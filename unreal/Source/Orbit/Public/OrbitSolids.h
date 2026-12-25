#pragma once

#include "Components/PrimitiveComponent.h"
#include "CoreMinimal.h"
#include "OrbitCore/Parts.h"

#include "OrbitSolids.generated.h"

class UBodySetup;

/** Boxes to bump into, many in one body and never drawn. One body for a piece of 64 m keeps both the making and the searching short. */
UCLASS(NotPlaceable, Transient)
class ORBIT_API UOrbitSolids : public UPrimitiveComponent
{
	GENERATED_BODY()

public:
	UOrbitSolids(const FObjectInitializer& Init);

	/** Before it is registered. Places are metres from the corner of the square. */
	void Take(TConstArrayView<orbit::Solid> Solids);

	virtual UBodySetup* GetBodySetup() override { return Body; }
	virtual FBoxSphereBounds CalcBounds(const FTransform& ToWorld) const override;

private:
	UPROPERTY(Transient) TObjectPtr<UBodySetup> Body;
	FBox Around{ForceInit};
};
