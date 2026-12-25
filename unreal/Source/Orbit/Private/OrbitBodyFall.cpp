// The player falls, lies, gets up again, or wakes up at the clinic.
#include "OrbitBodyFall.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "OrbitBody.h"
#include "OrbitBoarding.h"
#include "OrbitClimb.h"
#include "OrbitLog.h"
#include "OrbitPlayer.h"
#include "OrbitVehicle.h"
#include "OrbitWorld.h"

using OrbitBodyFall::BodyLow;

namespace
{
/** Which way the front of the body looks, from a bone that hangs in the physics. */
FVector FrontOf(const USkeletalMeshComponent& Mesh, FName Bone)
{
	const FReferenceSkeleton& Skeleton = Mesh.GetSkeletalMeshAsset()->GetRefSkeleton();
	FQuat Rest = FQuat::Identity;
	for (int32 B = Skeleton.FindBoneIndex(Bone); B != INDEX_NONE; B = Skeleton.GetParentIndex(B)) { Rest = Skeleton.GetRefBonePose()[B].GetRotation() * Rest; }
	return Mesh.GetSocketQuaternion(Bone).RotateVector(Rest.UnrotateVector(FVector::RightVector));
}
}

void OrbitBodyFall::Drop(USkeletalMeshComponent& Mesh, const FVector& Speed)
{
	Mesh.SetCollisionProfileName(TEXT("Ragdoll"));
	Mesh.SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Mesh.DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);          // else each move of the capsule puts the limbs back into the pose
	Mesh.SetSimulatePhysics(true);
	Mesh.SetAllBodiesPhysicsBlendWeight(1);
	// A body that begins to fall half inside a vehicle is let out of it slowly and not shot out.
	for (FBodyInstance* Part : Mesh.Bodies) { Part->SetMaxDepenetrationVelocity(120); }
	Mesh.SetAllPhysicsLinearVelocity(Speed.GetClampedToMaxSize(2200));
	Mesh.WakeAllRigidBodies();
}

void OrbitBodyFall::Restore(USkeletalMeshComponent& Mesh, USceneComponent& On)
{
	Mesh.SetSimulatePhysics(false);
	Mesh.SetAllBodiesPhysicsBlendWeight(0);
	Mesh.SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh.AttachToComponent(&On, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	Mesh.SetRelativeLocationAndRotation(FVector(0, 0, BodyLow), FRotator(0, -90, 0));
}

OrbitBodyFall::FRise OrbitBodyFall::Plan(const USkeletalMeshComponent& Mesh, const UOrbitClips& Clips)
{
	const bool bOnBack = (FrontOf(Mesh, TEXT("pelvis")) + FrontOf(Mesh, TEXT("spine_04"))).Z > 0;
	FRise Out;
	Out.Clip = Clips.Find(bOnBack ? TEXT("get_up_back") : TEXT("get_up_front"));
	const FVector Hips = Mesh.GetSocketLocation(TEXT("pelvis")), Head = (Mesh.GetSocketLocation(TEXT("head")) - Hips).GetSafeNormal2D();
	// The movement begins with the head in some direction from the hips; the body turns so that it is the one the physics left.
	Out.Yaw = float(Head.Rotation().Yaw) - (Out.Clip ? Out.Clip->Way : 0);
	Out.Feet = Hips;
	FHitResult Floor;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(OrbitGetUp), false, Mesh.GetOwner());
	if (Mesh.GetWorld()->LineTraceSingleByChannel(Floor, Hips + FVector(0, 0, 40), Hips - FVector(0, 0, 160), ECC_Pawn, Params)) { Out.Feet.Z = Floor.ImpactPoint.Z; }
	return Out;
}

bool OrbitBodyFall::RunOver(const UWorld& World, const FVector& Here, const FVector& Speed, FStrike& Out)
{
	constexpr double Wide = 33, Half = 90;                                                     // of a body that stands
	for (TActorIterator<AOrbitVehicle> It(&World); It; ++It)
	{
		if (It->IsHidden() || FVector::DistSquared(It->GetActorLocation(), Here) > FMath::Square(1000.0)) { continue; }
		const FVector Goes = It->GetMode() == EOrbitVehicleMode::Guided ? It->Nose() * It->State.speed * 100 : It->GetVelocity();
		if (Goes.SizeSquared2D() < 150 * 150) { continue; }
		const FVector Meets = Goes - Speed;
		const orbit::Vec3 Size = It->Shape().size;
		const FVector At = It->GetActorTransform().InverseTransformPositionNoScale(Here);
		// Reach out a little further than the capsule, and as far as it comes in a frame and a half: else the capsule stops the vehicle before it counts as a hit.
		const FVector Comes = It->GetActorTransform().InverseTransformVectorNoScale(Meets).GetAbs() * FMath::Min(World.GetDeltaSeconds(), 0.1f) * 1.5;
		if (FMath::Abs(At.X) > Size.x * 50 + Wide + Comes.X || FMath::Abs(At.Y) > Size.z * 50 + Wide + Comes.Y || At.Z < -120 || At.Z - Half > Size.y * 100) { continue; }
		// Only the side that comes nearer hits. Out of the middle of the box counts as the front or the back.
		Out.Out = It->GetActorTransform().TransformVectorNoScale(FMath::Abs(At.X) - Size.x * 50 > FMath::Abs(At.Y) - Size.z * 50 ? FVector(FMath::Sign(At.X), 0, 0) : FVector(0, FMath::Sign(At.Y), 0));
		Out.Hits = float(Meets | Out.Out) * 0.01f;
		if (Out.Hits < 1.2f) { continue; }
		// A bonnet takes the legs away: the body goes up and along, a little slower than the vehicle.
		Out.Throw = (Goes.GetSafeNormal() * 0.6 + Out.Out * 0.4) * FMath::Min(Out.Hits, 16.0f) * 80 + FVector(0, 0, FMath::Min(Out.Hits * 20, 260.0f));
		return true;
	}
	return false;
}

