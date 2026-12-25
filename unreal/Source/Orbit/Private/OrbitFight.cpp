// Fights: who is there to be hit, the blows of the player, and a person who fights back.
#include "OrbitFight.h"

#include "Components/CapsuleComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "OrbitBody.h"
#include "OrbitBodyFall.h"
#include "OrbitMap.h"
#include "OrbitPersonLook.h"
#include "OrbitPlayer.h"
#include "OrbitTraffic.h"

using orbit::Blow;
using orbit::Struck;

namespace
{
constexpr float HeadHigh = 158, ChestHigh = 122, BellyHigh = 100;             // centimetres above the feet of a person of 1.80 m
constexpr float Arm = 76;                        // from the shoulder to the knuckles

EOrbitLimb LimbOf(FName Bone)
{
	return Bone == TEXT("hand_l") ? EOrbitLimb::LeftHand : Bone == TEXT("hand_r") ? EOrbitLimb::RightHand : Bone == TEXT("foot_l") ? EOrbitLimb::LeftFoot : EOrbitLimb::RightFoot;
}

const FOrbitClip* ClipOf(const UOrbitClips* Clips, Blow Kind) { return Clips ? Clips->Find(FName(ANSI_TO_TCHAR(orbit::facts(Kind).clip))) : nullptr; }
float LandsAfter(const FOrbitClip* Clip, Blow Kind) { return (Clip ? Clip->Lands : 0.3f) / orbit::facts(Kind).pace; }

/** The place on somebody that a blow aims at. */
FVector AimAt(const FOrbitFoe& Foe, Blow Kind)
{
	return Foe.At + FVector(0, 0, (orbit::facts(Kind).high ? HeadHigh : Kind == Blow::PushKick ? BellyHigh : ChestHigh) * Foe.Size);
}

/** Bends the arm so that the fist really gets there, around the moment when the blow lands. */
void Aim(FOrbitBodyAsk& Ask, const USkeletalMeshComponent& Mesh, const FOrbitClip& Clip, Blow Kind, const FVector& Goal, float UntilLands)
{
	const EOrbitLimb Limb = LimbOf(Clip.Bone);
	FOrbitReach& R = Ask.Limb(Limb);
	const bool bHand = Limb == EOrbitLimb::LeftHand || Limb == EOrbitLimb::RightHand;
	const FVector Root = Mesh.GetSocketLocation(Limb == EOrbitLimb::LeftHand ? TEXT("upperarm_l") : Limb == EOrbitLimb::RightHand ? TEXT("upperarm_r") : Limb == EOrbitLimb::LeftFoot ? TEXT("thigh_l") : TEXT("thigh_r"));
	const bool bNow = UntilLands > -0.04f && UntilLands < 0.13f;
	if (bNow && FVector::Dist(Root, Goal) < (bHand ? Arm + 14 : 102) && Kind != Blow::Roundhouse) { R.Go(Goal + (Root - Goal).GetSafeNormal() * (bHand ? 17 : 12), 12); }
	else { R.Free(9); }
}

/** Shows what a blow did to this body. */
void ShowBlow(UOrbitBody* Body, const UOrbitClips* Clips, const FOrbitBlow& B, Struck Did)
{
	if (!Body || !Clips) { return; }
	const bool bHigh = B.Facts().high;
	if (Did == Struck::Blocked)
	{
		Body->Ask.Play(Clips->Find(TEXT("block")), 0.06f, 1.3f);
		Body->Reel(B.Way, 0.3f, false);
	}
	else if (Did == Struck::Hit)
	{
		Body->Ask.Play(Clips->Find(bHigh ? TEXT("hit_head") : TEXT("hit_chest")), 0.06f);
		Body->Reel(B.Way, 0.45f + B.Facts().harm * 0.03f, bHigh);
	}
}
}

// ---- Who is there ----------------------------------------------------------------------------------------------------------------------

UOrbitFights* UOrbitFights::Get(const UObject* World) { return World && World->GetWorld() ? World->GetWorld()->GetSubsystem<UOrbitFights>() : nullptr; }

