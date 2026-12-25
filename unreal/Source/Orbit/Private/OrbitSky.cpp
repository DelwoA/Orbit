#include "OrbitSky.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Containers/Ticker.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "OrbitCore/Sun.h"
#include "OrbitLog.h"
#include "OrbitMap.h"

static TAutoConsoleVariable<float> CVarClouds(TEXT("orbit.Clouds"), -10, TEXT("How much of the sky is clouds, for trying; -10 leaves it to the weather"));
static TAutoConsoleVariable<float> CVarFlash(TEXT("orbit.Flash"), -1, TEXT("Keeps lightning this bright, for trying; -1 leaves it to the weather"));

/** For the cloud material: at -0.5 there are none, at 0 half of the sky is covered, from 0.4 on all of it. */
static float CoverOf(EOrbitWeather Weather) { return Weather == EOrbitWeather::Clear ? -0.18f : Weather == EOrbitWeather::Cloudy ? 0.15f : 0.6f; }

AOrbitSky::AOrbitSky()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(RootComponent);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->bAtmosphereSunLight = true;
	Sun->AtmosphereSunLightIndex = 0;
	Sun->LightSourceAngle = 0.53f;
	Sun->bUseTemperature = false;
	Sun->bCastCloudShadows = true;
	Sun->CloudShadowStrength = 0.85f;
	// Only the map lies under them, not the 150 km round it that Unreal starts with: 94 m for each dot instead of 586, at a tenth of the time.
	Sun->CloudShadowExtent = 12;
	Sun->CloudShadowMapResolutionScale = 0.5f;
	Sun->CloudShadowRaySampleCountScale = 0.5f;
	Sun->DynamicShadowDistanceMovableLight = 30000;
	Sun->bCastVolumetricShadow = true;

	Moon = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Moon"));
	Moon->SetupAttachment(RootComponent);
	Moon->SetMobility(EComponentMobility::Movable);
	Moon->bAtmosphereSunLight = true;
	Moon->AtmosphereSunLightIndex = 1;
	Moon->LightColor = FColor(190, 208, 255);
	Moon->LightSourceAngle = 0.52f;

	Air = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Air"));
	Air->SetupAttachment(RootComponent);
	// The air of the humid coast: more haze than the standard sky.
	Air->MieScatteringScale = 0.008f;
	Air->MieAnisotropy = 0.78f;

	Clouds = CreateDefaultSubobject<UVolumetricCloudComponent>(TEXT("Clouds"));
	Clouds->SetupAttachment(RootComponent);
	Clouds->LayerBottomAltitude = 1.1f;                          // kilometres: low cumulus over the west coast
	Clouds->LayerHeight = 6.0f;
	Clouds->ViewSampleCountScale = 0.6f;
	Clouds->ShadowViewSampleCountScale = 0.6f;

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(RootComponent);
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->bRealTimeCapture = true;
	SkyLight->bLowerHemisphereIsBlack = false;

	Haze = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Haze"));
	Haze->SetupAttachment(RootComponent);
	Haze->SetFogInscatteringColor(FLinearColor::Black);          // the sky gives it its colour
	// Water in the air scatters all colours, so far haze is paler than the blue sky over it. These make it as bright as the sky just above it.
	Haze->SkyAtmosphereAmbientContributionColorScale = FLinearColor(4.2f, 2.9f, 1.85f);
	Haze->SetSecondFogDensity(0);

	Eye = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Eye"));
	Eye->SetupAttachment(RootComponent);
	Eye->bUnbound = true;
	FPostProcessSettings& P = Eye->Settings;
	P.bOverride_AutoExposureMethod = true;
	P.AutoExposureMethod = AEM_Histogram;
	P.bOverride_AutoExposureMinBrightness = P.bOverride_AutoExposureMaxBrightness = true;
	P.AutoExposureMinBrightness = 2.6f;                          // EV100: a street under lamps. Darker places stay dark
	P.AutoExposureMaxBrightness = 15.5f;                         // noon on a pale wall
	P.bOverride_AutoExposureSpeedUp = P.bOverride_AutoExposureSpeedDown = true;
	P.bOverride_AutoExposureBias = true;
	P.bOverride_AutoExposureLowPercent = P.bOverride_AutoExposureHighPercent = true;
	P.AutoExposureLowPercent = 40;
	P.AutoExposureHighPercent = 88;
	// A bright sky keeps its colour over a street in the shade, as it does for an eye.
	P.bOverride_LocalExposureHighlightContrastScale = P.bOverride_LocalExposureShadowContrastScale = true;
	P.LocalExposureHighlightContrastScale = 0.80f;
	P.LocalExposureShadowContrastScale = 1.0f;
	P.bOverride_BloomIntensity = true;
	P.BloomIntensity = 0.35f;
	P.bOverride_VignetteIntensity = true;
	P.VignetteIntensity = 0.25f;
	P.bOverride_MotionBlurAmount = true;
	P.MotionBlurAmount = 0.25f;
	P.bOverride_LumenSceneViewDistance = true;
	P.LumenSceneViewDistance = 30000;
	P.bOverride_LumenMaxTraceDistance = true;
	P.LumenMaxTraceDistance = 20000;
}

