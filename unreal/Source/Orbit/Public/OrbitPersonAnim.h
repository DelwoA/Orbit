#pragma once

#include "Animation/AnimInstance.h"
#include "CoreMinimal.h"
#include "OrbitCore/Crowd.h"

#include "OrbitPersonAnim.generated.h"

/** What a person on the street shall do in this frame. The body works out the pose from it on another thread. */
struct FOrbitPersonAsk
{
	orbit::Act Act = orbit::Act::Stand;
	bool bWoman = false;
	uint32 Seed = 0;                             // which way of standing, and when they blink
	float ActTime = 0;                           // seconds since the act began
	float Phase = 0;                             // of a double step, left foot down at 0
	float Ahead = 0, Left = 0;                   // cm/s at the size of the model
	float Stride = 0;                            // cm of a double step at the size of the model
	bool bUmbrella = false, bBag = false, bBasket = false;
	bool bFaceDown = false;                      // while they lie and get up
	bool bNear = true;                           // eyes, feet and face as well
	bool bLook = false;
	FVector LookAt = FVector::ZeroVector;        // world
	float Floor = 0, SlopeAhead = 0, SlopeLeft = 0;            // the ground under the feet against the one the body stands on, cm, and rises in cm for each cm
	FName Seat;                                  // in a vehicle: the pose, and where the hips are in the space of the mesh, cm
	FVector Hips = FVector::ZeroVector;
};

/** Moves one of the people. AOrbitPeople fills Ask. */
UCLASS(Transient, NotBlueprintable)
class ORBIT_API UOrbitPersonAnim : public UAnimInstance
{
	GENERATED_BODY()

public:
	FOrbitPersonAsk Ask;
	/** Keeps the pose of the ragdoll, to call before its physics stops. */
	void HoldPose();
	/** Goes on from the pose that was kept; the hips stay where they are in the world. */
	void BlendFromPhysics(float Seconds);
	/** Somebody else moves into this body: nothing is blended. */
	void Restart() { bRestart = true; }

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;

private:
	friend struct FOrbitPersonProxy;
	TArray<FTransform> Shown;                    // by bone of the mesh, in the space of the bone above
	FTransform HeldHips;
	float ShownBlend = 0;
	bool bRestart = true;
};