void UOrbitFights::Around(const FVector& From, float Reach, TArray<FFound>& Out, const UObject* Not) const
{
	TArray<FOrbitFoe> Foes;
	for (const FMember& M : Members)
	{
		if (!M.Owner.IsValid() || M.Owner == Not) { continue; }
		Foes.Reset();
		M.As->Foes(From, Reach, Foes);
		for (const FOrbitFoe& F : Foes) { Out.Add({F, M.As, M.Owner.Get()}); }
	}
}

bool UOrbitFights::Nearest(const FVector& From, const FVector& Ahead, float Reach, FFound& Out, const UObject* Not) const
{
	TArray<FFound> Found;
	Around(From, Reach, Found, Not);
	double Best = -1e9;
	for (const FFound& F : Found)
	{
		const FVector To = F.Foe.At - From;
		if (FMath::Abs(To.Z) > 130) { continue; }
		const double Front = To.GetSafeNormal2D() | Ahead, Score = Front * 120 - To.Size2D();
		if ((Front > -0.2 || To.Size2D() < 110) && Score > Best) { Best = Score; Out = F; }
	}
	return Best > -1e9;
}

// ---- The physics of a blow -------------------------------------------------------------------------------------------------------------

void FOrbitJolt::Begin(USkeletalMeshComponent& Mesh, FName Bone, const FVector& Impulse)
{
	Mesh.SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	Mesh.SetCollisionResponseToAllChannels(ECR_Ignore);
	Mesh.SetAllBodiesBelowSimulatePhysics(TEXT("spine_03"), true, true);
	Mesh.SetAllBodiesBelowPhysicsBlendWeight(TEXT("spine_03"), 0.5f);
	Mesh.AddImpulse(Impulse, Bone, true);
	Left = 0.38f;
}

void FOrbitJolt::Step(USkeletalMeshComponent& Mesh, float DeltaSeconds)
{
	if (Left <= 0) { return; }
	Left -= DeltaSeconds;
	if (Left <= 0) { End(Mesh); return; }
	Mesh.SetAllBodiesBelowPhysicsBlendWeight(TEXT("spine_03"), 0.5f * FMath::SmoothStep(0.0f, 0.38f, Left));
}