AOrbitSky* AOrbitSky::Get(const UWorld* World)
{
	if (!World) { return nullptr; }
	TActorIterator<AOrbitSky> It(World);
	return It ? *It : nullptr;
}

void AOrbitSky::BeginPlay()
{
	Super::BeginPlay();
	Shared = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Land/MPC_Weather.MPC_Weather"));
	if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst")))
	{
		CloudMaterial = UMaterialInstanceDynamic::Create(M, this);
		Clouds->SetMaterial(CloudMaterial);
	}
	else { UE_LOG(LogOrbit, Error, TEXT("The material of the clouds is not in this app")); }
	SetWeather(Weather, true);
	Apply();
}

void AOrbitSky::SetWeather(EOrbitWeather To, bool bNow)
{
	Weather = To;
	if (bNow)
	{
		Cover = CoverOf(To);
		Storm = Rain = Wetness = To == EOrbitWeather::Rain ? 1.0f : 0.0f;
	}
}

/**
 * Unreal works out bounced light, and what the sky gives, a little at a time. After a jump into the night the walls would glow with the light of the
 * day for a minute. The light of the sky has to be new before the walls forget theirs, or they take the old one again.
 */
static void ForgetLight()
{
	static FTSTicker::FDelegateHandle Waiting;
	const auto Set = [](const TCHAR* Name, int32 To)
	{
		if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name)) { Variable->Set(To); }
	};
	Set(TEXT("r.SkyLight.RealTimeReflectionCapture.TimeSlice"), 0);
	Set(TEXT("r.LumenScene.SurfaceCache.Reset"), 1);
	FTSTicker::RemoveTicker(Waiting);
	// Counted in frames, also while the world stands still in a menu.
	Waiting = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Set, Frames = 4](float) mutable
	{
		if (--Frames > 0) { return true; }
		Set(TEXT("r.SkyLight.RealTimeReflectionCapture.TimeSlice"), 1);
		Set(TEXT("r.LumenScene.SurfaceCache.Reset"), 1);
		return false;
	}));
}

void AOrbitSky::SetHour(float NewHour)
{
	Hour = FMath::Fmod(NewHour + 24, 24.0f);
	const float Jump = FMath::Abs(Hour - LitHour);
	if (FMath::Min(Jump, 24 - Jump) > 0.7f)
	{
		LitHour = Hour;
		SinceJump = 0;
		ForgetLight();
	}
	Apply();
}

void AOrbitSky::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	SinceJump += DeltaSeconds;
	if (bRunning)
	{
		Hour += DeltaSeconds * HoursPerSecond;
		if (Hour >= 24)
		{
			Hour -= 24;
			Day = Day % 365 + 1;
		}
		LitHour = Hour;
	}
	const bool bRains = Weather == EOrbitWeather::Rain;
	Cover = FMath::FInterpConstantTo(Cover, CoverOf(Weather), DeltaSeconds, 0.02f);
	Storm = FMath::FInterpConstantTo(Storm, bRains ? 1.0f : 0.0f, DeltaSeconds, 0.05f);
	Rain = bRains ? FMath::Clamp((Storm - 0.5f) * 2, 0.0f, 1.0f) : FMath::FInterpConstantTo(Rain, 0.0f, DeltaSeconds, 0.2f);
	Wetness = FMath::FInterpConstantTo(Wetness, Rain > 0.3f ? 1.0f : 0.0f, DeltaSeconds, Rain > 0.3f ? 0.05f : 0.008f);
	SinceStrike += DeltaSeconds;
	if (Rain > 0.8f && SinceStrike > 4 && FMath::FRand() < DeltaSeconds * 0.03f)
	{
		SinceStrike = 0;
		Strike = uint32(FMath::Rand());
	}
	Flash = CVarFlash.GetValueOnGameThread() >= 0 ? CVarFlash.GetValueOnGameThread() : orbit::lightning(SinceStrike, Strike);
	Apply();
}

static void TurnTo(UDirectionalLightComponent* Light, const orbit::Vec3& Towards)
{
	const FVector Shown = -Light->GetForwardVector(), Now = OrbitMap::DirToUnreal(Towards);
	const auto Core = [](const FVector& D) { return orbit::Vec3{float(D.X), float(D.Z), float(D.Y)}; };
	if (orbit::lightHasTurned(Core(Shown), Core(Now))) { Light->SetWorldRotation((-Now).Rotation()); }
}

