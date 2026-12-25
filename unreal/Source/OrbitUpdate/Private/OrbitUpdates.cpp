#include "OrbitUpdates.h"

#include "Containers/Ticker.h"
#include "HAL/FileManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "OrbitCore/Update.h"
#include "OrbitHelper.h"

using namespace orbit::update;

DEFINE_LOG_CATEGORY_STATIC(LogOrbitUpdate, Log, All);

#define TXT(Key, English) NSLOCTEXT("Orbit", Key, English)

namespace
{
const TCHAR* const Releases = TEXT("https://github.com/DelwoA/Orbit/releases");
constexpr double UpAfter = 20;                   // seconds of play after which a new version counts as one that works
constexpr int32 UpFrames = 60;
constexpr float LookAt = 0.25f;                  // seconds between two looks at the helper

FString Text(const std::string& From) { return FString(UTF8_TO_TCHAR(From.c_str())); }

/** One plain sentence about what went wrong. {0} is the version, {1} what the reason is about. */
FText Reason(const Status& S)
{
	const FText Version = FText::FromString(Text(S.version)), About = FText::FromString(Text(S.detail));
	const auto Say = [&](const FText& Sentence) { return FText::Format(Sentence, Version, About); };
	switch (S.why)
	{
	case Why::NoAnswer: return TXT("update_why_no_answer", "GitHub does not answer. Is this Mac online?");
	case Why::BadRelease: return Say(TXT("update_why_bad_release", "Version {0} is not complete on GitHub. Try again later."));
	case Why::NotThisChip: return Say(TXT("update_why_not_this_chip", "Version {0} does not run on this Mac, which has an {1}. You have the last version for it."));
	case Why::NotThisSystem: return Say(TXT("update_why_not_this_system", "Version {0} needs macOS {1} or newer."));
	case Why::FromImage: return TXT("update_why_from_image", "Orbit runs from a disk that cannot be changed. Move Orbit to the Applications folder and open it there.");
	case Why::Translocated: return TXT("update_why_translocated", "macOS runs Orbit from a hidden place. Move Orbit to the Applications folder and open it there.");
	case Why::NotAllowed: return Say(TXT("update_why_not_allowed", "Your account may not change the folder {1}. Ask the person who installed Orbit."));
	case Why::OddDisk: return Say(TXT("update_why_odd_disk", "The disk with {1} cannot exchange the app safely. Move Orbit to the Applications folder."));
	case Why::NoRoom: return Say(TXT("update_why_no_room", "There is not enough room on the disk: {1} GB have to be free."));
	case Why::BrokeOff: return TXT("update_why_broke_off", "The download broke off. The part that is here will be kept.");
	case Why::Damaged: return TXT("update_why_damaged", "The download arrived damaged and was deleted. Nothing was changed.");
	case Why::NotOurs: return TXT("update_why_not_ours", "The download is not signed by the makers of Orbit, so it was deleted. Nothing was changed.");
	case Why::WrongVersion: return TXT("update_why_wrong_version", "The download is another version than announced, so it was deleted. Nothing was changed.");
	case Why::StillOpen: return Say(TXT("update_why_still_open", "Orbit did not close in time, so version {0} is not installed yet."));
	case Why::NotReplaced: return TXT("update_why_not_replaced", "macOS did not let the new version take the place of the old one. Nothing was changed.");
	case Why::NotStarted: return Say(TXT("update_why_not_started", "Version {0} did not start on this Mac, so the old version is back."));
	case Why::NotPutBack: return Say(TXT("update_why_not_put_back", "Version {0} did not start on this Mac. The old version could not go back to its place. It is here: {1}"));
	case Why::None: return FText();
	default: return TXT("update_why_stopped", "The update stopped before it was done. Nothing was changed.");
	}
}

class FOrbitUpdates : public IOrbitUpdates
{
public:
	FOrbitUpdates(const FString& InApp, const FString& InFolder) : App(InApp), Folder(InFolder), Program(InApp / TEXT("Contents/Helpers/OrbitUpdater")),
		Front(Read(), TCHAR_TO_UTF8(*OwnVersion()))
	{
		if (!FPaths::FileExists(Program)) { Program.Empty(); }
	}
	/** Looking and downloading end with the game. An installation goes on: that is what the player asked for, and it waits for the end of the game. */
	virtual ~FOrbitUpdates() override { if (Started == Do::Install) { Helper.LetGo(); } }

