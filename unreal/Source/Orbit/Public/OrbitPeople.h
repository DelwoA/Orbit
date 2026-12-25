#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OrbitCore/Crowd.h"
#include "OrbitCore/Hours.h"
#include "OrbitFight.h"
#include "OrbitPersonLook.h"

#include "OrbitPeople.generated.h"

class AOrbitTraffic;
class AOrbitVehicle;
class UOrbitPersonAnim;
class USkeletalMesh;
struct FOrbitSquareData;
class USkeletalMeshComponent;
class UStaticMeshComponent;

/**
 * Everybody on the street. OrbitCore/Crowd.h decides who is where and what they do; this gives them bodies, sits people in the vehicles of the
 * traffic, and lets those fall who are hit. How they look is in OrbitPersonLook, how they move in OrbitPersonAnim.
 */
UCLASS(NotPlaceable, Transient)
class ORBIT_API AOrbitPeople : public AActor, public IOrbitFighter
{
	GENERATED_BODY()

public:
	AOrbitPeople();
	static AOrbitPeople* Get(const UWorld* World);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	/** The rules: who is there, and what can be told to them. Null until the roads are loaded. */
	orbit::Crowd* Rules() const { return Crowd.Get(); }
	/** A crash, a shot: everybody round it is frightened. `Reach` in metres. */
	void Alarm(const FVector& At, float Reach);
	/** The one who stands nearest in front of somebody, to talk to them; 0 when there is nobody. Reach in cm. */
	uint32 InFront(const FVector& From, const FVector& Ahead, float Reach) const;
	/** What waits some frames: a command that asks where the camera is, given together with a jump, would get the old place. */
	void Soon(TFunction<void()> Do) { Later.Emplace(3, MoveTemp(Do)); }
	/** After a jump to another place. */
	void Clear();
	/** To look at them: puts a row of different people in front of the camera, who do one thing. Console: orbit.PeopleRow <metres> <how many> <act> <seed>. */
	void Row(float Metres, int32 Count, orbit::Act Act, uint32 Seed);
	/** To try it out: throws over whoever stands nearest in front of the camera, at this speed in m/s. Console: orbit.PeopleKnock <m/s> <how many>. */
	void Knock(float Speed, int32 Count);
	/** Puts people whom the rules know in front of the camera. Console: orbit.PeopleAdd <metres> <how many>. */
	void Add(float Metres, int32 Count);
	/** How many people sit in this vehicle. */
	int32 Aboard(const AOrbitVehicle* Vehicle) const;
	/** What the bodies, their pictures and their movements take. Console: orbit.PeopleMemory. */
	void Memory() const;

	virtual void Foes(const FVector& Around, float Reach, TArray<FOrbitFoe>& Out) const override;
	virtual orbit::Struck TakeBlow(uint32 Id, const FOrbitBlow& Blow) override;
	virtual void Bump(uint32 Id, const FVector& Speed) override;

	/** One body with what it carries; used again when somebody has gone. */
	struct FBody
	{
		TObjectPtr<USkeletalMeshComponent> Mesh = nullptr;
		TObjectPtr<UOrbitPersonAnim> Anim = nullptr;
		TArray<TObjectPtr<UStaticMeshComponent>> Things;
		FOrbitPersonLook Look;
		TArray<FOrbitPersonThing, TInlineAllocator<4>> Holds;
		orbit::Act Act = orbit::Act::Stand;
		FVector At = FVector::ZeroVector;        // where it is shown
		float Yaw = 0;
		float FloorZ = 0, FloorAt = -1;          // the ground as last measured, and when
		FVector FloorNormal = FVector::UpVector;
		bool bOpen = false, bFar = false;
		bool bDown = false;                      // physics has it
		float DownFor = 0, StillFor = 0;
		bool bFaceDown = false;
		FVector2D RiseTo = FVector2D::ZeroVector;                  // from the hips to where they stand when they are up
		uint32 Seed = 0;
	};

private:
	void Squares();
	void Hits(float DeltaSeconds);
	void Show(const orbit::CrowdPerson& P, float DeltaSeconds);
	void Drivers(float DeltaSeconds);
	/** A body from the pool. When none is left of that kind, one is ordered and comes in one of the next frames; until then null. */
	TUniquePtr<FBody> TakeBody(const FOrbitPersonLook& Look, uint32 Seed);
	TUniquePtr<FBody> MakeBody(USkeletalMesh* Model);
	/** Makes at most one body in a frame: first what is ordered, then one of each kind to have at hand. */
	void FillPool();
	void PutBody(TUniquePtr<FBody> Body);
	UStaticMeshComponent* NewThing(USkeletalMeshComponent* On);
	void SetThings(FBody& Body, TConstArrayView<FOrbitPersonThing> Holds);
	void PlaceThings(FBody& Body, float Distance);
	void Floor(FBody& Body, const FVector& At, float Distance);
	/** What is under somebody whom the rules have here: a pavement, a step, the landing of a shop. In cm. False: they are inside a wall, where there is no floor, and it gives the land. */
	bool Under(const FVector& Rule, float& Z, FVector& Normal) const;
	/** Looks whether anybody stands sunk in something or hangs in the air, and writes it down. Console: orbit.PeopleFeet 1. */
	void CheckFeet();
	void Fall(uint32 Id, FBody& Body, const FVector& Speed);
	void Lying(uint32 Id, FBody& Body, float DeltaSeconds);
	void StandUp(FBody& Body);
	FVector Eye() const;

