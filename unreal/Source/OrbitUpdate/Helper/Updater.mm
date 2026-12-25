#include "Updater.h"
#include "MacFacts.h"
#include "Files.h"
#include "Unpack.h"
#include "OrbitCore/UpdateZip.h"

#import <Foundation/Foundation.h>

#include <algorithm>
#include <chrono>
#include <csignal>
#include <dirent.h>
#include <fcntl.h>
#include <sys/file.h>
#include <thread>
#include <unistd.h>

namespace orbit::update
{
namespace
{
using Clock = std::chrono::steady_clock;

constexpr const char* Beside = ".orbit-update-";              // the hidden folder next to the app for the moment of the exchange
constexpr int64_t LargestText = 8 << 20;                      // the list of releases or a table

/** The names in the folder of the updater. */
struct Folder
{
	explicit Folder(const std::string& in) : at(in + "/") {}
	std::string at;
	std::string status() const { return at + StatusFile; }
	std::string lock() const { return at + "lock"; }
	std::string started() const { return at + StartedFile; }   // written by the game when it is up: its version
	std::string refused() const { return at + "refused"; }     // the versions that did not start here, one in each line
	std::string note() const { return at + "progress"; }       // about the download: see Progress
	std::string fresh() const { return at + "unpacking"; }
	std::string ready() const { return at + "ready"; }         // a new app that has been checked is in here
	std::string newApp() const { return ready() + "/Orbit.app"; }
	std::string file(const std::string& name) const { return at + name; }
};

/** This Mac shuts down or the player logs out. */
volatile std::sig_atomic_t ending = 0;

void nap(int milliseconds) { std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds)); }

/** One run of the helper. */
class Work
{
public:
	explicit Work(const Job& j) : job(j), in(j.folder) {}
	~Work() { if (lock >= 0) { close(lock); } }

	/** False when another helper is at work. */
	bool begin()
	{
		if (!makeFolder(job.folder)) { logLine("no folder %s", job.folder.c_str()); return false; }
		lock = open(in.lock().c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0600);
		return lock >= 0 && flock(lock, LOCK_EX | LOCK_NB) == 0;
	}

	Exit say(Word word)
	{
		now.word = word;
		const std::string text = write(now);
		if (text != said && writeFile(in.status(), text)) { said = text; }
		return word == Word::Failed ? Wrong : Fine;
	}
	Exit fail(Why why, const std::string& detail = {})
	{
		logLine("failed: %s %s", std::string(name(why)).c_str(), detail.c_str());
		now.why = why;
		now.detail = detail;
		return say(Word::Failed);
	}
	/** The game that asked is still there. */
	bool wanted() const { return job.game == 0 || getppid() == job.game; }

	/**
	 * Finds the newest release for this Mac. None and `release` without a version: there is nothing new, or `now` says why not for this Mac.
	 * NotStarted: there is only one that did not start here before.
	 */
	Why choose();
	Why tableOf(const Release& r, Table& out) const;
	/** Which files of the table the installed app has. Without `sure` only by their size, which is quick. */
	std::vector<bool> heldFiles(bool sure) const;
	Why download(const std::vector<bool>& held);
	void tidy(const std::string& but = {}) const;
	/** The versions newer than this one that did not start here, for the file "refused". */
	std::string refusedAfter(const std::string& version) const;

	const Job& job;
	const Folder in;
	Status now;
	std::string have;                                      // the installed version
	Release release;
	Table table;

private:
	int lock = -1;
	std::string said;
};

std::string text(id value) { return [value isKindOfClass:NSString.class] ? std::string([value UTF8String]) : std::string(); }
int64_t whole(id value) { return [value isKindOfClass:NSNumber.class] ? int64_t([value longLongValue]) : -1; }
NSArray* list(id value) { return [value isKindOfClass:NSArray.class] ? value : @[]; }
NSDictionary* map(id value) { return [value isKindOfClass:NSDictionary.class] ? value : @{}; }
id parse(const std::string& json) { return [NSJSONSerialization JSONObjectWithData:[NSData dataWithBytes:json.data() length:json.size()] options:0 error:nil]; }

