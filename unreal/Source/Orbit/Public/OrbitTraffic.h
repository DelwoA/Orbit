#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OrbitCore/Traffic.h"

#include "OrbitTraffic.generated.h"

class AOrbitVehicle;

/** The vehicles of other people. OrbitCore/Traffic.h decides what they do; this shows them, and hands them to the physics when they are hit or taken. */
UCLASS(NotPlaceable, Transient)
class ORBIT_API AOrbitTraffic : public AActor
{
	GENERATED_BODY()

public:
	AOrbitTraffic();
	static AOrbitTraffic* Get(const UWorld* World);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	const orbit::RoadNet& Net() const { return Roads; }
	const orbit::Traffic* Cars() const { return Rules.Get(); }
	/** What the rules need to know about this moment: also for the people on foot. */
	const orbit::Scene& Scene() const { return Now; }
	/** Everybody whom physics or the player moves, as of the last frame. */
	TConstArrayView<orbit::RoadUser> Others() const { return Free; }

	/** The player or the physics takes a vehicle from the traffic. Does nothing when it is not part of it. */
	void Release(AOrbitVehicle* Vehicle);
	/** After a jump to another place. */
	void Clear();
	/** Somebody wants to get in: the driver waits. */
	void Hold(const AOrbitVehicle* Vehicle);

private:
	void Look();
	void Show(const orbit::TrafficCar& Car, float DeltaSeconds);
	AOrbitVehicle* Take(const orbit::TrafficCar& Car);
	void Put(AOrbitVehicle* Vehicle);

	orbit::RoadNet Roads;
	TUniquePtr<orbit::Traffic> Rules;
	orbit::Scene Now;
	TArray<orbit::RoadUser> Free;
	TSet<FIntPoint> Squares;                     // whose fronts and gates the rules know

	UPROPERTY(Transient) TMap<uint32, TObjectPtr<AOrbitVehicle>> Shown;                // by TrafficCar::id
	UPROPERTY(Transient) TArray<TObjectPtr<AOrbitVehicle>> Loose;                      // left behind or hit: physics has them
	struct FSpare { TArray<TWeakObjectPtr<AOrbitVehicle>> Waiting; };
	TMap<uint8, FSpare> Spare;                   // hidden vehicles to use again, by kind
};
