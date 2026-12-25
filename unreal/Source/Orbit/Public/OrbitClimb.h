#pragma once

#include "CoreMinimal.h"
#include "OrbitCore/Climb.h"

class ACharacter;
class UOrbitClips;
struct FOrbitBodyAsk;

/** The climbing rules of OrbitCore in the world of Unreal: what they feel are line traces, and hands and feet go where they say. */
class FOrbitClimb
{
public:
	/** Looks for something to get over or up, in this direction. `Square`: how directly it has to be in front, up to 1. */
	bool Start(const ACharacter& Who, const FVector& Toward, float Square, bool bWalls);
	/** From the edge of a roof down to hanging from it. */
	bool Lower(const ACharacter& Who, const FVector& Toward);
	/** Moves the body. False when it is over: then Speed() is what the body leaves with. */
	bool Step(float DeltaSeconds, ACharacter& Who, const FVector2D& Stick, bool bLeap);
	/** The movement that belongs to it. */
	void Show(float DeltaSeconds, const UOrbitClips& Clips, FOrbitBodyAsk& Ask);

	void Drop() { Rules.drop(); }
	bool Going() const { return Rules.going(); }
	orbit::ClimbWay Way() const { return Rules.way(); }
	FVector Speed() const;
	float Yaw() const;                           // the body faces this way, degrees

private:
	orbit::Solids Feel(const ACharacter& Who) const;
	struct FHand { FVector At = FVector::ZeroVector, From = FVector::ZeroVector; float Moves = -1; bool bOn = false; };

	orbit::Climb Rules;
	orbit::ClimbWay Shown = orbit::ClimbWay::None;
	FHand Hands[2];
	float Along = 0;                             // seconds into the movement for walls
};
