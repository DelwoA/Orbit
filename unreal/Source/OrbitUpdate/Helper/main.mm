// The helper that updates Orbit. It is in the app as Contents/Helpers/OrbitUpdater, and the game starts it:
//
//   OrbitUpdater look    <Orbit.app> <folder> [--again]
//   OrbitUpdater get     <Orbit.app> <folder> [--again]
//   OrbitUpdater install <Orbit.app> <folder>
//
// <folder> is where it keeps its files, first of all "status": see OrbitCore/Update.h. For a rehearsal, --from <address> takes the releases from a
// server that has the list as <address>/releases.json and the files under <address>/v<version>/. The rule for the signature stays the same.
#include "MacFacts.h"
#include "Files.h"
#include "Updater.h"

#import <Foundation/Foundation.h>

#include <climits>
#include <copyfile.h>
#include <cstdio>
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace orbit::update;

/**
 * Goes on as a copy in the folder of the updater, because the app that this program is in is about to be exchanged, and macOS wants to find a
 * program where it was started. Returns only when that is not possible.
 */
static void moveOut(const Job& job, char** words)
{
	char self[PATH_MAX] = {}, real[PATH_MAX] = {};
	uint32_t size = sizeof(self);
	const std::string copy = job.folder + "/OrbitUpdater";
	if (_NSGetExecutablePath(self, &size) != 0 || !realpath(self, real) || !makeFolder(job.folder)) { return; }
	char there[PATH_MAX] = {};
	if (realpath(copy.c_str(), there) && std::string_view(there) == real) { return; }    // this is the copy
	removeAll(copy);
	if (!copyFile(real, copy, true)) { return; }
	execv(copy.c_str(), words);
	logLine("cannot go on as a copy");
}

int main(int count, char** words)
{
	@autoreleasepool
	{
		umask(022);
		Job job;
		std::string what;
		for (int i = 1; i < count; ++i)
		{
			const std::string word = words[i];
			if (word == "--again") { job.again = true; }
			else if (word == "--from" && i + 1 < count)
			{
				const std::string from = words[++i];
				job.source = {from + "/releases.json", from + "/"};
			}
			else if (what.empty()) { what = word; }
			else if (job.app.empty()) { job.app = word; }
			else if (job.folder.empty()) { job.folder = word; }
			else { return Usage; }
		}
		if (!job.app.starts_with('/') || !job.app.ends_with(".app") || !job.folder.starts_with('/')) { std::fprintf(stderr, "OrbitUpdater look|get|install <Orbit.app> <folder>\n"); return Usage; }
		job.rule = OurRule;
		job.game = getppid();

		// From here on everything is told in the log. It keeps the last runs, not all of them.
		const std::string log = job.folder + "/log.txt";
		if (makeFolder(job.folder))
		{
			const int file = open(log.c_str(), O_WRONLY | O_CREAT | O_APPEND | (fileSize(log) > 200'000 ? O_TRUNC : 0), 0600);
			if (file >= 0) { dup2(file, STDERR_FILENO); close(file); }
		}
		setvbuf(stderr, nullptr, _IOLBF, 0);
		logLine("---- %s", what.c_str());

		if (what == "look") { return look(job); }
		if (what == "get") { return get(job); }
		if (what == "install") { moveOut(job, words); return install(job); }
		return Usage;
	}
}
