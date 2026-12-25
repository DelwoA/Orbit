#include "UiOptions.h"

#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformMisc.h"
#include "Misc/App.h"
#include "OrbitPlayer.h"
#include "Scalability.h"
#include "UiFiles.h"
#include "UiRules.h"
#include "UiTexts.h"

// The sound listens to these: 0 silent, 1 as it was made. OrbitSound reads them by name, so that neither module needs the other.
static TAutoConsoleVariable<float> CVarMaster(TEXT("orbit.Volume.Master"), 0.8f, TEXT("Volume of everything, 0 to 1"));
static TAutoConsoleVariable<float> CVarEffects(TEXT("orbit.Volume.Effects"), 1, TEXT("Steps, doors, blows, 0 to 1"));
static TAutoConsoleVariable<float> CVarVehicles(TEXT("orbit.Volume.Vehicles"), 1, TEXT("Engines, tyres and horns, 0 to 1"));
static TAutoConsoleVariable<float> CVarSurroundings(TEXT("orbit.Volume.Surroundings"), 1, TEXT("Birds, rain, places, 0 to 1"));
static TAutoConsoleVariable<float> CVarMusic(TEXT("orbit.Volume.Music"), 0.7f, TEXT("Music, 0 to 1"));
static TAutoConsoleVariable<float> CVarVoices(TEXT("orbit.Volume.Voices"), 1, TEXT("Voices, 0 to 1"));

// How much there is on the street in each preset; DefaultScalability.ini sets them. The options multiply this and write orbit.Traffic, orbit.Parked and orbit.People.
static TAutoConsoleVariable<int32> CVarFullTraffic(TEXT("orbit.FullTraffic"), 60, TEXT("Driving vehicles of this graphics preset"), ECVF_Scalability);
static TAutoConsoleVariable<int32> CVarFullParked(TEXT("orbit.FullParked"), 35, TEXT("Parked vehicles of this graphics preset"), ECVF_Scalability);
static TAutoConsoleVariable<int32> CVarFullPeople(TEXT("orbit.FullPeople"), 90, TEXT("People of this graphics preset"), ECVF_Scalability);

template <class Visitor> void FUiOptions::Each(Visitor&& Do)
{
	Do(TEXT("master"), Master, 0.0f, 1.0f);
	Do(TEXT("effects"), Effects, 0.0f, 1.0f);
	Do(TEXT("vehicles"), Vehicles, 0.0f, 1.0f);
	Do(TEXT("surroundings"), Surroundings, 0.0f, 1.0f);
	Do(TEXT("music"), Music, 0.0f, 1.0f);
	Do(TEXT("voices"), Voices, 0.0f, 1.0f);
	Do(TEXT("mouse"), MouseSpeed, 0.2f, 3.0f);
	Do(TEXT("stick"), StickSpeed, 0.2f, 3.0f);
	Do(TEXT("field_of_view"), FieldOfView, 60.0f, 100.0f);
	Do(TEXT("text_size"), TextSize, 1.0f, 1.5f);
	Do(TEXT("traffic"), Traffic, 0.0f, 2.0f);
	Do(TEXT("people"), People, 0.0f, 2.0f);
	Do(TEXT("small_map"), SmallMap, 0, 2);
	Do(TEXT("invert"), bInvert, false, true);
	Do(TEXT("vibration"), bVibration, false, true);
	Do(TEXT("camera_life"), bLife, false, true);
	Do(TEXT("motion_blur"), bMotionBlur, false, true);
	Do(TEXT("film_grain"), bFilmGrain, false, true);
	Do(TEXT("custom"), bCustom, false, true);
	Do(TEXT("subtitles"), bSubtitles, false, true);
	Do(TEXT("map_turns"), bMapTurns, false, true);
}

static FString OptionsPath() { return OrbitFiles::Folder() / TEXT("options.json"); }

