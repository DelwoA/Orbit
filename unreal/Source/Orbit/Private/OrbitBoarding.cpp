#include "OrbitBoarding.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "OrbitBody.h"
#include "OrbitBodyFall.h"
#include "OrbitFight.h"
#include "OrbitPeople.h"
#include "OrbitPersonLook.h"
#include "OrbitPlayer.h"
#include "OrbitTraffic.h"
#include "OrbitVehicle.h"

namespace
{
constexpr float OpenFor = 0.72f, PullFor = 1.55f, SitFor = 1.30f, LeaveFor = 1.45f;
constexpr float WalkLimit = 7;                   // seconds to reach the door
constexpr float NoseYaw = -90;                   // of the vehicle, in its own space
constexpr float DraggedFrom = 0.8f;              // seconds into the clip of being dragged out: still sitting

float Smooth(float From, float To, float V) { return FMath::SmoothStep(From, To, V); }

UStaticMeshComponent* PartOf(const AOrbitVehicle& V, const TCHAR* Name)
{
	TInlineComponentArray<UStaticMeshComponent*> All(&V);
	for (UStaticMeshComponent* C : All) { if (C->GetStaticMesh() && C->GetStaticMesh()->GetName() == Name) { return C; } }
	return nullptr;
}
}

void FOrbitBoarding::Take(AOrbitVehicle& V)
{
	Car = &V;
	const UOrbitClips* Clips = UOrbitClips::Get(&V);
	static const FOrbitSeat None;
	Facts = Clips ? &Clips->Seat(V.Shape().name) : &None;
	Door = Facts->bDoor ? PartOf(V, TEXT("door_fr")) : nullptr;
	Wheel = PartOf(V, TEXT("steering"));
	if (Wheel.IsValid() && !Facts->bBars) { Rim = float(Wheel->GetStaticMesh()->GetBounds().BoxExtent.X) * 0.95f; }
	const orbit::Vec3 Size = V.Shape().size;
	Flank = Door.IsValid() ? float(Facts->Handle.X) : V.Model().twoWheels ? 22.0f : Size.x * 50 - 8;
	Side = 1;
	bThrown = bClicked = false;
	Stuck = 0;
	Grips[0] = {200, 200, -1};
	Grips[1] = {-20, -20, -1};
}

FVector FOrbitBoarding::Hips() const { return OrbitMap::ToUnreal(Car->Shape().driver); }
FVector FOrbitBoarding::World(const FVector& P) const { return Car->GetActorTransform().TransformPositionNoScale(P); }
FVector FOrbitBoarding::HandleNow() const { return Door.IsValid() ? Door->GetComponentTransform().TransformPosition(Facts->Handle - Facts->Hinge) : World(Hips()); }

float FOrbitBoarding::FloorAt(const AOrbitPlayer& Player, const FVector& P) const
{
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(OrbitBoarding), false, &Player);
	Params.AddIgnoredActor(Car.Get());
	if (Driver.IsValid()) { Params.AddIgnoredActor(Driver.Get()); }
	const FVector At = World(FVector(P.X, P.Y, 0));
	if (!Player.GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 100), At - FVector(0, 0, 200), ECC_Pawn, Params)) { return 0; }
	return FMath::Clamp(float(Car->GetActorTransform().InverseTransformPositionNoScale(Hit.ImpactPoint).Z), -60.0f, 50.0f);
}

void FOrbitBoarding::Put(AOrbitPlayer& Player, const FVector& At, float Yaw, const FVector& ClipHips) const
{
	const FRotator Turn(0, Yaw, 0);
	Player.SetActorRelativeTransform(FTransform(Turn, At - Turn.RotateVector(ClipHips) + FVector(0, 0, -OrbitBodyFall::BodyLow)), false, nullptr, ETeleportType::TeleportPhysics);
}

// ---- Getting in ------------------------------------------------------------------------------------------------------------------------

void FOrbitBoarding::Enter(AOrbitPlayer& Player, AOrbitVehicle& V)
{
	Take(V);
	bSeated = false;
	bHadDriver = V.GetMode() == EOrbitVehicleMode::Guided && !V.bDriven;                        // it was part of the traffic: somebody sits in it
	if (V.Model().twoWheels && V.GetActorTransform().InverseTransformPositionNoScale(Player.GetActorLocation()).X < 0) { Side = -1; }
	DriverLook = V.GetUniqueID();
	if (AOrbitTraffic* Traffic = AOrbitTraffic::Get(V.GetWorld()))
	{
		if (const orbit::TrafficCar* Known = Traffic->CarOf(&V)) { DriverLook = Known->look; bHadDriver &= Known->people > 0; }          // nobody sits in a parked one
	}
	Next(EStep::Walk);
}

