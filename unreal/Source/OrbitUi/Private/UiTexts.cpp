#include "UiTexts.h"

#include "Internationalization/Culture.h"
#include "Internationalization/ILocalizedTextSource.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/TextLocalizationManager.h"
#include "Internationalization/TextLocalizationResource.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "OrbitLog.h"
#include "OrbitMap.h"
#include "Serialization/Csv/CsvParser.h"

namespace
{
const TCHAR* const Space = TEXT("Orbit");
TMap<FName, FString> Kinds;                      // the English words for kinds of places

/** The table Content/World/ui/texts.csv: key, english, sinhala, tamil. */
class FOrbitTextSource : public ILocalizedTextSource
{
public:
	struct FLine { FString Key, English, Other[2]; };
	TArray<FLine> Lines;

	bool Load()
	{
		const FString Path = FPaths::Combine(OrbitMap::Folder(), TEXT("ui/texts.csv"));
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Path))
		{
			UE_LOG(LogOrbit, Warning, TEXT("No %s, so the menus are in English"), *Path);
			return false;
		}
		const FCsvParser Table(MoveTemp(Text));
		const FCsvParser::FRows& Rows = Table.GetRows();
		for (int32 i = 1; i < Rows.Num(); ++i)
		{
			if (Rows[i].Num() < 4) { continue; }
			Lines.Add({Rows[i][0], Rows[i][1], {Rows[i][2], Rows[i][3]}});
			if (FString Word = Rows[i][0]; Word.RemoveFromStart(TEXT("kind_"))) { Kinds.Add(*Word, Rows[i][1]); }
		}
		return true;
	}

	/** Which column a culture such as si-LK is in, or -1. */
	static int32 Column(const FString& Culture)
	{
		return Culture.StartsWith(TEXT("si")) ? 0 : Culture.StartsWith(TEXT("ta")) ? 1 : -1;
	}

	virtual bool GetNativeCultureName(const ELocalizedTextSourceCategory Category, FString& Out) override
	{
		if (Category != ELocalizedTextSourceCategory::Game) { return false; }
		Out = TEXT("en");
		return true;
	}

	virtual void GetLocalizedCultureNames(const ELocalizationLoadFlags Flags, TSet<FString>& Out) override
	{
		if (ShouldLoadGame(Flags)) { Out.Append({TEXT("en"), TEXT("si"), TEXT("ta")}); }
	}

	virtual void LoadLocalizedResources(const ELocalizationLoadFlags Flags, TArrayView<const FString> Cultures, FTextLocalizationResource& Native, FTextLocalizationResource& Localized) override
	{
		if (!ShouldLoadGame(Flags)) { return; }
		for (int32 c = 0; c < Cultures.Num(); ++c)
		{
			const int32 At = Column(Cultures[c]);
			if (At < 0) { continue; }
			for (const FLine& L : Lines)
			{
				if (!L.Other[At].IsEmpty()) { Localized.AddEntry(Space, L.Key, L.English, L.Other[At], c); }
			}
			return;
		}
	}
};
}

void OrbitTexts::Register()
{
	const TSharedRef<FOrbitTextSource> Source = MakeShared<FOrbitTextSource>();
	if (Source->Load()) { FTextLocalizationManager::Get().RegisterTextSource(Source); }
}

void OrbitTexts::SetLanguage(const FString& Code)
{
	FString To = Code;
	if (To.IsEmpty())
	{
		const FString Own = FPlatformMisc::GetDefaultLanguage();
		To = FOrbitTextSource::Column(Own) == 0 ? TEXT("si") : FOrbitTextSource::Column(Own) == 1 ? TEXT("ta") : TEXT("en");
	}
	if (Language() != To && !FInternationalization::Get().SetCurrentLanguageAndLocale(To)) { UE_LOG(LogOrbit, Warning, TEXT("This build does not know the language %s"), *To); }
}

FString OrbitTexts::Language()
{
	return FInternationalization::Get().GetCurrentLanguage()->GetTwoLetterISOLanguageName();
}

FText OrbitTexts::Kind(FName Word)
{
	const FString* English = Kinds.Find(Word);
	const FTextConstDisplayStringPtr Found = FTextLocalizationManager::Get().FindDisplayString(Space, TEXT("kind_") + Word.ToString(), English);
	return FText::FromString(Found ? *Found : English ? *English : Word.ToString());
}
