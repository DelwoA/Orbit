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
	/** Walls nobody sees, just inside the edge, so that people and vehicles do not fall off the last square. */
	void AddWalls(const FBox2D& Map);

	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Land;
	UPROPERTY(Transient) TObjectPtr<class UStaticMesh> Mesh;
};
