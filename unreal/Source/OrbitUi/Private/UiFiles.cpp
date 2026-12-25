#include "UiFiles.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "OrbitLog.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

FString OrbitFiles::Folder()
{
	FString Own;
	if (FParse::Value(FCommandLine::Get(), TEXT("-saves="), Own)) { return FPaths::ConvertRelativePathToFull(Own); }
	return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Orbit")));
}

static FString Before(const FString& Path) { return Path + TEXT(".before"); }

static TSharedPtr<FJsonObject> Parse(const FString& Path)
{
	FString Text;
	TSharedPtr<FJsonObject> Data;
	// Nothing we write is near a megabyte.
	const int64 Size = IFileManager::Get().FileSize(*Path);
	if (Size <= 0 || Size > (1 << 20) || !FFileHelper::LoadFileToString(Text, *Path)) { return nullptr; }
	return FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Data) ? Data : nullptr;
}

bool OrbitFiles::Write(const FString& Path, const TSharedRef<FJsonObject>& Data)
{
	IFileManager& Files = IFileManager::Get();
	FString Text;
	FJsonSerializer::Serialize(Data, TJsonWriterFactory<>::Create(&Text));
	const FString New = Path + TEXT(".new");
	Files.MakeDirectory(*FPaths::GetPath(Path), true);
	if (!FFileHelper::SaveStringToFile(Text, *New, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) || !Parse(New))
	{
		UE_LOG(LogOrbit, Error, TEXT("Cannot write %s"), *New);
		return false;
	}
	if (Parse(Path)) { Files.Move(*Before(Path), *Path, true, true); }
	if (Files.Move(*Path, *New, true, true)) { return true; }
	UE_LOG(LogOrbit, Error, TEXT("Cannot replace %s"), *Path);
	return false;
}

TSharedPtr<FJsonObject> OrbitFiles::Read(const FString& Path, TFunctionRef<EVerdict(const FJsonObject&)> Judge)
{
	for (const FString& One : {Path, Before(Path)})
	{
		if (!FPaths::FileExists(One)) { continue; }
		const TSharedPtr<FJsonObject> Data = Parse(One);
		const EVerdict Verdict = Data ? Judge(*Data) : EVerdict::Damaged;
		if (Verdict == EVerdict::Good) { return Data; }
		if (Verdict == EVerdict::Newer)
		{
			UE_LOG(LogOrbit, Warning, TEXT("%s is from a newer version of Orbit and is left alone"), *One);
			return nullptr;
		}
		UE_LOG(LogOrbit, Warning, TEXT("%s is damaged and is not used"), *One);
	}
	return nullptr;
}

bool OrbitFiles::Exists(const FString& Path) { return FPaths::FileExists(Path) || FPaths::FileExists(Before(Path)); }

void OrbitFiles::Remove(const FString& Path)
{
	IFileManager::Get().Delete(*Path, false, true, true);
	IFileManager::Get().Delete(*Before(Path), false, true, true);
}
