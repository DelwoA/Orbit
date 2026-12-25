#include "OrbitCore/Update.h"
#include "OrbitCore/UpdateZip.h"

#include <algorithm>
#include <array>
#include <set>

namespace orbit::update
{
namespace
{
constexpr std::array<std::string_view, size_t(Why::Count)> Whys{"none", "no_answer", "bad_release", "not_this_chip", "not_this_system", "from_image", "translocated",
	"not_allowed", "odd_disk", "no_room", "broke_off", "damaged", "not_ours", "wrong_version", "still_open", "not_replaced", "not_started", "not_put_back", "stopped"};
constexpr std::array<std::string_view, size_t(Word::Count)> Words{"current", "found", "loading", "ready", "quit", "failed"};

bool isDigit(char c) { return c >= '0' && c <= '9'; }

/** A whole number without a sign. False for anything else and above 18 digits. */
bool number(std::string_view text, int64_t& out)
{
	if (text.empty() || text.size() > 18 || !std::all_of(text.begin(), text.end(), isDigit)) { return false; }
	out = 0;
	for (const char c : text) { out = out * 10 + (c - '0'); }
	return true;
}

/** Takes the text up to the mark, or all of it, off the front. */
std::string_view next(std::string_view& text, char mark)
{
	const size_t at = text.find(mark);
	const std::string_view first = text.substr(0, at);
	text = at == std::string_view::npos ? std::string_view() : text.substr(at + 1);
	return first;
}

template <size_t N> bool find(const std::array<std::string_view, N>& names, std::string_view name, size_t& at)
{
	at = size_t(std::find(names.begin(), names.end(), name) - names.begin());
	return at < N;
}

/** What comes from outside must not add a line to a file of lines. */
std::string oneLine(std::string_view text)
{
	std::string out(text);
	for (char& c : out) { if (uint8_t(c) < 32 || c == 127) { c = ' '; } }
	return out;
}
}

// ---- Versions ----------------------------------------------------------------------------------------------------------------------------------

bool isVersion(std::string_view text)
{
	if (text.empty() || text.back() == '.') { return false; }
	int parts = 0;
	while (!text.empty())
	{
		int64_t n = 0;
		const std::string_view part = next(text, '.');
		if (++parts > 4 || part.size() > 9 || !number(part, n)) { return false; }
	}
	return true;
}

int compare(std::string_view a, std::string_view b)
{
	while (!a.empty() || !b.empty())
	{
		int64_t x = 0, y = 0;
		number(next(a, '.'), x);
		number(next(b, '.'), y);
		if (x != y) { return x < y ? -1 : 1; }
	}
	return 0;
}

// ---- What the helper tells the game ------------------------------------------------------------------------------------------------------------

std::string_view name(Why why) { return Whys[size_t(why)]; }

std::string write(const Status& s)
{
	std::string out;
	const auto line = [&out](std::string_view key, std::string_view value) { out.append(key).append(" ").append(oneLine(value)).append("\n"); };
	line("word", Words[size_t(s.word)]);
	line("why", name(s.why));
	line("version", s.version);
	line("detail", s.detail);
	line("news", s.news);
	line("percent", std::to_string(std::clamp(s.percent, 0, 100)));
	line("left", std::to_string(std::max<int64_t>(0, s.left)));
	line("end", "");
	return out;
}

bool read(std::string_view text, Status& into)
{
	Status s;
	bool word = false, end = false;
	while (!text.empty() && !end)
	{
		std::string_view value = next(text, '\n');
		const std::string_view key = next(value, ' ');
		size_t at = 0;
		int64_t n = 0;
		if (key == "word") { word = find(Words, value, at); if (word) { s.word = Word(at); } }
		else if (key == "why") { if (!find(Whys, value, at)) { return false; } s.why = Why(at); }
		else if (key == "version") { if (!value.empty() && !isVersion(value)) { return false; } s.version = value; }
		else if (key == "detail") { s.detail = value; }
		else if (key == "news") { s.news = value; }
		else if (key == "percent") { if (!number(value, n) || n > 100) { return false; } s.percent = int(n); }
		else if (key == "left") { if (!number(value, s.left)) { return false; } }
		else if (key == "end") { end = true; }
	}
	if (!word || !end) { return false; }
	into = std::move(s);
	return true;
}

std::string firstSentence(std::string_view markdown, size_t most)
{
	while (!markdown.empty())
	{
		std::string_view line = next(markdown, '\n');
		while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) { line.remove_prefix(1); }
		// Headings, pictures, tables, HTML, quotes and lines across the page say nothing by themselves.
		if (line.empty() || line == "\r" || std::string_view("#!|<>=").find(line.front()) != std::string_view::npos || line.starts_with("---")) { continue; }
		if (line.starts_with("- ") || line.starts_with("* ")) { line.remove_prefix(2); }

		std::string out;
		for (size_t i = 0; i < line.size(); ++i)
		{
			const char c = line[i];
			if (c == '*' || c == '`' || c == '[' || c == '\r') { continue; }
			if (c == ']')
			{
				// [words](address): only the words stay.
				if (i + 1 < line.size() && line[i + 1] == '(') { i = std::min(line.find(')', i), line.size()); }
				continue;
			}
			out.push_back(uint8_t(c) < 32 || c == 127 ? ' ' : c);
			const bool ends = c == '.' || c == '!' || c == '?';
			if (ends && (i + 1 >= line.size() || line[i + 1] == ' ' || line[i + 1] == '\r')) { break; }
		}
		if (out.empty()) { continue; }
		if (out.size() > most)
		{
			// At the end of a word, and never inside a letter of several bytes.
			size_t cut = out.rfind(' ', most);
			if (cut == std::string::npos || cut == 0) { cut = most; while (cut > 0 && (uint8_t(out[cut]) & 0xC0) == 0x80) { --cut; } }
			out.resize(cut);
			out += "...";
		}
		return out;
	}
	return {};
}

