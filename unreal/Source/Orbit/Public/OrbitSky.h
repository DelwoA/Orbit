#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "OrbitSky.generated.h"

UENUM()
enum class EOrbitWeather : uint8 { Clear, Cloudy, Rain };

/** Sun, moon, sky, clouds, haze, rain and the eye's own adjustment. Real light levels: 100,000 lux at noon. */
UCLASS(NotPlaceable, Transient)
class ORBIT_API AOrbitSky : public AActor
{
	GENERATED_BODY()

public:
	AOrbitSky();
	static AOrbitSky* Get(const UWorld* World);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void SetWeather(EOrbitWeather To, bool bNow = false);
	void SetHour(float NewHour);

	float Hour = 16.2f;                          // the clock in Sri Lanka
	int32 Day = 359;                             // day of the year
	float HoursPerSecond = 24.0f / (48 * 60);    // a day takes 48 minutes
	bool bRunning = true;
	EOrbitWeather Weather = EOrbitWeather::Clear;

	float Wet() const { return Wetness; }        // 0 dry, 1 standing water
	float RainNow() const { return Rain; }
	float Night() const { return Darkness; }     // 0 day, 1 night
	float SunUp() const { return SunHeight; }    // sine of the sun's height
	float FlashNow() const { return Flash; }     // 1 when lightning strikes, 0 in between

private:
	void Apply();

	UPROPERTY() TObjectPtr<class UDirectionalLightComponent> Sun;
	UPROPERTY() TObjectPtr<class UDirectionalLightComponent> Moon;
	UPROPERTY() TObjectPtr<class USkyAtmosphereComponent> Air;
	UPROPERTY() TObjectPtr<class UVolumetricCloudComponent> Clouds;
	UPROPERTY() TObjectPtr<class USkyLightComponent> SkyLight;
	UPROPERTY() TObjectPtr<class UExponentialHeightFogComponent> Haze;
	UPROPERTY() TObjectPtr<class UPostProcessComponent> Eye;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> CloudMaterial;
	UPROPERTY(Transient) TObjectPtr<class UMaterialParameterCollection> Shared;

	float Cover = 0.4f, Storm = 0, Rain = 0, Wetness = 0, Darkness = 0, SunHeight = 0, Flash = 0;
	float LitHour = 16.2f;                       // the hour that the bounced light knows
	float SinceJump = 0;                         // seconds since the hour was set to another part of the day
	float SinceStrike = 100;                     // seconds
	uint32 Strike = 0;                           // differs for each one
};
