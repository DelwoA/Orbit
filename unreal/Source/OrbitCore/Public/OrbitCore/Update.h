#pragma once
// The rules for updating the game, without files, network or windows. Source/OrbitUpdate uses them: its helper program does the work and its
// module shows it. How an update goes, step by step: docs/unreal-release.md.
#include "OrbitCore/Api.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace orbit::update
{
// ---- Versions ----------------------------------------------------------------------------------------------------------------------------------

/** One to four numbers with points between them, such as 0.4.0. Nothing else may come out of the name of a release. */
ORBITCORE_API bool isVersion(std::string_view text);
/** Below 0 when a is older than b, 0 when they are the same (0.4 and 0.4.0 are), above 0 when it is newer. Both have to be versions. */
ORBITCORE_API int compare(std::string_view a, std::string_view b);

// ---- What the helper tells the game ------------------------------------------------------------------------------------------------------------

/** Why an update does not go on. The words for the player are in OrbitUpdates.cpp. */
enum class Why : uint8_t
{
	None,
	NoAnswer,                                              // offline, or GitHub is not there
	BadRelease,                                            // files are missing or do not fit together
	NotThisChip,
	NotThisSystem,                                         // macOS is too old
	FromImage,                                             // the app runs from a disk that cannot be written, such as a disk image
	Translocated,                                          // macOS runs a copy of the app from a place of its own
	NotAllowed,                                            // another account owns the app or its folder
	OddDisk,                                               // the disk cannot exchange two folders in one step
	NoRoom,
	BrokeOff,
	Damaged,
	NotOurs,                                               // the signature, the team or Apple's check
	WrongVersion,
	StillOpen,
	NotReplaced,
	NotStarted,                                            // the new version ended before it was up, and the old one is back
	NotPutBack,                                            // the same, but the old one lies somewhere else now
	Stopped,                                               // the helper itself ended early
	Count
};
ORBITCORE_API std::string_view name(Why why);

enum class Word : uint8_t { Current, Found, Loading, Ready, Quit, Failed, Count };

/** What the helper returns when it ends. */
enum Exit : int { Fine = 0, Wrong = 1, Usage = 2, Busy = 3 };       // Busy: another helper is at work

/** Files in the folder of the updater that the helper and the game share. */
inline constexpr const char* StatusFile = "status";            // from the helper: see Status
inline constexpr const char* StartedFile = "started";          // from the game: its version, when it is up

/** One look at the work, kept in the file "status". */
struct Status
{
	Word word = Word::Current;                             // Quit: all is checked and lies beside the app, and the game has to end now
	Why why = Why::None;
	std::string version;                                   // the new one
	std::string detail;                                    // for some reasons: the chip, the macOS, the folder, the gigabytes, the old app
	std::string news;                                      // one sentence about the new version
	int percent = 0;
	int64_t left = 0;                                      // bytes still to download
};
ORBITCORE_API std::string write(const Status& status);
/** False when the text is damaged or cut short. */
ORBITCORE_API bool read(std::string_view text, Status& into);

/** The first sentence of the notes of a release, without the marks of Markdown and at most this many bytes long. */
ORBITCORE_API std::string firstSentence(std::string_view markdown, size_t most = 160);

// ---- Where the app is --------------------------------------------------------------------------------------------------------------------------

struct Place
{
	std::string app;                                       // the path of Orbit.app
	bool diskIsReadOnly = false;
	bool mayChange = false;                                // this account may write to the app and to the folder it is in
	bool canSwap = false;                                  // the disk can exchange two folders in one step
};
/** None when the app can be replaced where it is. */
ORBITCORE_API Why whyNotHere(const Place& place);

// ---- Releases ----------------------------------------------------------------------------------------------------------------------------------

/** GitHub takes no file of 2 GiB or more, and release.sh makes none. */
inline constexpr int64_t LargestFile = int64_t(2) << 30;
/** More than any app of ours. It keeps sums of the sizes in a table far from the end of the numbers. */
inline constexpr int64_t LargestApp = int64_t(1) << 40;

struct ReleaseFile
{
	std::string name;
	std::string sha256;                                    // 64 small hexadecimal digits
	int64_t size = 0;
};

struct Release
{
	std::string version;                                   // the name of its tag, without the v
	std::string news;
	std::vector<ReleaseFile> files;

	const ReleaseFile* find(std::string_view name) const;
};

ORBITCORE_API std::string zipName(std::string_view version);    // Orbit-0.4.0-macOS-arm64.zip
ORBITCORE_API std::string tableName(std::string_view version);  // Orbit-0.4.0-macOS-arm64.json
ORBITCORE_API bool isSha256(std::string_view text);

/** The versions in a text with one in each line. Other lines are left out. */
ORBITCORE_API std::vector<std::string> versions(std::string_view lines);

/** The releases that are newer than `have`, the newest first. Those without a zip and a table, and the versions `refused`, are left out. */
ORBITCORE_API std::vector<Release> newer(std::vector<Release> all, std::string_view have, const std::vector<std::string>& refused);

/** One file in the zip, which has its bytes from `at` for `packed` bytes. */
struct TableFile
{
	std::string path;                                      // from the top of the zip: Orbit/Orbit.app/Contents/...
	std::string sha256;                                    // of the unpacked file
	int64_t size = 0;
	int64_t at = 0;
	int64_t packed = 0;
};

/** What release.sh writes about the zip of a release. */
struct Table
{
	std::string version;
	std::string system;                                    // the oldest macOS
	std::vector<std::string> notOn;                        // chips, such as "Apple M1", which stands for M1 Pro, Max and Ultra too
	std::vector<TableFile> files;
};
/** The table says what this release needs and only names files inside the zip, each at a place of its own. */
ORBITCORE_API bool isGood(const Table& table, std::string_view version, int64_t zipSize);

/** "Apple M1 Pro" is an "Apple M1", and "Apple M10" is not. */
ORBITCORE_API bool isChip(std::string_view chip, std::string_view model);
/** None when this version runs on a Mac with this chip and this macOS. */
ORBITCORE_API Why whyNotOn(const Table& table, std::string_view chip, std::string_view system);

// ---- The download ------------------------------------------------------------------------------------------------------------------------------

struct Piece
{
	int64_t at = 0;
	int64_t size = 0;
	bool operator==(const Piece&) const = default;
};
/** Files smaller than this are always downloaded: a request of their own would take longer. */
inline constexpr int64_t WorthSkipping = 256 * 1024;

/** The parts of the zip that this Mac needs. held[i]: the installed app has files[i] already. Nothing held gives the whole zip as one piece. */
ORBITCORE_API std::vector<Piece> pieces(const Table& table, int64_t zipSize, const std::vector<bool>& held);
ORBITCORE_API int64_t total(const std::vector<Piece>& pieces);

/** A note beside a download: what it is part of, and how many bytes of the pieces are there. It decides whether a download can go on. */
struct Progress
{
	std::string sha256;                                    // of the zip
	std::vector<Piece> pieces;
	int64_t done = 0;
};
ORBITCORE_API std::string write(const Progress& progress);
/** How many bytes can be kept: 0 unless the note is about the same pieces of the same zip. */
ORBITCORE_API int64_t keep(std::string_view note, const Progress& wanted);

/** Bytes that have to be free before the work starts: what is still to download, what is to unpack, and some room for everybody else. */
ORBITCORE_API int64_t roomNeeded(int64_t toDownload, int64_t toUnpack);

// ---- What the player sees ----------------------------------------------------------------------------------------------------------------------

/** What the helper is started for. */
enum class Do : uint8_t { Nothing, Look, Get, Install };

/** Decides when the helper runs and what the player sees of it. The game gives it the time, the words of the helper and the clicks. */
class ORBITCORE_API Front
{
public:
	/** `last` is what the helper said before the game started, and `own` the version of this game. */
	Front(const Status& last, std::string_view own);

	/** What to start the helper for now. To be asked every moment or so, with the time in seconds. */
	Do next(double now);
	/** The helper has something new to say. */
	void says(const Status& status);
	/** The helper has ended and returned `answer`. */
	void ended(int answer, const Status& status, double now);

	/** The player pressed the button. True when the helper that runs has to be stopped. */
	bool act();
	/** Whether later() can still do something: an installation that was asked for goes on. */
	bool mayWait() const { return running != Do::Install && wanted != Do::Install; }
	/** Not now. True when the helper that runs has to be stopped. */
	bool later();

	/** Current stands for "nothing to show", though why() may say that a new version is not for this Mac. Quit counts as Loading. */
	Word shown() const;
	const Status& status() const { return seen; }
	/** The player asked for a version that did not start before. */
	bool isAgain() const { return again; }
	/** Everything lies ready and the helper waits for the game to end. */
	bool hasToQuit() const { return running == Do::Install && seen.word == Word::Quit; }

private:
	Status seen;
	Do running = Do::Nothing, wanted = Do::Nothing;            // wanted: by the player, and not started yet
	Do failed = Do::Look;                                  // what the failure in `seen` came from
	bool asked = false;                                    // the player wants what is running
	bool again = false;
	std::string hidden;                                    // the version that the player does not want now
	double nextLook = -1, notBefore = 0;
};
}