void FUiOptions::Load()
{
	const TSharedPtr<FJsonObject> O = OrbitFiles::Read(OptionsPath(), [](const FJsonObject&) { return true; });
	bFirst = !O;
	if (!O) { return; }
	// Each value for itself: a wrong one keeps what it was.
	Each([&O](const TCHAR* Key, auto& Value, auto Least, auto Most)
	{
		using V = std::decay_t<decltype(Value)>;
		if constexpr (std::is_same_v<V, bool>) { O->TryGetBoolField(Key, Value); }
		else
		{
			double N = 0;
			if (O->TryGetNumberField(Key, N) && FMath::IsFinite(N)) { Value = V(FMath::Clamp(N, double(Least), double(Most))); }
		}
	});
	FString Code;
	if (O->TryGetStringField(TEXT("language"), Code) && (Code == TEXT("en") || Code == TEXT("si") || Code == TEXT("ta"))) { Language = Code; }
}

void FUiOptions::Save() const
{
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	const_cast<FUiOptions*>(this)->Each([&O](const TCHAR* Key, auto& Value, auto, auto)
	{
		if constexpr (std::is_same_v<std::decay_t<decltype(Value)>, bool>) { O->SetBoolField(Key, Value); }
		else { O->SetNumberField(Key, Value); }
	});
	O->SetStringField(TEXT("language"), Language);
	OrbitFiles::Write(OptionsPath(), O);
	if (UGameUserSettings* G = Graphics()) { G->SaveSettings(); }
}

UGameUserSettings* FUiOptions::Graphics()
{
	return GEngine ? GEngine->GetGameUserSettings() : nullptr;
}

int32 FUiOptions::Preset()
{
	const UGameUserSettings* G = Graphics();
	return G ? G->ScalabilityQuality.GetSingleQualityLevel() : -1;
}

void FUiOptions::SetPreset(int32 To)
{
	if (UGameUserSettings* G = Graphics())
	{
		G->ScalabilityQuality.SetFromSingleQualityLevel(To);
		G->ApplyNonResolutionSettings();
	}
}

int32 FUiOptions::PresetForThisMac()
{
	return orbit::ui::presetFor(TCHAR_TO_UTF8(*FPlatformMisc::GetCPUBrand()), float(FPlatformMemory::GetConstants().TotalPhysical) / (1ull << 30));
}

void FUiOptions::Apply(APlayerController* Player) const
{
	CVarMaster->Set(Master, ECVF_SetByGameSetting);
	CVarEffects->Set(Effects, ECVF_SetByGameSetting);
	CVarVehicles->Set(Vehicles, ECVF_SetByGameSetting);
	CVarSurroundings->Set(Surroundings, ECVF_SetByGameSetting);
	CVarMusic->Set(Music, ECVF_SetByGameSetting);
	CVarVoices->Set(Voices, ECVF_SetByGameSetting);
	FApp::SetVolumeMultiplier(Master);

	IConsoleManager& Console = IConsoleManager::Get();
	const auto Amount = [&Console](const TCHAR* Name, float Of)
	{
		if (IConsoleVariable* V = Console.FindConsoleVariable(Name)) { V->Set(FMath::RoundToInt32(Of), ECVF_SetByGameSetting); }
	};
	Amount(TEXT("orbit.Traffic"), CVarFullTraffic.GetValueOnGameThread() * Traffic);
	Amount(TEXT("orbit.Parked"), CVarFullParked.GetValueOnGameThread() * Traffic);
	Amount(TEXT("orbit.People"), CVarFullPeople.GetValueOnGameThread() * People);
	// Off beats the preset; on leaves it to the preset.
	if (IConsoleVariable* Blur = Console.FindConsoleVariable(TEXT("r.MotionBlurQuality")))
	{
		if (bMotionBlur) { Blur->Unset(ECVF_SetByGameSetting); }
		else { Blur->Set(0, ECVF_SetByGameSetting); }
	}
	if (IConsoleVariable* Grain = Console.FindConsoleVariable(TEXT("r.FilmGrain"))) { Grain->Set(bFilmGrain ? 1 : 0, ECVF_SetByGameSetting); }
	OrbitTexts::SetLanguage(Language);

	if (Player) { Player->bForceFeedbackEnabled = bVibration; }
	if (AOrbitPlayer* Body = Player ? Cast<AOrbitPlayer>(Player->GetPawn()) : nullptr)
	{
		FOrbitViewSettings& View = Body->View.Settings;
		View.MouseSpeed = MouseSpeed;
		View.StickSpeed = StickSpeed;
		View.bInvert = bInvert;
		View.FieldOfView = FieldOfView;
		View.bLife = bLife;
	}
}
