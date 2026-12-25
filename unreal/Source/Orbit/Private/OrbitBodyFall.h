#pragma once

#include "CoreMinimal.h"

class UOrbitBody;
class UOrbitClips;
class USkeletalMeshComponent;
struct FOrbitClip;

/** A body that goes limp and gets up again. */
namespace OrbitBodyFall
{
	inline constexpr float BodyLow = -92.2f;     // of the mesh, from the middle of the capsule

	/** From now on the physics has the body, which goes on with this speed (cm/s). */
	void Drop(USkeletalMeshComponent& Mesh, const FVector& Speed);
	/** Back on the capsule, as before. */
	void Restore(USkeletalMeshComponent& Mesh, USceneComponent& On);

	/** How a body that lies there gets up: with which movement, and where the actor has to be for it. */
	struct FRise { const FOrbitClip* Clip = nullptr; FVector Feet = FVector::ZeroVector; float Yaw = 0; };
	FRise Plan(const USkeletalMeshComponent& Mesh, const UOrbitClips& Clips);
}
