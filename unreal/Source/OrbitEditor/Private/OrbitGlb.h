#pragma once

#include "CoreMinimal.h"

/** One material's triangles from a .glb file, in Unreal's axes and centimetres. */
struct FOrbitGlbSection
{
	FString Material;
	TArray<FVector3f> Points, Normals;
	TArray<FVector2f> Uv, Uv1;                   // the second set is empty when the file has none
	TArray<FVector4f> Colours;                   // as written in the file: 0.5 stands for "unchanged"
	TArray<int32> Index;
};

namespace OrbitGlb
{
	/** Reads the triangles of a file, or of one node of it, with or without what is below it. False, with the reason, when the file cannot be used. */
	bool Read(const FString& File, const FString& Node, bool bBelow, TArray<FOrbitGlbSection>& Out, FString& Why);
}
