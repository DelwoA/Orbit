#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "OrbitBeyond.generated.h"

/** The land round the map, out to the horizon: only trees, roofs and the sea seen from afar. Nobody can go there. */
UCLASS(NotPlaceable, Transient)
class ORBIT_API AOrbitBeyond : public AActor
{
	GENERATED_BODY()

public:
	AOrbitBeyond();
	virtual void BeginPlay() override;

private:
	/** Walls nobody sees, a strip inside the edge: see OrbitMap::Strip. */
	void AddWalls(const FBox2D& Open);
	/** A belt of trees along the outside of the edge. It hides where the streets and gardens end. */
	void AddTrees(class AOrbitWorld& World, const FBox2D& Map);

	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Land;
	UPROPERTY(Transient) TObjectPtr<class UStaticMesh> Mesh;
};
