#include "OrbitSky.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "OrbitCore/Sun.h"
#include "OrbitMap.h"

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

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(RootComponent);
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->bRealTimeCapture = true;
	SkyLight->bLowerHemisphereIsBlack = false;

	Haze = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Haze"));
	Haze->SetupAttachment(RootComponent);
	Haze->SetFogInscatteringColor(FLinearColor::Black);          // the sky gives it its colour
	Haze->SetSecondFogDensity(0);

	Eye = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Eye"));
	Eye->SetupAttachment(RootComponent);
	Eye->bUnbound = true;
	FPostProcessSettings& P = Eye->Settings;
	P.bOverride_AutoExposureMethod = true;
	P.AutoExposureMethod = AEM_Histogram;
	P.bOverride_AutoExposureMinBrightness = P.bOverride_AutoExposureMaxBrightness = true;
	P.AutoExposureMinBrightness = -1.0f;                         // EV100: a street with few lamps
	P.AutoExposureMaxBrightness = 15.5f;                         // noon on a pale wall
	P.bOverride_AutoExposureSpeedUp = P.bOverride_AutoExposureSpeedDown = true;
	P.AutoExposureSpeedUp = 3.0f;
	P.AutoExposureSpeedDown = 1.5f;
	P.bOverride_AutoExposureLowPercent = P.bOverride_AutoExposureHighPercent = true;
	P.AutoExposureLowPercent = 40;
	P.AutoExposureHighPercent = 88;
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
	SetWeather(Weather, true);
	Apply();
}

void AOrbitSky::SetWeather(EOrbitWeather To, bool bNow)
{
	Weather = To;
	if (bNow)
	{
		Cover = To == EOrbitWeather::Clear ? 0.4f : To == EOrbitWeather::Cloudy ? 0.65f : 1;
		Storm = Rain = Wetness = To == EOrbitWeather::Rain ? 1.0f : 0.0f;
	}
}

void AOrbitSky::SetHour(float NewHour)
{
	Hour = FMath::Fmod(NewHour + 24, 24.0f);
	Apply();
}

void AOrbitSky::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bRunning)
	{
		Hour += DeltaSeconds * HoursPerSecond;
		if (Hour >= 24)
		{
			Hour -= 24;
			Day = Day % 365 + 1;
		}
	}
	const bool bRains = Weather == EOrbitWeather::Rain;
	Cover = FMath::FInterpConstantTo(Cover, Weather == EOrbitWeather::Clear ? 0.4f : bRains ? 1.0f : 0.65f, DeltaSeconds, 0.02f);
	Storm = FMath::FInterpConstantTo(Storm, bRains ? 1.0f : 0.0f, DeltaSeconds, 0.05f);
	Rain = bRains ? FMath::Clamp((Storm - 0.5f) * 2, 0.0f, 1.0f) : FMath::FInterpConstantTo(Rain, 0.0f, DeltaSeconds, 0.2f);
	Wetness = FMath::FInterpConstantTo(Wetness, Rain > 0.3f ? 1.0f : 0.0f, DeltaSeconds, Rain > 0.3f ? 0.05f : 0.008f);
	Flash = FMath::FInterpConstantTo(Flash, 0.0f, DeltaSeconds, 4.0f);
	if (Rain > 0.8f && FMath::FRand() < DeltaSeconds * 0.03f) { Flash = 1; }
	Apply();
}

void AOrbitSky::Apply()
{
	const orbit::Vec3 ToSun = orbit::sunDirection(Day, Hour);
	const orbit::Vec3 ToMoon = orbit::moonDirection(Day, Hour, 12.5f);
	SunHeight = ToSun.y;
	Darkness = 1 - orbit::smooth(-0.17f, 0.0f, SunHeight);

	// The sky dims the sun on its way through the air. Thick rain clouds take most of the rest.
	const float Through = FMath::Lerp(1.0f, 0.05f, Storm);
	Sun->SetWorldRotation((-OrbitMap::DirToUnreal(ToSun)).Rotation());
	Sun->SetIntensity(120000 * Through * orbit::smooth(-0.06f, 0.0f, SunHeight));
	Sun->SetVisibility(SunHeight > -0.06f);
	Moon->SetWorldRotation((-OrbitMap::DirToUnreal(ToMoon)).Rotation());
	// Ten times a real full moon, or a screen shows nothing at all.
	Moon->SetIntensity((2.5f * FMath::Lerp(1.0f, 0.1f, Storm) * orbit::smooth(0.0f, 0.1f, ToMoon.y) + Flash * 400) * Darkness);
	Moon->SetVisibility(Darkness > 0.01f && (ToMoon.y > 0 || Flash > 0));

	const float Morning = orbit::smooth(0.30f, 0.0f, SunHeight) * orbit::smooth(-0.05f, 0.02f, SunHeight);
	Haze->SetFogDensity(FMath::Lerp(0.006f, 0.035f, Storm) + 0.012f * Morning);
	Haze->SetFogHeightFalloff(FMath::Lerp(0.08f, 0.03f, Storm));
	Haze->SetVolumetricFog(true);
	Haze->SetVolumetricFogScatteringDistribution(0.5f);
	Haze->SetVolumetricFogExtinctionScale(1);
	Haze->SetVolumetricFogDistance(12000);

	if (CloudMaterial) { CloudMaterial->SetScalarParameterValue(TEXT("Cloud_GlobalCoverage"), Cover); }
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