	/** An animal on the street. The rules move it as they move people. */
	struct FBeast
	{
		orbit::PersonKind Kind = orbit::PersonKind::Dog;
		TObjectPtr<USkeletalMeshComponent> Mesh = nullptr;                                   // dogs and cattle
		TObjectPtr<UStaticMeshComponent> Parts[3] = {};                                       // birds: the body, the left wing, the right one
		FVector At = FVector::ZeroVector;
		float Yaw = 0, Phase = 0, Clock = 0, Climb = 0;
		double LastZ = 0;
		uint32 Look = 0;
		float FloorZ = 0;                                                                    // as in FBody
		double FloorAt = -1;
		bool bFlies = false;
	};
	void ShowBeast(const orbit::CrowdPerson& P, float DeltaSeconds);
	void DropBeasts(const TSet<uint32>& Here);
	void Cats(const FOrbitSquareData& Square);
	UStaticMeshComponent* NewStill();
	TMap<uint32, TUniquePtr<FBeast>> Beasts;
	TArray<TUniquePtr<FBeast>> SpareBeasts;
	TMap<FIntPoint, TObjectPtr<UStaticMeshComponent>> CatsOf;

	TUniquePtr<orbit::Crowd> Crowd;
	TMap<uint32, TUniquePtr<FBody>> Bodies;      // by CrowdPerson::id
	struct FRiders
	{
		TArray<TUniquePtr<FBody>> Bodies;
		TWeakObjectPtr<AOrbitVehicle> In;
		uint8 People = 0;
		bool bHit = false;                       // the physics has the vehicle, and not because of the player's hand on the door
		float StillFor = 0;
	};
	bool StaySeated(FRiders& Riders, float DeltaSeconds);
	uint32 GetOut(TUniquePtr<FBody> Body, const FVector& At, orbit::Temper Temper);
	TMap<uint32, FRiders> Riders;                // by TrafficCar::id
	TArray<TUniquePtr<FBody>> Spare;
	TArray<USkeletalMesh*> Orders;
	int32 ThingsMade = 0;                        // how many of OrbitPersonLook::Things were drawn once
	int32 Fresh = 0;                             // the last ones of Spare, still visible so that everything for drawing them is made

	/** Somebody who belongs into a shop, of FOrbitSquareData::Inside. The rules do not know them. */
	struct FShopSpot { FIntPoint Square; orbit::ShopHours Hours; orbit::CrowdPerson Who; bool bKeeper = false, bSits = false, bNear = false, bHere = false; };
	TArray<FShopSpot> ShopSpots;
	void KnowShops(const FOrbitSquareData& Square);
	void ShowShops(TSet<uint32>& Here, float DeltaSeconds);

	TArray<TPair<int32, TFunction<void()>>> Later;
	TSet<FIntPoint> Known;                       // squares whose doors the rules know
	UPROPERTY(Transient) TObjectPtr<AOrbitTraffic> Traffic;
	UPROPERTY(Transient) TArray<TObjectPtr<UActorComponent>> Own;                  // keeps the components alive
	TArray<orbit::CrowdPerson> Posed;            // of Row
	double Now = 0;
	/** Making a body can take milliseconds the first time, so a frame makes no more once this much time went into it. */
	bool MayMake() const { return MadeFor < 0.0015; }
	struct FMaking
	{
		explicit FMaking(AOrbitPeople& In) : Of(In), Began(FPlatformTime::Seconds()) {}
		~FMaking() { Of.MadeFor += FPlatformTime::Seconds() - Began; }
		AOrbitPeople& Of;
		double Began;
	};
	double MadeFor = 0;                          // seconds, in this frame
	int32 Made = 0;                              // bodies, since the last line in the log
	double FeetAt = 0;                           // when CheckFeet looked
};