/** GitHub's list of releases. */
std::vector<Release> releasesFrom(const std::string& json)
{
	std::vector<Release> out;
	for (id one in list(parse(json)))
	{
		NSDictionary* r = map(one);
		Release release;
		release.version = text(r[@"tag_name"]);
		if (release.version.starts_with('v')) { release.version.erase(0, 1); }
		release.news = firstSentence(text(r[@"body"]));
		for (id file in list(r[@"assets"]))
		{
			NSDictionary* f = map(file);
			const std::string sum = text(f[@"digest"]);
			release.files.push_back({text(f[@"name"]), sum.starts_with("sha256:") ? sum.substr(7) : std::string(), whole(f[@"size"])});
		}
		out.push_back(std::move(release));
	}
	return out;
}

/** What release.sh writes. */
Table tableFrom(const std::string& json)
{
	Table out;
	NSDictionary* t = map(parse(json));
	out.version = text(t[@"version"]);
	out.system = text(t[@"macos"]);
	for (id chip in list(t[@"not_on"])) { out.notOn.push_back(text(chip)); }
	for (id file in list(t[@"files"]))
	{
		NSDictionary* f = map(file);
		out.files.push_back({text(f[@"path"]), text(f[@"sha256"]), whole(f[@"size"]), whole(f[@"at"]), whole(f[@"packed"])});
	}
	return out;
}

std::string addressOf(const Job& job, const std::string& version, const std::string& file) { return job.source.files + "v" + version + "/" + file; }

Why Work::tableOf(const Release& r, Table& out) const
{
	const std::string name = tableName(r.version), path = in.file(name);
	const ReleaseFile* file = r.find(name);
	if (sha256(path) != file->sha256)
	{
		std::string json;
		if (!fetchText(addressOf(job, r.version, name), LargestText, json)) { return Why::NoAnswer; }
		if (!writeFile(path, json)) { return Why::NoRoom; }
		if (sha256(path) != file->sha256) { removeAll(path); return Why::Damaged; }
	}
	out = tableFrom(readFile(path, LargestText));
	return isGood(out, r.version, r.find(zipName(r.version))->size) ? Why::None : Why::BadRelease;
}

/** What a player has to know about the reason: this chip, or the macOS that is needed. */
std::string detailOf(Why why, const Table& t) { return why == Why::NotThisChip ? thisChip() : why == Why::NotThisSystem ? t.system : std::string(); }

Why Work::choose()
{
	now = Status();
	have = appVersion(job.app);
	if (!isVersion(have)) { logLine("no version in %s", job.app.c_str()); return Why::Stopped; }
	std::string json;
	if (!fetchText(job.source.list, LargestText, json)) { return Why::NoAnswer; }
	if (job.again) { removeAll(in.refused()); }                 // for good, so that what is downloaded now is still wanted at the next start
	const std::vector<Release> all = releasesFrom(json);
	const std::vector<std::string> refused = versions(readFile(in.refused()));
	for (const Release& r : newer(all, have, refused))
	{
		Table t;
		Why why = tableOf(r, t);
		if (why == Why::NoAnswer || why == Why::NoRoom) { return why; }
		if (why == Why::None) { why = whyNotOn(t, thisChip(), thisSystem()); }
		logLine("%s: %s", r.version.c_str(), std::string(name(why)).c_str());
		if (why == Why::None)
		{
			release = r;
			table = std::move(t);
			now = Status();
			now.version = r.version;
			now.news = r.news;
			return Why::None;
		}
		if (now.why == Why::None && (why == Why::NotThisChip || why == Why::NotThisSystem))
		{
			// A version for other Macs is no news and no failure. The reason is there for who wants to show it.
			now.why = why;
			now.version = r.version;
			now.detail = detailOf(why, t);
		}
	}
	const std::vector<Release> others = refused.empty() ? std::vector<Release>() : newer(all, have, {});
	const auto failed = std::find_if(others.begin(), others.end(), [&](const Release& r) { return newer({r}, have, refused).empty(); });
	if (failed == others.end()) { return Why::None; }
	now = Status();
	now.version = failed->version;
	return Why::NotStarted;
}

std::string Work::refusedAfter(const std::string& version) const
{
	std::string out;
	for (const std::string& v : versions(readFile(in.refused()))) { if (compare(v, version) > 0) { out += v + "\n"; } }
	return out;
}

