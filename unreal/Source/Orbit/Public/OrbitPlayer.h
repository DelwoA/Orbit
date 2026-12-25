#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "OrbitCamera.h"
#include "OrbitCore/Moves.h"
#include "OrbitFight.h"

#include "OrbitPlayer.generated.h"

class AOrbitVehicle;
class FOrbitBoarding;
class FOrbitClimb;
class UOrbitBody;
class UOrbitClips;
struct FInputActionValue;
struct FOrbitClip;

/** What the player is busy with. */
enum class EOrbitDoing : uint8
{
	Foot,                                        // stands, walks, runs, jumps, fights
	Act,                                         // a movement that moves the body itself: a roll, a stumble, coming to a halt
	Climb,
	Swim,
	Down,                                        // limp: the physics moves the body
	Rise,                                        // gets up
	Board,                                       // on the way into or out of a vehicle
	Ride
};

/** Things the player does that can be heard. The strength goes from 0 to 1. */
enum class EOrbitNoise : uint8 { Step, Jump, Land, Grab, Stroke, Splash, Whoosh, Punch, Block, Hurt, Door, Thump };
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOrbitOnNoise, EOrbitNoise, const FVector& /*At*/, float /*Strength*/);

/** What the hands ask for: from the keys, the gamepad or a test. */
struct FOrbitHands
{
	FVector2D Stick = FVector2D::ZeroVector;     // x right, y ahead, as the camera looks
	bool bRun = false, bStroll = false, bGuard = false, bJump = false, bHorn = false;
};

/** The person you play: moves, climbs, swims, fights and rides, and the camera that follows. */
UCLASS()
class ORBIT_API AOrbitPlayer : public ACharacter
{
	GENERATED_BODY()

public:
	explicit AOrbitPlayer(const FObjectInitializer& Init);
	explicit AOrbitPlayer(FVTableHelper& Helper);                             // only for Unreal: its own one would need to know FOrbitClimb
	virtual ~AOrbitPlayer() override;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void CalcCamera(float DeltaSeconds, FMinimalViewInfo& Out) override;
	virtual void Landed(const FHitResult& Hit) override;

	// ---- For the rest of the game ----
	EOrbitDoing GetDoing() const { return Doing; }
	/** The vehicle the player sits in. */
	AOrbitVehicle* GetRiding() const { return Riding; }
	/** The vehicle that Use would get into now, for a hint on the screen. */
	AOrbitVehicle* VehicleInReach() const;
	float GetHealth() const { return Fight.health; }                          // 0 to 100
	float GetBreath() const { return Breath.left; }                           // 0 to 1
	/** 1 right after a blow, for a red edge on the screen. */
	float GetHurt() const { return Hurt; }
	/** Where the body is, also while it lies on the ground. */
	FVector HipsAt() const;
	/** Puts the player somewhere else, with the vehicle if there is one. The ground there has to be loaded. */
	void Travel(const FVector& Ground, float Yaw);
	/** A vehicle, a fall or a crash. `Speed` is what the body goes on with, cm/s. */
	void KnockDown(const FVector& Speed, float Harm);
	void HurtBy(float Harm);
	/** Somebody strikes the player, and says so in the moment when the blow lands. */
	orbit::Struck TakeBlow(const FOrbitBlow& Blow);

	FOrbitOnNoise OnNoise;
	/** No strength left: the player wakes up at the clinic a few seconds later. */
	FSimpleMulticastDelegate OnPassedOut;
	FOrbitCamera View;                                                        // its Settings are for the options menu

	// ---- What the keys do; a test may do it too ----
	FOrbitHands Hands;
	void PressJump();
	void PressUse();
	void PressFlip();
	void PressAttack(bool bKick);

	// Centimetres per second, as in the Godot game.
	static constexpr float Walk = 145, Jog = 320, Sprint = 670;

private:
	void OnLook(const FInputActionValue& Value);
	void OnTurn(const FInputActionValue& Value);
	void OnView();
	void OnWeather();
	void OnTime();