	virtual EOrbitUpdate State() const override
	{
		if (Program.IsEmpty()) { return EOrbitUpdate::Off; }
		switch (Front.shown())
		{
		case Word::Found: return EOrbitUpdate::Found;
		case Word::Loading:
		case Word::Quit: return EOrbitUpdate::Loading;
		case Word::Ready: return EOrbitUpdate::Ready;
		case Word::Failed: return EOrbitUpdate::Failed;
		default: return EOrbitUpdate::Current;
		}
	}
	virtual FString Version() const override { return Text(Front.status().version); }
	virtual float Percent() const override { return float(Front.status().percent); }
	virtual FText Note() const override
	{
		const Status& S = Front.status();
		return S.why == Why::None ? FText::FromString(Text(S.news)) : Reason(S);
	}
	virtual int32 Megabytes() const override { return int32((Front.status().left + 999'999) / 1'000'000); }
	virtual void Act() override { if (Front.act()) { Helper.Stop(); } }
	virtual bool MayWait() const override { return Front.mayWait(); }
	virtual void Later() override { if (Front.later()) { Helper.Stop(); } }

	void Tick(double Now)
	{
		if (Program.IsEmpty()) { return; }
		int32 Answer = 0;
		if (Helper.HasEnded(Answer)) { Front.ended(Answer, Read(), Now); }
		else if (Helper.IsRunning())
		{
			// Until the helper has written something new, the file is from the one before.
			const std::string Is = File();
			Status S;
			if (Is != Before && read(Is, S)) { Front.says(S); }
			if (Front.hasToQuit() && !bQuitting)
			{
				UE_LOG(LogOrbitUpdate, Display, TEXT("Version %s lies ready, so the game ends now"), *Version());
				bQuitting = true;
				FPlatformMisc::RequestExit(false, TEXT("OrbitUpdate"));
			}
			return;
		}
		if (bQuitting) { return; }

		const Do What = Front.next(Now);
		if (What == Do::Nothing) { return; }
		Started = What;
		TArray<FString> Words{What == Do::Look ? TEXT("look") : What == Do::Get ? TEXT("get") : TEXT("install"), App, Folder};
		if (Front.isAgain() && What != Do::Install) { Words.Add(TEXT("--again")); }
		Before = File();
		if (!Helper.Start(Program, Words, What != Do::Install))
		{
			UE_LOG(LogOrbitUpdate, Warning, TEXT("Cannot start %s"), *Program);
			Front.ended(-1, Status(), Now);
		}
	}

private:
	std::string File() const
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *(Folder / StatusFile), FILEREAD_Silent)) { return {}; }
		return std::string(reinterpret_cast<const char*>(Bytes.GetData()), size_t(Bytes.Num()));
	}
	Status Read() const
	{
		Status S;
		return read(File(), S) ? S : Status();
	}

	FString App, Folder, Program;
	orbit::update::Front Front;
	FOrbitHelper Helper;
	Do Started = Do::Nothing;                    // what the helper was started for the last time
	std::string Before;                          // the status file at that moment
	bool bQuitting = false;
};

TSharedPtr<FOrbitUpdates> Updates;
}

FString IOrbitUpdates::OwnVersion()
{
	FString V;
	GConfig->GetString(TEXT("/Script/EngineSettings.GeneralProjectSettings"), TEXT("ProjectVersion"), V, GGameIni);
	return V;
}