void FOrbitJolt::End(USkeletalMeshComponent& Mesh)
{
	Left = 0;
	Mesh.SetAllBodiesSimulatePhysics(false);
	Mesh.SetAllBodiesPhysicsBlendWeight(0);
	Mesh.SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

// ---- The player ------------------------------------------------------------------------------------------------------------------------

void AOrbitPlayer::PressAttack(bool bKick)
{
	if (Doing != EOrbitDoing::Foot || !GetCharacterMovement()->IsMovingOnGround()) { return; }
	const Blow Kind = Fight.next(bKick);
	if (Fight.strike(Kind, LandsAfter(ClipOf(Clips, Kind), Kind))) { Throw(Kind); }
}

void AOrbitPlayer::Throw(Blow Kind)
{
	UOrbitFights::FFound Found;
	const FVector Way = StickWay().SizeSquared() > 0.09 ? StickWay().GetSafeNormal2D() : GetActorForwardVector();
	const UOrbitFights* All = UOrbitFights::Get(this);
	Foe = All && All->Nearest(FeetAt(), Way, 340, Found, this) ? Found : UOrbitFights::FFound();
	FoeOwner = Foe.Owner;
	if (Body) { Body->Ask.Play(ClipOf(Clips, Kind), 0.09f, orbit::facts(Kind).pace); }
	OnNoise.Broadcast(EOrbitNoise::Whoosh, GetActorLocation() + FVector(0, 0, 50), orbit::facts(Kind).leg ? 0.8f : 0.5f);
}

/** The foe where he is now, or nothing when he is gone, far away or on the ground. */
bool AOrbitPlayer::SeeFoe()
{
	if (!FoeOwner.IsValid() || !Foe.As) { return false; }
	TArray<FOrbitFoe> Near;
	Foe.As->Foes(FeetAt(), 500, Near);
	const FOrbitFoe* Same = Near.FindByPredicate([this](const FOrbitFoe& F) { return F.Id == Foe.Foe.Id; });
	if (!Same) { return false; }
	Foe.Foe = *Same;
	return true;
}

/** True while a fight has the body: then nothing else moves it. */
bool AOrbitPlayer::Fights(float Dt)
{
	Jolt.Step(*GetMesh(), Dt);
	UCharacterMovementComponent* M = GetCharacterMovement();
	Fight.guard = Hands.bGuard && !Fight.striking();
	const bool bFoe = SeeFoe();
	if (Fight.guard && !bFoe)
	{
		// Fists up: look at whoever is in front.
		UOrbitFights::FFound Found;
		if (const UOrbitFights* All = UOrbitFights::Get(this); All && All->Nearest(FeetAt(), GetActorForwardVector(), 500, Found, this)) { Foe = Found; FoeOwner = Foe.Owner; }
	}
	if (const std::optional<Blow> Kept = Fight.kept()) { if (Fight.strike(*Kept, LandsAfter(ClipOf(Clips, *Kept), *Kept), false)) { Throw(*Kept); } }
	Pushed = Pushed.GetClampedToMaxSize(FMath::Max(Pushed.Size() - Dt * 900, 0.0));

	const bool bUp = Fight.guard || Fight.alert > 0 || Fight.busy();
	if (!bUp) { FoeOwner.Reset(); return false; }
	const FVector To = bFoe ? Foe.Foe.At - FeetAt() : GetActorForwardVector();
	const bool bFaces = bFoe && To.Size2D() < 500;
	if (bFaces && (Fight.busy() || Fight.guard || GetVelocity().Size2D() < 200))
	{
		M->bOrientRotationToMovement = false;
		SetActorRotation(FRotator(0, FMath::FInterpTo(0.0f, FMath::FindDeltaAngleDegrees(float(GetActorRotation().Yaw), float(To.Rotation().Yaw)), Dt, 12.0f) + GetActorRotation().Yaw, 0));
	}
	const bool bBusy = Fight.busy() || Pushed.Size() > 20;
	if (bBusy)
	{
		// Step in until the blow reaches, or be pushed back by one.
		FVector Goes = Pushed;
		const std::optional<Blow> Now = Fight.blow();
		if (Pushed.Size() <= 20 && Now && bFoe && Fight.untilLands() > 0)
		{
			const FOrbitClip* C = ClipOf(Clips, *Now);
			const float Wanted = FMath::Clamp((C ? C->Reach : 70) * 0.9f, 55.0f, 105.0f);
			Goes = To.GetSafeNormal2D() * FMath::Clamp((float(To.Size2D()) - Wanted) / FMath::Max(Fight.untilLands(), 0.06f), -150.0f, 620.0f);
		}
		else if (Fight.isDodging()) { Goes = DodgeWay * 330; }
		M->GroundFriction = M->BrakingDecelerationWalking = 0;
		M->Velocity = FMath::VInterpTo(FVector(M->Velocity.X, M->Velocity.Y, 0), Goes, Dt, 18);
	}
	if (!Body) { return bBusy; }
	FOrbitBodyAsk& Ask = Body->Ask;
	Ask.Fists = 1;
	Ask.bFeet = true;
	Ask.Velocity = FVector(GetVelocity().X, GetVelocity().Y, 0);
	Ask.Lean *= FMath::Exp(-Dt * 8);
	Ask.Breath = FMath::Max(Breath.heavy(), 0.25f);
	Ask.bLook = bFoe && !Fight.busy();
	if (bFoe) { Ask.LookAt = Foe.Foe.At + FVector(0, 0, HeadHigh * Foe.Foe.Size); }
	if (const std::optional<Blow> Now = Fight.blow(); Now && bFoe)
	{
		if (const FOrbitClip* C = ClipOf(Clips, *Now)) { Aim(Ask, *GetMesh(), *C, *Now, AimAt(Foe.Foe, *Now), Fight.untilLands()); }
	}
	else { Ask.FreeLimbs(9); }
	if (!bBusy && Fight.guard && GetVelocity().Size2D() < 25) { Ask.Keep(Clip(TEXT("block")), 0.14f, 0); Ask.Time = 0.3f; }
	else if (!bBusy && GetVelocity().Size2D() < 25) { Ask.Keep(Clip(TEXT("guard")), 0.22f); }
	return bBusy;
}

/** The blow arrives where the fist is, whoever stands there. */
void AOrbitPlayer::Lands()
{
	const std::optional<Blow> Now = Fight.blow();
	const FOrbitClip* C = Now ? ClipOf(Clips, *Now) : nullptr;
	if (!C || !SeeFoe()) { return; }
	const FVector Hits = GetMesh()->GetSocketLocation(C->Bone), Goal = AimAt(Foe.Foe, *Now), To = (Foe.Foe.At - FeetAt()).GetSafeNormal2D();
	const FVector Miss = Hits - Goal;
	if (Miss.Size2D() > (orbit::facts(*Now).leg ? 52 : 40) || FMath::Abs(Miss.Z) > 45 || (To | GetActorForwardVector()) < 0.5) { return; }
	FOrbitBlow B;
	B.Kind = *Now;
	B.Way = To;
	B.At = Hits;
	B.From = this;
	const Struck Did = Foe.As->TakeBlow(Foe.Foe.Id, B);
	if (Did == Struck::Missed) { return; }
	View.Shake(Did == Struck::Down ? 0.35f : 0.2f);
	OnNoise.Broadcast(Did == Struck::Blocked ? EOrbitNoise::Block : EOrbitNoise::Punch, Hits, B.Facts().harm / 24);
}

Struck AOrbitPlayer::TakeBlow(const FOrbitBlow& B)
{
	if (Doing == EOrbitDoing::Act) { EndAct(); }
	if (Doing != EOrbitDoing::Foot) { return Struck::Missed; }
	const Struck Did = Fight.take(B.Kind, (B.Way | GetActorForwardVector()) < -0.2, 0.55f);
	if (Did == Struck::Missed) { return Did; }
	Pushed = B.Way * B.Facts().push * (Did == Struck::Blocked ? 50 : 100);
	View.Shake(Did == Struck::Blocked ? 0.2f : 0.4f);
	OnNoise.Broadcast(Did == Struck::Blocked ? EOrbitNoise::Block : EOrbitNoise::Punch, B.At, 0.5f);
	if (Did == Struck::Blocked) { ShowBlow(Body, Clips, B, Did); return Did; }
	Hurt = 1;
	if (Did == Struck::Down) { KnockDown(B.Way * (100 + B.Facts().push * 60) + FVector(0, 0, 40), 0); return Did; }
	ShowBlow(Body, Clips, B, Did);
	Jolt.Begin(*GetMesh(), B.Facts().high ? TEXT("head") : TEXT("spine_04"), B.Way * (120 + B.Facts().harm * 8));
	return Did;
}

/** Ran into somebody: both give way, and at a run they fall. */
void AOrbitPlayer::BumpInto()
{
	const UOrbitFights* All = UOrbitFights::Get(this);
	if (!All) { return; }
	TArray<UOrbitFights::FFound> Found;
	All->Around(FeetAt(), 62, Found, this);
	for (const UOrbitFights::FFound& F : Found)
	{
		const FVector To = (F.Foe.At - FeetAt()).GetSafeNormal2D();
		const float Into = float(GetVelocity() | To);
		if (Into < 60 || FMath::Abs(F.Foe.At.Z - FeetAt().Z) > 130) { continue; }
		F.As->Bump(F.Foe.Id, To * Into);
		if (Body) { Body->Reel(-To, FMath::Clamp(Into / 900, 0.1f, 0.6f), false); }
		if (Into > 500) { GetCharacterMovement()->Velocity *= 0.5; View.Shake(0.25f); }
	}
}

// ---- A person who fights back ----------------------------------------------------------------------------------------------------------

AOrbitFightBody::AOrbitFightBody()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(28, 90);
	GetMesh()->SetRelativeLocationAndRotation(FVector(0, 0, OrbitBodyFall::BodyLow), FRotator(0, -90, 0));
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	GetCharacterMovement()->bRunPhysicsWithNoController = true;
	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->MaxAcceleration = 900;
	GetCharacterMovement()->GravityScale = 1.15f;
}

