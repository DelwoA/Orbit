#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OrbitCore/Crowd.h"
#include "OrbitFight.h"
#include "OrbitPersonLook.h"

#include "OrbitPeople.generated.h"

class AOrbitTraffic;
class AOrbitVehicle;
class UOrbitPersonAnim;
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
	/** After a jump to another place. */
	void Clear();
	/** To look at them: puts a row of different people in front of the camera, who do one thing. Console: orbit.PeopleRow <metres> <how many> <act> <seed>. */
	void Row(float Metres, int32 Count, orbit::Act Act, uint32 Seed);
	/** To try it out: throws over whoever stands nearest in front of the camera, at this speed in m/s. Console: orbit.PeopleKnock <m/s> <how many>. */
	void Knock(float Speed, int32 Count);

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
	void Drivers();
	TUniquePtr<FBody> TakeBody(const FOrbitPersonLook& Look, uint32 Seed);
	void PutBody(TUniquePtr<FBody> Body);
	void SetThings(FBody& Body, TConstArrayView<FOrbitPersonThing> Holds);
	void PlaceThings(FBody& Body, float Distance);
	void Floor(FBody& Body, const FVector& At, float Distance);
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
	struct FRiders { TArray<TUniquePtr<FBody>> Bodies; TWeakObjectPtr<AOrbitVehicle> In; uint32 Look = 0; uint8 People = 0; };
	TMap<uint32, FRiders> Riders;                // by TrafficCar::id
	TArray<TUniquePtr<FBody>> Spare;
	TSet<FIntPoint> Known;                       // squares whose doors the rules know
	UPROPERTY(Transient) TObjectPtr<AOrbitTraffic> Traffic;
	UPROPERTY(Transient) TArray<TObjectPtr<UActorComponent>> Own;                  // keeps the components alive
	TArray<orbit::CrowdPerson> Posed;            // of Row
	double Now = 0;
	int32 NewNow = 0;
};
