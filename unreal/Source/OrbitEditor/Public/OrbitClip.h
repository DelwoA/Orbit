#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "OrbitClip.generated.h"

class USkeleton;

/** Movements for skeletons, made from files that a script of the pipeline wrote. */
UCLASS()
class ORBITEDITOR_API UOrbitClip : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Makes or fills the AnimSequence at `Asset`. The file holds floats: for each frame and each of `Bones` the place (x, y, z) and the turn (x, y, z, w)
	 * in the space of the bone above, in Unreal's axes and centimetres. Gives null, and says why in the log, when something does not fit.
	 */
	UFUNCTION(BlueprintCallable, Category = "Orbit")
	static UAnimSequence* MakeClip(const FString& File, const FString& Asset, USkeleton* Skeleton, const TArray<FName>& Bones, int32 FramesPerSecond);
};