void AOrbitFightBody::BeginPlay()
{
	Super::BeginPlay();
	Clips = UOrbitClips::Get(this);
	Wear(OrbitPersonLook::Rider(orbit::vehicle::Kind::CorollaE80, GetUniqueID(), 0));
	if (UOrbitFights* All = UOrbitFights::Get(this)) { All->Join(this, this); }
}

void AOrbitFightBody::Wear(const FOrbitPersonLook& Look)
{
	const FString Name = TEXT("fighter_") + GetNameSafe(Look.Mesh);
	const USkeletalMesh* Now = GetMesh()->GetSkeletalMeshAsset();
	if (!Now || Now->GetName() != Name) { Body = UOrbitBody::Wear(*GetMesh(), *Name); }
	Look.Dress(*GetMesh());
}

void AOrbitFightBody::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UOrbitFights* All = UOrbitFights::Get(this)) { All->Leave(this); }
	Super::EndPlay(Reason);
}

void AOrbitFightBody::Foes(const FVector& Around, float Reach, TArray<FOrbitFoe>& Out) const
{
	const FVector Feet = GetActorLocation() - FVector(0, 0, 92);
	if (!bDown && RisesFor <= 0 && !bHeld && FVector::DistSquared(Feet, Around) < FMath::Square(Reach + 30)) { Out.Add({1, Feet, 1}); }
}