// ---- Where the app is --------------------------------------------------------------------------------------------------------------------------

Why whyNotHere(const Place& p)
{
	// First, because such a place cannot be written either, and moving the app is the only thing that helps.
	if (p.app.find("/AppTranslocation/") != std::string::npos) { return Why::Translocated; }
	if (p.diskIsReadOnly) { return Why::FromImage; }
	if (!p.mayChange) { return Why::NotAllowed; }
	return p.canSwap ? Why::None : Why::OddDisk;
}

// ---- Releases ----------------------------------------------------------------------------------------------------------------------------------

const ReleaseFile* Release::find(std::string_view wanted) const
{
	const auto at = std::find_if(files.begin(), files.end(), [wanted](const ReleaseFile& f) { return f.name == wanted; });
	return at == files.end() ? nullptr : &*at;
}

std::string zipName(std::string_view version) { return "Orbit-" + std::string(version) + "-macOS-arm64.zip"; }
std::string tableName(std::string_view version) { return "Orbit-" + std::string(version) + "-macOS-arm64.json"; }

bool isSha256(std::string_view text)
{
	return text.size() == 64 && std::all_of(text.begin(), text.end(), [](char c) { return isDigit(c) || (c >= 'a' && c <= 'f'); });
}

std::vector<std::string> versions(std::string_view lines)
{
	std::vector<std::string> out;
	while (!lines.empty()) { if (const std::string_view line = next(lines, '\n'); isVersion(line)) { out.emplace_back(line); } }
	return out;
}

std::vector<Release> newer(std::vector<Release> all, std::string_view have, const std::vector<std::string>& refused)
{
	std::erase_if(all, [&](const Release& r)
	{
		if (!isVersion(r.version) || compare(r.version, have) <= 0) { return true; }
		if (std::any_of(refused.begin(), refused.end(), [&r](const std::string& v) { return compare(r.version, v) == 0; })) { return true; }
		const auto usable = [&r](const std::string& file)
		{
			const ReleaseFile* f = r.find(file);
			return f && isSha256(f->sha256) && f->size > 0 && f->size < LargestFile;
		};
		return !usable(zipName(r.version)) || !usable(tableName(r.version));
	});
	std::stable_sort(all.begin(), all.end(), [](const Release& a, const Release& b) { return compare(a.version, b.version) > 0; });
	return all;
}

