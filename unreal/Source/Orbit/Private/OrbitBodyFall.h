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

	/** What a vehicle does to somebody on foot: from which side it comes, how fast (m/s), and what the body goes on with if it falls (cm/s). */
	struct FStrike
	{
		FVector Out = FVector::ZeroVector, Throw = FVector::ZeroVector;
		float Hits = 0;
		bool Topples() const { return Hits >= 2.6f; }                                      // slower than that it only pushes aside
	};
	/** The first vehicle that runs into a body with its middle here, which moves with this speed (cm/s). */
	bool RunOver(const UWorld& World, const FVector& Here, const FVector& Speed, FStrike& Out);
}
