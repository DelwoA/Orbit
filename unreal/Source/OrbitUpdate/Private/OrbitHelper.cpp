#include "OrbitHelper.h"

#include <CoreFoundation/CoreFoundation.h>
#include <crt_externs.h>
#include <csignal>
#include <fcntl.h>
#include <pthread/spawn.h>
#include <spawn.h>
#include <sys/sysctl.h>
#include <sys/wait.h>

bool FOrbitHelper::Start(const FString& Program, const TArray<FString>& Words, bool bGently)
{
	check(!IsRunning());
	TArray<TArray<ANSICHAR>> Bytes;
	const auto Add = [&Bytes](const FString& Word)
	{
		const FTCHARToUTF8 Text(*Word);
		TArray<ANSICHAR>& B = Bytes.AddDefaulted_GetRef();
		B.Append(reinterpret_cast<const ANSICHAR*>(Text.Get()), Text.Length());
		B.Add(0);
	};
	Add(Program);
	for (const FString& Word : Words) { Add(Word); }
	TArray<char*> Argv;
	for (TArray<ANSICHAR>& B : Bytes) { Argv.Add(B.GetData()); }
	Argv.Add(nullptr);

	// It gets no files, no signal settings and no terminal of the game.
	posix_spawnattr_t How;
	posix_spawn_file_actions_t Files;
	posix_spawnattr_init(&How);
	posix_spawn_file_actions_init(&Files);
	sigset_t All, None;
	sigfillset(&All);
	sigemptyset(&None);
	posix_spawnattr_setsigdefault(&How, &All);
	posix_spawnattr_setsigmask(&How, &None);
	posix_spawnattr_setflags(&How, POSIX_SPAWN_SETSID | POSIX_SPAWN_CLOEXEC_DEFAULT | POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETSIGMASK);
	if (bGently) { posix_spawnattr_set_qos_class_np(&How, QOS_CLASS_UTILITY); }
	posix_spawn_file_actions_addopen(&Files, 0, "/dev/null", O_RDONLY, 0);
	posix_spawn_file_actions_addopen(&Files, 1, "/dev/null", O_WRONLY, 0);
	posix_spawn_file_actions_addopen(&Files, 2, "/dev/null", O_WRONLY, 0);
	pid_t New = 0;
	const int Error = posix_spawn(&New, Argv[0], &Files, &How, Argv.GetData(), *_NSGetEnviron());
	posix_spawn_file_actions_destroy(&Files);
	posix_spawnattr_destroy(&How);
	Process = Error == 0 ? New : 0;
	return Error == 0;
}

bool FOrbitHelper::HasEnded(int32& Answer)
{
	if (!IsRunning()) { return false; }
	int Status = 0;
	const pid_t Got = waitpid(Process, &Status, WNOHANG);
	if (Got == 0 || (Got < 0 && errno == EINTR)) { return false; }
	Answer = Got == Process && WIFEXITED(Status) ? WEXITSTATUS(Status) : -1;
	Process = 0;
	return true;
}

void FOrbitHelper::Stop()
{
	if (!IsRunning()) { return; }
	kill(Process, SIGKILL);
	int Status = 0;
	while (waitpid(Process, &Status, 0) < 0 && errno == EINTR) {}
	Process = 0;
}

namespace
{
FString From(CFTypeRef Value)
{
	if (!Value || CFGetTypeID(Value) != CFStringGetTypeID()) { return FString(); }
	const CFStringRef Text = static_cast<CFStringRef>(Value);
	TArray<UTF8CHAR> Out;
	Out.SetNumZeroed(int32(CFStringGetMaximumSizeForEncoding(CFStringGetLength(Text), kCFStringEncodingUTF8)) + 1);
	return CFStringGetCString(Text, reinterpret_cast<char*>(Out.GetData()), Out.Num(), kCFStringEncodingUTF8) ? FString(Out.GetData()) : FString();
}

/** A text of macOS that is let go at the end. */
struct FMacText
{
	explicit FMacText(const FString& Text) : Is(CFStringCreateWithCString(nullptr, reinterpret_cast<const char*>(FTCHARToUTF8(*Text).Get()), kCFStringEncodingUTF8)) {}
	~FMacText() { if (Is) { CFRelease(Is); } }
	FMacText(const FMacText&) = delete;
	CFStringRef Is;
};

CFTypeRef Entry(const TCHAR* Key) { return CFBundleGetValueForInfoDictionaryKey(CFBundleGetMainBundle(), FMacText(Key).Is); }
}

FString OrbitMac::App()
{
	const CFURLRef Place = CFBundleCopyBundleURL(CFBundleGetMainBundle());
	if (!Place) { return FString(); }
	UInt8 Path[PATH_MAX] = {};
	const bool bGood = CFURLGetFileSystemRepresentation(Place, true, Path, sizeof(Path));
	CFRelease(Place);
	const FString Out = bGood ? FString(reinterpret_cast<const UTF8CHAR*>(Path)) : FString();
	return Out.EndsWith(TEXT(".app")) ? Out : FString();
}

FString OrbitMac::Info(const TCHAR* Key) { return From(Entry(Key)); }

TArray<FString> OrbitMac::InfoList(const TCHAR* Key)
{
	TArray<FString> Out;
	const CFTypeRef Value = Entry(Key);
	if (!Value || CFGetTypeID(Value) != CFArrayGetTypeID()) { return Out; }
	const CFArrayRef List = static_cast<CFArrayRef>(Value);
	for (CFIndex i = 0; i < CFArrayGetCount(List); ++i) { Out.Add(From(CFArrayGetValueAtIndex(List, i))); }
	return Out;
}

FString OrbitMac::Chip()
{
	char Name[128] = {};
	size_t Size = sizeof(Name) - 1;
	return sysctlbyname("machdep.cpu.brand_string", Name, &Size, nullptr, 0) == 0 ? FString(UTF8_TO_TCHAR(Name)) : FString();
}

bool OrbitMac::Ask(const FText& Title, const FText& Text, const FText& First, const FText& Second)
{
	// This window belongs to macOS and not to the game, which has not made its own application yet.
	CFOptionFlags Answer = 0;
	const FMacText T(Title.ToString()), M(Text.ToString()), A(First.ToString()), B(Second.ToString());
	const SInt32 Error = CFUserNotificationDisplayAlert(0, kCFUserNotificationStopAlertLevel, nullptr, nullptr, nullptr, T.Is, M.Is, A.Is, B.Is, nullptr, &Answer);
	return Error == 0 && (Answer & 3) == kCFUserNotificationDefaultResponse;
}