void AOrbitPlayer::HurtBy(float Harm)
{
	Fight.harm(Harm);
	Hurt = 1;
	OnNoise.Broadcast(EOrbitNoise::Hurt, GetActorLocation(), FMath::Clamp(Harm / 40, 0.2f, 1.0f));
}

void AOrbitPlayer::KnockDown(const FVector& Speed, float Harm)
{
	if (Doing == EOrbitDoing::Down) { return; }
	if (Harm > 0) { HurtBy(Harm); }
	Fight.stop();
	if (Jolt.Left > 0) { Jolt.End(*GetMesh()); }
	Pushed = FVector::ZeroVector;
	if (Boarding->Now() != FOrbitBoarding::EStep::None) { Boarding->Cancel(*this); }
	if (Riding || GetAttachParentActor()) { LetGo(); }
	if (Climbing->Going()) { Climbing->Drop(); }
	Doing = EOrbitDoing::Down;
	Acted = nullptr;
	DownFor = RestFor = 0;
	UCharacterMovementComponent* M = GetCharacterMovement();
	M->StopMovementImmediately();
	M->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (Body) { Body->Ask.FreeLimbs(20); }
	OrbitBodyFall::Drop(*GetMesh(), Speed);
}

void AOrbitPlayer::Lies(float Dt)
{
	DownFor += Dt;
	const USkeletalMeshComponent* Mesh = GetMesh();
	const FVector Hips = Mesh->GetSocketLocation(TEXT("pelvis"));
	SetActorLocation(Hips + FVector(0, 0, 60), false, nullptr, ETeleportType::TeleportPhysics);      // the world and the camera follow
	RestFor = Mesh->GetPhysicsLinearVelocity(TEXT("pelvis")).Size() < 18 ? RestFor + Dt : 0;
	const bool bDeep = WaterOver(Hips) > 20;
	if (bDeep) { GetMesh()->SetAllPhysicsLinearVelocity(Mesh->GetPhysicsLinearVelocity(TEXT("pelvis")) * FMath::Exp(-Dt * 3) + FVector(0, 0, 60 * Dt)); }

	if (Fight.out())
	{
		if (!bPassedOut)
		{
			bPassedOut = true;
			OnPassedOut.Broadcast();
		}
		APlayerController* P = Cast<APlayerController>(Controller);
		if (P && P->PlayerCameraManager && DownFor > 2.2f && DownFor - Dt <= 2.2f) { P->PlayerCameraManager->StartCameraFade(0, 1, 1.4f, FLinearColor::Black, false, true); }
		if (DownFor > 4) { WakeAtClinic(); }
		return;
	}
	if (bDeep && DownFor > 1.5f)
	{
		EndPhysics();
		SetActorLocation(Hips + FVector(0, 0, 40), false, nullptr, ETeleportType::TeleportPhysics);
		StartSwim();
	}
	else if ((DownFor > 0.9f && RestFor > 0.25f) || DownFor > 7) { GetUp(); }
}

/** The capsule and the walking take over again. The body hangs on the capsule as before. */
void AOrbitPlayer::EndPhysics()
{
	OrbitBodyFall::Restore(*GetMesh(), *GetCapsuleComponent());
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	StepOff = Dip = DipSpeed = 0;
	SpeedWas = FVector::ZeroVector;
}

void AOrbitPlayer::GetUp()
{
	if (!Clips || !Body) { EndPhysics(); Doing = EOrbitDoing::Foot; GetCharacterMovement()->SetMovementMode(MOVE_Falling); return; }
	const OrbitBodyFall::FRise R = OrbitBodyFall::Plan(*GetMesh(), *Clips);
	Body->HoldPose();
	EndPhysics();
	SetActorLocationAndRotation(R.Feet + FVector(0, 0, -BodyLow), FRotator(0, R.Yaw, 0), false, nullptr, ETeleportType::TeleportPhysics);
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	if (!R.Clip) { Doing = EOrbitDoing::Foot; return; }
	Act(R.Clip->Name, 0.3f, 1.25f, 1, false);
	ActYaw = R.Yaw;
	Doing = EOrbitDoing::Rise;
	Body->Ask.bFeet = false;
	Body->BlendFromPhysics(0.45f);
}

