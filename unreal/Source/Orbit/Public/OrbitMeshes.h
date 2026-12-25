#pragma once

#include "CoreMinimal.h"

class UMaterialInterface;
class UStaticMesh;

/** Triangles that are made while the game runs, in Unreal's axes and centimetres. */
struct FOrbitSheet
{
	TArray<FVector3f> Points;
	TArray<FVector2f> Uv;                        // for each point, or empty
	TArray<TArray<FVector2f>> MoreUv;            // more places on textures, each with one for every point
	TArray<FVector4f> Colour;                    // for each point, or empty
	TArray<int32> Index;
	bool IsEmpty() const { return Index.IsEmpty(); }
};

namespace OrbitMeshes
{
/** A model of a sheet, without collision and with every normal straight up. The owner has to keep it. */
UStaticMesh* Make(UObject* Owner, const FOrbitSheet& Sheet, UMaterialInterface* Material);
}