Struck AOrbitFightBody::TakeBlow(uint32, const FOrbitBlow& B)
{
	if (bDown || bHeld) { return Struck::Missed; }
	const Struck Did = Fight.take(B.Kind, (B.Way | GetActorForwardVector()) < -0.2);
	if (Did == Struck::Missed) { return Did; }
	if (Temper == ETemper::Stands) { Temper = ETemper::Fights; }
	Pushed = B.Way * B.Facts().push * (Did == Struck::Blocked ? 50 : 100);
	Next = FMath::Max(Next, 0.5f);
	if (Did == Struck::Down) { Fall(B.Way * (100 + B.Facts().push * 60) + FVector(0, 0, 40)); GetMesh()->AddImpulse(B.Way * 260 + FVector(0, 0, 80), B.Facts().high ? TEXT("head") : TEXT("spine_04"), true); return Did; }
	ShowBlow(Body, Clips, B, Did);
	if (Did == Struck::Hit) { Jolt.Begin(*GetMesh(), B.Facts().high ? TEXT("head") : TEXT("spine_04"), B.Way * (120 + B.Facts().harm * 8)); }
	return Did;
}

void AOrbitFightBody::Bump(uint32, const FVector& Speed)
{
	if (bDown || bHeld) { return; }
	if (Speed.Size() > 500) { Fight.harm(8); Fall(Speed * 0.7 + FVector(0, 0, 60)); return; }
	Pushed = Speed.GetClampedToMaxSize(200);
	if (Body) { Body->Reel(Speed, 0.2f, false); }
}

void AOrbitFightBody::Hold(bool bOn)
{
	bHeld = bOn;
	SetActorEnableCollision(!bOn);
	if (bOn) { GetCharacterMovement()->DisableMovement(); }
	else { GetCharacterMovement()->SetMovementMode(MOVE_Falling); }
}

void AOrbitFightBody::Fall(const FVector& Speed)
{
	if (bDown) { return; }
	if (Jolt.Left > 0) { Jolt.End(*GetMesh()); }
	Fight.stop();
	bDown = true;
	bHeld = false;
	DownFor = RestFor = RisesFor = 0;
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (Body) { Body->Ask.FreeLimbs(20); }
	OrbitBodyFall::Drop(*GetMesh(), Speed);
}