TSharedPtr<IOrbitUpdates> IOrbitUpdates::Get() { return Updates; }

class FOrbitUpdateModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		if (GIsEditor || IsRunningCommandlet()) { return; }
		const FString App = OrbitMac::App();
		if (App.IsEmpty() || OrbitMac::Info(TEXT("CFBundleIdentifier")) != TEXT("io.github.delwoa.orbit")) { return; }    // the editor with -game
		RefuseChip();

		const FString Library = FPaths::Combine(FPlatformProcess::UserHomeDir(), TEXT("Library/Application Support"));
		const FString Folder = Library / TEXT("io.github.delwoa.orbit/Update");
		// The version that came from Godot was put in place by the updater of Godot's version, which waits for the same word in its own folder.
		Waiting = {Folder, Library / TEXT("Godot/app_userdata/Orbit/update")};
		const bool bTour = FCString::Strifind(FCommandLine::Get(), TEXT("-tour=")) != nullptr;
		if (!bTour && !FApp::IsUnattended()) { Updates = MakeShared<FOrbitUpdates>(App, Folder); }

		Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FOrbitUpdateModule::Tick));
		Exit = FCoreDelegates::OnEnginePreExit.AddRaw(this, &FOrbitUpdateModule::End);
	}

	virtual void ShutdownModule() override
	{
		FTSTicker::RemoveTicker(Ticker);
		FCoreDelegates::OnEnginePreExit.Remove(Exit);
		Updates.Reset();
	}

private:
	bool Tick(float)
	{
		const double Now = FPlatformTime::Seconds();
		if (Frames++ == 0) { First = Now; }
		if (Now < Next) { return true; }
		Next = Now + LookAt;
		if (!bUp && Frames > UpFrames && Now - First > UpAfter) { SayWeAreUp(); }
		if (Updates) { Updates->Tick(Now); }
		return true;
	}

	/** Somebody who plays a new version for ten seconds and quits has seen it work as well. A crash does not come here. */
	void End() { if (!bUp && Frames > UpFrames) { SayWeAreUp(); } }

	/** The updater keeps the old version until it reads this, and brings it back when the game ends without it. So it is tried again until it is written. */
	void SayWeAreUp()
	{
		const FString Version = OrbitMac::Info(TEXT("CFBundleShortVersionString"));
		bUp = true;
		for (const FString& In : Waiting)
		{
			if (!IFileManager::Get().DirectoryExists(*In)) { continue; }
			bUp &= FFileHelper::SaveStringToFile(Version, *(In / StartedFile), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		}
	}

	/** Without this, a Mac with an M1 would show a message about shader models, or nothing at all. */
	static void RefuseChip()
	{
		const FString Chip = OrbitMac::Chip();
		for (const FString& Model : OrbitMac::InfoList(TEXT("OrbitNotOn")))
		{
			if (!isChip(TCHAR_TO_UTF8(*Chip), TCHAR_TO_UTF8(*Model))) { continue; }
			const FText Words = FText::Format(TXT("chip_text", "This version of Orbit needs a Mac with an M2 chip or newer, and this Mac has an {0}. An older version of Orbit runs here: it is on the page with all versions."), FText::FromString(Chip));
			if (OrbitMac::Ask(TXT("chip_title", "Orbit does not run on this Mac"), Words, TXT("chip_page", "Show All Versions"), TXT("chip_quit", "Quit")))
			{
				FPlatformProcess::LaunchURL(Releases, nullptr, nullptr);
			}
			FPlatformMisc::RequestExit(true, TEXT("OrbitUpdate"));
		}
	}

	TArray<FString> Waiting;                     // folders where an updater may wait for this version
	FTSTicker::FDelegateHandle Ticker;
	FDelegateHandle Exit;
	double First = 0, Next = 0;
	int32 Frames = 0;
	bool bUp = false;
};

IMPLEMENT_MODULE(FOrbitUpdateModule, OrbitUpdate)
