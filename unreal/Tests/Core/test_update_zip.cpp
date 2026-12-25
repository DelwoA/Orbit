#include "OrbitCore/UpdateZip.h"
#include "check.h"
#include "test_update_help.h"

using namespace orbit::update;

/** Reads a zip as the updater does. The answer: empty when it may be unpacked, "damaged", or what is wrong with it. */
static std::string judge(const std::string& zip, std::vector<ZipFile>* out = nullptr)
{
	ZipList where;
	std::vector<ZipFile> files;
	const size_t last = std::min(zip.size(), size_t(ZipEndSize));
	if (!readZipEnd(std::string_view(zip).substr(zip.size() - last), int64_t(zip.size()), where)) { return "damaged"; }
	if (!readZipList(std::string_view(zip).substr(size_t(where.at), size_t(where.size)), where, files)) { return "damaged"; }
	if (out) { *out = files; }
	return whyNotUnpack(files);
}

static std::string judgeWith(const ZipPart& extra)
{
	std::vector<ZipPart> parts = appParts();
	parts.push_back(extra);
	return judge(makeZip(parts));
}

TEST(update_a_zip_gives_its_files_with_rights_and_places)
{
	for (const Bits64 bits : {Bits64::No, Bits64::OnlyEnd, Bits64::All})
	{
		std::vector<ZipPart> parts = appParts();
		parts.push_back({"Orbit/Orbit.app/Contents/data", std::string(5000, 'x'), 0100644, true});
		parts.push_back({"Orbit/Orbit.app/Contents/Current", "data", 0120755});
		const std::string zip = makeZip(parts, bits, "a comment");
		std::vector<ZipFile> files;
		CHECK(judge(zip, &files).empty());
		CHECK(files.size() == 6);
		if (files.size() != 6) { return; }
		CHECK(files[0].kind == ZipFile::Kind::Folder && files[0].path == "Orbit");
		CHECK(files[3].kind == ZipFile::Kind::File && files[3].runs && !files[3].deflated);
		CHECK(files[4].size == 5000 && files[4].packed < 100 && files[4].deflated && !files[4].runs);
		CHECK(files[5].kind == ZipFile::Kind::Link);
		for (size_t i = 0; i < files.size(); ++i)
		{
			int64_t data = 0;
			CHECK(files[i].at == parts[i].at);
			CHECK(readZipHeader(std::string_view(zip).substr(size_t(files[i].at)), files[i], data));
			CHECK(data == files[i].at + 30 + int64_t(parts[i].path.size()));
		}
	}
}

TEST(update_a_path_that_leaves_the_folder_is_refused)
{
	for (const char* path : {"../evil", "/etc/evil", "Orbit/../../evil", "Orbit/Orbit.app/../../../evil", "Orbit//evil", "Orbit/./evil", "Orbit/..", "Orbit\\..\\evil", "", "Orbit/a\nb"})
	{
		CHECK(!judgeWith({path, "x"}).empty());
	}
	CHECK(judgeWith({"Orbit/..hidden..", "x"}).empty());          // only looks like it
	CHECK(!isSafePath(std::string("Orbit/a\0b", 9)));
	CHECK(!isSafePath("Orbit/" + std::string(256, 'n')));
}

TEST(update_nothing_is_unpacked_behind_a_link_or_twice)
{
	std::vector<ZipPart> parts = appParts();
	parts.push_back({"Orbit/Orbit.app/out", "/tmp", 0120755});
	parts.push_back({"Orbit/Orbit.app/out/evil", "x"});
	CHECK(!judge(makeZip(parts)).empty());

	parts = appParts();                                          // the same with the link last, and in capitals
	parts.push_back({"Orbit/Orbit.app/OUT/evil", "x"});
	parts.push_back({"Orbit/Orbit.app/out", "/tmp", 0120755});
	CHECK(!judge(makeZip(parts)).empty());

	CHECK(!judgeWith({"Orbit/Orbit.app/Contents/Orbit", "another"}).empty());
	CHECK(!judgeWith({"Orbit/Orbit.app/contents/ORBIT", "another"}).empty());
	CHECK(!judgeWith({"Orbit/Orbit.app/Contents/Orbit/below", "x"}).empty());
}

