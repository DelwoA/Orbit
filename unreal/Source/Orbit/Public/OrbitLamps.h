#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "OrbitLamps.generated.h"

class USpotLightComponent;

/** The street lamps that really give light at night: the nearest ones to the camera, from a fixed pool. The others only glow. */
UCLASS(NotPlaceable, Transient)
class ORBIT_API AOrbitLamps : public AActor
{
	GENERATED_BODY()

public:
	AOrbitLamps();
	virtual void Tick(float DeltaSeconds) override;

private:
	void Choose(const FVector& Eye, int32 Count);

	struct FSlot
	{
		FVector At = FVector::ZeroVector;        // the lamp it stands for
		uint8 Kind = 0;
		float Lumen = 0;                         // when fully on
		float Share = 0;                         // fades in and out, so that no lamp jumps on
		bool bWanted = false;
	};
	UPROPERTY(Transient) TArray<TObjectPtr<USpotLightComponent>> Lights;
	TArray<FSlot> Slots;
	float Until = 0;                             // seconds to the next choice
};