void AOrbitFightBody::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);
	// Whoever was left behind is forgotten where nobody sees it.
	const APlayerController* C = GetWorld()->GetFirstPlayerController();
	if (!bHeld && C && C->PlayerCameraManager && !GetMesh()->WasRecentlyRendered(2) && FVector::Dist(C->PlayerCameraManager->GetCameraLocation(), GetActorLocation()) > 6000) { Destroy(); return; }
	if (bDown)
	{
		DownFor += Dt;
		SetActorLocation(GetMesh()->GetSocketLocation(TEXT("pelvis")) + FVector(0, 0, 60), false, nullptr, ETeleportType::TeleportPhysics);
		RestFor = GetMesh()->GetPhysicsLinearVelocity(TEXT("pelvis")).Size() < 18 ? RestFor + Dt : 0;
		if (DownFor < (Fight.out() ? 6 : 1.2f) || (RestFor < 0.3f && DownFor < 9) || !Clips || !Body) { return; }
		if (Fight.out()) { Fight.health = 40; Temper = ETemper::Flees; }
		const OrbitBodyFall::FRise R = OrbitBodyFall::Plan(*GetMesh(), *Clips);
		Body->HoldPose();
		OrbitBodyFall::Restore(*GetMesh(), *GetCapsuleComponent());
		GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		SetActorLocationAndRotation(R.Feet + FVector(0, 0, -OrbitBodyFall::BodyLow), FRotator(0, R.Yaw, 0), false, nullptr, ETeleportType::TeleportPhysics);
		GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		Body->Ask.Play(R.Clip, 0.3f, 1.1f);
		Body->Ask.bFeet = false;
		Body->BlendFromPhysics(0.45f);
		RisesFor = R.Clip ? R.Clip->Seconds / 1.1f : 0.1f;
		bDown = false;
		return;
	}
	if (bHeld || !Body) { return; }
	if (OrbitBodyFall::FStrike By; OrbitBodyFall::RunOver(*GetWorld(), GetActorLocation(), GetVelocity(), By))
	{
		if (By.Topples()) { Fight.harm(orbit::knockHarm(By.Hits)); Fall(By.Throw); return; }
		Body->Reel(By.Out, 0.6f, false);
		Pushed = By.Out * (By.Hits * 100 + 60);
	}
	const bool bLands = Fight.step(Dt);
	Jolt.Step(*GetMesh(), Dt);
	if (RisesFor > 0) { RisesFor -= Dt; Body->Ask.bFeet = RisesFor < 0.4f; if (RisesFor <= 0) { Body->Ask.Stand(0.3f); } return; }
	Think(Dt, bLands);
}

void AOrbitFightBody::Turn(const FVector& Way, float Dt)
{
	const float Yaw = float(GetActorRotation().Yaw);
	SetActorRotation(FRotator(0, Yaw + FMath::FInterpTo(0.0f, FMath::FindDeltaAngleDegrees(Yaw, float(Way.Rotation().Yaw)), Dt, 8.0f), 0));
}

FVector AOrbitFightBody::ToVerge() const
{
	const AOrbitTraffic* Traffic = AOrbitTraffic::Get(GetWorld());
	if (!Traffic) { return FVector::ZeroVector; }
	const orbit::RoadNet& Net = Traffic->Net();
	const orbit::Vec3 At = OrbitMap::FromUnreal(GetActorLocation());
	const orbit::Vec2 Here{At.x, At.z};
	if (Net.gap(Here, 2) > 0.3f) { return FVector::ZeroVector; }
	const orbit::RoadNet::Near Road = Net.nearest(Here, 15);
	if (Road.edge < 0) { return FVector::ZeroVector; }
	bool bLeft = Road.off > 0;
	if (!Net.verge(Road.edge, Road.s, bLeft).open) { bLeft = !bLeft; }
	if (!Net.verge(Road.edge, Road.s, bLeft).open) { return FVector::ZeroVector; }
	return (OrbitMap::ToUnreal(Net.beside(Road.edge, Road.s, bLeft)) - GetActorLocation()).GetSafeNormal2D() * 140;
}