bool isGood(const Table& t, std::string_view version, int64_t zipSize)
{
	if (t.version != version || !isVersion(t.system) || t.files.empty()) { return false; }
	if (std::any_of(t.notOn.begin(), t.notOn.end(), [](const std::string& chip) { return chip.empty(); })) { return false; }
	std::set<std::string_view> paths;
	std::vector<Piece> places;
	int64_t unpacked = 0;
	for (const TableFile& f : t.files)
	{
		if (f.size > LargestApp - unpacked) { return false; }
		unpacked += std::max<int64_t>(0, f.size);
		if (!isSafePath(f.path) || !paths.insert(f.path).second || !isSha256(f.sha256) || f.size < 0) { return false; }
		if (f.at < 0 || f.packed <= 0 || f.at > zipSize || f.packed > zipSize - f.at) { return false; }
		places.push_back({f.at, f.packed});
	}
	std::sort(places.begin(), places.end(), [](const Piece& a, const Piece& b) { return a.at < b.at; });
	for (size_t i = 1; i < places.size(); ++i) { if (places[i].at < places[i - 1].at + places[i - 1].size) { return false; } }
	return true;
}

bool isChip(std::string_view chip, std::string_view model)
{
	return !model.empty() && chip.starts_with(model) && (chip.size() == model.size() || chip[model.size()] == ' ');
}

Why whyNotOn(const Table& t, std::string_view chip, std::string_view system)
{
	if (std::any_of(t.notOn.begin(), t.notOn.end(), [chip](const std::string& model) { return isChip(chip, model); })) { return Why::NotThisChip; }
	return compare(system, t.system) < 0 ? Why::NotThisSystem : Why::None;
}

// ---- The download ------------------------------------------------------------------------------------------------------------------------------

std::vector<Piece> pieces(const Table& t, int64_t zipSize, const std::vector<bool>& held)
{
	std::vector<Piece> skipped;
	for (size_t i = 0; i < t.files.size() && i < held.size(); ++i)
	{
		if (held[i] && t.files[i].packed >= WorthSkipping) { skipped.push_back({t.files[i].at, t.files[i].packed}); }
	}
	std::sort(skipped.begin(), skipped.end(), [](const Piece& a, const Piece& b) { return a.at < b.at; });
	std::vector<Piece> out;
	int64_t from = 0;
	for (const Piece& s : skipped)
	{
		if (s.at > from) { out.push_back({from, s.at - from}); }
		from = s.at + s.size;
	}
	if (from < zipSize) { out.push_back({from, zipSize - from}); }
	return out;
}

int64_t total(const std::vector<Piece>& all)
{
	int64_t sum = 0;
	for (const Piece& p : all) { sum += p.size; }
	return sum;
}

std::string write(const Progress& p)
{
	std::string out = p.sha256 + "\n";
	for (const Piece& one : p.pieces) { out += std::to_string(one.at) + " " + std::to_string(one.size) + "\n"; }
	return out + "done " + std::to_string(p.done) + "\n";
}

int64_t keep(std::string_view note, const Progress& wanted)
{
	Progress same = wanted;
	same.done = 0;
	const std::string expected = write(same);
	const std::string_view head = std::string_view(expected).substr(0, expected.size() - 2);    // without "0\n"
	int64_t done = 0;
	if (!note.starts_with(head) || note.back() != '\n' || !number(note.substr(head.size(), note.size() - head.size() - 1), done)) { return 0; }
	return done <= total(wanted.pieces) ? done : 0;
}

int64_t roomNeeded(int64_t toDownload, int64_t toUnpack)
{
	constexpr int64_t Spare = 1'000'000'000;                 // a Mac with a full disk gets slow, and the game keeps files of its own
	return std::max<int64_t>(0, toDownload) + std::max<int64_t>(0, toUnpack) + Spare;
}

// ---- What the player sees ----------------------------------------------------------------------------------------------------------------------