void AOrbitPlayer::Rises(float Dt)
{
	Acts(Dt);
	if (Body && Acted) { Body->Ask.bFeet = ActTime / Acted->Seconds > 0.8f; }
}

void AOrbitPlayer::WakeAtClinic()
{
	const AOrbitWorld* World = AOrbitWorld::Get(GetWorld());
	const FOrbitPlace* Best = nullptr;
	const FVector Here = GetActorLocation();
	const auto Look = [&](const TArray<FOrbitPlace>& Places)
	{
		for (const FOrbitPlace& P : Places)
		{
			if (!(P.Kind.Contains(TEXT("clinic")) || P.Kind.Contains(TEXT("hospital")) || P.Kind.Contains(TEXT("doctor")) || P.Name.Contains(TEXT("hospital")))) { continue; }
			if (!Best || FVector::DistSquared2D(P.At, Here) < FVector::DistSquared2D(Best->At, Here)) { Best = &P; }
		}
	};
	if (World) { Look(World->Info().Landmarks); Look(World->Info().Places); }
	Fight.health = 60;
	Breath.left = 1;
	bPassedOut = false;
	Hurt = 0;
	const FVector To = Best ? Best->At : Here;
	if (Best && World) { const_cast<AOrbitWorld*>(World)->LoadNow(To); }
	Travel(FVector(To.X, To.Y, World ? World->GroundHeight(To.X, To.Y) : To.Z), Best ? Best->Yaw : 0);
	UE_LOG(LogOrbit, Display, TEXT("Wakes up at %s"), Best ? *Best->Name : TEXT("the same place"));
	if (APlayerController* P = Cast<APlayerController>(Controller); P && P->PlayerCameraManager) { P->PlayerCameraManager->StartCameraFade(1, 0, 1.8f, FLinearColor::Black, false, false); }
}

void AOrbitPlayer::Travel(const FVector& Ground, float Yaw)
{
	if (Riding)
	{
		Riding->Travel(Ground, Yaw);
		NoseWas = Yaw;
		RideSpeed = FVector::ZeroVector;                                                            // or the next frame would count as a crash
	}
	else
	{
		if (Boarding->Now() != FOrbitBoarding::EStep::None) { Boarding->Cancel(*this); LetGo(); }
		if (Doing == EOrbitDoing::Down) { EndPhysics(); }
		if (Climbing->Going()) { Climbing->Drop(); }
		// Beside a wall or a parked vehicle rather than in it.
		FVector At = Ground + FVector(0, 0, 100);
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(OrbitTravel), false, this);
		const FCollisionShape Shape = GetCapsuleComponent()->GetCollisionShape();
		for (int32 N = 0; N < 80; ++N)
		{
			const FVector Try = Ground + FRotator(0, N * 45 + N / 8 * 20, 0).Vector() * (N == 0 ? 0 : (N / 8 + 1) * 120);
			FHitResult Floor;
			if (!GetWorld()->LineTraceSingleByChannel(Floor, Try + FVector(0, 0, 150), Try - FVector(0, 0, 300), ECC_Pawn, Params) || Floor.bStartPenetrating) { continue; }
			const FVector Stand = Floor.ImpactPoint + FVector(0, 0, 95);
			if (GetWorld()->OverlapBlockingTestByChannel(Stand, FQuat::Identity, ECC_Pawn, Shape, Params)) { continue; }
			At = Stand;
			break;
		}
		SetActorLocationAndRotation(At, FRotator(0, Yaw, 0), false, nullptr, ETeleportType::ResetPhysics);
		GetCharacterMovement()->SetMovementMode(MOVE_Falling);
		GetCharacterMovement()->Velocity = FVector::ZeroVector;
		Doing = EOrbitDoing::Foot;
		Acted = nullptr;
		if (Body) { Body->Ask.Stand(0); Body->Ask.FreeLimbs(20); }
		if (Fight.out())
		{
			// Away before anybody came to help: as well as after the clinic, and no longer in the dark.
			Fight.health = 60;
			bPassedOut = false;
			if (const APlayerController* P = Cast<APlayerController>(Controller); P && P->PlayerCameraManager) { P->PlayerCameraManager->StopCameraFade(); }
		}
	}
	StepOff = Dip = DipSpeed = 0;
	SpeedWas = FVector::ZeroVector;
	if (Controller) { Controller->SetControlRotation(FRotator(-8, Yaw, 0)); }
	View.Cut();
}
