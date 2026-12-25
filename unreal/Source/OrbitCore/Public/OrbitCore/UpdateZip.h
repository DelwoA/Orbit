#pragma once
// Reads the list of files in a zip and says whether it may be unpacked. A zip is only data from the internet until the app inside has been checked,
// so nothing in it may reach outside the folder it is unpacked into.
#include "OrbitCore/Api.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace orbit::update
{
/** The app inside the zip of a release. The other files there are for people who open the zip themselves. */
inline constexpr std::string_view AppInZip = "Orbit/Orbit.app";

struct ZipFile
{
	enum class Kind : uint8_t { File, Folder, Link, Other };
	std::string path;                                      // without the / at the end of a folder
	Kind kind = Kind::File;
	bool runs = false;                                     // a program
	bool deflated = false;
	uint32_t crc = 0;
	int64_t size = 0;
	int64_t packed = 0;                                    // bytes of data
	int64_t at = 0;                                        // where its own header is
};

/** A relative path that stays inside: no empty part, no . or .., no backslash, no control characters. */
ORBITCORE_API bool isSafePath(std::string_view path);

/** Where the list of files is. */
struct ZipList
{
	int64_t at = 0;
	int64_t size = 0;
	int64_t count = 0;
};
/** The end of a zip is never longer than this. */
inline constexpr int64_t ZipEndSize = 65535 + 22 + 20 + 56;
/** Finds the list from the last bytes of the file, at most ZipEndSize of them. Zips above 4 GB have their numbers in another place. */
ORBITCORE_API bool readZipEnd(std::string_view last, int64_t zipSize, ZipList& out);
ORBITCORE_API bool readZipList(std::string_view list, const ZipList& where, std::vector<ZipFile>& out);
/** Where the data of a file begins, from the first bytes of its own header. False when header and list do not agree. */
inline constexpr int64_t ZipHeaderSize = 30;
ORBITCORE_API bool readZipHeader(std::string_view header, const ZipFile& file, int64_t& data);

/**
 * Empty when this may be unpacked, or what is wrong, for the log. Refused are paths that leave the folder, two entries for one place on a disk that
 * does not tell capitals apart, anything inside a file or behind a link, and things that are no file, folder or link.
 */
ORBITCORE_API std::string whyNotUnpack(const std::vector<ZipFile>& files);

/** A link may only lead to another place in the app. `path` is where the link is, both from the top of the zip. */
ORBITCORE_API bool isSafeLink(std::string_view path, std::string_view target);
}
