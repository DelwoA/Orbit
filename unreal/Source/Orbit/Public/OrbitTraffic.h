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

	/** The people on foot as the crowd has them now: the next step of the traffic sees them. */
	void SeeWalkers(std::span<const orbit::RoadUser> Users) { Walkers = TArray<orbit::RoadUser>(Users.data(), int32(Users.size())); }
	/** The vehicle that shows this car, or null while there is none. */
	AOrbitVehicle* VehicleOf(uint32 Car) const { const TObjectPtr<AOrbitVehicle>* Found = Shown.Find(Car); return Found ? Found->Get() : nullptr; }
	/** What the rules know about this vehicle, or null when it is not theirs. Valid until the next step. */
	const orbit::TrafficCar* CarOf(const AOrbitVehicle* Vehicle) const;
	/** Vehicles that physics moves: left behind, hit, or driven by the player. */
	TConstArrayView<TObjectPtr<AOrbitVehicle>> LooseVehicles() const { return Loose; }

	/** The player or the physics takes a vehicle from the traffic. Does nothing when it is not part of it. */
	void Release(AOrbitVehicle* Vehicle);
	/** The vehicle of a game that is being loaded: it stays although the player only arrives with the next frame. */
	void Expect(AOrbitVehicle* Vehicle);
	/** After a jump to another place. */
	void Clear();
	/** Puts a parked vehicle there, for a test. Gives its number in the rules, or 0 when there is no room. `NoseYaw` is in degrees. */
	uint32 Park(orbit::vehicle::Kind Kind, const FVector& Ground, float NoseYaw, uint8 People = 1, uint32 Look = 5);
	/** Somebody wants to get in: the driver waits. */
	void Hold(const AOrbitVehicle* Vehicle);

private:
	void Look();
	void Loosen(float DeltaSeconds);
	void Show(const orbit::TrafficCar& Car, float DeltaSeconds);
	AOrbitVehicle* Take(const orbit::TrafficCar& Car);
	void Put(AOrbitVehicle* Vehicle);

	orbit::RoadNet Roads;
	TUniquePtr<orbit::Traffic> Rules;
	orbit::Scene Now;
	TArray<orbit::RoadUser> Free, Walkers;
	TSet<FIntPoint> Squares;                     // whose fronts and gates the rules know
	TSet<FIntPoint> RoadsRead;                   // whose surfaces, pavements and zebra crossings the network knows; it never forgets them
	TWeakObjectPtr<AOrbitVehicle> Last;          // which the player drove last: it waits for them
	TWeakObjectPtr<AOrbitVehicle> Expected;      // see Expect; until the player has been near it

	UPROPERTY(Transient) TMap<uint32, TObjectPtr<AOrbitVehicle>> Shown;                // by TrafficCar::id
	UPROPERTY(Transient) TArray<TObjectPtr<AOrbitVehicle>> Loose;                      // left behind or hit: physics has them
	struct FSpare { TArray<TWeakObjectPtr<AOrbitVehicle>> Waiting; };
	TMap<uint8, FSpare> Spare;                   // hidden vehicles to use again, by kind
};