std::vector<bool> Work::heldFiles(bool sure) const
{
	std::vector<bool> held;
	for (const TableFile& f : table.files)
	{
		const std::string path = job.app + f.path.substr(std::min(f.path.size(), AppInZip.size()));
		bool same = f.path.starts_with(AppInZip) && fileSize(path) == f.size;
		if (same && sure) { same = wanted() && sha256(path) == f.sha256; }
		// The size of a program says little, and every version has a new one.
		if (same && !sure && path.find("/MacOS/") != std::string::npos) { same = false; }
		held.push_back(same);
	}
	return held;
}

/** Deletes what earlier updates left, but not the files whose name begins with `but`. */
void Work::tidy(const std::string& but) const
{
	const auto clean = [&](const std::string& folder, const auto& isOld)
	{
		DIR* all = opendir(folder.c_str());
		if (!all) { return; }
		std::vector<std::string> old;
		while (const dirent* one = readdir(all)) { if (isOld(std::string_view(one->d_name))) { old.push_back(folder + "/" + one->d_name); } }
		closedir(all);
		for (const std::string& path : old) { logLine("deleting %s", path.c_str()); removeAll(path); }
	};
	clean(job.folder, [&](std::string_view n) { return (n.starts_with("Orbit-") && (but.empty() || !n.starts_with(but))) || n == "unpacking"; });
	// A hidden folder beside the app has the new app before the exchange and the old one after it. That one stays until the version in its place has
	// said that it is up: it may be the only one that works.
	const bool isUp = readFile(in.started()) == have;
	clean(above(job.app), [&](std::string_view n)
	{
		if (!n.starts_with(Beside)) { return false; }
		const std::string there = appVersion(above(job.app) + "/" + std::string(n) + "/Orbit.app");
		return isUp || !isVersion(there) || compare(there, have) >= 0;
	});
	if (but.empty()) { removeAll(in.note()); }
}