bool FOrbitBoarding::Step(float Dt, AOrbitPlayer& Player)
{
	if (!Car.IsValid()) { Cancel(Player); }
	if (Doing == EStep::None) { return false; }
	Time += Dt;
	FOrbitBodyAsk& Ask = Player.Body->Ask;
	switch (Doing)
	{
	case EStep::Walk: Walk(Dt, Player); break;
	case EStep::Open:
	{
		if (Time > 0.24f)
		{
			Car->DoorOpen = FMath::Min(Car->DoorOpen + Dt / 0.5f, 1.0f);
			if (!bClicked) { bClicked = true; Player.OnNoise.Broadcast(EOrbitNoise::Door, HandleNow(), 0.6f); }
		}
		if (Car->DoorOpen < 0.6f) { Ask.Limb(EOrbitLimb::RightHand).Hold(HandleNow(), 7); }
		else { Ask.Limb(EOrbitLimb::RightHand).Free(5); }
		if (Time > OpenFor) { AfterDoor(Player); }
		break;
	}
	case EStep::Pull: Pull(Player); break;
	case EStep::Sit:
	{
		const float U = FMath::Clamp(Time / SitFor, 0.0f, 1.0f);
		const FOrbitClip* Clip = Player.Clip(Side > 0 ? TEXT("sit_from_right") : TEXT("sit_from_left"));
		if (!Clip) { Seat(Player, *Car, 0.3f); break; }
		const float At = FMath::Min(0.95f + Time * 1.65f, Clip->Seconds - 0.03f);
		Ask.Time = At;
		Between(Player, U, *Clip, At, Side > 0 ? 180.0f : 0.0f);
		if (U > 0.55f) { HoldWheel(Dt, Ask, 1); Ask.Limb(EOrbitLimb::RightHand).Free(6); }
		if (Door.IsValid() && U > 0.70f) { Ask.Limb(EOrbitLimb::RightHand).Hold(HandleNow() - Car->Right() * 12, 7); }
		if (U >= 1) { Seat(Player, *Car, 0.35f); }
		break;
	}
	case EStep::Leave:
	{
		const FOrbitClip* Clip = Player.Clip(TEXT("stand_to_right"));
		const float Wait = Door.IsValid() ? 0.28f : 0;
		const float U = FMath::Clamp((Time - Wait) / (LeaveFor - Wait), 0.0f, 1.0f);
		Car->DoorOpen = Door.IsValid() ? FMath::Min(Car->DoorOpen + Dt / 0.4f, 1.0f) : 0;
		if (Clip)
		{
			const float At = FMath::Min(0.35f + Time * 1.5f, Clip->Seconds - 0.03f);
			Ask.Time = At;
			Between(Player, 1 - U, *Clip, At, NoseYaw);
		}
		if (Door.IsValid() && U < 0.3f) { Ask.Limb(EOrbitLimb::RightHand).Hold(HandleNow() - Car->Right() * 12, 7); }
		else { Ask.Limb(EOrbitLimb::RightHand).Free(4); }
		if (U >= 1 || !Clip) { bSeated = false; Next(EStep::None); }
		break;
	}
	default: break;
	}
	return Doing != EStep::None;
}

void FOrbitBoarding::Cancel(AOrbitPlayer& Player)
{
	if (Driver.IsValid() && !bThrown)
	{
		Driver->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		if (Doing == EStep::Open && Car.IsValid()) { Driver->SetActorLocationAndRotation(World(FVector((Flank + 62) * Side, Hips().Y, Floor + 95)), FRotator(0, Driver->GetActorRotation().Yaw, 0), false, nullptr, ETeleportType::TeleportPhysics); }
		Driver->Hold(false);
		if (Doing != EStep::Open) { Driver->Fall(FVector(0, 0, 50)); }
	}
	Driver = nullptr;
	bSeated = false;
	Next(EStep::None);
}

