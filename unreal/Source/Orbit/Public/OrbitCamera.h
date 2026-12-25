#pragma once

#include "CoreMinimal.h"

struct FMinimalViewInfo;

/** What the options menu can change. */
struct FOrbitViewSettings
{
	float MouseSpeed = 1;
	float StickSpeed = 1;
	bool bInvert = false;
	float FieldOfView = 75;                      // degrees, across the screen
	bool bLife = true;                           // the small movements when running, and the shakes
};

enum class EOrbitShot : uint8 { Shoulder, Far, Eyes, Count };

/** The camera behind, or in the eyes of, the player. It never has a wall between itself and the body. */
class ORBIT_API FOrbitCamera
{
public:
	/** What there is to look at in this frame. */
	struct FScene
	{
		const AActor* Self = nullptr;
		const AActor* Vehicle = nullptr;         // rides in it, or gets in or out
		FVector Head = FVector::ZeroVector;      // the point the camera looks past, on foot about at the eyes
		FVector Face = FVector::ZeroVector;      // between the eyes
		FRotator Look = FRotator::ZeroRotator;
		float Speed = 0;                         // over the ground, centimetres per second
		float Back = 0;                          // how far behind, for the vehicle or the climbing; 0: as the player set it
		bool bGlide = false;                     // the body moves in steps or in jerks: follow softly
		bool bGlance = false;                    // look down at the dials
	};

	void Place(float DeltaSeconds, const UWorld& World, const FScene& Scene, FMinimalViewInfo& Out);
	/** A blow, a crash, a hard landing: 0 to 1. */
	void Shake(float Strength) { Shaking = FMath::Max(Shaking, FMath::Min(Strength, 1.0f)); }
	/** The body was put somewhere else. */
	void Cut() { bCut = true; }
	void Closer(float By) { Zoom = FMath::Clamp(Zoom - By, 160.0f, 900.0f); }
	/** How close the camera is to the body: under about 45 cm the body should not be drawn. */
	float Distance() const { return Far; }

	EOrbitShot Shot = EOrbitShot::Shoulder;
	FOrbitViewSettings Settings;

private:
	float Zoom = 300, Behind = 300, Aside = 38;
	float Share = 1, Free = 0;                   // how much of its way back it has with walls there, and seconds since the last one
	float Far = 300, Shaking = 0, Clock = 0, Fast = 0, Fov = 75;
	FVector Head = FVector::ZeroVector, Lag = FVector::ZeroVector;
	const AActor* Was = nullptr;
	TWeakObjectPtr<const AActor> Left;           // the last vehicle, and seconds since
	float LeftFor = 0;
	bool bCut = true;
};
