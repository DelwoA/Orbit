#pragma once

#include "CoreMinimal.h"

class AOrbitFightBody;
class AOrbitPlayer;
class AOrbitVehicle;
class UStaticMeshComponent;
struct FOrbitBodyAsk;
struct FOrbitClip;
struct FOrbitSeat;

/**
 * Getting into and out of vehicles, one step after the other: walk to the door, open it, pull out whoever sits there, sit down, pull it shut.
 * From the moment the door is opened everything happens in the space of the vehicle, so it also works on a slope or while the vehicle still rolls.
 * That space is Unreal's: centimetres, x to the right, the nose at -y.
 */
class FOrbitBoarding
{
public:
	enum class EStep : uint8 { None, Walk, Open, Pull, Sit, Leave };

	void Enter(AOrbitPlayer& Player, AOrbitVehicle& Vehicle);
	void Leave(AOrbitPlayer& Player, AOrbitVehicle& Vehicle);
	/** False when it is over: InSeat() says how. */
	bool Step(float DeltaSeconds, AOrbitPlayer& Player);
	/** Changed their mind on the way, or something else came first. */
	void Cancel(AOrbitPlayer& Player);
	/** Sits, drives and holds on to the vehicle. */
	void Ride(float DeltaSeconds, AOrbitPlayer& Player, AOrbitVehicle& Vehicle);
	/** Puts the body on the seat at once. */
	void Seat(AOrbitPlayer& Player, AOrbitVehicle& Vehicle, float Blend);

	/** Makes the vehicle a body that the physics moves, with this speed in cm/s. */
	static void Free(AOrbitVehicle& Vehicle, const FVector& Speed = FVector::ZeroVector);

	EStep Now() const { return Doing; }
	bool InSeat() const { return bSeated; }
	AOrbitVehicle* Vehicle() const { return Car.Get(); }

private:
	void Take(AOrbitVehicle& Vehicle);
	void Next(EStep To) { Doing = To; Time = 0; }
	void Walk(float DeltaSeconds, AOrbitPlayer& Player);
	void Arrive(AOrbitPlayer& Player);
	void AfterDoor(AOrbitPlayer& Player);
	/** Whoever drives becomes a person of their own, still in the seat. */
	void SeatDriver(AOrbitPlayer& Player);
	void Pull(AOrbitPlayer& Player);
	/** How far out of the seat: from 0 to 1 of the whole pull. */
	void MoveDriver(float U, const FOrbitClip& Clip, float ClipTime);
	void StartSitting(AOrbitPlayer& Player);
	/** Hips and feet between the road and the seat: 0 beside the vehicle, 1 on the seat. */
	void Between(AOrbitPlayer& Player, float U, const FOrbitClip& Clip, float ClipTime, float Yaw);
	/** The body with its hips at this place in the vehicle. */
	void Put(AOrbitPlayer& Player, const FVector& Hips, float Yaw, const FVector& ClipHips) const;
	void HoldWheel(float DeltaSeconds, FOrbitBodyAsk& Ask, float Share);
	FVector World(const FVector& InVehicle) const;
	FVector HandleNow() const;
	float FloorAt(const AOrbitPlayer& Player, const FVector& InVehicle) const;
	FVector Hips() const;
	FVector RestOf(bool bLeft) const;

	TWeakObjectPtr<AOrbitVehicle> Car;
	TWeakObjectPtr<UStaticMeshComponent> Door, Wheel;
	TWeakObjectPtr<AOrbitFightBody> Driver;
	uint32 DriverLook = 0;                       // TrafficCar::look
	const FOrbitSeat* Facts = nullptr;
	EStep Doing = EStep::None;
	float Time = 0, Side = 1, Flank = 90, Floor = 0, Stuck = 0, Shut = 0;
	float Rim = 18;                              // of the steering wheel
	FVector From = FVector::ZeroVector;          // where the feet stand beside the vehicle
	FVector SpotWas = FVector::ZeroVector, SpeedWas = FVector::ZeroVector;
	bool bSeated = false, bHadDriver = false, bThrown = false, bClicked = false;
	struct FGrip { float Angle = 0, Was = 0, Moves = -1; } Grips[2];             // degrees on the wheel, clockwise from the right side as the driver sees it
};