void FOrbitBoarding::Walk(float Dt, AOrbitPlayer& Player)
{
	if (AOrbitTraffic* Traffic = AOrbitTraffic::Get(Car->GetWorld())) { Traffic->Hold(Car.Get()); }          // one hold is shorter than the way can be
	const FTransform Place = Car->GetActorTransform();
	const FVector Here = Place.InverseTransformPositionNoScale(Player.GetActorLocation());
	const orbit::Vec3 Size = Car->Shape().size;
	// Beside the edge of the door that opens, not in its way.
	const FVector Goal = Door.IsValid() ? FVector(Flank + 42, Facts->Handle.Y + 30, 0) : FVector((Flank + 42) * Side, Hips().Y + 10, 0);
	FVector At = Goal;
	const double Wide = Size.x * 50 + 45, Long = Size.z * 50 + 50;
	const double Out = Here.X * Side;
	if (Out < Flank * 0.8 && FMath::Abs(Here.Y) < Long - 15)
	{
		// On the wrong side: along it to the nearer end, and round that.
		const double End = Here.Y > Goal.Y ? Long : -Long;
		At = FVector(-Wide * Side, End, 0);
	}
	else if (Out < Wide - 25) { At = FVector((Wide + 5) * Side, FMath::Sign(Here.Y) * Long, 0); }
	else if (FMath::Abs(Here.Y - Goal.Y) > 60 && Out < Wide + 10) { At = FVector((Wide + 5) * Side, Goal.Y, 0); }
	const FVector Way = Place.TransformVectorNoScale(At - FVector(Here.X, Here.Y, 0));
	const float Close = float(FVector::Dist2D(Here, Goal)), Still = FMath::Abs(Car->State.speed);
	const float Pace = Close > 160 ? AOrbitPlayer::Jog : 130.0f;
	const FVector Was = SpotWas;
	SpotWas = Player.GetActorLocation();
	Player.Stride(Way.GetSafeNormal2D(), Pace, Dt);
	Stuck = FVector::Dist2D(Was, SpotWas) < Pace * Dt * 0.25 && Time > 0.4f ? Stuck + Dt : 0;
	if (Close < 24 && Still < 1.2f) { Arrive(Player); }
	else if (Time > WalkLimit || Stuck > 0.9f || Close > Size.z * 100 + 900)
	{
		if (Close < 130 && Still < 1.2f) { Arrive(Player); }
		else { Cancel(Player); }
	}
}

void FOrbitBoarding::Free(AOrbitVehicle& Vehicle, const FVector& Speed)
{
	Vehicle.SetMode(EOrbitVehicleMode::Free, Speed);
}

void FOrbitBoarding::Arrive(AOrbitPlayer& Player)
{
	bHadDriver &= Car->GetMode() == EOrbitVehicleMode::Guided;                                    // hit by somebody meanwhile: then they get out by themselves
	if (AOrbitTraffic* Traffic = AOrbitTraffic::Get(Car->GetWorld())) { Traffic->Release(Car.Get()); }
	if (Car->GetMode() == EOrbitVehicleMode::Guided) { Free(*Car, Car->Nose() * Car->State.speed * 100); }
	Car->Controls = {};
	Car->Controls.handbrake = true;
	Player.RideAlong(*Car);
	const FVector At = Door.IsValid() ? FVector(Flank + 42, Facts->Handle.Y + 30, 0) : FVector((Flank + 42) * Side, Hips().Y + 10, 0);
	Floor = FloorAt(Player, At);
	From = FVector(At.X, At.Y, Floor);
	Player.Body->HoldPose();
	Player.SetActorRelativeTransform(FTransform(FRotator(0, Side > 0 ? 200 : 0, 0), From + FVector(0, 0, -OrbitBodyFall::BodyLow)), false, nullptr, ETeleportType::TeleportPhysics);
	Player.Body->BlendFromPhysics(0.3f);
	FOrbitBodyAsk& Ask = Player.Body->Ask;
	Ask.Velocity = FVector::ZeroVector;
	Ask.Lean = Ask.Bow = FVector2f::ZeroVector;
	Ask.HipsShift = FVector::ZeroVector;
	if (bHadDriver) { SeatDriver(Player); }
	if (!Door.IsValid()) { AfterDoor(Player); return; }
	Next(EStep::Open);
	Ask.Play(Player.Clip(TEXT("open_door")), 0.3f, 1.5f, 1.25f);
	Ask.bFeet = true;
	Ask.bLook = true;
	Ask.LookAt = World(Hips());
}

