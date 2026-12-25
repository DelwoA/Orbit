#pragma once

#include "CoreMinimal.h"
#include "OrbitCore/Parts.h"
#include "OrbitMap.h"

struct FOrbitBatch;
struct FOrbitPartKey;
struct FOrbitSquareData;

/** From the parts of OrbitCore to instances of Unreal models. */
namespace OrbitParts
{
	/** Meshes that are no part of a set by themselves, numbered after the last name of the street. */
	inline constexpr uint16 Line = 0xFFFF;                       // a thin rod of 1 m along x with a radius of 1 m, for wires

	/** How a part is turned: about its own x axis first, then about the vertical one. */
	FORCEINLINE FQuat Turn(float Yaw, float Pitch) { return FQuat(FVector::UpVector, Yaw) * FQuat(FVector::ForwardVector, -Pitch); }

	FORCEINLINE FTransform Place(const orbit::Part& P)
	{
		return FTransform(Turn(P.yaw, P.pitch), OrbitMap::ToUnreal(P.at), FVector(P.size.x, P.size.z, P.size.y));
	}

	void Add(TMap<FOrbitPartKey, FOrbitBatch>& To, const orbit::Part& P);
	/** Adds all parts and solids to a square. For worker threads. */
	void Add(FOrbitSquareData& To, const orbit::Placed& From);

	/** The names of a set, in the order of its numbers. Empty for the signs, which have pages. */
	TConstArrayView<const char*> Names(orbit::PartSet Set);
	const TCHAR* Folder(orbit::PartSet Set);
}
