#pragma once
// Makes small zips by hand, good ones and ones that nobody should unpack. For test_update_zip.cpp and Source/OrbitUpdate/Tests.
#include <zlib.h>

#include <cstdint>
#include <string>
#include <vector>

struct ZipPart
{
	std::string path;
	std::string data;
	uint32_t mode = 0100644;
	bool deflate = false;
	std::string headerPath = {};                               // what its own header calls it, if that is something else
	uint32_t flags = 0;
	int64_t claims = -1;                                     // the unpacked size in the list, if that is something else
	int64_t at = 0;                                          // set by makeZip, and so are the bytes it takes in the zip
	int64_t takes = 0;
};

inline void put(std::string& out, uint64_t n, int size) { for (int i = 0; i < size; ++i) { out.push_back(char(n >> (8 * i))); } }

/** No: 32 bits for all numbers. All: 64 bits for all. OnlyEnd: the end has both kinds, which is what `zip` writes when one file is above 4 GB. */
enum class Bits64 { No, OnlyEnd, All };

inline std::string makeZip(std::vector<ZipPart>& parts, Bits64 bits = Bits64::No, const std::string& comment = {})
{
	const bool big = bits == Bits64::All;
	std::string out, list;
	for (ZipPart& p : parts)
	{
		std::string packed = p.data;
		if (p.deflate)
		{
			z_stream z{};
			deflateInit2(&z, 6, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY);
			packed.resize(deflateBound(&z, uLong(p.data.size())));
			z.next_in = reinterpret_cast<Bytef*>(p.data.data());
			z.avail_in = uInt(p.data.size());
			z.next_out = reinterpret_cast<Bytef*>(packed.data());
			z.avail_out = uInt(packed.size());
			deflate(&z, Z_FINISH);
			packed.resize(z.total_out);
			deflateEnd(&z);
		}
		const uint64_t crc = crc32(0, reinterpret_cast<const Bytef*>(p.data.data()), uInt(p.data.size()));
		const uint64_t size = p.claims >= 0 ? uint64_t(p.claims) : p.data.size();
		const std::string& own = p.headerPath.empty() ? p.path : p.headerPath;
		p.at = int64_t(out.size());
		put(out, 0x04034b50, 4); put(out, 20, 2); put(out, p.flags, 2); put(out, p.deflate ? 8 : 0, 2); put(out, 0, 4);
		put(out, crc, 4); put(out, packed.size(), 4); put(out, size, 4); put(out, own.size(), 2); put(out, 0, 2);
		out += own + packed;
		p.takes = int64_t(out.size()) - p.at;

		put(list, 0x02014b50, 4); put(list, 20 | 3 << 8, 2); put(list, 20, 2); put(list, p.flags, 2); put(list, p.deflate ? 8 : 0, 2); put(list, 0, 4);
		put(list, crc, 4); put(list, big ? 0xFFFFFFFF : packed.size(), 4); put(list, big ? 0xFFFFFFFF : size, 4);
		put(list, p.path.size(), 2); put(list, big ? 28 : 0, 2); put(list, 0, 2); put(list, 0, 2); put(list, 0, 2);
		put(list, uint64_t(p.mode) << 16, 4); put(list, big ? 0xFFFFFFFF : uint64_t(p.at), 4);
		list += p.path;
		if (big) { put(list, 1, 2); put(list, 24, 2); put(list, size, 8); put(list, packed.size(), 8); put(list, uint64_t(p.at), 8); }
	}
	const uint64_t at = out.size(), end = at + list.size();
	out += list;
	if (bits != Bits64::No)
	{
		put(out, 0x06064b50, 4); put(out, 44, 8); put(out, 45, 2); put(out, 45, 2); put(out, 0, 8);
		put(out, parts.size(), 8); put(out, parts.size(), 8); put(out, list.size(), 8); put(out, at, 8);
		put(out, 0x07064b50, 4); put(out, 0, 4); put(out, end, 8); put(out, 1, 4);
	}
	put(out, 0x06054b50, 4); put(out, 0, 4); put(out, big ? 0xFFFF : parts.size(), 2); put(out, big ? 0xFFFF : parts.size(), 2);
	put(out, big ? 0xFFFFFFFF : list.size(), 4); put(out, big ? 0xFFFFFFFF : at, 4); put(out, comment.size(), 2);
	return out + comment;
}

/** The folders and the program that every release has. */
inline std::vector<ZipPart> appParts()
{
	return {{"Orbit/", "", 040755}, {"Orbit/Orbit.app/", "", 040755}, {"Orbit/Orbit.app/Contents/", "", 040755},
		{"Orbit/Orbit.app/Contents/Orbit", "a program", 0100755}};
}