void FOrbitBoarding::AfterDoor(AOrbitPlayer& Player)
{
	Player.Body->Ask.bLook = false;
	Player.Body->Ask.Limb(EOrbitLimb::RightHand).Free(5);
	if (!Driver.IsValid()) { StartSitting(Player); return; }
	Next(EStep::Pull);
	Driver->GetBody()->Ask.Play(Player.Clip(TEXT("dragged_out")), 0, 1.15f, DraggedFrom);
	Player.Body->Ask.Play(Player.Clip(TEXT("drag_out")), 0.3f, 1.15f, 0.75f);
	Player.OnNoise.Broadcast(EOrbitNoise::Hurt, World(Hips()), 0.4f);
	if (AOrbitPeople* People = AOrbitPeople::Get(Car->GetWorld())) { People->Alarm(World(Hips()), 18); }              // a theft, for all to see
	Pull(Player);
}

void FOrbitBoarding::SeatDriver(AOrbitPlayer& Player)
{
	const FOrbitClip* Its = Player.Clip(TEXT("dragged_out"));
	if (!Its) { return; }
	const FTransform Seat = Car->GetActorTransform();
	FActorSpawnParameters How;
	How.ObjectFlags |= RF_Transient;
	How.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Driver = Car->GetWorld()->SpawnActor<AOrbitFightBody>(Seat.TransformPositionNoScale(Hips()), FRotator::ZeroRotator, How);
	if (!Driver.IsValid()) { return; }
	Driver->Wear(OrbitPersonLook::Rider(Car->Kind, DriverLook, 0));
	if (!Driver->GetBody()) { Driver->Destroy(); Driver = nullptr; return; }
	Driver->Temper = DriverLook % 3 == 0 ? AOrbitFightBody::ETemper::Fights : AOrbitFightBody::ETemper::Flees;             // some want their vehicle back
	Driver->Hold(true);
	Driver->AttachToActor(Car.Get(), FAttachmentTransformRules::KeepWorldTransform);
	Driver->GetBody()->Ask.Play(Its, 0, 0, DraggedFrom);                                       // sits still until somebody takes hold of them
	Driver->GetBody()->Ask.bFeet = false;
	MoveDriver(0, *Its, DraggedFrom);
}

void FOrbitBoarding::MoveDriver(float U, const FOrbitClip& Clip, float ClipTime)
{
	const float Out = Smooth(0.12f, 0.80f, U);
	const FVector Seat = Hips(), ClipHips = Clip.HipsAt(ClipTime);
	FVector At(FMath::Lerp(Seat.X, (Flank + 62) * Side, Out), Seat.Y + 10 * Out, 0);
	At.Z = FMath::Lerp(Seat.Z, Floor + ClipHips.Z, Smooth(0.35f, 0.95f, Out)) + FMath::Sin(Out * UE_PI) * (6 + FMath::Max(Seat.Z - 90, 0.0) * 0.2);
	// From facing the road to facing the player.
	const FRotator Turn(0, FMath::Lerp(NoseYaw, Side > 0 ? 0.0f : -180.0f, Smooth(0, 0.45f, U)), 0);
	Driver->SetActorRelativeTransform(FTransform(Turn, At - Turn.RotateVector(ClipHips) + FVector(0, 0, -OrbitBodyFall::BodyLow)), false, nullptr, ETeleportType::TeleportPhysics);
	Driver->GetBody()->Ask.Bow = FVector2f(0.55f * FMath::Sin(Out * UE_PI), 0) * (Door.IsValid() ? 1 : 0);
}

