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
#include "UiRules.h"

namespace
{
const TCHAR* const Space = TEXT("Orbit");
TMap<FString, FString> Spoken;                   // the English of texts that the code looks up by a made key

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
			if (const FString Key = Rows[i][0]; Key.StartsWith(TEXT("kind_")) || Key.StartsWith(TEXT("vehicle_"))) { Spoken.Add(Rows[i][0], Rows[i][1]); }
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
			const bool bLast = c == Cultures.Num() - 1;
			if (At < 0 && !bLast) { continue; }
			// English is written down too: Unreal keeps the text of the language before where the new one has none.
			for (const FLine& L : Lines) { Localized.AddEntry(Space, L.Key, L.English, At < 0 || L.Other[At].IsEmpty() ? L.English : L.Other[At], c); }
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

FText OrbitTexts::Of(const FString& Key, const FString& Other)
{
	const FString* English = Spoken.Find(Key);
	const FTextConstDisplayStringPtr Found = English ? FTextLocalizationManager::Get().FindDisplayString(Space, Key, English) : nullptr;
	return FText::FromString(Found ? *Found : English ? *English : Other);
}

FText OrbitTexts::Clock(float Hour)
{
	const int32 Minutes = int32(FMath::Fmod(Hour + 24, 24.0f) * 60), H = Minutes / 60;
	const FText Time = FText::FromString(FString::Printf(TEXT("%d:%02d"), (H + 11) % 12 + 1, Minutes % 60));
	return FText::Format(H < 12 ? TXT("time_am", "{0} am") : TXT("time_pm", "{0} pm"), Time);
}

FText OrbitTexts::Distance(float Metres)
{
	const orbit::ui::Said S = orbit::ui::said(Metres);
	FNumberFormattingOptions One;
	One.SetMinimumFractionalDigits(S.kilometres && S.number < 10 ? 1 : 0).SetMaximumFractionalDigits(S.kilometres && S.number < 10 ? 1 : 0);
	return FText::Format(S.kilometres ? TXT("far_km", "{0} km") : TXT("far_m", "{0} m"), FText::AsNumber(S.number, &One));
}