void AOrbitFightBody::Think(float Dt, bool bLands)
{
	const APlayerController* C = GetWorld()->GetFirstPlayerController();
	AOrbitPlayer* Player = C ? Cast<AOrbitPlayer>(C->GetPawn()) : nullptr;
	UCharacterMovementComponent* M = GetCharacterMovement();
	Pushed = Pushed.GetClampedToMaxSize(FMath::Max(Pushed.Size() - Dt * 900, 0.0));
	FOrbitBodyAsk& Ask = Body->Ask;
	Ask.bFeet = true;
	Ask.Fists = Temper == ETemper::Fights ? 1 : 0;
	FVector Goes = FVector::ZeroVector;
	const float Cares = Temper == ETemper::Flees ? 2500 : 900;              // how near the player has to be
	if (Temper != ETemper::Stands && (!Player || FVector::DistXY(Player->GetActorLocation(), GetActorLocation()) >= Cares))
	{
		// In the road the traffic would wait for them for good.
		Goes = ToVerge();
		if (!Goes.IsZero()) { Turn(Goes, Dt); }
	}
	else if (Player && Temper != ETemper::Stands)
	{
		const FVector To = Player->GetActorLocation() - GetActorLocation();
		const float Far = float(To.Size2D());
		const FVector Way = To.GetSafeNormal2D() * (Temper == ETemper::Flees ? -1 : 1);
		Turn(Way, Dt);
		if (Temper == ETemper::Flees) { Goes = Way * 520; }
		else
		{
			const bool bCan = Player->GetDoing() == EOrbitDoing::Foot;
			Next -= Dt;
			Fight.guard = !Fight.striking() && Far < 220 && FMath::Fmod(GetWorld()->GetTimeSeconds() + GetUniqueID() * 0.37, 2.6) < 1.1;
			if (Far > 118) { Goes = Way * (Far > 300 ? 300 : 130); }
			else if (Far < 75) { Goes = Way * -90; }
			if (bCan && Next <= 0 && Far < 150)
			{
				const Blow Kind = Fight.next(FMath::FRand() < 0.2f);
				if (Fight.strike(Kind, LandsAfter(ClipOf(Clips, Kind), Kind), false)) { Ask.Play(ClipOf(Clips, Kind), 0.09f, orbit::facts(Kind).pace); Next = FMath::FRandRange(0.5f, 1.9f); }
			}
		}
		if (const std::optional<Blow> Now = Fight.blow())
		{
			const FOrbitClip* Its = ClipOf(Clips, *Now);
			const FOrbitFoe Me{1, Player->GetActorLocation() - FVector(0, 0, 92), 1};
			if (Its) { Aim(Ask, *GetMesh(), *Its, *Now, AimAt(Me, *Now), Fight.untilLands()); }
			if (Fight.untilLands() > 0) { Goes = Way * FMath::Clamp((Far - 85) / FMath::Max(Fight.untilLands(), 0.08f), -100.0f, 350.0f); }
			if (Its && bLands && Player->GetDoing() == EOrbitDoing::Foot)
			{
				const FVector Hits = GetMesh()->GetSocketLocation(Its->Bone), Miss = Hits - AimAt(Me, *Now);
				if (Miss.Size2D() < 45 && FMath::Abs(Miss.Z) < 45) { Player->TakeBlow({*Now, Way, Hits, this}); }
			}
		}
	}
	if (!Fight.striking()) { Ask.FreeLimbs(9); }
	if (Pushed.Size() > 20) { Goes = Pushed; }
	M->GroundFriction = M->BrakingDecelerationWalking = 0;
	if (M->IsMovingOnGround()) { M->Velocity = FMath::VInterpTo(FVector(M->Velocity.X, M->Velocity.Y, 0), Goes, Dt, Pushed.Size() > 20 ? 25 : 9); }
	Ask.Velocity = FVector(GetVelocity().X, GetVelocity().Y, 0);
	Ask.bLook = Player && Temper == ETemper::Fights;
	if (Player) { Ask.LookAt = Player->GetActorLocation() + FVector(0, 0, 66); }
	if (Fight.busy()) { return; }
	if (GetVelocity().Size2D() > 25 || Temper != ETemper::Fights) { Ask.Stand(0.2f); }
	else if (Fight.guard) { Ask.Keep(Clips->Find(TEXT("block")), 0.14f, 0); Ask.Time = 0.3f; }
	else { Ask.Keep(Clips->Find(TEXT("guard")), 0.22f); }
}
