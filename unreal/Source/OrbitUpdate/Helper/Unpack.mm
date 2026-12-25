#include "Unpack.h"
#include "Files.h"
#include "OrbitCore/UpdateZip.h"

#import <CommonCrypto/CommonDigest.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <map>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

namespace orbit::update
{
namespace
{
constexpr size_t Step = 1 << 20;

/** Reads exactly this many bytes. */
bool readAt(int file, int64_t at, int64_t size, std::string& out)
{
	out.resize(size_t(size));
	size_t got = 0;
	while (got < out.size())
	{
		const ssize_t n = pread(file, out.data() + got, out.size() - got, at + int64_t(got));
		if (n <= 0) { return false; }
		got += size_t(n);
	}
	return true;
}

/** Gives the unpacked bytes of one file to `use`. False when they are not what the list says, or `use` did not want them. */
bool inflateFile(int zip, const ZipFile& f, const std::function<bool(const uint8_t*, size_t)>& use)
{
	std::string part;
	int64_t at = 0;
	if (!readAt(zip, f.at, ZipHeaderSize + int64_t(f.path.size()) + 1, part) || !readZipHeader(part, f, at)) { return false; }

	std::vector<uint8_t> out(Step);
	z_stream z = {};
	if (f.deflated && inflateInit2(&z, -MAX_WBITS) != Z_OK) { return false; }
	int64_t left = f.packed, made = 0;
	uLong crc = crc32(0, nullptr, 0);
	bool good = true, ended = !f.deflated;
	while (good && left > 0)
	{
		const int64_t size = std::min(left, int64_t(Step));
		good = readAt(zip, at, size, part);
		at += size;
		left -= size;
		if (!good) { break; }
		if (!f.deflated)
		{
			crc = crc32(crc, reinterpret_cast<const Bytef*>(part.data()), uInt(part.size()));
			made += size;
			good = use(reinterpret_cast<const uint8_t*>(part.data()), part.size());
			continue;
		}
		z.next_in = reinterpret_cast<Bytef*>(part.data());
		z.avail_in = uInt(part.size());
		do
		{
			z.next_out = out.data();
			z.avail_out = uInt(out.size());
			const int answer = inflate(&z, Z_NO_FLUSH);
			const size_t n = out.size() - z.avail_out;
			made += int64_t(n);
			crc = crc32(crc, out.data(), uInt(n));
			// More than the list says is a trick to fill the disk.
			good = (answer == Z_OK || answer == Z_STREAM_END || (answer == Z_BUF_ERROR && z.avail_in == 0)) && made <= f.size && use(out.data(), n);
			ended = answer == Z_STREAM_END;
		} while (good && !ended && (z.avail_in > 0 || z.avail_out == 0));
		if (ended && (z.avail_in > 0 || left > 0)) { good = false; }
	}
	if (f.deflated) { inflateEnd(&z); }
	return good && ended && made == f.size && uint32_t(crc) == f.crc;
}

/** Writes one file and says which SHA-256 it has. */
Why writeOne(int zip, const ZipFile& f, const std::string& to, std::string& sum)
{
	const int file = open(to.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
	if (file < 0) { return errno == ENOSPC ? Why::NoRoom : Why::Damaged; }
	CC_SHA256_CTX sha;
	CC_SHA256_Init(&sha);
	bool full = false;
	const bool good = inflateFile(zip, f, [&](const uint8_t* bytes, size_t size)
	{
		CC_SHA256_Update(&sha, bytes, CC_LONG(size));
		while (size > 0)
		{
			const ssize_t n = ::write(file, bytes, size);
			if (n <= 0) { full = true; return false; }
			bytes += n;
			size -= size_t(n);
		}
		return true;
	});
	const bool closed = fchmod(file, f.runs ? 0755 : 0644) == 0 && close(file) == 0;
	if (full || !closed) { return Why::NoRoom; }
	uint8_t bytes[CC_SHA256_DIGEST_LENGTH];
	CC_SHA256_Final(bytes, &sha);
	sum = hex(bytes, sizeof(bytes));
	return good ? Why::None : Why::Damaged;
}

Why bad(const char* what, const std::string& path)
{
	logLine("%s: %s", what, path.c_str());
	return Why::BadRelease;
}

Why unpackFrom(int zip, const Unpack& job)
{
	struct stat info = {};
	std::string last, list;
	ZipList where;
	std::vector<ZipFile> files;
	if (fstat(zip, &info) != 0) { return Why::Damaged; }
	const int64_t size = info.st_size, end = std::min(size, ZipEndSize);
	if (!readAt(zip, size - end, end, last) || !readZipEnd(last, size, where) || !readAt(zip, where.at, where.size, list) || !readZipList(list, where, files))
	{
		return Why::Damaged;
	}
	if (const std::string wrong = whyNotUnpack(files); !wrong.empty()) { return bad("not unpacked", wrong); }

	const std::string inside = std::string(AppInZip) + "/", top = above(std::string(AppInZip));
	std::map<std::string, size_t> known;
	for (size_t i = 0; i < job.table.files.size(); ++i) { known.emplace(job.table.files[i].path, i); }
	int64_t all = 1, made = 0;
	for (const ZipFile& f : files) { all += f.size; }

	if (mkdir(job.into.c_str(), 0755) != 0) { return errno == ENOSPC ? Why::NoRoom : Why::Damaged; }
	const auto placeOfFile = [&](const ZipFile& f) { return job.into + f.path.substr(top.size()); };
	// Folders first, and the outer ones before the inner ones. Links last, so no file can be written through one.
	std::vector<const ZipFile*> folders, links;
	for (const ZipFile& f : files)
	{
		if (f.path != AppInZip && !f.path.starts_with(inside)) { continue; }
		if (f.kind == ZipFile::Kind::Folder) { folders.push_back(&f); }
		if (f.kind == ZipFile::Kind::Link) { links.push_back(&f); }
	}
	std::sort(folders.begin(), folders.end(), [](const ZipFile* a, const ZipFile* b) { return a->path < b->path; });
	for (const ZipFile* f : folders)
	{
		if (mkdir(placeOfFile(*f).c_str(), 0755) != 0) { return errno == ENOSPC ? Why::NoRoom : bad("cannot make the folder", f->path); }
	}

	size_t used = 0;
	for (const ZipFile& f : files)
	{
		if (f.kind != ZipFile::Kind::File || !f.path.starts_with(inside)) { continue; }
		const auto at = known.find(f.path);
		if (at == known.end()) { return bad("not in the table", f.path); }
		const TableFile& t = job.table.files[at->second];
		if (t.at != f.at || t.size != f.size) { return bad("another place or size in the table", f.path); }
		++used;
		const std::string to = placeOfFile(f);
		if (at->second < job.held.size() && job.held[at->second])
		{
			if (!copyFile(job.installed + f.path.substr(AppInZip.size()), to, f.runs)) { return errno == ENOSPC ? Why::NoRoom : Why::Damaged; }
		}
		else
		{
			std::string sum;
			if (const Why why = writeOne(zip, f, to, sum); why != Why::None) { logLine("cannot unpack %s", f.path.c_str()); return why; }
			if (sum != t.sha256) { logLine("wrong SHA-256: %s", f.path.c_str()); return Why::Damaged; }
		}
		made += f.size;
		if (!job.more(int(100 * made / all))) { return Why::Stopped; }
	}
	if (used != known.size()) { return bad("the table has files that are not in the zip", job.table.version); }

	for (const ZipFile* f : links)
	{
		std::string target;
		if (f->size > 1000 || !inflateFile(zip, *f, [&](const uint8_t* bytes, size_t n) { target.append(reinterpret_cast<const char*>(bytes), n); return true; })) { return Why::Damaged; }
		if (!isSafeLink(f->path, target) || target.find('\0') != std::string::npos) { return bad("a link that leaves the app", f->path); }
		if (symlink(target.c_str(), placeOfFile(*f).c_str()) != 0) { return Why::Damaged; }
	}
	return Why::None;
}
}

Why unpack(const Unpack& job)
{
	const int zip = open(job.zip.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
	if (zip < 0) { return Why::Damaged; }
	fcntl(zip, F_NOCACHE, 1);
	const Why why = unpackFrom(zip, job);
	close(zip);
	return why;
}
}
