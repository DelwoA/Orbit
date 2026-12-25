#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "OrbitMake.generated.h"

class UMaterialInterface;
class UStaticMesh;

/** What the Python scripts in unreal/Scripts/content cannot do themselves. */
UCLASS()
class ORBITEDITOR_API UOrbitMake : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Puts the land into the open level: one landscape, `Across` by `Down` squares of 256 m, from heights that pipeline/unreal/land.py wrote. */
	UFUNCTION(BlueprintCallable, Category = "Orbit")
	static bool MakeLand(const FString& HeightFile, int32 Across, int32 Down, FVector2D CornerMetres, UMaterialInterface* Material);

	/**
	 * Makes a mesh from a .glb file of the pipeline, in metres with y up. `Asset` is the path in the game, such as /Game/Kit/Wall. Each material
	 * of the file gets the one of the same name from `Materials`; what has none there is left out. `Node` picks one node of the file with all below it, and its own place becomes
	 * the middle of the mesh; empty takes the whole file; `bAlone` leaves out what is below the node. Gives null, and says why in the log, when something does not fit.
	 */
	UFUNCTION(BlueprintCallable, Category = "Orbit")
	static UStaticMesh* MakeMesh(const FString& File, const FString& Asset, const TMap<FString, UMaterialInterface*>& Materials, const FString& Node, bool bNanite, bool bAlone = false);
};