namespace
{
constexpr double FirstLook = 5, LookEvery = 4 * 3600, AfterNoAnswer = 1800, AfterBusy = 30, TryAgain = 2;    // seconds

/** The version did not start on this Mac, so it is only offered when the player asks. */
bool isRefusal(Why why) { return why == Why::NotStarted || why == Why::NotPutBack; }
/** The new version lies ready and could not take its place. */
bool isHindrance(Why why) { return why == Why::NotReplaced || why == Why::StillOpen; }
}

Front::Front(const Status& last, std::string_view own)
{
	// The player may have installed that very version by hand since then.
	if (isVersion(own) && isVersion(last.version) && compare(last.version, own) <= 0) { return; }
	// What went wrong while the game was closed. All else is old news, and the first look brings it up to date.
	if (last.word == Word::Failed && (isRefusal(last.why) || isHindrance(last.why))) { seen = last; }
}

Do Front::next(double now)
{
	if (nextLook < 0) { nextLook = now + FirstLook; }
	if (running != Do::Nothing || now < notBefore) { return Do::Nothing; }
	asked = wanted != Do::Nothing;
	if (asked) { running = wanted; }
	else if (now >= nextLook) { running = Do::Look; }
	wanted = Do::Nothing;
	return running;
}

void Front::says(const Status& status)
{
	if (running == Do::Get || running == Do::Install) { seen = status; }    // a look only counts when it is done
}

void Front::ended(int answer, const Status& status, double now)
{
	const Do was = running;
	running = Do::Nothing;
	nextLook = now + LookEvery;
	if (answer == Busy)
	{
		if (asked) { wanted = was; notBefore = now + TryAgain; }
		else { nextLook = now + AfterBusy; }
		return;
	}
	Status s = status;
	if ((answer != Fine && answer != Wrong) || s.word == Word::Loading || s.word == Word::Quit)
	{
		s = Status();
		s.word = Word::Failed;
		s.why = Why::Stopped;
		s.version = seen.version;
	}
	if (was == Do::Look && !asked)
	{
		// Nobody asked, so the player hears only what can be of use: a new version, that one can be tried again, or that this copy cannot be replaced where it is.
		if (s.why == Why::NoAnswer) { nextLook = now + AfterNoAnswer; }
		const bool isPlace = s.why == Why::FromImage || s.why == Why::Translocated || s.why == Why::NotAllowed || s.why == Why::OddDisk;
		if (s.word == Word::Failed && !isPlace && s.why != Why::NotStarted) { return; }
		// What went wrong is there to be read until the player does something, unless there is news.
		const bool isKnown = isRefusal(seen.why) ? s.word == Word::Current || s.why == Why::NotStarted : isHindrance(seen.why) && s.word == Word::Ready && s.version == seen.version;
		if (seen.word == Word::Failed && isKnown) { return; }
	}
	seen = s;
	failed = was;
}

bool Front::act()
{
	const Word now = shown();
	if (wanted != Do::Nothing || (running != Do::Nothing && asked)) { return false; }
	if (now == Word::Found) { wanted = Do::Get; }
	else if (now == Word::Ready) { wanted = Do::Install; }
	else if (now == Word::Failed)
	{
		wanted = failed == Do::Get ? Do::Get : Do::Look;
		again = again || isRefusal(seen.why);
	}
	else { return false; }
	const bool stop = running != Do::Nothing;                     // a look that nobody asked for
	running = Do::Nothing;
	return stop;
}

bool Front::later()
{
	if (!mayWait()) { return false; }
	const bool stop = running == Do::Get;
	if (stop) { running = Do::Nothing; }
	wanted = Do::Nothing;
	hidden = seen.version;
	if (seen.word == Word::Failed || seen.word == Word::Loading) { seen = Status(); }
	return stop;
}

Word Front::shown() const
{
	if (wanted == Do::Get || wanted == Do::Install || running == Do::Get || running == Do::Install) { return Word::Loading; }
	if (seen.word == Word::Current || (!hidden.empty() && seen.version == hidden)) { return Word::Current; }
	return seen.word;
}
}