	void Moved(float DeltaSeconds, FVector OldLocation, FVector OldVelocity);
	UFUNCTION() void OnMoved(float DeltaSeconds, FVector OldLocation, FVector OldVelocity) { Moved(DeltaSeconds, OldLocation, OldVelocity); }

	FVector StickWay() const;                                                 // over the ground, not longer than 1
	FVector FeetAt() const;
	float WaterOver(const FVector& Place) const;                              // centimetres of water above it
	void OnFoot(float DeltaSeconds);
	void InAir(float DeltaSeconds);
	bool TryClimb(const FVector& Toward, float Square, bool bWalls);
	void Climbs(float DeltaSeconds);
	void StartSwim();
	void Swims(float DeltaSeconds);
	/** Plays a movement that also moves the body. `Scale` is for the way it goes. */
	bool Act(FName Clip, float Blend, float Pace, float Scale, bool bCanStop);
	void Acts(float DeltaSeconds);
	void EndAct();
	void Ground(float Grip, float Fastest);
	void ShowOnFoot(float DeltaSeconds);
	bool HitByVehicle();

	// OrbitBodyFall.cpp
	void Lies(float DeltaSeconds);
	void GetUp();
	void Rises(float DeltaSeconds);
	void EndPhysics();
	void WakeAtClinic();

	// OrbitFight.cpp
	void Throw(orbit::Blow Kind);
	bool SeeFoe();
	bool Fights(float DeltaSeconds);
	void Lands();
	void BumpInto();

	// Vehicles: the rest is in OrbitBoarding.cpp
	friend class FOrbitBoarding;
	/** Walks this way, for the last steps to a door. */
	void Stride(const FVector& Way, float Pace, float DeltaSeconds);
	/** From now on the body moves with the vehicle. */
	void RideAlong(AOrbitVehicle& Vehicle);
	void Boards(float DeltaSeconds);
	void Sits(AOrbitVehicle& Vehicle);
	void GetOut();
	/** Off the vehicle, wherever the body is now. */
	void LetGo();
	/** Stands beside, behind or on the vehicle, where there is room. */
	void StandBeside(const AOrbitVehicle& Vehicle, const FVector& Speed);
	void Drives(float DeltaSeconds);

	const FOrbitClip* Clip(FName Name) const;
	UPROPERTY() TObjectPtr<UOrbitBody> Body;
	UPROPERTY() TObjectPtr<AOrbitVehicle> Riding;
	const UOrbitClips* Clips = nullptr;
	TUniquePtr<FOrbitClimb> Climbing;
	TUniquePtr<FOrbitBoarding> Boarding;
	orbit::Fight Fight;
	orbit::Breath Breath;

	EOrbitDoing Doing = EOrbitDoing::Foot;
	float Hurt = 0;
	float Foothold = 1;                          // how hard the feet can push on this ground
	float Still = 0;                             // seconds of standing about
	float Air = 0, SinceTry = 0;
	bool bJumped = false;
	FVector SpeedWas = FVector::ZeroVector;
	FVector2f Lean = FVector2f::ZeroVector;
	float StepOff = 0;                           // a step that the capsule jumped up or down and the body has still to make
	float Dip = 0, DipSpeed = 0;                 // the knees give way after a landing
	float RanFor = 0;                            // seconds at a run

	const FOrbitClip* Acted = nullptr;
	float ActTime = 0, ActPace = 1, ActScale = 1, ActYaw = 0;
	bool bActStops = false;

	float DownFor = 0, RestFor = 0;
	bool bPassedOut = false;

	UOrbitFights::FFound Foe;                    // who the fists are up against
	TWeakObjectPtr<UObject> FoeOwner;
	FOrbitJolt Jolt;
	FVector Pushed = FVector::ZeroVector;        // by a blow, cm/s
	FVector DodgeWay = FVector::ZeroVector;

	FVector RideSpeed = FVector::ZeroVector;
	float SinceLook = 10;                        // seconds since the player looked round: then the camera swings back behind the vehicle
	float NoseWas = 0;
};
