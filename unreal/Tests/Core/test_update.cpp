#include "OrbitCore/Update.h"
#include "check.h"

using namespace orbit::update;

static const std::string Sha(64, 'a');

static Release release(const std::string& version, int64_t size = 1000)
{
	return {version, "", {{tableName(version), Sha, 50}, {zipName(version), Sha, size}}};
}

static Table table()
{
	Table t{"0.4.0", "15.0", {"Apple M1"}, {}};
	t.files.push_back({"Orbit/Orbit.app/Contents/MacOS/Orbit", Sha, 900'000, 100, 500'000});
	t.files.push_back({"Orbit/Orbit.app/Contents/UE/small.ini", Sha, 20, 500'100, 80});
	t.files.push_back({"Orbit/Orbit.app/Contents/UE/land.pak", Sha, 3'000'000, 500'180, 2'000'000});
	return t;
}
constexpr int64_t ZipSize = 2'600'000;

TEST(update_versions_are_numbers_with_points)
{
	for (const char* good : {"0.4.0", "1", "10.20.30.40", "0.4"}) { CHECK(isVersion(good)); }
	for (const char* bad : {"", ".", "0.4.", ".4", "0..4", "v0.4", "0.4.0-beta", "0.4 ", "0.4.0.0.0", "1234567890", "0.4;rm", "-1", "0.4\n"}) { CHECK(!isVersion(bad)); }
}

TEST(update_versions_are_compared_as_numbers)
{
	CHECK(compare("0.10.0", "0.9.9") > 0);
	CHECK(compare("0.4.0", "0.4.1") < 0);
	CHECK(compare("0.4", "0.4.0") == 0);
	CHECK(compare("0.4", "0.4.0.1") < 0);
	CHECK(compare("1.0", "0.99.99") > 0);
}

TEST(update_the_newest_usable_release_comes_first)
{
	Release noTable = release("0.9.0"), noZip = release("0.8.0"), noSum = release("0.7.0"), strange = release("0.6.0");
	noTable.files.erase(noTable.files.begin());
	noZip.files.pop_back();
	noSum.files[1].sha256.clear();
	strange.version = "0.6.0/../../x";
	// GitHub sorts by date, and a repair of an old version may be the last one that came out.
	const std::vector<Release> found = newer({release("0.2.5"), noTable, noZip, noSum, strange, release("0.4.0"), release("0.10.0"), release("0.3.0"), release("0.5.0", LargestFile)}, "0.3.0", {});
	CHECK(found.size() == 2 && found[0].version == "0.10.0" && found[1].version == "0.4.0");
	CHECK(newer({release("0.3.0"), release("0.2.0")}, "0.3.0", {}).empty());
}

TEST(update_versions_that_did_not_start_are_not_offered_again)
{
	const std::vector<std::string> refused = versions("0.5.0\nrubbish\n\n0.6\n0.7.0; rm\n0.4.5");
	CHECK(refused == std::vector<std::string>({"0.5.0", "0.6", "0.4.5"}));
	const std::vector<Release> found = newer({release("0.6.0"), release("0.5.0"), release("0.4.5"), release("0.4.0")}, "0.3.0", refused);
	CHECK(found.size() == 1 && found[0].version == "0.4.0");      // not only the last one that failed is left out
	CHECK(newer({release("0.6.1")}, "0.3.0", refused).size() == 1);
	CHECK(versions("").empty());
}

TEST(update_m1_macs_and_old_systems_do_not_get_it)
{
	const Table t = table();
	for (const char* chip : {"Apple M1", "Apple M1 Pro", "Apple M1 Max", "Apple M1 Ultra"}) { CHECK(whyNotOn(t, chip, "26.0") == Why::NotThisChip); }
	for (const char* chip : {"Apple M2", "Apple M3 Pro", "Apple M10", "Apple M11 Max", "Apple A18 Pro"}) { CHECK(whyNotOn(t, chip, "26.0") == Why::None); }
	CHECK(whyNotOn(t, "Apple M2", "14.7.1") == Why::NotThisSystem);
	CHECK(whyNotOn(t, "Apple M2", "15.0") == Why::None);
	CHECK(whyNotOn(t, "Apple M2", "15.0.1") == Why::None);
}

TEST(update_a_table_has_to_fit_its_zip)
{
	CHECK(isGood(table(), "0.4.0", ZipSize));
	CHECK(!isGood(table(), "0.4.1", ZipSize));
	CHECK(!isGood(table(), "0.4.0", 2'500'000));                  // the last file would end behind it
	const auto broken = [](auto&& change) { Table t = table(); change(t); return !isGood(t, "0.4.0", ZipSize); };
	CHECK(broken([](Table& t) { t.system = "Sequoia"; }));
	CHECK(broken([](Table& t) { t.files[0].size = INT64_MAX; }));
	CHECK(broken([](Table& t) { for (TableFile& f : t.files) { f.size = LargestApp / 2; } }));    // each is possible, but not all of them
	CHECK(broken([](Table& t) { t.notOn.push_back(""); }));
	CHECK(broken([](Table& t) { t.files.clear(); }));
	CHECK(broken([](Table& t) { t.files[1].path = "Orbit/../../x"; }));
	CHECK(broken([](Table& t) { t.files[1].path = t.files[0].path; }));
	CHECK(broken([](Table& t) { t.files[1].sha256 = "abc"; }));
	CHECK(broken([](Table& t) { t.files[1].at = 400'000; }));       // inside the first one
	CHECK(broken([](Table& t) { t.files[0].at = -1; }));
	CHECK(broken([](Table& t) { t.files[0].packed = INT64_MAX; }));
}

TEST(update_only_what_changed_is_downloaded)
{
	const Table t = table();
	CHECK((pieces(t, ZipSize, {}) == std::vector<Piece>{{0, ZipSize}}));
	CHECK((pieces(t, ZipSize, {false, false, false}) == std::vector<Piece>{{0, ZipSize}}));
	// The large file is there: everything before and after it is still needed, with the list at the end.
	CHECK((pieces(t, ZipSize, {false, false, true}) == std::vector<Piece>{{0, 500'180}, {2'500'180, 99'820}}));
	CHECK((pieces(t, ZipSize, {true, true, true}) == std::vector<Piece>{{0, 100}, {500'100, 80}, {2'500'180, 99'820}}));
	// For a small file alone no second request is made.
	CHECK((pieces(t, ZipSize, {false, true, false}) == std::vector<Piece>{{0, ZipSize}}));
	CHECK(total(pieces(t, ZipSize, {false, false, true})) == ZipSize - 2'000'000);
}

TEST(update_a_download_goes_on_only_with_the_same_pieces)
{
	const Progress p{Sha, {{0, 100}, {500, 50}}, 0};
	Progress at = p;
	at.done = 120;
	CHECK(keep(write(at), p) == 120);
	Progress other = p;
	other.pieces[1].size = 60;
	CHECK(keep(write(at), other) == 0);
	other = p;
	other.sha256 = std::string(64, 'b');
	CHECK(keep(write(at), other) == 0);
	at.done = 151;
	CHECK(keep(write(at), p) == 0);                                // more than there is
	at.done = 120;
	const std::string note = write(at);
	for (size_t cut = 0; cut < note.size(); ++cut) { CHECK(keep(note.substr(0, cut), p) == 0); }
	CHECK(keep(note + "x\n", p) == 0);
}

TEST(update_the_status_comes_back_as_it_was)
{
	const Status s{Word::Failed, Why::NoRoom, "0.4.0", "12.5", "Buses stop at their stops.\nword ready", 42, 1234567890123};
	Status t;
	CHECK(read(write(s), t));
	CHECK(t.word == Word::Failed && t.why == Why::NoRoom && t.version == "0.4.0" && t.detail == "12.5" && t.percent == 42 && t.left == 1234567890123);
	CHECK(t.news == "Buses stop at their stops. word ready");     // a new line from outside does not change the state
	for (int i = 0; i < int(Why::Count); ++i) { CHECK(read(write({Word::Failed, Why(i), "", "", "", 0, 0}), t) && t.why == Why(i)); }
	for (int i = 0; i < int(Word::Count); ++i) { CHECK(read(write({Word(i), Why::None, "", "", "", 0, 0}), t) && t.word == Word(i)); }
}

TEST(update_a_status_that_is_cut_short_is_not_used)
{
	const std::string whole = write(Status{Word::Loading, Why::None, "0.4.0", "", "News", 7, 99});
	Status t;
	t.version = "before";
	for (size_t cut = 0; cut + 2 < whole.size(); ++cut) { CHECK(!read(whole.substr(0, cut), t)); }
	CHECK(!read("word nonsense\nend \n", t) && !read("word ready\nversion x\nend \n", t) && !read("word ready\npercent 101\nend \n", t));
	CHECK(t.version == "before");
}

TEST(update_the_news_is_one_plain_sentence)
{
	CHECK(firstSentence("# Orbit 0.4.0\n\n![Picture](https://x/y.jpg)\n**Buses** stop at [their stops](https://x.y/z). Second one.\n") == "Buses stop at their stops.");
	CHECK(firstSentence("From 0.2.2 on it is quick! More.") == "From 0.2.2 on it is quick!");
	CHECK(firstSentence("- One point\r\n- Another") == "One point");
	CHECK(firstSentence("").empty() && firstSentence("# Only a title\n\n| a | b |\n---\n").empty());
	CHECK(firstSentence("one two three four", 10) == "one two...");
	CHECK(firstSentence("\u0db6\u0dc3\u0dca\u0dbb\u0dae", 7) == "\u0db6\u0dc3...");    // never half a letter
	CHECK(firstSentence("open [link without end").size() > 0);
}

TEST(update_an_app_that_cannot_be_replaced_says_so_first)
{
	const Place good{"/Applications/Orbit.app", false, true, true};
	CHECK(whyNotHere(good) == Why::None);
	CHECK(whyNotHere({"/private/var/folders/x/T/AppTranslocation/1-2-3/d/Orbit.app", true, false, false}) == Why::Translocated);
	CHECK(whyNotHere({"/Volumes/Orbit/Orbit.app", true, false, true}) == Why::FromImage);
	CHECK(whyNotHere({"/Applications/Orbit.app", false, false, true}) == Why::NotAllowed);
	CHECK(whyNotHere({"/Volumes/Stick/Orbit.app", false, true, false}) == Why::OddDisk);
}

TEST(update_room_is_for_the_download_the_new_app_and_some_more)
{
	CHECK(roomNeeded(2'000'000'000, 3'000'000'000) >= 5'500'000'000);
	CHECK(roomNeeded(0, 0) > 0);
	CHECK(roomNeeded(-5, 100) == roomNeeded(0, 100));
}

// ---- What the player sees ----------------------------------------------------------------------------------------------------------------------

static Status says(Word word, const std::string& version = {}, Why why = Why::None)
{
	Status s;
	s.word = word;
	s.version = version;
	s.why = why;
	return s;
}

/** A game that has run for a while and was told about version 2. */
static Front frontWith(const Status& found)
{
	Front f{Status(), "1"};
	f.next(0);
	CHECK(f.next(10) == Do::Look);
	f.ended(found.word == Word::Failed ? Wrong : Fine, found, 11);
	return f;
}

TEST(update_the_game_looks_soon_after_the_start_and_every_few_hours)
{
	Front f{Status(), "1"};
	CHECK(f.next(100) == Do::Nothing);                            // not while the game is still loading
	CHECK(f.next(106) == Do::Look);
	CHECK(f.next(107) == Do::Nothing);                            // one helper at a time
	f.ended(Fine, says(Word::Current), 108);
	CHECK(f.shown() == Word::Current);
	CHECK(f.next(108 + 3 * 3600) == Do::Nothing);
	CHECK(f.next(108 + 5 * 3600) == Do::Look);
	f.ended(Wrong, says(Word::Failed, "", Why::NoAnswer), 20000);    // offline: quiet, and again after a shorter time
	CHECK(f.shown() == Word::Current);
	CHECK(f.next(20000 + 2000) == Do::Look);
	f.ended(Busy, says(Word::Loading, "2"), 30000);               // another game does it
	CHECK(f.shown() == Word::Current && f.next(30040) == Do::Look);
}

TEST(update_nothing_is_downloaded_or_installed_without_a_click)
{
	Front f = frontWith(says(Word::Found, "2"));
	CHECK(f.shown() == Word::Found);
	for (int hours = 1; hours < 30; ++hours)
	{
		const Do what = f.next(hours * 3600);
		CHECK(what == Do::Nothing || what == Do::Look);
		if (what == Do::Look) { f.ended(Fine, says(hours < 15 ? Word::Found : Word::Ready, "2"), hours * 3600); }
	}
	CHECK(f.shown() == Word::Ready && !f.hasToQuit());
	CHECK(!f.act());
	CHECK(f.shown() == Word::Loading);
	CHECK(f.next(200000) == Do::Install);
	CHECK(!f.hasToQuit());
	f.says(says(Word::Quit, "2"));
	CHECK(f.hasToQuit());
}

TEST(update_a_click_goes_through_download_and_install)
{
	Front f = frontWith(says(Word::Found, "2"));
	CHECK(!f.act() && !f.act());                                  // twice is once
	CHECK(f.next(20) == Do::Get && f.next(21) == Do::Nothing);
	f.says(says(Word::Loading, "2"));
	CHECK(f.shown() == Word::Loading && !f.act());
	f.ended(Fine, says(Word::Ready, "2"), 30);
	CHECK(f.shown() == Word::Ready && f.next(31) == Do::Nothing);
	f.act();
	CHECK(f.next(32) == Do::Install);
	f.ended(Wrong, says(Word::Failed, "2", Why::StillOpen), 100);
	CHECK(f.shown() == Word::Failed && !f.hasToQuit());
	f.act();
	CHECK(f.next(101) == Do::Look);                               // it is still ready, and that is what a look finds
	f.ended(Fine, says(Word::Ready, "2"), 102);
	CHECK(f.shown() == Word::Ready);
}

TEST(update_a_click_does_not_wait_for_a_look)
{
	Front f = frontWith(says(Word::Found, "2"));
	CHECK(f.next(20000) == Do::Look);
	CHECK(f.shown() == Word::Found);
	CHECK(f.act());                                               // so the look has to be stopped
	CHECK(f.next(20001) == Do::Get);
	f.ended(Busy, says(Word::Found, "2"), 20002);                  // it had not quite ended
	CHECK(f.shown() == Word::Loading);
	CHECK(f.next(20003) == Do::Nothing && f.next(20005) == Do::Get);
}

TEST(update_a_broken_download_is_told_and_goes_on_with_a_click)
{
	Front f = frontWith(says(Word::Found, "2"));
	f.act();
	f.next(20);
	f.ended(Wrong, says(Word::Failed, "2", Why::BrokeOff), 30);
	CHECK(f.shown() == Word::Failed && f.status().why == Why::BrokeOff);
	f.act();
	CHECK(f.next(31) == Do::Get);
	f.says(says(Word::Loading, "2"));
	f.ended(9, says(Word::Loading, "2"), 32);                     // the helper was killed or crashed
	CHECK(f.shown() == Word::Failed && f.status().why == Why::Stopped);
	CHECK(f.next(33) == Do::Nothing);
}

TEST(update_later_hides_one_version_and_not_the_next)
{
	Front f = frontWith(says(Word::Found, "2"));
	CHECK(!f.later());
	CHECK(f.shown() == Word::Current && !f.act());
	CHECK(f.next(20000) == Do::Look);
	f.ended(Fine, says(Word::Found, "2"), 20001);
	CHECK(f.shown() == Word::Current);
	CHECK(f.next(40000) == Do::Look);
	f.ended(Fine, says(Word::Found, "3"), 40001);
	CHECK(f.shown() == Word::Found);
	f.act();
	CHECK(f.next(40002) == Do::Get);
	f.says(says(Word::Loading, "3"));
	CHECK(f.later());                                             // stops the download
	CHECK(f.shown() == Word::Current && f.next(40003) == Do::Nothing);
}

TEST(update_a_version_that_did_not_start_is_told_once_and_offered_only_when_asked)
{
	Front f(says(Word::Failed, "2", Why::NotStarted), "1");
	CHECK(f.shown() == Word::Failed);
	f.next(0);
	CHECK(f.next(10) == Do::Look && !f.isAgain());
	f.ended(Fine, says(Word::Current), 11);
	CHECK(f.shown() == Word::Failed);                             // still there to be read
	f.act();
	CHECK(f.next(12) == Do::Look && f.isAgain());
	f.ended(Fine, says(Word::Found, "2"), 13);
	f.act();
	CHECK(f.shown() == Word::Loading && f.isAgain());               // the download has to look for the same version

	// In every game after that one it is there to be asked for, and an ordinary "try again" does not ask for it.
	f = frontWith(says(Word::Failed, "2", Why::NotStarted));
	CHECK(f.shown() == Word::Failed && f.status().version == "2" && !f.isAgain());
	f.act();
	CHECK(f.next(12) == Do::Look && f.isAgain());
	f = frontWith(says(Word::Failed, "2", Why::NotAllowed));
	f.act();
	CHECK(f.next(12) == Do::Look && !f.isAgain());

	// Where the old app lies is said until the player has asked for something, and looks do not take it away.
	f = Front(says(Word::Failed, "2", Why::NotPutBack), "1");
	f.next(0);
	CHECK(f.next(10) == Do::Look);
	f.ended(Wrong, says(Word::Failed, "2", Why::NotStarted), 11);
	CHECK(f.shown() == Word::Failed && f.status().why == Why::NotPutBack);

	CHECK(Front(says(Word::Failed, "2", Why::BrokeOff), "1").shown() == Word::Current);    // old news
	CHECK(Front(says(Word::Loading, "2"), "1").shown() == Word::Current);
	CHECK(Front(says(Word::Quit, "2"), "1").shown() == Word::Current && !Front(says(Word::Quit, "2"), "1").hasToQuit());
}

TEST(update_a_version_that_came_by_hand_ends_the_old_message)
{
	for (const Why why : {Why::StillOpen, Why::NotStarted})
	{
		CHECK(Front(says(Word::Failed, "2", why), "2").shown() == Word::Current);        // it runs, although it "is not installed yet"
		CHECK(Front(says(Word::Failed, "2", why), "2.1").shown() == Word::Current);
		CHECK(Front(says(Word::Failed, "2", why), "1.9").shown() == Word::Failed);
	}
}

TEST(update_a_failed_installation_is_told_until_the_player_acts)
{
	for (const Why why : {Why::NotReplaced, Why::StillOpen})
	{
		Front f(says(Word::Failed, "2", why), "1");
		f.next(0);
		CHECK(f.next(10) == Do::Look);
		f.ended(Fine, says(Word::Ready, "2"), 11);                    // the download is still there, which is no news
		CHECK(f.shown() == Word::Failed && f.status().why == why);
		f.act();
		CHECK(f.next(12) == Do::Look);
		f.ended(Fine, says(Word::Ready, "2"), 13);
		CHECK(f.shown() == Word::Ready);
		// But a newer version is news, and so is that there is nothing left to install.
		for (const Status& news : {says(Word::Found, "3"), says(Word::Current)})
		{
			Front g(says(Word::Failed, "2", why), "1");
			g.next(0);
			g.next(10);
			g.ended(Fine, news, 11);
			CHECK(g.shown() == news.word);
		}
	}
}

TEST(update_an_installation_cannot_wait)
{
	Front f = frontWith(says(Word::Found, "2"));
	CHECK(f.mayWait());
	f.act();
	f.next(12);
	CHECK(f.mayWait());                                           // a download can
	f.ended(Fine, says(Word::Ready, "2"), 13);
	f.act();
	CHECK(!f.mayWait());
	f.next(14);
	CHECK(!f.mayWait() && !f.later());
}

TEST(update_a_copy_that_cannot_be_replaced_says_so_without_being_asked)
{
	CHECK(frontWith(says(Word::Failed, "2", Why::FromImage)).shown() == Word::Failed);
	CHECK(frontWith(says(Word::Failed, "2", Why::NotAllowed)).shown() == Word::Failed);
	CHECK(frontWith(says(Word::Failed, "2", Why::BadRelease)).shown() == Word::Current);    // nothing a player can do
	CHECK(frontWith(says(Word::Current, "2", Why::NotThisSystem)).status().why == Why::NotThisSystem);
}
