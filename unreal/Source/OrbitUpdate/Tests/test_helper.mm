#include "MacFacts.h"
#include "Files.h"
#include "Unpack.h"
#include "Updater.h"
#include "OrbitCore/UpdateZip.h"
#include "check.h"
#include "test_update_help.h"

#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <functional>
#include <mach-o/dyld.h>
#include <signal.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace orbit::update;
extern char** environ;

// ---- What the tests stand on ---------------------------------------------------------------------------------------------------------------------

static const std::string Rule = "identifier \"test.orbit\"";
static std::string box, tools, outs;                         // a folder of our own, Source/OrbitUpdate, and the built programs

static int start(const std::vector<std::string>& words, bool quiet = true)
{
	std::vector<char*> all;
	for (const std::string& w : words) { all.push_back(const_cast<char*>(w.c_str())); }
	all.push_back(nullptr);
	posix_spawn_file_actions_t files;
	posix_spawn_file_actions_init(&files);
	if (quiet)
	{
		posix_spawn_file_actions_addopen(&files, 1, "/dev/null", O_WRONLY, 0);
		posix_spawn_file_actions_addopen(&files, 2, (box + "/noise.txt").c_str(), O_WRONLY | O_CREAT | O_APPEND, 0600);
	}
	pid_t process = 0;
	if (posix_spawnp(&process, all[0], &files, nullptr, all.data(), environ) != 0) { process = 0; }
	posix_spawn_file_actions_destroy(&files);
	return process;
}
static int wait(int process)
{
	int answer = 0;
	if (process <= 0 || waitpid(process, &answer, 0) != process) { return -1; }
	return WIFEXITED(answer) ? WEXITSTATUS(answer) : 128 + WTERMSIG(answer);
}
static int run(const std::vector<std::string>& words) { return wait(start(words)); }
static bool until(const std::function<bool()>& done, double seconds = 20)
{
	for (int i = 0; i < int(seconds * 50); ++i) { if (done()) { return true; } usleep(20'000); }
	return false;
}
static void put(const std::string& path, const std::string& text)
{
	makeFolder(above(path));
	CHECK(writeFile(path, text));
	chmod(path.c_str(), 0644);
}

/** A stand-in for the app: a program, two large files and a link, signed for this Mac only. */
struct Make
{
	std::string version = "1.0";
	std::string does = "up";
	std::string signer = "test.orbit";
	std::string inside = {};                                    // the version in its Info.plist, if that is another one
	std::string needs = "14.0";
	std::string folder = {};                                    // where it writes "started"
	std::string change = {};                                    // the second large file has this in it
	bool tampered = false;
	std::string notOn = {};                                     // a chip that its Info.plist names
	std::vector<std::pair<std::string, char>> containers = {};  // more large files: their names, and what makes their bytes
	bool helperTampered = false;                                // a byte of the signed program inside it was changed
};
static std::string large(char seed)
{
	// Not to be packed smaller, so the ranges in the zip are as large as the files.
	std::string out(600'000, 0);
	uint32_t n = uint32_t(seed) * 7919 + 1;
	for (char& c : out) { n = n * 1664525 + 1013904223; c = char(n >> 24); }
	return out;
}
static void makeApp(const std::string& app, const Make& m)
{
	removeAll(app);
	const std::string in = app + "/Contents/";
	makeFolder(in + "MacOS");
	CHECK(copyFile(outs + "/stand_in", in + "MacOS/Orbit", true));
	put(in + "Resources/does", m.does);
	put(in + "Resources/folder", m.folder);
	put(in + "Resources/version", m.version);
	put(in + "UE/land.pak", large('l'));
	put(in + "UE/town.pak", large('t') + m.change);
	for (const auto& [name, seed] : m.containers) { put(in + "UE/" + name, large(seed)); }
	CHECK(symlink("land.pak", (in + "UE/current").c_str()) == 0);
	const std::string& version = m.inside.empty() ? m.version : m.inside;
	put(in + "Info.plist", "<?xml version=\"1.0\" encoding=\"UTF-8\"?><plist version=\"1.0\"><dict><key>CFBundleExecutable</key><string>Orbit</string>"
		"<key>CFBundlePackageType</key><string>APPL</string><key>LSBackgroundOnly</key><true/><key>CFBundleIdentifier</key><string>" + m.signer + "</string>"
		"<key>CFBundleShortVersionString</key><string>" + version + "</string><key>LSMinimumSystemVersion</key><string>" + m.needs + "</string>"
		"<key>OrbitNotOn</key><array><string>Apple Z9</string><string>" + m.notOn + "</string></array></dict></plist>");
	const std::string helper = in + "Helpers/OrbitUpdater";
	if (m.helperTampered)
	{
		makeFolder(above(helper));
		CHECK(copyFile(outs + "/stand_in", helper, true) && run({"codesign", "-s", "-", "--force", helper}) == 0);
	}
	CHECK(run({"codesign", "-s", "-", "--force", "-r=designated => identifier \"" + m.signer + "\"", app}) == 0);
	if (m.tampered) { put(in + "Resources/does", "something else"); }
	if (m.helperTampered)
	{
		const int file = open(helper.c_str(), O_RDWR);
		char byte = 0;
		CHECK(pread(file, &byte, 1, 8192) == 1);
		byte = char(byte ^ 1);
		CHECK(pwrite(file, &byte, 1, 8192) == 1);
		close(file);
	}
}

/** One Mac with an app, and a GitHub with releases. */
struct Scene
{
	explicit Scene(const std::string& name, const Make& installed = {}) : at(box + "/" + name)
	{
		removeAll(at);
		makeFolder(web);
		makeFolder(above(job.app));
		Make m = installed;
		m.folder = job.folder;
		makeApp(job.app, m);
		job.rule = Rule;
		job.patience = 5;
		server = start({"python3", "-I", tools + "/Tests/server.py", web});
		CHECK(until([&] { return fileSize(web + "/port") > 0; }));
		const std::string address = "http://127.0.0.1:" + readFile(web + "/port");
		job.source = {address + "/releases.json", address + "/"};
		put(web + "/releases.json", "[]");
	}
	~Scene()
	{
		if (server > 0) { kill(server, SIGKILL); wait(server); }
		run({"pkill", "-9", "-f", at + "/"});
	}
	Scene(const Scene&) = delete;

	/** Publishes a version, made the way release.sh does it. */
	void publish(Make m, const std::string& notOn = "", const std::string& system = "14.0")
	{
		m.folder = job.folder;
		const std::string pack = at + "/pack";
		removeAll(pack);
		makeFolder(pack + "/Orbit");
		makeApp(pack + "/Orbit/Orbit.app", m);
		put(pack + "/Orbit/LICENSE", "MIT");
		const std::string zip = web + "/v" + m.version + "/" + zipName(m.version), table = web + "/v" + m.version + "/" + tableName(m.version);
		makeFolder(above(zip));
		removeAll(zip);
		CHECK(run({"sh", "-c", "cd \"$1\" && zip -qryX \"$2\" Orbit", "sh", pack, zip}) == 0);
		CHECK(run({"sh", "-c", "python3 -I \"$1\" \"$2\" \"$3\" \"$4\" \"$5\" > \"$6\"", "sh", tools + "/Tools/table.py", zip, m.version, system, notOn, table}) == 0);
		announce(m.version);
	}
	/** GitHub's list, from the files that are there. */
	void announce(const std::string& version, const std::string& zipSum = {}, const std::string& tableSum = {})
	{
		const std::string zip = web + "/v" + version + "/" + zipName(version), table = web + "/v" + version + "/" + tableName(version);
		const auto asset = [](const std::string& path, const std::string& name, const std::string& sum)
		{
			return "{\"name\": \"" + name + "\", \"size\": " + std::to_string(fileSize(path)) + ", \"digest\": \"sha256:" + (sum.empty() ? sha256(path) : sum) + "\"}";
		};
		put(web + "/releases.json", "[{\"tag_name\": \"v" + version + "\", \"body\": \"Buses **stop** now. More.\", \"assets\": [" + asset(zip, zipName(version), zipSum) + ", "
			+ asset(table, tableName(version), tableSum) + "]}]");
	}

	Status status() const { Status s; CHECK(read(readFile(job.folder + "/status"), s)); return s; }
	std::string installed() const { return meets(job.app, Rule) ? appVersion(job.app) : "broken"; }
	bool isPublished(const std::string& app) const { return run({"diff", "-r", app, at + "/pack/Orbit/Orbit.app"}) == 0; }
	std::string requests() const { return readFile(web + "/requests.txt"); }
	std::string newApp() const { return job.folder + "/ready/Orbit.app"; }
	std::vector<std::string> beside() const
	{
		std::vector<std::string> out;
		std::string all;
		FILE* f = popen(("ls -A '" + above(job.app) + "'").c_str(), "r");
		char line[512];
		while (f && std::fgets(line, sizeof(line), f)) { out.push_back(std::string(line, std::strlen(line) - 1)); }
		if (f) { pclose(f); }
		return out;
	}
	/** The helper as a process of its own, as in the game. */
	int helper(const std::string& what) const
	{
		return start({outs + "/run", "--job", what, job.app, job.folder, job.source.list, job.source.files});
	}
	/** Starts the installed app and waits until it is up. */
	void play() const
	{
		makeFolder(job.folder);
		removeAll(job.folder + "/started");
		CHECK(startApp(job.app) > 0);
		CHECK(until([&] { return fileSize(job.folder + "/started") > 0; }));
	}
	/** Ends whatever version is running. */
	void quit() const { run({"pkill", "-9", "-f", job.app + "/Contents/MacOS/"}); }
	std::string runs() const { std::string r = readFile(job.folder + "/runs"); for (char& c : r) { if (c == '\n') { c = ' '; } } return r; }

	std::string at;
	std::string web = at + "/web";
	int server = 0;
	Job job{at + "/My Apps/Orbit.app", at + "/player data/Update", {}, {}};
};

#define SAYS(scene, w, y) do { const Status s_ = (scene).status(); CHECK(s_.word == (w)); CHECK(s_.why == (y)); } while (0)

// ---- Is there something new? ---------------------------------------------------------------------------------------------------------------------

TEST(look_finds_a_newer_version_with_its_news)
{
	Scene s("look");
	CHECK(look(s.job) == Fine);
	SAYS(s, Word::Current, Why::None);
	s.publish({"1.1"});
	CHECK(look(s.job) == Fine);
	const Status t = s.status();
	CHECK(t.word == Word::Found && t.version == "1.1" && t.news == "Buses stop now.");
	CHECK(t.left > 0 && t.left < 600'000);                        // the two large files have not changed
	CHECK(s.requests().find(".zip") == std::string::npos);        // nothing is downloaded before the player agrees
	CHECK(s.requests().find("Darwin") == std::string::npos && s.requests().find("Orbit en") != std::string::npos);
	s.publish({"0.9"});
	CHECK(look(s.job) == Fine);
	SAYS(s, Word::Current, Why::None);
}

TEST(look_is_quiet_when_the_new_version_is_for_other_macs)
{
	Scene s("others");
	s.publish({"1.1"}, "Apple Z9," + thisChip());
	CHECK(look(s.job) == Fine);
	SAYS(s, Word::Current, Why::NotThisChip);
	CHECK(s.status().detail == thisChip());
	s.publish({"1.1"}, "", "99.0");
	CHECK(look(s.job) == Fine);
	SAYS(s, Word::Current, Why::NotThisSystem);
	CHECK(get(s.job) == Fine);                                    // and it is not downloaded either
	CHECK(s.requests().find(".zip") == std::string::npos);
}

TEST(look_says_when_github_does_not_answer)
{
	Scene s("offline");
	s.job.source.list = "http://127.0.0.1:1/releases.json";
	CHECK(look(s.job) == Wrong);
	SAYS(s, Word::Failed, Why::NoAnswer);
}

TEST(look_survives_an_answer_that_makes_no_sense)
{
	Scene s("nonsense");
	for (const char* answer : {"[]", "{}", "null", "[1, null, {\"tag_name\": 5, \"assets\": {}}]", "<html>", "[{\"tag_name\": \"v9.9\", \"assets\": [{\"name\": 1}, null]}]"})
	{
		put(s.web + "/releases.json", answer);
		CHECK(look(s.job) == Fine);
		SAYS(s, Word::Current, Why::None);
	}
}

TEST(look_says_why_this_copy_cannot_be_updated)
{
	Scene s("place");
	s.publish({"1.1"});
	const std::string folder = above(s.job.app);
	chmod(folder.c_str(), 0555);
	CHECK(look(s.job) == Wrong);
	SAYS(s, Word::Failed, Why::NotAllowed);
	CHECK(s.status().version == "1.1");
	CHECK(get(s.job) == Wrong);
	CHECK(s.requests().find(".zip") == std::string::npos);        // found out before gigabytes are downloaded
	chmod(folder.c_str(), 0755);
	chmod(s.job.app.c_str(), 0555);
	CHECK(look(s.job) == Wrong);
	SAYS(s, Word::Failed, Why::NotAllowed);
	chmod(s.job.app.c_str(), 0755);

	const std::string image = s.at + "/orbit.dmg", disk = box + "/disks/image";
	makeFolder(above(disk));
	CHECK(run({"hdiutil", "create", "-quiet", "-fs", "APFS", "-srcfolder", folder, "-volname", "Orbit", image}) == 0);
	CHECK(run({"hdiutil", "attach", "-quiet", "-nobrowse", "-readonly", "-mountpoint", disk, image}) == 0);
	Job from = s.job;
	from.app = disk + "/Orbit.app";
	CHECK(look(from) == Wrong);
	SAYS(s, Word::Failed, Why::FromImage);
	CHECK(run({"hdiutil", "detach", "-quiet", "-force", disk}) == 0);

	from.app = s.at + "/AppTranslocation/1-2/d/Orbit.app";
	Make m;
	makeFolder(above(from.app));
	makeApp(from.app, m);
	CHECK(look(from) == Wrong);
	SAYS(s, Word::Failed, Why::Translocated);
}

// ---- The download --------------------------------------------------------------------------------------------------------------------------------

TEST(get_downloads_only_what_changed)
{
	Scene s("part");
	s.publish({.version = "1.1", .change = "a new street"});
	CHECK(get(s.job) == Fine);
	SAYS(s, Word::Ready, Why::None);
	CHECK(s.status().percent == 100 && s.status().left == 0);
	CHECK(s.isPublished(s.newApp()));
	CHECK(meets(s.newApp(), Rule));
	CHECK(s.installed() == "1.0");                                // nothing has changed for the player yet
	CHECK(s.requests().find(zipName("1.1") + " all") == std::string::npos);
	CHECK(s.requests().find(zipName("1.1") + " bytes=") != std::string::npos);
	CHECK(fileSize(s.job.folder + "/" + zipName("1.1")) < 0);     // the download is gone
	CHECK(look(s.job) == Fine);
	SAYS(s, Word::Ready, Why::None);                              // still known at the next start
}

TEST(get_follows_containers_that_come_go_and_get_another_number)
{
	// Unreal loads every container it finds, so one of the old version that stayed would be a fault in the game.
	Scene s("containers", {.containers = {{"pakchunk1-Mac.ucas", 'a'}, {"pakchunk2-Mac.ucas", 'b'}, {"pakchunk3-Mac.ucas", 'c'}}});
	s.publish({.version = "1.1", .containers = {{"pakchunk1-Mac.ucas", 'a'}, {"pakchunk2-Mac.ucas", 'c'}, {"pakchunk4-Mac.ucas", 'd'}}});
	CHECK(get(s.job) == Fine);
	CHECK(s.isPublished(s.newApp()));                             // the same files with the same bytes, and no others
	CHECK(fileSize(s.newApp() + "/Contents/UE/pakchunk3-Mac.ucas") < 0);
	CHECK(s.requests().find(zipName("1.1") + " all") == std::string::npos);
}

TEST(get_downloads_everything_when_nothing_is_the_same)
{
	Scene s("whole");
	put(s.job.app + "/Contents/UE/land.pak", large('x'));         // somebody changed the installed copy: same size, other bytes
	put(s.job.app + "/Contents/UE/town.pak", "short");
	s.publish({"1.1"});
	CHECK(get(s.job) == Fine);
	CHECK(s.isPublished(s.newApp()));
	CHECK(s.requests().find(zipName("1.1") + " all") != std::string::npos);
}

TEST(get_goes_on_where_a_download_broke_off)
{
	for (const bool whole : {false, true})
	{
		Scene s(whole ? "resume whole" : "resume part");
		if (whole) { put(s.job.app + "/Contents/UE/land.pak", "short"); }
		s.publish({.version = "1.1", .change = "more"});
		const int helper = s.helper("get");
		put(s.web + "/cut", "50000");                               // each answer brings 50 kB, and then the line breaks
		wait(helper);
		SAYS(s, Word::Ready, Why::None);
		CHECK(s.isPublished(s.newApp()));
	}
}

TEST(get_keeps_what_is_there_after_the_helper_was_killed)
{
	Scene s("killed");
	put(s.job.app + "/Contents/UE/land.pak", "short");
	put(s.job.app + "/Contents/UE/town.pak", "short");
	s.publish({"1.1"});
	put(s.web + "/cut", "200000");
	put(s.web + "/hold", "yes");                                  // and then nothing more comes
	const int helper = s.helper("get");
	CHECK(until([&] { return readFile(s.job.folder + "/progress").find("done 200000") != std::string::npos; }));
	kill(helper, SIGKILL);
	wait(helper);
	removeAll(s.web + "/cut");
	removeAll(s.web + "/hold");
	CHECK(look(s.job) == Fine);
	const int64_t size = fileSize(s.web + "/v1.1/" + zipName("1.1"));
	CHECK(s.status().left <= size - 200000);
	removeAll(s.web + "/requests.txt");
	CHECK(get(s.job) == Fine);
	CHECK(s.requests().find(zipName("1.1") + " all") == std::string::npos);
	CHECK(s.isPublished(s.newApp()));
}

TEST(get_works_where_only_whole_files_can_be_sent)
{
	Scene s("no ranges");
	s.publish({.version = "1.1", .change = "more"});
	put(s.web + "/no_ranges", "yes");
	CHECK(get(s.job) == Fine);
	CHECK(s.isPublished(s.newApp()));
}

TEST(get_ends_when_the_game_has_gone)
{
	Scene s("gone");
	s.publish({"1.1"});
	s.job.game = 1;                                               // not our parent
	CHECK(get(s.job) == Wrong);
	SAYS(s, Word::Failed, Why::Stopped);
}

TEST(get_does_not_go_on_to_another_address_without_https)
{
	Scene s("redirect");
	s.publish({"1.1"});
	// The other address has the very same files, so only its name can be the reason.
	const std::string other = s.at + "/other";
	makeFolder(other);
	CHECK(run({"cp", "-R", s.web + "/v1.1", other}) == 0);
	const int server = start({"python3", "-I", tools + "/Tests/server.py", other});
	CHECK(until([&] { return fileSize(other + "/port") > 0; }));
	put(s.web + "/redirect", "http://localhost:" + readFile(other + "/port"));
	CHECK(get(s.job) == Wrong);
	SAYS(s, Word::Failed, Why::NoAnswer);
	CHECK(!isFolder(s.newApp()) && fileSize(other + "/requests.txt") < 0);
	put(s.web + "/redirect", "http://127.0.0.1:" + readFile(other + "/port"));    // a rehearsal may go on to the same Mac
	CHECK(get(s.job) == Fine);
	kill(server, SIGKILL);
	wait(server);
}

TEST(only_one_helper_works_at_a_time)
{
	Scene s("busy");
	makeFolder(s.job.folder);
	const int lock = open((s.job.folder + "/lock").c_str(), O_CREAT | O_RDWR, 0600);
	CHECK(flock(lock, LOCK_EX | LOCK_NB) == 0);
	CHECK(look(s.job) == Busy && get(s.job) == Busy && install(s.job) == Busy);
	CHECK(fileSize(s.job.folder + "/status") < 0);
	close(lock);
	CHECK(look(s.job) == Fine);
}

// ---- What may not get in -------------------------------------------------------------------------------------------------------------------------

/** After every refusal: the installed app is as before, and nothing is left that could be installed. */
static void refused(Scene& s, Why why)
{
	CHECK(get(s.job) == Wrong);
	SAYS(s, Word::Failed, why);
	CHECK(s.installed() == "1.0");
	CHECK(!isFolder(s.newApp()) && !isFolder(s.job.folder + "/unpacking"));
	CHECK(fileSize(s.job.folder + "/" + zipName("1.1")) < 0);
	CHECK(install(s.job) == Wrong);
	CHECK(s.installed() == "1.0");
}

TEST(get_refuses_a_download_with_another_sha256)
{
	Scene s("sum");
	put(s.job.app + "/Contents/UE/land.pak", "short");            // nothing to use again, so the whole file is downloaded and compared
	put(s.job.app + "/Contents/UE/town.pak", "short");
	s.publish({"1.1"});
	s.announce("1.1", std::string(64, '0'));
	CHECK(get(s.job) == Wrong);
	SAYS(s, Word::Failed, Why::Damaged);
	CHECK(!isFolder(s.newApp()) && fileSize(s.job.folder + "/" + zipName("1.1")) < 0);
}

TEST(get_refuses_a_changed_byte_in_a_part)
{
	Scene s("byte");
	s.publish({.version = "1.1", .change = "more"});
	const std::string zip = s.web + "/v1.1/" + zipName("1.1");
	std::string bytes = readFile(zip, 1 << 30);
	const std::string sum = sha256(zip);
	// In the middle of the file that changed. The list of the zip stays whole.
	const size_t at = bytes.find("town.pak") + 200'000;
	bytes[at] = char(~bytes[at]);
	put(zip, bytes);
	s.announce("1.1", sum);
	refused(s, Why::Damaged);
}

TEST(get_refuses_a_table_that_was_changed)
{
	Scene s("table");
	s.publish({"1.1"});
	const std::string table = s.web + "/v1.1/" + tableName("1.1"), sum = sha256(table);
	put(table, readFile(table) + " ");
	s.announce("1.1", {}, sum);
	CHECK(get(s.job) == Fine);
	SAYS(s, Word::Current, Why::None);                            // as if there were no such release
	CHECK(!isFolder(s.newApp()));
}

TEST(get_refuses_an_app_of_somebody_else)
{
	Scene s("signer");
	s.publish({.version = "1.1", .signer = "someone.else"});
	refused(s, Why::NotOurs);
	s.publish({.version = "1.1", .tampered = true});
	refused(s, Why::NotOurs);
}

TEST(get_refuses_our_name_without_our_signature)
{
	Scene s("name");
	s.publish({.version = "1.1", .signer = "io.github.delwoa.orbit"});
	s.job.rule = OurRule;
	refused(s, Why::NotOurs);
}

TEST(get_refuses_a_changed_program_inside_the_app)
{
	Scene s("nested");
	s.publish({.version = "1.1", .helperTampered = true});
	refused(s, Why::NotOurs);
}

TEST(get_asks_the_signed_app_too_which_chips_it_is_not_for)
{
	Scene s("signed facts");
	s.publish({.version = "1.1", .notOn = thisChip()});            // the table says nothing about this chip
	CHECK(get(s.job) == Wrong);
	SAYS(s, Word::Failed, Why::NotThisChip);
	CHECK(s.status().detail == thisChip() && !isFolder(s.newApp()));
}

TEST(get_refuses_another_version_than_announced)
{
	Scene s("version");
	s.publish({.version = "1.1", .inside = "0.5"});
	refused(s, Why::WrongVersion);
	s.publish({.version = "1.1", .needs = "99.0"});               // the table says 14.0, the app knows better
	refused(s, Why::NotThisSystem);
}

/** A release whose zip was made by hand, with a table that fits it. */
static void publishBad(Scene& s, std::vector<ZipPart> parts)
{
	const std::string zip = s.web + "/v1.1/" + zipName("1.1"), table = s.web + "/v1.1/" + tableName("1.1");
	put(zip, makeZip(parts));
	std::string files;
	for (const ZipPart& p : parts)
	{
		if ((p.mode & S_IFMT) != S_IFREG || !p.path.starts_with("Orbit/Orbit.app/") || !isSafePath(p.path)) { continue; }
		put(box + "/one", p.data);
		files += std::string(files.empty() ? "" : ",") + "{\"path\": \"" + p.path + "\", \"size\": " + std::to_string(p.data.size()) + ", \"sha256\": \"" + sha256(box + "/one")
			+ "\", \"at\": " + std::to_string(p.at) + ", \"packed\": " + std::to_string(p.takes) + "}";
	}
	put(table, "{\"version\": \"1.1\", \"macos\": \"14.0\", \"not_on\": [], \"files\": [" + files + "]}");
	s.announce("1.1");
}

TEST(get_writes_nothing_outside_its_folder)
{
	Scene s("evil");
	const std::string outside = s.job.folder + "/evil";
	const std::vector<std::vector<ZipPart>> tricks{
		{{"Orbit/Orbit.app/../../../evil", "x"}},
		{{"../evil", "x"}},
		{{outside, "x"}},
		{{"Orbit/Orbit.app/out", "../../..", 0120755}},
		{{"Orbit/Orbit.app/out", s.job.folder, 0120755}},
		{{"Orbit/Orbit.app/out", "../../..", 0120755}, {"Orbit/Orbit.app/out/evil", "x"}},
		{{"Orbit/Orbit.app/OUT/evil", "x"}, {"Orbit/Orbit.app/out", "../..", 0120755}},
		{{"Orbit/Orbit.app/twice", "x"}, {"Orbit/Orbit.app/TWICE", "y"}},
		{{"Orbit/Orbit.app/no folder/file", "x"}},
	};
	for (const std::vector<ZipPart>& trick : tricks)
	{
		std::vector<ZipPart> parts = appParts();
		parts.insert(parts.end(), trick.begin(), trick.end());
		publishBad(s, parts);
		CHECK(get(s.job) == Wrong);
		const Status t = s.status();
		CHECK(t.word == Word::Failed && (t.why == Why::BadRelease || t.why == Why::Damaged));
		CHECK(!isFolder(s.newApp()) && !isFolder(s.job.folder + "/unpacking"));
		CHECK(fileSize(outside) < 0 && fileSize(s.at + "/evil") < 0 && fileSize(above(s.job.folder) + "/evil") < 0);
	}
	std::vector<ZipPart> good = appParts();                       // the same way without a trick gets as far as the signature
	publishBad(s, good);
	CHECK(get(s.job) == Wrong);
	SAYS(s, Word::Failed, Why::NotOurs);
}

TEST(get_refuses_a_file_that_unpacks_to_more_than_it_says)
{
	Scene s("bomb");
	std::vector<ZipPart> parts = appParts();
	parts.push_back({"Orbit/Orbit.app/bomb", std::string(5'000'000, 'x'), 0100644, true, {}, 0, 10});
	publishBad(s, parts);
	std::string table = readFile(s.web + "/v1.1/" + tableName("1.1"));
	const size_t at = table.find("\"size\": 5000000");
	table.replace(at, 15, "\"size\": 10");
	put(s.web + "/v1.1/" + tableName("1.1"), table);
	s.announce("1.1");
	refused(s, Why::Damaged);
}

// ---- Room ----------------------------------------------------------------------------------------------------------------------------------------

/** A small disk of its own. */
struct Disk
{
	Disk(const std::string& name, const std::string& size, const std::string& kind = "APFS") : at(box + "/disks/" + name)
	{
		makeFolder(above(at));
		const std::string image = box + "/" + name + ".sparseimage";
		CHECK(run({"hdiutil", "create", "-quiet", "-type", "SPARSE", "-fs", kind, "-size", size, "-volname", name, image}) == 0);
		CHECK(run({"hdiutil", "attach", "-quiet", "-nobrowse", "-owners", "on", "-mountpoint", at, image}) == 0);
	}
	~Disk() { run({"hdiutil", "detach", "-quiet", "-force", at}); }
	std::string at;
};

TEST(get_needs_room_before_it_downloads)
{
	Scene s("room");
	const Disk disk("small", "60m");
	s.publish({"1.1"});
	s.job.folder = disk.at + "/Update";
	CHECK(get(s.job) == Wrong);
	SAYS(s, Word::Failed, Why::NoRoom);
	CHECK(s.status().detail == "2");                              // gigabytes, rounded up
	CHECK(s.requests().find(".zip") == std::string::npos);
}

TEST(unpack_stops_when_the_disk_is_full)
{
	const Disk disk("full", "20m");
	std::vector<ZipPart> parts = appParts();
	parts.push_back({"Orbit/Orbit.app/big", std::string(40'000'000, 'x'), 0100644, true});
	const std::string zip = box + "/big.zip";
	put(zip, makeZip(parts));
	Table t{"1.1", "14.0", {}, {}};
	for (const ZipPart& p : parts)
	{
		if ((p.mode & S_IFMT) != S_IFREG) { continue; }
		put(box + "/one", p.data);
		t.files.push_back({p.path, sha256(box + "/one"), int64_t(p.data.size()), p.at, 1});
	}
	const auto to = [&](const std::string& into) { return unpack({zip, "", into, t, {}, [](int) { return true; }}); };
	CHECK(to(box + "/fits") == Why::None);
	CHECK(to(disk.at + "/new") == Why::NoRoom);
	CHECK(unpack({zip, "", box + "/stopped", t, {}, [](int) { return false; }}) == Why::Stopped);
}

TEST(an_update_can_lie_on_another_disk_than_the_app)
{
	Scene s("two disks");
	const Disk disk("other", "4g");
	s.job.folder = disk.at + "/Update";
	s.publish({"1.1"});
	CHECK(get(s.job) == Fine);
	CHECK(s.isPublished(s.newApp()));
	CHECK(install(s.job) == Fine);
	CHECK(s.installed() == "1.1" && s.isPublished(s.job.app));
	CHECK(s.beside().size() == 1);
	s.quit();                                                     // it writes to that disk
}

TEST(a_disk_that_cannot_exchange_folders_is_known_before)
{
	const Disk disk("stick", "20m", "ExFAT");
	makeFolder(disk.at + "/Orbit.app");
	CHECK(!placeOf(disk.at + "/Orbit.app").canSwap);
	CHECK(placeOf(box).canSwap);
}

// ---- The exchange --------------------------------------------------------------------------------------------------------------------------------

TEST(install_waits_for_the_game_and_starts_the_new_one)
{
	Scene s("install");
	s.publish({.version = "1.1", .change = "more"});
	s.play();
	CHECK(get(s.job) == Fine);
	const int helper = s.helper("install");
	CHECK(until([&] { return s.status().word == Word::Quit; }));
	usleep(500'000);
	CHECK(s.installed() == "1.0");                                // while the game runs it is not touched
	s.quit();
	CHECK(wait(helper) == Fine);
	SAYS(s, Word::Current, Why::None);
	CHECK(s.installed() == "1.1" && s.isPublished(s.job.app));
	CHECK(s.runs() == "1.0 1.1 ");
	CHECK(s.beside() == std::vector<std::string>{"Orbit.app"});
	CHECK(!isFolder(s.job.folder + "/ready"));
}

TEST(install_brings_the_old_one_back_when_the_new_one_does_not_start)
{
	Scene s("crash");
	s.publish({.version = "1.1", .does = "crash"});
	CHECK(get(s.job) == Fine);
	put(s.job.folder + "/started", "1.1");                        // from an earlier try, so it says nothing about this one
	CHECK(install(s.job) == Wrong);
	SAYS(s, Word::Failed, Why::NotStarted);
	CHECK(s.status().version == "1.1");
	CHECK(s.installed() == "1.0");
	CHECK(until([&] { return s.runs() == "1.1 1.0 "; }));         // and it runs again
	CHECK(s.beside() == std::vector<std::string>{"Orbit.app"});
}

TEST(versions_that_did_not_start_are_only_offered_when_the_player_asks)
{
	Scene s("refused");
	for (const char* version : {"1.1", "1.2"})
	{
		s.publish({.version = version, .does = "crash"});
		CHECK(get(s.job) == Fine);
		CHECK(install(s.job) == Wrong);
		s.quit();
	}
	for (const char* version : {"1.1", "1.2"})                     // 1.1 is the newest again when 1.2 is withdrawn
	{
		s.announce(version);
		CHECK(look(s.job) == Wrong);
		SAYS(s, Word::Failed, Why::NotStarted);                     // not offered, but there to be asked for
		CHECK(s.status().version == version);
		CHECK(get(s.job) == Wrong);
	}
	s.job.again = true;
	CHECK(look(s.job) == Fine);
	SAYS(s, Word::Found, Why::None);
	CHECK(get(s.job) == Fine);
	s.job.again = false;
	CHECK(look(s.job) == Fine);
	SAYS(s, Word::Ready, Why::None);                              // the next game still knows that the player wanted it

	Scene t("refused and newer");
	put(t.job.folder + "/refused", "1.1\n");
	t.publish({"1.2"});
	CHECK(look(t.job) == Fine);
	SAYS(t, Word::Found, Why::None);
	CHECK(t.status().version == "1.2");
}

TEST(install_never_deletes_the_old_one_when_it_cannot_go_back)
{
	for (const std::string does : {"keep app", "keep folder"})
	{
		Scene s(does);
		const std::string folder = above(s.job.app);
		s.publish({.version = "1.1", .does = does});
		CHECK(get(s.job) == Fine);
		CHECK(install(s.job) == Wrong);
		SAYS(s, Word::Failed, Why::NotPutBack);
		const std::string old = s.status().detail;                  // what the player is told
		CHECK(appVersion(old) == "1.0" && meets(old, Rule));
		CHECK((old == folder + "/Orbit 1.0.app") == (does == "keep app"));
		CHECK(until([&] { return s.runs() == "1.1 1.0 "; }));       // the old one runs from there
		run({"pkill", "-9", "-f", old});
		chmod(folder.c_str(), 0755);
		chmod(s.job.app.c_str(), 0755);

		look(s.job);
		get(s.job);
		CHECK(appVersion(old) == "1.0");                            // clearing up leaves it alone
		put(s.job.folder + "/started", "1.1");
		look(s.job);
		CHECK(appVersion(old) == (does == "keep app" ? "1.0" : ""));    // the hidden one goes when the new one works after all
	}
}

TEST(install_does_not_trust_a_word_that_it_cannot_delete)
{
	Scene s("old word");
	s.publish({.version = "1.1", .does = "crash"});
	CHECK(get(s.job) == Fine);
	const std::string word = s.job.folder + "/started";
	put(word, "1.1");
	CHECK(chflags(word.c_str(), UF_IMMUTABLE) == 0);
	CHECK(install(s.job) == Wrong);
	CHECK(chflags(word.c_str(), 0) == 0);
	SAYS(s, Word::Failed, Why::NotReplaced);
	CHECK(s.installed() == "1.0" && s.beside().size() == 1);
}

TEST(install_leaves_nothing_unwatched_when_the_player_logs_out)
{
	Scene s("log out");
	s.publish({.version = "1.1", .does = "slow"});
	CHECK(get(s.job) == Fine);
	s.play();
	int helper = s.helper("install");
	CHECK(until([&] { return s.status().word == Word::Quit; }));
	kill(helper, SIGTERM);
	CHECK(wait(helper) == Wrong);
	s.quit();
	CHECK(s.installed() == "1.0" && s.beside().size() == 1);
	CHECK(look(s.job) == Fine);
	SAYS(s, Word::Ready, Why::None);                              // the download is kept

	helper = s.helper("install");                                 // and now while the new one starts
	CHECK(until([&] { return s.runs() == "1.0 1.1 "; }));
	kill(helper, SIGTERM);
	s.quit();
	CHECK(wait(helper) == Wrong);
	CHECK(s.installed() == "1.0" && s.beside().size() == 1);
	CHECK(look(s.job) == Fine);
	SAYS(s, Word::Ready, Why::None);                              // it had no fair try, so it is still offered
	CHECK(install(s.job) == Fine);
	CHECK(s.installed() == "1.1");
}

TEST(install_keeps_the_download_when_the_player_logs_out_before_the_game_has_ended)
{
	// Large enough that the check of the signature takes a moment, in which the helper is told to end.
	Scene s("log out early");
	Make m{.version = "1.1"};
	for (int i = 0; i < 60; ++i) { m.containers.push_back({"more" + std::to_string(i) + ".pak", char('A' + i)}); }
	s.publish(m);
	CHECK(get(s.job) == Fine);
	s.play();
	for (int i = 0; i < 3; ++i)
	{
		const int helper = s.helper("install");
		const auto isBeside = [](const std::string& folder)
		{
			DIR* all = opendir(folder.c_str());
			int many = 0;
			while (all && readdir(all)) { ++many; }
			if (all) { closedir(all); }
			return many > 3;                                        // ".", "..", the app and the folder that has just been made
		};
		const time_t from = time(nullptr);
		while (!isBeside(above(s.job.app)) && time(nullptr) - from < 20) { usleep(200); }
		kill(helper, SIGTERM);
		CHECK(wait(helper) == Wrong);
		CHECK(s.beside().size() == 1 && s.installed() == "1.0");
		CHECK(look(s.job) == Fine);
		SAYS(s, Word::Ready, Why::None);
	}
}

TEST(install_opens_the_old_one_again_when_macos_does_not_let_it_go)
{
	Scene s("immovable");
	s.publish({"1.1"});
	CHECK(get(s.job) == Fine);
	s.play();
	const int helper = s.helper("install");
	CHECK(until([&] { return s.status().word == Word::Quit; }));
	CHECK(chflags(s.job.app.c_str(), UF_IMMUTABLE) == 0);
	s.quit();
	CHECK(wait(helper) == Wrong);
	CHECK(chflags(s.job.app.c_str(), 0) == 0);
	SAYS(s, Word::Failed, Why::NotReplaced);
	CHECK(until([&] { return s.runs() == "1.0 1.0 "; }, 5));       // the player asked for a restart
	CHECK(s.installed() == "1.0" && s.beside().size() == 1 && isFolder(s.newApp()));
}

TEST(install_brings_the_old_one_back_when_the_new_program_cannot_run)
{
	Scene s("no program");
	Make m{"1.1"};
	s.publish(m);
	CHECK(get(s.job) == Fine);
	// Signed again without a program that this Mac can run, as with a damaged build.
	put(s.newApp() + "/Contents/MacOS/Orbit", "not a program");
	chmod((s.newApp() + "/Contents/MacOS/Orbit").c_str(), 0755);
	CHECK(run({"codesign", "-s", "-", "--force", "-r=designated => identifier \"test.orbit\"", s.newApp()}) == 0);
	CHECK(install(s.job) == Wrong);
	SAYS(s, Word::Failed, Why::NotStarted);
	CHECK(s.installed() == "1.0" && s.beside().size() == 1);
}

TEST(install_gives_a_slow_start_its_time)
{
	Scene s("slow");
	s.publish({.version = "1.1", .does = "slow"});
	CHECK(get(s.job) == Fine);
	CHECK(install(s.job) == Fine);
	CHECK(s.installed() == "1.1");
}

TEST(install_gives_up_when_the_game_stays_open)
{
	Scene s("open");
	s.publish({"1.1"});
	CHECK(get(s.job) == Fine);
	s.play();
	s.job.patience = 1;
	CHECK(install(s.job) == Wrong);
	SAYS(s, Word::Failed, Why::StillOpen);
	CHECK(s.installed() == "1.0" && s.beside().size() == 1);
	usleep(500'000);
	CHECK(s.runs() == "1.0 ");                                    // two games of one player would write the same saves
	CHECK(look(s.job) == Fine);
	SAYS(s, Word::Ready, Why::None);                              // nothing has to be downloaded again
	s.quit();
	CHECK(install(s.job) == Fine);
	CHECK(s.installed() == "1.1");
}

TEST(install_opens_the_game_again_while_somebody_else_plays)
{
	Scene s("two_players");
	s.publish({"1.1"});
	CHECK(get(s.job) == Fine);
	s.play();                                                     // in another account of this Mac
	s.job.patience = 1;
	s.job.game = 1;                                               // the game that asked has ended: it is not our parent any more
	CHECK(install(s.job) == Wrong);
	SAYS(s, Word::Failed, Why::StillOpen);
	CHECK(until([&] { return s.runs() == "1.0 1.0 "; }, 5));
	CHECK(s.installed() == "1.0");
}

TEST(install_checks_again_what_has_waited)
{
	Scene s("changed");
	s.publish({"1.1"});
	CHECK(get(s.job) == Fine);
	put(s.newApp() + "/Contents/Resources/does", "something else");
	CHECK(install(s.job) == Wrong);
	SAYS(s, Word::Failed, Why::NotOurs);
	CHECK(s.installed() == "1.0" && s.beside().size() == 1 && !isFolder(s.newApp()));
}

TEST(install_refuses_a_link_to_an_app)
{
	// Whoever owns the place it leads to could change the app after the check.
	Scene s("link");
	s.publish({"1.1"});
	CHECK(get(s.job) == Fine);
	const std::string elsewhere = s.at + "/elsewhere.app";
	CHECK(rename(s.newApp().c_str(), elsewhere.c_str()) == 0 && symlink(elsewhere.c_str(), s.newApp().c_str()) == 0);
	CHECK(install(s.job) == Wrong);
	SAYS(s, Word::Failed, Why::NotOurs);
	CHECK(isFolder(s.job.app) && s.installed() == "1.0" && s.beside().size() == 1);
	CHECK(appVersion(elsewhere) == "1.1");                        // what it leads to is somebody else's
}

TEST(install_leaves_a_newer_version_alone_that_comes_while_it_waits)
{
	Scene s("by hand later");
	s.publish({"1.1"});
	CHECK(get(s.job) == Fine);
	s.play();
	const int helper = s.helper("install");
	CHECK(until([&] { return s.status().word == Word::Quit; }));
	const std::string newer = s.at + "/newer.app";
	makeApp(newer, {.version = "1.2", .folder = s.job.folder});
	CHECK(swapFolders(newer, s.job.app));
	run({"pkill", "-9", "-f", newer});
	CHECK(wait(helper) == Wrong);
	CHECK(s.installed() == "1.2" && s.beside().size() == 1);
}

TEST(install_leaves_a_newer_version_alone_that_came_by_hand)
{
	Scene s("by hand");
	s.publish({"1.1"});
	CHECK(get(s.job) == Fine);
	makeApp(s.job.app, {.version = "1.2"});
	CHECK(install(s.job) == Fine);
	SAYS(s, Word::Current, Why::None);
	CHECK(s.installed() == "1.2" && !isFolder(s.newApp()));
}

TEST(install_does_not_bring_back_an_app_that_was_thrown_away)
{
	Scene s("thrown away");
	s.publish({"1.1"});
	s.play();
	CHECK(get(s.job) == Fine);
	const int helper = s.helper("install");
	CHECK(until([&] { return s.status().word == Word::Quit; }));
	const std::string bin = s.at + "/bin.app";
	CHECK(rename(s.job.app.c_str(), bin.c_str()) == 0);
	run({"pkill", "-9", "-f", bin});
	CHECK(wait(helper) == Wrong);
	CHECK(s.beside().empty());
}

TEST(install_can_die_at_any_moment)
{
	Scene s("dies");
	s.publish({"1.1"});
	CHECK(get(s.job) == Fine);
	const std::string kept = s.at + "/kept", first = s.at + "/first";
	CHECK(run({"cp", "-cR", s.job.folder + "/ready", kept}) == 0 && run({"cp", "-cR", s.job.app, first}) == 0);
	int olds = 0, news = 0, waiting = 0;
	for (int i = 0; i < 30; ++i)
	{
		const int helper = s.helper("install");
		usleep(useconds_t(20'000 * i));
		kill(helper, SIGKILL);
		wait(helper);
		CHECK(until([&] { s.quit(); usleep(50'000); return !isRunning(s.job.app); }));    // macOS can still be opening what the helper asked for
		const std::string now = s.installed();
		CHECK(now == "1.0" || now == "1.1");                        // never nothing, and never something in between
		(now == "1.0" ? olds : news)++;
		// The next start clears up, but the old one stays until the new one has said that it is up.
		const bool isUp = readFile(s.job.folder + "/started") == "1.1";
		CHECK(look(s.job) == Fine);
		if (now == "1.1" && !isUp && s.beside().size() == 2)
		{
			CHECK(appVersion(above(s.job.app) + "/" + s.beside()[0] + "/Orbit.app") == "1.0" || appVersion(above(s.job.app) + "/" + s.beside()[1] + "/Orbit.app") == "1.0");
			waiting++;
			put(s.job.folder + "/started", "1.1");
			CHECK(look(s.job) == Fine);
		}
		CHECK(s.beside() == std::vector<std::string>{"Orbit.app"});
		removeAll(s.job.folder + "/started");
		removeAll(s.job.app);
		removeAll(s.job.folder + "/ready");
		CHECK(run({"cp", "-cR", first, s.job.app}) == 0 && run({"cp", "-cR", kept, s.job.folder + "/ready"}) == 0);
	}
	std::printf("  killed 30 times: %d times the old one was there, %d times the new one, and %d times the old one still beside it\n", olds, news, waiting);
	CHECK(olds > 0 && news > 0);
}

// ---- The rule for our own app --------------------------------------------------------------------------------------------------------------------

TEST(the_rule_fits_the_app_that_players_have)
{
	const std::string app = "/Applications/Orbit.app";
	if (appVersion(app).empty()) { std::printf("  skipped: there is no %s\n", app.c_str()); return; }
	CHECK(meets(app, OurRule));
	CHECK(!meets(app, std::string(OurRule) + " and certificate leaf[subject.OU] = \"0000000000\""));
	const std::string copy = box + "/copy.app";
	CHECK(run({"cp", "-cR", app, copy}) == 0);
	CHECK(meets(copy, OurRule));
	const std::string note = copy + "/Contents/Resources/PrivacyInfo.xcprivacy";
	put(note, readFile(note) + " ");
	CHECK(!meets(copy, OurRule));
	removeAll(copy);
}

TEST(the_program_itself_goes_on_as_a_copy_and_keeps_to_our_rule)
{
	Scene s("program");
	s.publish({.version = "1.1", .signer = "io.github.delwoa.orbit"});
	CHECK(get(s.job) == Wrong);                                   // so put it there by hand
	CHECK(run({"mkdir", "-p", s.job.folder + "/ready"}) == 0 && run({"cp", "-R", s.at + "/pack/Orbit/Orbit.app", s.job.folder + "/ready/"}) == 0);
	CHECK(run({outs + "/OrbitUpdater", "install", s.job.app, s.job.folder}) == Wrong);
	SAYS(s, Word::Failed, Why::NotOurs);
	CHECK(sha256(s.job.folder + "/OrbitUpdater") == sha256(outs + "/OrbitUpdater"));
	CHECK(readFile(s.job.folder + "/log.txt").find("---- install") != std::string::npos);
	CHECK(s.installed() == "1.0");
	for (const std::vector<std::string>& words : std::vector<std::vector<std::string>>{{}, {"look"}, {"look", "Orbit.app", "/tmp/x"}, {"nonsense", s.job.app, s.job.folder}})
	{
		std::vector<std::string> all{outs + "/OrbitUpdater"};
		all.insert(all.end(), words.begin(), words.end());
		CHECK(run(all) == Usage);
	}
}

// ---- main ----------------------------------------------------------------------------------------------------------------------------------------

std::vector<Test>& tests() { static std::vector<Test> all; return all; }
int failures = 0;

int main(int count, char** words)
{
	const auto setting = [](const char* name) { const char* v = std::getenv(name); return std::string(v ? v : ""); };
	box = setting("ORBIT_BOX");
	tools = setting("ORBIT_TOOLS");
	outs = setting("ORBIT_OUT");
	if (box.empty() || count < 4) { std::printf("run.sh starts this\n"); return 1; }
	const int log = open((box + "/log.txt").c_str(), O_WRONLY | O_CREAT | O_APPEND, 0600);
	dup2(log, STDERR_FILENO);
	if (count == 7 && !std::strcmp(words[1], "--job"))
	{
		Job job{words[3], words[4], Rule, {words[5], words[6]}};
		job.patience = 20;
		const std::string what = words[2];
		return what == "get" ? get(job) : what == "install" ? install(job) : Usage;
	}
	// --part 1 4 [part of a name]: every fourth test from the second one on.
	const size_t part = size_t(std::atoi(words[2])), parts = size_t(std::atoi(words[3]));
	int ran = 0, bad = 0;
	size_t next = 0;
	for (const Test& t : tests())
	{
		if (count > 4 && !std::strstr(t.name, words[4])) { continue; }
		if (next++ % parts != part) { continue; }
		const int before = failures;
		const time_t from = time(nullptr);
		@autoreleasepool { t.run(); }
		++ran;
		std::printf("%s %s (%ld s)\n", failures == before ? "ok    " : "FAILED", t.name, long(time(nullptr) - from));
		std::fflush(stdout);
		if (failures != before) { ++bad; }
	}
	std::printf("%d tests, %d failed\n", ran, bad);
	if (bad) { std::printf("%s\n", readFile(box + "/log.txt", 1 << 22).c_str()); }
	return bad ? 1 : 0;
}
