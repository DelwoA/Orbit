#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "OrbitRain.generated.h"

/** Falling rain and its splashes round the camera. The graphics card moves them, see Shaders/Rain.ush; here it is found out what keeps them off. */
UCLASS(NotPlaceable, Transient)
class ORBIT_API AOrbitRain : public AActor
{
	GENERATED_BODY()

public:
	AOrbitRain();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	void MakeDrops(class UMaterialInterface* Look);
	void LookUp(const FVector& Eye);

	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Drops;
	UPROPERTY(Transient) TObjectPtr<class UStaticMesh> Mesh;
	UPROPERTY(Transient) TObjectPtr<class UTexture2D> Roofs;
	TArray<float> Heights;                                       // of the first thing under the sky, for each cell round the camera
	TArray<FIntPoint> Known;                                     // which cell of the world each height belongs to
	int32 Next = 0;
};
