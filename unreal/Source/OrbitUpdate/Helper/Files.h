#pragma once
// Files, folders and the log for the updater. No shell anywhere: a path goes to the system as it is, whatever is in it.
#include <cstdint>
#include <string>
#include <string_view>

namespace orbit::update
{
/** One line in log.txt, which stays on this Mac. */
void logLine(const char* format, ...) __attribute__((format(printf, 1, 2)));

/** Empty when the file is missing or larger than `most`. */
std::string readFile(const std::string& path, int64_t most = 1 << 20);
/** In one step: who reads it sees the old text or the new one. */
bool writeFile(const std::string& path, std::string_view text);
/** -1 when there is none. */
int64_t fileSize(const std::string& path);
bool isFolder(const std::string& path);
bool makeFolder(const std::string& path);
/** The folder something is in. */
std::string above(const std::string& path);
/** Also when it is not there. Never follows a link. */
bool removeAll(const std::string& path);
/** Empty when it cannot be read. */
std::string sha256(const std::string& path);
std::string hex(const uint8_t* bytes, size_t size);

/** A second copy of a file, without the marks that macOS has put on the first. On an APFS disk it takes no room. */
bool copyFile(const std::string& from, const std::string& to, bool runs);
/** Moves a folder, also to another disk. `to` must not be there. When it fails, `from` is still whole. */
bool moveFolder(const std::string& from, const std::string& to);
/** Exchanges two folders on the same disk in one step: there is no moment at which one of the names is missing. */
bool swapFolders(const std::string& a, const std::string& b);
bool sameDisk(const std::string& a, const std::string& b);
int64_t freeBytes(const std::string& folder);
}
