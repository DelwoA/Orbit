#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "OrbitCore/Moves.h"
#include "Subsystems/WorldSubsystem.h"

#include "OrbitFight.generated.h"

class UOrbitBody;
class UOrbitClips;
class USkeletalMeshComponent;
struct FOrbitPersonLook;

/** A blow that arrives. */
struct FOrbitBlow
{
	orbit::Blow Kind = orbit::Blow::Jab;
	FVector Way = FVector::ForwardVector;        // the way it goes, over the ground, length 1
	FVector At = FVector::ZeroVector;            // where the fist or the foot is
	AActor* From = nullptr;
	const orbit::BlowFacts& Facts() const { return orbit::facts(Kind); }        // harm 8 to 24, push in m/s, high: to the head
};

/** Somebody who can be hit. */
struct FOrbitFoe
{
	uint32 Id = 0;                               // what the owner calls them; one owner can stand for a whole crowd
	FVector At = FVector::ZeroVector;            // the ground between the feet
	float Size = 1;                              // of the body: 1 is 1.80 m
};

/**
 * Whoever has people that can be fought implements this and joins UOrbitFights. The player finds them there, strikes, runs into them and is told
 * what became of it. To strike the player: AOrbitPlayer::TakeBlow.
 */
class IOrbitFighter
{
public:
	virtual ~IOrbitFighter() = default;
	/** Adds everybody who stands within `Reach` of a place. Not those who lie on the ground. */
	virtual void Foes(const FVector& Around, float Reach, TArray<FOrbitFoe>& Out) const = 0;
	/** The blow has reached this person: show it, and say what it did. */
	virtual orbit::Struck TakeBlow(uint32 Id, const FOrbitBlow& Blow) = 0;
	/** The player ran into them, at this speed in cm/s. Over about 500 it should throw them over. */
	virtual void Bump(uint32 Id, const FVector& Speed) {}
};

/** Everybody who can be fought in this world. */
UCLASS()
class ORBIT_API UOrbitFights : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UOrbitFights* Get(const UObject* World);
	/** `As` lives as long as `Owner`. */
	void Join(UObject* Owner, IOrbitFighter* As) { Members.Add({Owner, As}); }
	void Leave(const UObject* Owner) { Members.RemoveAll([Owner](const FMember& M) { return !M.Owner.IsValid() || M.Owner == Owner; }); }

	struct FFound { FOrbitFoe Foe; IOrbitFighter* As = nullptr; UObject* Owner = nullptr; };
	/** The one who is nearest and most in front. */
	bool Nearest(const FVector& From, const FVector& Ahead, float Reach, FFound& Out, const UObject* Not = nullptr) const;
	void Around(const FVector& From, float Reach, TArray<FFound>& Out, const UObject* Not = nullptr) const;

private:
	struct FMember { TWeakObjectPtr<UObject> Owner; IOrbitFighter* As; };
	TArray<FMember> Members;
};

/** The arms and the chest give way to a blow through the physics for a moment, on top of the movement. */
struct FOrbitJolt
{
	void Begin(USkeletalMeshComponent& Mesh, FName Bone, const FVector& Impulse);
	void Step(USkeletalMeshComponent& Mesh, float DeltaSeconds);
	void End(USkeletalMeshComponent& Mesh);
	float Left = 0;
};

/** One person who can fight, on the same body and rules as the player: a partner for tests, and the driver who was pulled out of a vehicle. */
UCLASS(NotPlaceable, Transient)
class ORBIT_API AOrbitFightBody : public ACharacter, public IOrbitFighter
{
	GENERATED_BODY()

public:
	AOrbitFightBody();
	enum class ETemper : uint8 { Stands, Fights, Flees };
	ETemper Temper = ETemper::Fights;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	virtual void Foes(const FVector& Around, float Reach, TArray<FOrbitFoe>& Out) const override;
	virtual orbit::Struck TakeBlow(uint32 Id, const FOrbitBlow& Blow) override;
	virtual void Bump(uint32 Id, const FVector& Speed) override;

	void Fall(const FVector& Speed);
	bool IsDown() const { return bDown; }
	/** These clothes, and the body that goes with them if there is one in /Game/Player/Bodies. */
	void Wear(const FOrbitPersonLook& Look);
	/** Somebody else moves it, for example out of a vehicle. */
	void Hold(bool bOn);
	UOrbitBody* GetBody() const { return Body; }
	orbit::Fight Fight;

private:
	void Think(float DeltaSeconds, bool bLands);
	void Turn(const FVector& Way, float DeltaSeconds);
	/** How to walk to the roadside; zero when they are not on a road, or when it has no side with room. */
	FVector ToVerge() const;
	UPROPERTY() TObjectPtr<UOrbitBody> Body;
	const UOrbitClips* Clips = nullptr;
	FOrbitJolt Jolt;
	FVector Pushed = FVector::ZeroVector;
	float DownFor = 0, RestFor = 0, RisesFor = 0, Next = 1.5f;
	bool bDown = false, bHeld = false;
};