void FOrbitBoarding::Pull(AOrbitPlayer& Player)
{
	const float U = FMath::Clamp(Time / PullFor, 0.0f, 1.0f);
	const FOrbitClip* Its = Player.Clip(TEXT("dragged_out"));
	if (!Driver.IsValid() || !Its) { StartSitting(Player); return; }
	FOrbitBodyAsk& Ask = Player.Body->Ask;
	if (!bThrown)
	{
		MoveDriver(U, *Its, DraggedFrom + Time * 1.15f);
		Ask.Limb(EOrbitLimb::RightHand).Hold(Driver->GetMesh()->GetSocketLocation(TEXT("upperarm_l")), 7);
		Ask.Limb(EOrbitLimb::LeftHand).Hold(Driver->GetMesh()->GetSocketLocation(TEXT("lowerarm_r")), 7);
		Ask.Grip = 0.8f;
		Ask.Bow = FVector2f(0.42f * (1 - Smooth(0.1f, 0.6f, U)), 0);
	}
	const float Back = Smooth(0.25f, 0.8f, U);
	const FVector Stand((Flank + 42 + (-16 + 62 * Back)) * Side, Hips().Y + 10 - 10 * Back, Floor);
	Player.SetActorRelativeTransform(FTransform(FRotator(0, Side > 0 ? 180 : 0, 0), Stand + FVector(0, 0, -OrbitBodyFall::BodyLow)), false, nullptr, ETeleportType::TeleportPhysics);
	if (U > 0.84f && !bThrown)
	{
		bThrown = true;
		Ask.FreeLimbs(6);
		Ask.Grip = 0;
		Driver->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		Driver->Hold(false);
		Driver->Fall(Car->GetVelocity() + Car->GetActorTransform().TransformVectorNoScale(FVector(160 * Side, 200, 60)));
	}
	if (U >= 1) { StartSitting(Player); }
}

void FOrbitBoarding::StartSitting(AOrbitPlayer& Player)
{
	Next(EStep::Sit);
	Driver = nullptr;
	FOrbitBodyAsk& Ask = Player.Body->Ask;
	Ask.Bow = FVector2f::ZeroVector;
	Ask.Fists = Ask.Grip = 0;
	Ask.bFeet = false;
	const FVector Now = Player.GetRootComponent()->GetRelativeLocation();
	From = FVector(Now.X, Now.Y, Floor);
	Player.Body->HoldPose();
	Ask.Play(Player.Clip(Side > 0 ? TEXT("sit_from_right") : TEXT("sit_from_left")), 0.28f, 1.65f, 0.95f);
	if (const FOrbitClip* Clip = Player.Clip(Side > 0 ? TEXT("sit_from_right") : TEXT("sit_from_left"))) { Between(Player, 0, *Clip, 0.95f, Side > 0 ? 180.0f : 0.0f); }
	Player.Body->BlendFromPhysics(0.28f);
}

void FOrbitBoarding::Between(AOrbitPlayer& Player, float U, const FOrbitClip& Clip, float ClipTime, float Yaw)
{
	const FVector Seat = Hips(), ClipHips = Clip.HipsAt(ClipTime);
	const bool bBike = Car->Model().twoWheels;
	const float Over = FMath::Max(float(Seat.Z) + (bBike ? 24 : 16), 72.0f);                     // the hips pass over the sill or the saddle
	FVector At(FMath::Lerp(From.X, Seat.X, double(Smooth(0.22f, 0.88f, U))), FMath::Lerp(From.Y, Seat.Y, double(Smooth(0.05f, 0.7f, U))), 0);
	At.Z = U < 0.6f ? FMath::Lerp(Floor + 90, Over, Smooth(0.1f, 0.6f, U)) : FMath::Lerp(Over, float(Seat.Z), Smooth(0.6f, 1.0f, U));
	Put(Player, At, Yaw, ClipHips);
	FOrbitBodyAsk& Ask = Player.Body->Ask;
	Ask.bFeet = false;
	// Under the edge of the roof.
	Ask.Bow = Door.IsValid() ? FVector2f(0.62f * FMath::Sin(FMath::Clamp(U * 1.05f, 0.0f, 1.0f) * UE_PI), 0) : FVector2f::ZeroVector;
	for (int32 N = 0; N < 2; ++N)
	{
		const bool bLeft = N == 0, bFirst = bLeft == (Side > 0);                               // the leg nearer to the vehicle goes in first
		const float W = bFirst ? Smooth(0.10f, 0.55f, U) : Smooth(0.45f, 0.95f, U);
		const FVector Road(From.X, From.Y + (bFirst ? -12 : 12), Floor + 10);
		FVector Rest = RestOf(bLeft);
		float Lift = bBike ? (bFirst ? 75 : 10) : 16 + FMath::Max(float(Rest.Z) - 40, 0.0f) * 0.35f;
		FVector Foot = FMath::Lerp(Road, Rest, double(W)) + FVector(0, 0, FMath::Sin(W * UE_PI) * Lift);
		if (bBike && bFirst) { Foot.Y += FMath::Sin(W * UE_PI) * 62; }                          // one leg swings over the back of the saddle
		Ask.Limb(bLeft ? EOrbitLimb::LeftFoot : EOrbitLimb::RightFoot).Go(World(Foot), 7);
	}
}

