#include "MacFacts.h"
#include "Files.h"

#import <AppKit/AppKit.h>
#import <Security/Security.h>

#include <cerrno>
#include <climits>
#include <cstring>
#include <libproc.h>
#include <sys/attr.h>
#include <sys/mount.h>
#include <sys/sysctl.h>
#include <unistd.h>

namespace orbit::update
{
const char* const OurRule = "identifier \"io.github.delwoa.orbit\" and anchor apple generic"
	" and certificate 1[field.1.2.840.113635.100.6.2.6] exists and certificate leaf[field.1.2.840.113635.100.6.1.13] exists"
	" and certificate leaf[subject.OU] = \"FMS4W53T57\" and notarized";

bool meets(const std::string& app, const std::string& rule)
{
	NSURL* place = [NSURL fileURLWithFileSystemRepresentation:app.c_str() isDirectory:YES relativeToURL:nil];
	SecStaticCodeRef code = nullptr;
	SecRequirementRef wanted = nullptr;
	OSStatus answer = SecRequirementCreateWithString((__bridge CFStringRef)@(rule.c_str()), kSecCSDefaultFlags, &wanted);
	if (answer == errSecSuccess) { answer = SecStaticCodeCreateWithPath((__bridge CFURLRef)place, kSecCSDefaultFlags, &code); }
	if (answer == errSecSuccess)
	{
		const SecCSFlags all = kSecCSCheckAllArchitectures | kSecCSCheckNestedCode | kSecCSStrictValidate | kSecCSRestrictSymlinks | kSecCSRestrictSidebandData;
		CFErrorRef error = nullptr;
		answer = SecStaticCodeCheckValidityWithErrors(code, all, wanted, &error);
		if (error) { logLine("%s", [(__bridge NSError*)error description].UTF8String); CFRelease(error); }
	}
	if (answer != errSecSuccess) { logLine("%s does not meet the rule: %d", app.c_str(), int(answer)); }
	if (code) { CFRelease(code); }
	if (wanted) { CFRelease(wanted); }
	return answer == errSecSuccess;
}

static id infoValue(const std::string& app, const char* key)
{
	const std::string text = readFile(app + "/Contents/Info.plist");
	NSData* data = [NSData dataWithBytes:text.data() length:text.size()];
	id all = [NSPropertyListSerialization propertyListWithData:data options:NSPropertyListImmutable format:nil error:nil];
	return [all isKindOfClass:NSDictionary.class] ? [all objectForKey:@(key)] : nil;
}
static std::string infoText(id value) { return [value isKindOfClass:NSString.class] ? std::string([value UTF8String]) : std::string(); }
std::string appInfo(const std::string& app, const char* key) { return infoText(infoValue(app, key)); }
std::vector<std::string> appInfoList(const std::string& app, const char* key)
{
	std::vector<std::string> out;
	id value = infoValue(app, key);
	if ([value isKindOfClass:NSArray.class]) { for (id one in value) { out.push_back(infoText(one)); } }
	return out;
}

static std::string systemText(const char* name)
{
	char text[256] = {};
	size_t size = sizeof(text) - 1;
	return sysctlbyname(name, text, &size, nullptr, 0) == 0 ? std::string(text) : std::string();
}
std::string thisChip() { return systemText("machdep.cpu.brand_string"); }
std::string thisSystem() { return systemText("kern.osproductversion"); }

static bool diskCanSwap(const std::string& path)
{
	struct statfs disk = {};
	if (statfs(path.c_str(), &disk) != 0) { return false; }
	struct attrlist wanted = {};
	wanted.bitmapcount = ATTR_BIT_MAP_COUNT;
	wanted.volattr = ATTR_VOL_INFO | ATTR_VOL_CAPABILITIES;
	struct __attribute__((packed)) { u_int32_t size; vol_capabilities_attr_t can; } got = {};
	if (getattrlist(disk.f_mntonname, &wanted, &got, sizeof(got), 0) != 0) { return false; }
	return (got.can.capabilities[VOL_CAPABILITIES_INTERFACES] & got.can.valid[VOL_CAPABILITIES_INTERFACES] & VOL_CAP_INT_RENAME_SWAP) != 0;
}

Place placeOf(const std::string& app)
{
	Place p;
	p.app = app;
	const std::string folder = above(app);
	struct statfs disk = {};
	p.diskIsReadOnly = statfs(app.c_str(), &disk) != 0 || (disk.f_flags & MNT_RDONLY) != 0;
	p.mayChange = access(app.c_str(), W_OK) == 0 && access(folder.c_str(), W_OK) == 0 && sameDisk(app, folder);
	p.canSwap = diskCanSwap(folder);
	return p;
}

bool isRunning(const std::string& app)
{
	char real[PATH_MAX] = {};
	if (!realpath(app.c_str(), real)) { return false; }            // there is no app, so nobody runs it
	const std::string programs = std::string(real) + "/Contents/MacOS/";
	std::vector<pid_t> all(size_t(std::max(0, proc_listpids(PROC_ALL_PIDS, 0, nullptr, 0))) / sizeof(pid_t) + 256);    // some may start meanwhile
	const int bytes = proc_listpids(PROC_ALL_PIDS, 0, all.data(), int(all.size() * sizeof(pid_t)));
	if (bytes <= 0) { return true; }
	for (size_t i = 0; i < size_t(bytes) / sizeof(pid_t); ++i)
	{
		char path[PROC_PIDPATHINFO_MAXSIZE] = {};
		if (all[i] > 0 && proc_pidpath(all[i], path, sizeof(path)) > 0 && std::string_view(path).starts_with(programs)) { return true; }
	}
	return false;
}

int startApp(const std::string& app)
{
	NSURL* place = [NSURL fileURLWithFileSystemRepresentation:app.c_str() isDirectory:YES relativeToURL:nil];
	NSWorkspaceOpenConfiguration* how = [NSWorkspaceOpenConfiguration configuration];
	how.createsNewApplicationInstance = YES;                      // the one that has just ended can still be on the list of running apps
	how.promptsUserIfNeeded = NO;
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	__block int process = 0;
	NSString* name = @(app.c_str());
	[NSWorkspace.sharedWorkspace openApplicationAtURL:place configuration:how completionHandler:^(NSRunningApplication* started, NSError* error)
	{
		if (started) { process = started.processIdentifier; }
		if (error) { logLine("cannot start %s: %s", name.UTF8String, error.description.UTF8String); }
		dispatch_semaphore_signal(done);
	}];
	// macOS reads the whole app before its first start, which takes a while for gigabytes.
	if (dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 300 * int64_t(NSEC_PER_SEC))) != 0) { logLine("no answer from macOS about the start"); }
	return process;
}

bool isAlive(int process) { return process > 0 && (kill(process, 0) == 0 || errno == EPERM); }
}
