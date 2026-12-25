#include "OrbitCore/UpdateZip.h"

#include <algorithm>
#include <map>

namespace orbit::update
{
namespace
{
/** Reads small end first numbers and never past the end. */
class Bytes
{
public:
	explicit Bytes(std::string_view all, size_t from = 0) : s(all), at(from), good(from <= all.size()) {}

	uint64_t number(size_t size)
	{
		if (!good || s.size() - at < size) { good = false; return 0; }
		uint64_t n = 0;
		for (size_t i = 0; i < size; ++i) { n |= uint64_t(uint8_t(s[at + i])) << (8 * i); }
		at += size;
		return n;
	}
	std::string_view text(size_t size)
	{
		if (!good || s.size() - at < size) { good = false; return {}; }
		at += size;
		return s.substr(at - size, size);
	}
	bool isGood() const { return good; }
	bool atEnd() const { return at == s.size(); }

private:
	std::string_view s;
	size_t at;
	bool good;
};

constexpr uint32_t EndMark = 0x06054b50, End64Mark = 0x06064b50, Locator64Mark = 0x07064b50, ListMark = 0x02014b50, HeaderMark = 0x04034b50;
constexpr uint64_t Full32 = 0xFFFFFFFF, Full16 = 0xFFFF;
constexpr uint64_t MostFiles = 200'000;
constexpr uint64_t MostBytes = uint64_t(1) << 40;            // so that sums of sizes cannot run over

std::string small(std::string_view text)
{
	std::string out(text);
	for (char& c : out) { if (c >= 'A' && c <= 'Z') { c = char(c - 'A' + 'a'); } }
	return out;
}
}

bool isSafePath(std::string_view path)
{
	if (path.empty() || path.size() > 1000) { return false; }
	while (true)
	{
		const size_t end = path.find('/');
		const std::string_view part = path.substr(0, end);
		if (part.empty() || part.size() > 255 || part == "." || part == "..") { return false; }
		if (std::any_of(part.begin(), part.end(), [](char c) { return uint8_t(c) < 32 || c == 127 || c == '\\'; })) { return false; }
		if (end == std::string_view::npos) { return true; }
		path.remove_prefix(end + 1);
	}
}

bool readZipEnd(std::string_view last, int64_t zipSize, ZipList& out)
{
	if (zipSize < int64_t(last.size()) || last.size() < 22) { return false; }
	// From the back: a comment may follow the end. It has to fill the file exactly.
	for (size_t at = last.size() - 22 + 1; at-- > 0;)
	{
		Bytes b(last, at);
		if (b.number(4) != EndMark) { continue; }
		const uint64_t disk = b.number(2), listDisk = b.number(2), here = b.number(2);
		uint64_t count = b.number(2), size = b.number(4), from = b.number(4);
		b.text(b.number(2));
		if (!b.isGood() || !b.atEnd()) { continue; }
		if (disk != 0 || listDisk != 0 || here != count) { return false; }

		uint64_t end = uint64_t(zipSize) - (last.size() - at);
		const bool isFull = count == Full16 || size == Full32 || from == Full32;
		const bool has64 = at >= 20 + 56 && Bytes(last, at - 20).number(4) == Locator64Mark;
		if (isFull && !has64) { return false; }
		// `zip` writes the 64 bit end as soon as one file needs it, also when the numbers of the short end still fit.
		if (has64)
		{
			Bytes locator(last, at - 20 + 4);
			if (locator.number(4) != 0) { return false; }
			const uint64_t at64 = locator.number(8);
			// The numbers lie directly before the note that says where they are.
			if (at64 != end - 20 - 56) { return false; }
			Bytes b64(last, at - 20 - 56);
			if (b64.number(4) != End64Mark || b64.number(8) != 44) { return false; }
			b64.text(4);
			if (b64.number(4) != 0 || b64.number(4) != 0) { return false; }
			const uint64_t here64 = b64.number(8), count64 = b64.number(8), size64 = b64.number(8), from64 = b64.number(8);
			if (!b64.isGood() || here64 != count64) { return false; }
			// Two ends that say different things would show two readers two zips.
			if ((count != Full16 && count != count64) || (size != Full32 && size != size64) || (from != Full32 && from != from64)) { return false; }
			count = count64;
			size = size64;
			from = from64;
			end = at64;
		}
		// The list lies directly before the end, so nothing can hide between the two.
		if (count > MostFiles || size > end || from != end - size) { return false; }
		out = {int64_t(from), int64_t(size), int64_t(count)};
		return true;
	}
	return false;
}

bool readZipList(std::string_view list, const ZipList& where, std::vector<ZipFile>& out)
{
	out.clear();
	if (int64_t(list.size()) != where.size) { return false; }
	Bytes b(list);
	uint64_t all = 0;
	for (int64_t i = 0; i < where.count; ++i)
	{
		if (b.number(4) != ListMark) { return false; }
		b.number(1);
		const uint64_t system = b.number(1);
		b.number(2);
		const uint64_t flags = b.number(2), method = b.number(2);
		b.number(4);
		ZipFile f;
		f.crc = uint32_t(b.number(4));
		uint64_t packed = b.number(4), size = b.number(4);
		const uint64_t nameSize = b.number(2), extraSize = b.number(2), commentSize = b.number(2), disk = b.number(2);
		b.number(2);
		const uint64_t outside = b.number(4);
		uint64_t at = b.number(4);
		std::string_view path = b.text(nameSize);
		const std::string_view extra = b.text(extraSize);
		b.text(commentSize);
		if (!b.isGood() || disk != 0) { return false; }

		// Numbers that do not fit into 32 bits are in an extra field, in this order.
		for (Bytes e(extra); !e.atEnd();)
		{
			const uint64_t kind = e.number(2);
			Bytes field(e.text(e.number(2)));
			if (!e.isGood()) { break; }                             // some programs fill up with single bytes
			if (kind != 1) { continue; }
			if (size == Full32) { size = field.number(8); }
			if (packed == Full32) { packed = field.number(8); }
			if (at == Full32) { at = field.number(8); }
			if (!field.isGood()) { return false; }
		}
		// Bit 0 means encrypted, and 0 and 8 are the only two ways to pack that release.sh uses.
		if ((flags & 1) != 0 || (method != 0 && method != 8) || size > MostBytes || packed > MostBytes || at > MostBytes) { return false; }
		if (method == 0 && size != packed) { return false; }
		if (at + uint64_t(ZipHeaderSize) + nameSize + packed > uint64_t(where.at)) { return false; }
		all += size;
		if (all > MostBytes) { return false; }

		f.deflated = method == 8;
		f.size = int64_t(size);
		f.packed = int64_t(packed);
		f.at = int64_t(at);
		const bool slash = path.ends_with('/');
		if (slash) { path.remove_suffix(1); }
		f.path = path;
		const uint64_t mode = system == 3 ? outside >> 16 : 0;    // 3: written on Unix, with the rights of the file
		switch (mode & 0170000)
		{
		case 0: f.kind = slash ? ZipFile::Kind::Folder : ZipFile::Kind::File; break;
		case 0100000: f.kind = slash ? ZipFile::Kind::Other : ZipFile::Kind::File; break;
		case 0040000: f.kind = ZipFile::Kind::Folder; break;
		case 0120000: f.kind = slash ? ZipFile::Kind::Other : ZipFile::Kind::Link; break;
		default: f.kind = ZipFile::Kind::Other; break;
		}
		if (f.kind == ZipFile::Kind::Folder && size != 0) { return false; }
		f.runs = (mode & 0100) != 0;
		out.push_back(std::move(f));
	}
	return b.isGood() && b.atEnd();
}

bool readZipHeader(std::string_view header, const ZipFile& f, int64_t& data)
{
	Bytes b(header);
	if (b.number(4) != HeaderMark) { return false; }
	b.number(2);
	const uint64_t flags = b.number(2), method = b.number(2);
	b.text(4 + 4 + 4 + 4);
	const uint64_t nameSize = b.number(2), extraSize = b.number(2);
	const std::string_view path = b.text(nameSize);
	if (!b.isGood() || (flags & 1) != 0 || (method == 8) != f.deflated) { return false; }
	if (path != f.path && path != f.path + "/") { return false; }
	data = f.at + ZipHeaderSize + int64_t(nameSize) + int64_t(extraSize);
	return true;
}

std::string whyNotUnpack(const std::vector<ZipFile>& files)
{
	std::map<std::string, ZipFile::Kind> seen;
	for (const ZipFile& f : files)
	{
		if (!isSafePath(f.path)) { return "a path leaves the folder: " + f.path; }
		if (f.kind == ZipFile::Kind::Other) { return "neither file, folder nor link: " + f.path; }
		if (!seen.emplace(small(f.path), f.kind).second) { return "two entries for " + f.path; }
	}
	for (const ZipFile& f : files)
	{
		const std::string path = small(f.path);
		for (size_t end = path.find('/'); end != std::string::npos; end = path.find('/', end + 1))
		{
			const auto above = seen.find(path.substr(0, end));
			if (above != seen.end() && above->second != ZipFile::Kind::Folder) { return "inside something that is no folder: " + f.path; }
		}
	}
	const auto app = seen.find(small(AppInZip));
	return app != seen.end() && app->second == ZipFile::Kind::Folder ? std::string() : "no " + std::string(AppInZip);
}

bool isSafeLink(std::string_view path, std::string_view target)
{
	const std::string root = std::string(AppInZip) + "/";
	if (!path.starts_with(root) || target.empty()) { return false; }
	// Folders between the app and the link.
	int64_t deep = std::count(path.begin() + int64_t(root.size()), path.end(), '/');
	// .. may only stand at the front: behind the name of another link it would lead to a place that the text does not show.
	while (target == ".." || target.starts_with("../"))
	{
		if (--deep < 0) { return false; }
		target.remove_prefix(std::min<size_t>(3, target.size()));
	}
	return isSafePath(target);
}
}
