#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OrbitSquare.h"
#include "Tasks/Task.h"

#include "OrbitGrass.generated.h"

class UInstancedStaticMeshComponent;

/** Grass and small weeds round the camera, in tiles of 32 m that come and go. Trees and shrubs belong to the squares, see AOrbitSquare. */
UCLASS(NotPlaceable, Transient)
class ORBIT_API AOrbitGrass : public AActor
{
	GENERATED_BODY()

public:
	AOrbitGrass();

	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	/** A model and whether its tufts are drawn only near the eye: one component for each. */
	struct FKey
	{
		uint16 Part = 0;
		bool bClose = false;
		bool operator==(const FKey&) const = default;
		friend uint32 GetTypeHash(const FKey& K) { return uint32(K.Part) << 1 | uint32(K.bClose); }
	};
	using FMade = TMap<FKey, FOrbitBatch>;
	struct FTile
	{
		UE::Tasks::TTask<TSharedRef<FMade, ESPMode::ThreadSafe>> Task;
		TArray<TWeakObjectPtr<UInstancedStaticMeshComponent>> Shown;
		bool bShown = false;
	};

	void Show(FIntPoint At, FTile& Tile, class AOrbitWorld& World, float Reach);

	TMap<FIntPoint, FTile> Tiles;                               // by their place, counted in tiles from the origin of the map
	float ShownReach = 0;
};