TEST(update_only_files_folders_and_links_are_unpacked)
{
	CHECK(!judgeWith({"Orbit/Orbit.app/pipe", "", 0010644}).empty());
	CHECK(!judgeWith({"Orbit/Orbit.app/disk", "", 0060644}).empty());
	CHECK(!judgeWith({"Orbit/Orbit.app/file/", "", 0100644}).empty());
	std::vector<ZipPart> noApp{{"Orbit/", "", 040755}, {"Orbit/readme", "x"}};
	CHECK(judge(makeZip(noApp)) == "no Orbit/Orbit.app");
}

TEST(update_a_damaged_or_cut_zip_is_refused)
{
	std::vector<ZipPart> parts = appParts();
	const std::string zip = makeZip(parts);
	for (const std::string& whole : {zip, makeZip(parts, Bits64::OnlyEnd), makeZip(parts, Bits64::All)})
	{
		for (size_t cut = 1; cut < whole.size(); ++cut) { CHECK(judge(whole.substr(0, whole.size() - cut)) == "damaged"); }
		CHECK(judge(whole + "x") == "damaged");
	}
	for (size_t at = 0; at < zip.size(); ++at)
	{
		std::string bad = zip;
		bad[at] = char(~bad[at]);
		judge(bad);                                                  // any answer, but no reading outside: the test is built to stop at that
	}
	std::string hidden = zip;                                       // something between the list and the end
	hidden.insert(zip.size() - 22, "hidden");
	CHECK(judge(hidden) == "damaged");
	std::string two = makeZip(parts, Bits64::OnlyEnd);              // the short end says one file less than the long one
	two[two.size() - 22 + 8] = two[two.size() - 22 + 10] = char(parts.size() - 1);
	CHECK(judge(two) == "damaged");
}

TEST(update_encrypted_files_and_wrong_sizes_are_refused)
{
	std::vector<ZipPart> parts = appParts();
	parts.push_back({"Orbit/Orbit.app/secret", "x", 0100644, false, {}, 1});
	CHECK(judge(makeZip(parts)) == "damaged");
	parts.back() = {"Orbit/Orbit.app/large", "x", 0100644, false, {}, 0, 3000};    // stored, so both sizes have to be the same
	CHECK(judge(makeZip(parts)) == "damaged");
}

TEST(update_a_file_whose_own_header_has_another_name_is_refused)
{
	std::vector<ZipPart> parts = appParts();
	parts.push_back({"Orbit/Orbit.app/good", "x", 0100644, false, "Orbit/Orbit.app/evil"});
	const std::string zip = makeZip(parts);
	std::vector<ZipFile> files;
	CHECK(judge(zip, &files).empty());
	int64_t data = 0;
	CHECK(files.size() == 5 && !readZipHeader(std::string_view(zip).substr(size_t(files.back().at)), files.back(), data));
}

TEST(update_links_stay_in_the_app)
{
	const std::string at = "Orbit/Orbit.app/Contents/Frameworks/A.framework/A";
	CHECK(isSafeLink(at, "Versions/Current/A"));
	CHECK(isSafeLink(at, "../../Resources/x"));
	CHECK(isSafeLink(at, "../../../x"));
	CHECK(!isSafeLink(at, "../../../../x"));                      // beside the app
	CHECK(!isSafeLink(at, "/etc/passwd"));
	CHECK(!isSafeLink(at, "Versions/../../x"));                   // Versions may be a link itself
	CHECK(!isSafeLink(at, ""));
	CHECK(!isSafeLink("Orbit/notes", "Orbit.app"));               // only links in the app are unpacked
}
