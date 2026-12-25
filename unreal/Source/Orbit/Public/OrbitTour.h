#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "OrbitTour.generated.h"

/**
 * Visits a list of places, takes pictures and measures frame times, then quits:
 *   -tour=<file.json> -out=<folder> [-measure=<seconds>]
 * The file holds a list of stops: {"name", "x", "z" (metres on the map), "up" (metres over the ground, 1.7 if left out), "yaw" (degrees, 0 is east,
 * 90 is south), "pitch", "fov", "hour", "day", "weather" (clear, cloudy, rain), "settle" (the least seconds before the picture), "clock" (true: the time goes on, so the sun moves), "run" (console commands, with | between them)}.
 * Everything keeps the last value it was given. Timings go to <out>/timings.json.
 */
UCLASS(NotPlaceable, Transient)
class ORBIT_API AOrbitTour : public AActor
{
	GENERATED_BODY()

public:
	AOrbitTour();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	FString File;

private:
	enum class EStep : uint8 { Go, Load, Settle, Measure, Picture, Wait, End };
	void Go();
	void Report();

	TArray<TSharedPtr<class FJsonValue>> Stops;
	TArray<TSharedPtr<class FJsonValue>> Results;
	FString Out;
	int32 At = 0, Drawn = 0;                     // the stop, and the frames since it was loaded
	static constexpr int32 LeastFrames = 90;     // what Lumen, TSR and the clouds need after a jump
	static constexpr double LongestWait = 45;    // seconds more for textures, which may not all fit into their memory
	EStep Step = EStep::Go;
	double Since = 0, SettleSeconds = 3, MeasureSeconds = 0;
	float Hour = 16.2f;
	bool bClock = false;
	TArray<float> Frames, Gpu, Game, Render;
	FString Picture;
};