Why Work::download(const std::vector<bool>& held)
{
	const ReleaseFile& zip = *release.find(zipName(release.version));
	const std::string path = in.file(zip.name);
	Progress p{zip.sha256, pieces(table, zip.size, held), 0};
	const int64_t all = total(p.pieces);
	p.done = fileSize(path) < 0 ? 0 : keep(readFile(in.note()), p);

	int64_t unpacked = 0;
	const bool oneDisk = sameDisk(job.app, job.folder);
	for (size_t i = 0; i < table.files.size(); ++i) { if (!held[i] || !oneDisk) { unpacked += table.files[i].size; } }
	const int64_t room = roomNeeded(all - p.done, unpacked);
	int64_t beside = 0;
	for (const TableFile& f : table.files) { beside += f.size; }
	const bool enough = freeBytes(job.folder) >= room && (oneDisk || freeBytes(above(job.app)) >= roomNeeded(0, beside));
	now.detail = std::to_string((std::max(room, oneDisk ? 0 : roomNeeded(0, beside)) + 999'999'999) / 1'000'000'000);
	if (!enough) { return Why::NoRoom; }
	now.detail.clear();

	logLine("%lld of %lld bytes, %zu pieces, %lld are here", (long long)all, (long long)zip.size, p.pieces.size(), (long long)p.done);
	if (p.done == 0) { removeAll(path); }
	const int file = open(path.c_str(), O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
	if (file < 0 || ftruncate(file, zip.size) != 0) { if (file >= 0) { close(file); } return Why::NoRoom; }

	const auto show = [&](int64_t done)
	{
		now.percent = int(90 * done / std::max<int64_t>(1, all));
		now.left = all - done;
		say(Word::Loading);
	};
	Why why = Why::None;
	int64_t before = 0;                                          // the pieces that are whole
	int silent = 0;                                              // tries in a row without a new byte
	Clock::time_point noted = Clock::now();
	show(p.done);
	for (const Piece& one : p.pieces)
	{
		while (why == Why::None && p.done < before + one.size)
		{
			const int64_t from = p.done;
			const Fetched got = fetchPiece(addressOf(job, release.version, zip.name), zip.size, one, from - before, file, [&](int64_t bytes)
			{
				p.done = from + bytes;
				show(p.done);
				if (Clock::now() - noted > std::chrono::seconds(2)) { writeFile(in.note(), write(p)); noted = Clock::now(); }
				return wanted();
			});
			writeFile(in.note(), write(p));
			if (got == Fetched::Stopped) { why = Why::Stopped; }
			else if (got == Fetched::DiskFull) { why = Why::NoRoom; }
			else if (got == Fetched::Broken)
			{
				silent = p.done > from ? 0 : silent + 1;
				if (silent == 5) { why = p.done > 0 ? Why::BrokeOff : Why::NoAnswer; }
				else if (silent > 0) { nap(500 << silent); }              // 1, 2, 4 and 8 seconds: a network that changes needs a moment
			}
		}
		before += one.size;
	}
	close(file);
	if (why == Why::NoRoom) { removeAll(path); removeAll(in.note()); }    // makes room again
	if (why != Why::None) { return why; }

	// The whole file against GitHub's number. With only some pieces there is no number for it, and each file is compared when it is unpacked.
	if (p.pieces.size() == 1 && all == zip.size && sha256(path) != zip.sha256) { return Why::Damaged; }
	return Why::None;
}
}

Exit look(const Job& job)
{
	Work w(job);
	if (!w.begin()) { return Busy; }
	const Why found = w.choose();
	if (found != Why::None && found != Why::NotStarted) { return w.fail(found); }
	if (w.release.version.empty())
	{
		w.tidy();
		removeAll(w.in.ready());
		return found == Why::None ? w.say(Word::Current) : w.fail(found);
	}
	w.tidy("Orbit-" + w.now.version + "-");
	if (appVersion(w.in.newApp()) == w.now.version) { return w.say(Word::Ready); }
	removeAll(w.in.ready());
	if (const Why why = whyNotHere(placeOf(job.app)); why != Why::None) { return w.fail(why, above(job.app)); }

	const ReleaseFile& zip = *w.release.find(zipName(w.now.version));
	Progress p{zip.sha256, pieces(w.table, zip.size, w.heldFiles(false)), 0};
	w.now.left = total(p.pieces) - keep(readFile(w.in.note()), p);
	return w.say(Word::Found);
}

Exit get(const Job& job)
{
	Work w(job);
	if (!w.begin()) { return Busy; }
	if (const Why why = w.choose(); why != Why::None) { return w.fail(why); }
	if (w.release.version.empty()) { return w.say(Word::Current); }
	w.say(Word::Loading);
	if (const Why why = whyNotHere(placeOf(job.app)); why != Why::None) { return w.fail(why, above(job.app)); }
	w.tidy("Orbit-" + w.now.version + "-");
	removeAll(w.in.ready());

	const std::vector<bool> held = w.heldFiles(true);
	const std::string zip = w.in.file(zipName(w.now.version));
	const auto forget = [&] { removeAll(zip); removeAll(w.in.note()); };
	if (const Why why = w.download(held); why != Why::None)
	{
		if (why == Why::Damaged) { forget(); }
		return w.fail(why, w.now.detail);
	}

	const Unpack job2{zip, job.app, w.in.fresh(), w.table, held, [&](int percent) { w.now.percent = 90 + percent * 7 / 100; w.say(Word::Loading); return w.wanted(); }};
	Why why = unpack(job2);
	const std::string app = w.in.fresh() + "/Orbit.app";
	if (why == Why::None && !meets(app, job.rule)) { why = Why::NotOurs; }
	if (why == Why::None && appVersion(app) != w.now.version) { why = Why::WrongVersion; }
	if (why == Why::None)
	{
		// The table said so before the download. The app itself is signed, and the table is not.
		const Table inside{w.now.version, appInfo(app, "LSMinimumSystemVersion"), appInfoList(app, "OrbitNotOn"), {}};
		why = whyNotOn(inside, thisChip(), thisSystem());
		w.now.detail = detailOf(why, inside);
	}
	if (why == Why::None && rename(w.in.fresh().c_str(), w.in.ready().c_str()) != 0) { why = Why::NoRoom; }
	if (why != Why::Stopped) { forget(); }
	if (why != Why::None)
	{
		removeAll(w.in.fresh());
		return w.fail(why, w.now.detail);
	}
	w.now.percent = 100;
	w.now.left = 0;
	return w.say(Word::Ready);
}

Exit install(const Job& job)
{
	Work w(job);
	if (!w.begin()) { return Busy; }
	const std::string have = appVersion(job.app), version = appVersion(w.in.newApp());
	w.now.version = isVersion(version) ? version : std::string();
	w.now.percent = 100;
	if (!isVersion(have) || !isVersion(version)) { return w.fail(Why::Stopped); }
	if (compare(version, have) <= 0) { removeAll(w.in.ready()); return w.say(Word::Current); }    // somebody has put a newer one there by hand
	if (const Why why = whyNotHere(placeOf(job.app)); why != Why::None) { return w.fail(why, above(job.app)); }
	w.say(Word::Loading);

	// Logging out ends the game too, and then nobody would see whether the new version starts. It may also come while the new app is moved.
	std::signal(SIGTERM, [](int) { ending = 1; });
	// Everything slow comes before the game ends: the move, which can be to another disk, and the last check, of the very files that will be used.
	std::string beside = above(job.app) + "/" + Beside + "XXXXXX";
	if (!mkdtemp(beside.data())) { return w.fail(Why::NotAllowed, above(job.app)); }
	const std::string other = beside + "/Orbit.app";
	if (!moveFolder(w.in.newApp(), other)) { removeAll(beside); return w.fail(Why::NotReplaced); }
	// A link would leave the app in a place that others can change after this check.
	if (!isFolder(other) || !meets(other, job.rule)) { removeAll(beside); removeAll(w.in.ready()); return w.fail(Why::NotOurs); }
	const auto putBack = [&](Why why)
	{
		moveFolder(other, w.in.newApp());
		removeAll(beside);
		const Exit answer = w.fail(why);
		// The player asked for a restart. The game may still be open for somebody else who uses this Mac, but never twice for the same player.
		if (!ending && (!isRunning(job.app) || !w.wanted()) && isVersion(appVersion(job.app))) { startApp(job.app); }
		return answer;
	};
	if (ending) { return putBack(Why::Stopped); }
	w.say(Word::Quit);
	const Clock::time_point asked = Clock::now();
	while (isRunning(job.app) && !ending)
	{
		if (Clock::now() - asked > std::chrono::seconds(job.patience)) { return putBack(Why::StillOpen); }
		nap(100);
	}
	if (ending || appVersion(job.app) != have) { return putBack(Why::Stopped); }    // or moved or replaced in the meantime
	if (!removeAll(w.in.started())) { return putBack(Why::NotReplaced); }           // what an earlier try wrote would speak for this one
	if (!swapFolders(other, job.app)) { return putBack(Why::NotReplaced); }

	// From here on the old app is in `other`. The new one is up when it says so, and has failed when it ends before that.
	logLine("%s is in place of %s", version.c_str(), have.c_str());
	const auto isUp = [&] { return readFile(w.in.started()) == version; };
	const int process = ending ? 0 : startApp(job.app);
	while ((isAlive(process) || isRunning(job.app)) && !isUp()) { nap(200); }
	if (isUp())
	{
		removeAll(beside);
		removeAll(w.in.ready());
		writeFile(w.in.refused(), w.refusedAfter(version));
		w.now = Status();
		return w.say(Word::Current);
	}

	logLine("%s ended before it was up", version.c_str());
	if (!ending) { writeFile(w.in.refused(), w.refusedAfter("0") + version + "\n"); }
	if (swapFolders(other, job.app))
	{
		if (ending) { return putBack(Why::Stopped); }             // it had no fair try, so it stays ready
		removeAll(beside);
		removeAll(w.in.ready());
		const Exit answer = w.fail(Why::NotStarted);
		startApp(job.app);
		return answer;
	}
	// `other` is still the old app, and may be the only one that works: it is not deleted, and gets a place where the player finds it if possible.
	const std::string open = above(job.app) + "/Orbit " + have + ".app";
	const std::string old = moveFolder(other, job.app) ? job.app : moveFolder(other, open) ? open : other;
	if (old != other) { removeAll(beside); }
	removeAll(w.in.ready());
	const Exit answer = old == job.app ? w.fail(Why::NotStarted) : w.fail(Why::NotPutBack, old);
	if (!ending) { startApp(old); }
	return answer;
}
}
