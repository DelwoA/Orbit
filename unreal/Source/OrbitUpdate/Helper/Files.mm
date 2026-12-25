#include "Files.h"

#import <CommonCrypto/CommonDigest.h>
#import <Foundation/Foundation.h>

#include <cerrno>
#include <copyfile.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <removefile.h>
#include <sys/clonefile.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>
#include <vector>

namespace orbit::update
{
void logLine(const char* format, ...)
{
	char when[32] = {};
	const time_t now = time(nullptr);
	struct tm parts = {};
	localtime_r(&now, &parts);
	strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S", &parts);
	va_list values;
	va_start(values, format);
	std::fprintf(stderr, "%s ", when);
	std::vfprintf(stderr, format, values);
	std::fputc('\n', stderr);
	va_end(values);
}

std::string readFile(const std::string& path, int64_t most)
{
	const int file = open(path.c_str(), O_RDONLY | O_CLOEXEC);
	if (file < 0) { return {}; }
	struct stat info = {};
	std::string out;
	if (fstat(file, &info) == 0 && S_ISREG(info.st_mode) && info.st_size <= most)
	{
		out.resize(size_t(info.st_size));
		if (read(file, out.data(), out.size()) != ssize_t(out.size())) { out.clear(); }
	}
	close(file);
	return out;
}

bool writeFile(const std::string& path, std::string_view text)
{
	const std::string fresh = path + ".new";
	const int file = open(fresh.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
	if (file < 0) { return false; }
	const bool good = write(file, text.data(), text.size()) == ssize_t(text.size());
	return (close(file) == 0) && good && rename(fresh.c_str(), path.c_str()) == 0;
}

int64_t fileSize(const std::string& path)
{
	struct stat info = {};
	return lstat(path.c_str(), &info) == 0 && S_ISREG(info.st_mode) ? int64_t(info.st_size) : -1;
}

bool isFolder(const std::string& path)
{
	struct stat info = {};
	return lstat(path.c_str(), &info) == 0 && S_ISDIR(info.st_mode);
}

bool makeFolder(const std::string& path)
{
	NSString* folder = [NSFileManager.defaultManager stringWithFileSystemRepresentation:path.c_str() length:path.size()];
	return [NSFileManager.defaultManager createDirectoryAtPath:folder withIntermediateDirectories:YES attributes:nil error:nil] == YES;
}

std::string above(const std::string& path)
{
	const size_t at = path.rfind('/');
	return at == std::string::npos ? "." : at == 0 ? "/" : path.substr(0, at);
}

bool removeAll(const std::string& path)
{
	if (removefile(path.c_str(), nullptr, REMOVEFILE_RECURSIVE) == 0 || errno == ENOENT) { return true; }
	logLine("cannot delete %s: %s", path.c_str(), std::strerror(errno));
	return false;
}

std::string hex(const uint8_t* bytes, size_t size)
{
	std::string out;
	for (size_t i = 0; i < size; ++i) { out.push_back("0123456789abcdef"[bytes[i] >> 4]); out.push_back("0123456789abcdef"[bytes[i] & 15]); }
	return out;
}

std::string sha256(const std::string& path)
{
	const int file = open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
	if (file < 0) { return {}; }
	fcntl(file, F_NOCACHE, 1);                                    // gigabytes that nobody reads again must not push the game out of memory
	std::vector<uint8_t> part(1 << 20);
	CC_SHA256_CTX sum;
	CC_SHA256_Init(&sum);
	ssize_t got = 0;
	while ((got = read(file, part.data(), part.size())) > 0) { CC_SHA256_Update(&sum, part.data(), CC_LONG(got)); }
	close(file);
	if (got < 0) { return {}; }
	uint8_t bytes[CC_SHA256_DIGEST_LENGTH];
	CC_SHA256_Final(bytes, &sum);
	return hex(bytes, sizeof(bytes));
}

bool copyFile(const std::string& from, const std::string& to, bool runs)
{
	if (clonefile(from.c_str(), to.c_str(), CLONE_NOFOLLOW) != 0)
	{
		if (errno != EXDEV && errno != ENOTSUP) { return false; }
		if (copyfile(from.c_str(), to.c_str(), nullptr, COPYFILE_DATA | COPYFILE_EXCL | COPYFILE_NOFOLLOW) != 0) { return false; }
	}
	std::vector<char> names(size_t(std::max<ssize_t>(0, listxattr(to.c_str(), nullptr, 0, XATTR_NOFOLLOW))));
	const ssize_t size = listxattr(to.c_str(), names.data(), names.size(), XATTR_NOFOLLOW);
	for (ssize_t at = 0; at < size; at += ssize_t(std::strlen(&names[size_t(at)])) + 1) { removexattr(to.c_str(), &names[size_t(at)], XATTR_NOFOLLOW); }
	return chmod(to.c_str(), runs ? 0755 : 0644) == 0;
}

bool moveFolder(const std::string& from, const std::string& to)
{
	if (renamex_np(from.c_str(), to.c_str(), RENAME_EXCL) == 0) { return true; }
	if (errno != EXDEV) { logLine("cannot move %s to %s: %s", from.c_str(), to.c_str(), std::strerror(errno)); return false; }
	if (copyfile(from.c_str(), to.c_str(), nullptr, COPYFILE_ALL | COPYFILE_RECURSIVE | COPYFILE_NOFOLLOW | COPYFILE_EXCL) != 0)
	{
		logLine("cannot copy %s to %s: %s", from.c_str(), to.c_str(), std::strerror(errno));
		removeAll(to);
		return false;
	}
	removeAll(from);
	return true;
}

bool swapFolders(const std::string& a, const std::string& b)
{
	if (renamex_np(a.c_str(), b.c_str(), RENAME_SWAP) == 0) { return true; }
	logLine("cannot exchange %s and %s: %s", a.c_str(), b.c_str(), std::strerror(errno));
	return false;
}

bool sameDisk(const std::string& a, const std::string& b)
{
	struct stat x = {}, y = {};
	return stat(a.c_str(), &x) == 0 && stat(b.c_str(), &y) == 0 && x.st_dev == y.st_dev;
}

int64_t freeBytes(const std::string& folder)
{
	// The number Finder shows: macOS makes room by itself up to it. The other one leaves that out and is the fallback.
	NSNumber* room = nil;
	NSURL* place = [NSURL fileURLWithFileSystemRepresentation:folder.c_str() isDirectory:YES relativeToURL:nil];
	if ([place getResourceValue:&room forKey:NSURLVolumeAvailableCapacityForImportantUsageKey error:nil] && room.longLongValue > 0) { return room.longLongValue; }
	struct statfs disk = {};
	return statfs(folder.c_str(), &disk) == 0 ? int64_t(disk.f_bavail) * disk.f_bsize : 0;
}
}