void AOrbitSky::Apply()
{
	const orbit::Vec3 ToSun = orbit::sunDirection(Day, Hour);
	const orbit::Vec3 ToMoon = orbit::moonDirection(Day, Hour, 12.5f);
	SunHeight = ToSun.y;
	Darkness = 1 - orbit::smooth(-0.17f, 0.0f, SunHeight);

	// The sky dims the sun on its way through the air. Thick rain clouds take most of the rest.
	const float Through = FMath::Lerp(1.0f, 0.05f, Storm);
	TurnTo(Sun, ToSun);
	// It stays on at night: below the horizon the air lets nothing through, twilight comes from it, and without it the sky light would keep the
	// colours of the evening.
	Sun->SetIntensity(120000 * Through);
	// Unreal does not let the earth stand in its way: the town must not be lit from below, only the air and the clouds.
	const bool bUp = SunHeight > -0.02f;
	Sun->SetCastShadows(bUp);
	Sun->SetLightingChannels(bUp, false, false);
	Sun->SetIndirectLightingIntensity(bUp ? 1.0f : 0.0f);        // bounced light does not look at the channel
	Sun->SetVolumetricScatteringIntensity(bUp ? 1.0f : 0.0f);
	// Sixteen times a real full moon: with less, a screen shows a road without lamps as plain black. Lightning borrows its light: it comes from another side each time, and it has to
	// be far brighter by day to be seen.
	const bool bFlash = Flash > 0.02f;
	if (bFlash) { Moon->SetWorldRotation(FRotator(-35.0f - Strike % 25, Strike % 360, 0)); } else { TurnTo(Moon, ToMoon); }
	Moon->SetIntensity(bFlash ? Flash * FMath::Lerp(20000.0f, 400.0f, Darkness) : FMath::Lerp(4.0f, 0.8f, Storm) * orbit::smooth(0.0f, 0.1f, ToMoon.y) * Darkness);
	Moon->SetVisibility(bFlash || (Darkness > 0.01f && ToMoon.y > 0));

	// Under rain clouds the sky is grey, not white, and the street a little darker than an eye would make it.
	Eye->Settings.LocalExposureHighlightContrastScale = FMath::Lerp(0.80f, 0.55f, Storm);
	Eye->Settings.AutoExposureBias = -0.8f * Storm * (1 - Darkness);
	// After a jump from day to night the eye follows at once. At its usual pace the screen would stay black for eight seconds.
	const float Haste = SinceJump < 1 ? 20 : 1;
	Eye->Settings.AutoExposureSpeedUp = 3.0f * Haste;
	Eye->Settings.AutoExposureSpeedDown = 1.5f * Haste;
	Air->SetSkyLuminanceFactor(FLinearColor(FVector(FMath::Lerp(1.0f, 0.6f, Storm))));
	// The haze over a town shines a little at night from all its lamps.
	Haze->SetFogInscatteringColor(FLinearColor(0.055f, 0.055f, 0.070f) * Darkness);

	const float Morning = orbit::smooth(0.30f, 0.0f, SunHeight) * orbit::smooth(-0.05f, 0.02f, SunHeight);
	Haze->SetFogDensity(FMath::Lerp(0.006f, 0.035f, Storm) + 0.012f * Morning);
	Haze->SetFogHeightFalloff(FMath::Lerp(0.08f, 0.03f, Storm));
	Haze->SetVolumetricFog(true);
	Haze->SetVolumetricFogScatteringDistribution(0.5f);
	Haze->SetVolumetricFogExtinctionScale(1);
	Haze->SetVolumetricFogDistance(12000);

	if (CloudMaterial) { CloudMaterial->SetScalarParameterValue(TEXT("Cloud_GlobalCoverage"), CVarClouds.GetValueOnGameThread() > -10 ? CVarClouds.GetValueOnGameThread() : Cover); }
	if (Shared)
	{
		if (UMaterialParameterCollectionInstance* I = GetWorld()->GetParameterCollectionInstance(Shared))
		{
			I->SetScalarParameterValue(TEXT("Wet"), Wetness);
			I->SetScalarParameterValue(TEXT("Rain"), Rain);
			I->SetScalarParameterValue(TEXT("Night"), Darkness);
			I->SetScalarParameterValue(TEXT("Clock"), float(FMath::Fmod(GetWorld()->GetTimeSeconds(), 60.0)));     // for traffic lights
			I->SetScalarParameterValue(TEXT("Hour"), Hour);                                                         // for boards that are switched off late
			I->SetScalarParameterValue(TEXT("SkyLux"), 16000 * orbit::smooth(-0.12f, 0.5f, SunHeight) * FMath::Lerp(1.0f, 0.35f, Storm));
			I->SetScalarParameterValue(TEXT("Wind"), FMath::Lerp(0.45f, 1.5f, Storm));
		}
	}
}