/** Where the ankles are while driving. */
FVector FOrbitBoarding::RestOf(bool bLeft) const
{
	const FVector Seat = Hips();
	const double X = bLeft ? -12 : 12;
	if (Facts->bPegs) { return FVector(Facts->Pegs.X * (bLeft ? -1 : 1), Facts->Pegs.Y + 6, Facts->Pegs.Z + 9); }
	const double Drop = Seat.Z > 80 ? 44 : 27;                                                 // to the ankle: vans and buses have chairs, cars have low seats
	return FVector(Seat.X + X, Seat.Y - FMath::Sqrt(FMath::Square(72.0) - Drop * Drop), Seat.Z - Drop);
}

// ---- In the seat -----------------------------------------------------------------------------------------------------------------------

void FOrbitBoarding::Seat(AOrbitPlayer& Player, AOrbitVehicle& V, float Blend)
{
	if (Car != &V || !Facts) { Take(V); }
	Player.RideAlong(V);
	Next(EStep::None);
	bSeated = true;
	Shut = 0.25f;
	const FOrbitClip* Clip = Player.Clip(TEXT("drive"));
	if (!Player.Body) { return; }
	FOrbitBodyAsk& Ask = Player.Body->Ask;
	Player.Body->HoldPose();
	Put(Player, Hips(), NoseYaw, Clip ? Clip->HipsAt(0) : FVector(0, 0, 92));
	Ask.Play(Clip, Blend);
	Ask.bFeet = Ask.bLook = false;
	Ask.Velocity = FVector::ZeroVector;
	Ask.Lean = FVector2f::ZeroVector;
	Ask.HipsShift = FVector::ZeroVector;
	if (Blend > 0) { Player.Body->BlendFromPhysics(Blend); }
}

void FOrbitBoarding::Ride(float Dt, AOrbitPlayer& Player, AOrbitVehicle& V)
{
	if (!Player.Body) { return; }
	FOrbitBodyAsk& Ask = Player.Body->Ask;
	// The door falls shut behind the driver.
	if (Shut > 0) { Shut -= Dt; Ask.Limb(EOrbitLimb::RightHand).Hold(HandleNow() - V.Right() * 12, 7); }
	if (V.DoorOpen > 0)
	{
		V.DoorOpen = FMath::Max(V.DoorOpen - Dt / 0.35f, 0.0f);
		if (V.DoorOpen <= 0) { Player.OnNoise.Broadcast(EOrbitNoise::Door, HandleNow(), 1); }
	}
	HoldWheel(Dt, Ask, Shut > 0 ? 0 : 1);
	for (const bool bLeft : {true, false}) { Ask.Limb(bLeft ? EOrbitLimb::LeftFoot : EOrbitLimb::RightFoot).Go(World(RestOf(bLeft)), 8); }
	Ask.Grip = 0;
	Ask.Fists = 0.72f;                                                                              // closed as far as a bar lets them
	// The body gives way in bends and under the brakes. On two wheels it leans with the machine, which the seat does already.
	const FVector Speed = V.GetVelocity(), Pull = V.GetActorTransform().InverseTransformVectorNoScale((Speed - SpeedWas) / FMath::Max(Dt, 0.004f)) * 0.01;
	SpeedWas = Speed;
	const bool bOpen = Facts->bBars;
	const FVector2f Goal(FMath::Clamp(float(Pull.Y) * 0.012f, -0.10f, 0.16f) + (V.Model().twoWheels ? 0.30f : bOpen ? 0.12f : 0.0f), FMath::Clamp(float(-Pull.X) * 0.014f, -0.14f, 0.14f));
	Ask.Bow += (Goal - Ask.Bow) * (1 - FMath::Exp(-Dt * 5));
	Ask.bLook = true;
	const FRotator Look = Player.GetControlRotation();
	const float Aside = FMath::Clamp(FMath::FindDeltaAngleDegrees(float(V.Nose().Rotation().Yaw), float(Look.Yaw)), -65.0f, 65.0f);
	Ask.LookAt = Player.GetMesh()->GetSocketLocation(TEXT("head")) + V.Nose().RotateAngleAxis(Aside, FVector::UpVector) * 1000;
}

