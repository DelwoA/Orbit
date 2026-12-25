// Plays Orbit in the tests of the updater. What it does is in its Resources: "does" and "folder".
#import <AppKit/AppKit.h>
#include <libgen.h>
#include <mach-o/dyld.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void text(const char* name, char* into, size_t size)
{
	char self[PATH_MAX], path[PATH_MAX + 64];
	uint32_t length = sizeof(self);
	_NSGetExecutablePath(self, &length);
	snprintf(path, sizeof(path), "%s/../Resources/%s", dirname(self), name);
	FILE* f = fopen(path, "r");
	into[0] = 0;
	if (f) { into[fread(into, 1, size - 1, f)] = 0; fclose(f); }
}

int main(void)
{
	char does[64], folder[PATH_MAX], version[64], path[PATH_MAX + 64];
	text("does", does, sizeof(does));
	text("folder", folder, sizeof(folder));
	text("version", version, sizeof(version));
	snprintf(path, sizeof(path), "%s/runs", folder);
	FILE* f = fopen(path, "a");                                  // which versions were started, for the tests
	if (f) { fprintf(f, "%s\n", version); fclose(f); }
	// macOS counts an app as started when it has reported itself, and waits half a minute for one that never does.
	[NSApplication sharedApplication];
	[NSApp finishLaunching];
	if (!strcmp(does, "keep app") || !strcmp(does, "keep folder"))    // crashes, and before that takes away the right to move the app, or anything beside it
	{
		char self[PATH_MAX];
		uint32_t length = sizeof(self);
		_NSGetExecutablePath(self, &length);
		for (int up = !strcmp(does, "keep app") ? 3 : 4; up > 0; --up) { *strrchr(self, '/') = 0; }
		chmod(self, 0555);
		_exit(1);
	}
	if (!strcmp(does, "crash")) { usleep(300 * 1000); _exit(1); }
	if (!strcmp(does, "slow")) { sleep(2); }
	snprintf(path, sizeof(path), "%s/started", folder);
	f = fopen(path, "w");
	if (f) { fputs(version, f); fclose(f); }
	[NSTimer scheduledTimerWithTimeInterval:40 repeats:NO block:^(NSTimer* timer) { (void)timer; exit(0); }];
	[NSApp run];
	return 0;
}