/** Both hands on the wheel, or on the bars. When the wheel turns too far for a hand, the hand lets go and takes hold again further on. */
void FOrbitBoarding::HoldWheel(float Dt, FOrbitBodyAsk& Ask, float Right)
{
	if (Facts->bBars)
	{
		for (const bool bLeft : {true, false})
		{
			if (!bLeft && Right <= 0) { continue; }
			FVector At = Facts->Bars[bLeft ? 0 : 1], Along = Facts->BarsIn[bLeft ? 0 : 1] - At;
			// The bars turn with the front wheel.
			if (Wheel.IsValid())
			{
				const FVector Axis = Wheel->GetRelativeRotation().Quaternion().GetUpVector(), Middle = Wheel->GetRelativeLocation();
				const FQuat Turn(Axis, Car->State.steer);
				At = Middle + Turn.RotateVector(At - Middle);
				Along = Turn.RotateVector(Along);
			}
			Ask.Limb(bLeft ? EOrbitLimb::LeftHand : EOrbitLimb::RightHand).Grasp(World(At), Car->GetActorTransform().TransformVectorNoScale(Along), 6);
		}
		return;
	}
	if (!Wheel.IsValid()) { return; }
	const float Turned = FMath::RadiansToDegrees(Car->State.steeringWheel);
	for (int32 N = 0; N < 2; ++N)
	{
		if (N == 1 && Right <= 0) { continue; }
		FGrip& G = Grips[N];
		const float Home = N == 0 ? 200.0f : -20.0f;                                           // a little above the middle, on both sides
		const float Off = FMath::FindDeltaAngleDegrees(Home, G.Angle + Turned);
		if (G.Moves < 0 && Grips[1 - N].Moves < 0 && FMath::Abs(Off) > 62)
		{
			G.Moves = 0;
			G.Was = G.Angle;
			G.Angle = Home - Turned - FMath::Sign(Off) * 40;
		}
		float Angle = G.Angle, Lift = 0;
		if (G.Moves >= 0)
		{
			G.Moves += Dt / 0.24f;
			const float U = Smooth(0, 1, G.Moves);
			Angle = G.Was + FMath::FindDeltaAngleDegrees(G.Was, G.Angle) * U;
			Lift = FMath::Sin(FMath::Clamp(G.Moves, 0.0f, 1.0f) * UE_PI) * 5;
			if (G.Moves >= 1) { G.Moves = -1; }
		}
		const float A = FMath::DegreesToRadians(Angle);
		const FTransform& On = Wheel->GetComponentTransform();
		const FVector ToThumb = FVector(-FMath::Sin(A), FMath::Cos(A), 0) * (N == 0 ? 1 : -1);                 // upwards on both sides
		Ask.Limb(N == 0 ? EOrbitLimb::LeftHand : EOrbitLimb::RightHand).Grasp(On.TransformPosition(FVector(FMath::Cos(A) * Rim, FMath::Sin(A) * Rim, Lift)), On.TransformVectorNoScale(ToThumb), 6);
	}
}

// ---- Getting out -----------------------------------------------------------------------------------------------------------------------

void FOrbitBoarding::Leave(AOrbitPlayer& Player, AOrbitVehicle& V)
{
	if (Car != &V || !Facts) { Take(V); }
	Side = 1;
	const FVector At((Flank + 54), Hips().Y + 12, 0);
	Floor = FloorAt(Player, At);
	From = FVector(At.X, At.Y, Floor);
	V.Controls = {};
	V.Controls.handbrake = true;
	Next(EStep::Leave);
	Player.OnNoise.Broadcast(EOrbitNoise::Door, HandleNow(), 0.6f);
	FOrbitBodyAsk& Ask = Player.Body->Ask;
	Ask.Limb(EOrbitLimb::LeftHand).Free(4);
	Ask.Grip = Ask.Fists = 0;
	Ask.bLook = false;
	const FOrbitClip* Clip = Player.Clip(TEXT("stand_to_right"));
	if (!Clip) { return; }
	Player.Body->HoldPose();
	Ask.Play(Clip, 0.3f, 1.5f, 0.35f);
	Between(Player, 1, *Clip, 0.35f, NoseYaw);
	Player.Body->BlendFromPhysics(0.3f);
}
