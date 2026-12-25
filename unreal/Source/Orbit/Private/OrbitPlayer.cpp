#include "OrbitPlayer.h"

#include "Animation/AnimInstance.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkeletalMesh.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputActionValue.h"
#include "OrbitInput.h"
#include "OrbitSky.h"
#include "OrbitVehicle.h"
#include "OrbitWorld.h"

#include "EngineUtils.h"

AOrbitPlayer::AOrbitPlayer(const FObjectInitializer& Init) : Super(Init)
{
	PrimaryActorTick.bCanEverTick = true;
	bUseControllerRotationYaw = false;
	GetCapsuleComponent()->InitCapsuleSize(30, 90);
	UCharacterMovementComponent* M = GetCharacterMovement();
	M->bOrientRotationToMovement = true;
	M->RotationRate = FRotator(0, 520, 0);
	M->MaxWalkSpeed = Jog;
	M->MaxAcceleration = 900;
	M->BrakingDecelerationWalking = 1100;
	M->GroundFriction = 6;
	M->JumpZVelocity = 440;
	M->AirControl = 0.25f;
	M->GravityScale = 1.15f;
	M->MaxStepHeight = 45;
	M->SetWalkableFloorAngle(52);
	M->NavAgentProps.bCanCrouch = true;
	M->bEnablePhysicsInteraction = true;
	M->Mass = 70;
	GetMesh()->SetRelativeLocationAndRotation(FVector(0, 0, -90), FRotator(0, -90, 0));

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(RootComponent);
	Camera->SetUsingAbsoluteLocation(true);
	Camera->SetUsingAbsoluteRotation(true);
	Camera->FieldOfView = 75;
}

void AOrbitPlayer::BeginPlay()
{
	Super::BeginPlay();
	if (USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple")))
	{
		GetMesh()->SetSkeletalMesh(Body);
		if (UClass* Moves = LoadClass<UAnimInstance>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed.ABP_Unarmed_C"))) { GetMesh()->SetAnimInstanceClass(Moves); }
	}
	Head = GetActorLocation() + FVector(0, 0, 62);
}

void AOrbitPlayer::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	const APlayerController* P = Cast<APlayerController>(NewController);
	UOrbitInput* Input = UOrbitInput::Get(this);
	if (!P || !Input || !P->GetLocalPlayer()) { return; }
	if (UEnhancedInputLocalPlayerSubsystem* S = P->GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>()) { S->AddMappingContext(Input->Keys, 0); }
}

void AOrbitPlayer::SetupPlayerInputComponent(UInputComponent* Base)
{
	Super::SetupPlayerInputComponent(Base);
	UEnhancedInputComponent* C = Cast<UEnhancedInputComponent>(Base);
	const UOrbitInput* I = UOrbitInput::Get(this);
	if (!C || !I) { return; }
	C->BindAction(I->Move, ETriggerEvent::Triggered, this, &AOrbitPlayer::OnMove);
	C->BindActionValueLambda(I->Move, ETriggerEvent::Completed, [this](const FInputActionValue&) { Stick = FVector2D::ZeroVector; });
	C->BindAction(I->Look, ETriggerEvent::Triggered, this, &AOrbitPlayer::OnLook);
	C->BindAction(I->Turn, ETriggerEvent::Triggered, this, &AOrbitPlayer::OnTurn);
	C->BindAction(I->Zoom, ETriggerEvent::Triggered, this, &AOrbitPlayer::OnZoom);
	C->BindActionValueLambda(I->Run, ETriggerEvent::Started, [this](const FInputActionValue&) { bRun = true; });
	C->BindActionValueLambda(I->Run, ETriggerEvent::Completed, [this](const FInputActionValue&) { bRun = false; });
	C->BindActionValueLambda(I->Stroll, ETriggerEvent::Started, [this](const FInputActionValue&) { bStroll = true; });
	C->BindActionValueLambda(I->Stroll, ETriggerEvent::Completed, [this](const FInputActionValue&) { bStroll = false; });
	C->BindActionValueLambda(I->Jump, ETriggerEvent::Started, [this](const FInputActionValue&) { bBrakeByHand = true; if (!Riding) { Jump(); } });
	C->BindActionValueLambda(I->Jump, ETriggerEvent::Completed, [this](const FInputActionValue&) { bBrakeByHand = false; StopJumping(); });
	C->BindAction(I->Use, ETriggerEvent::Started, this, &AOrbitPlayer::OnUse);
	C->BindAction(I->Flip, ETriggerEvent::Started, this, &AOrbitPlayer::OnFlip);
	C->BindAction(I->View, ETriggerEvent::Started, this, &AOrbitPlayer::OnView);
	C->BindAction(I->Weather, ETriggerEvent::Started, this, &AOrbitPlayer::OnWeather);
	C->BindAction(I->Time, ETriggerEvent::Started, this, &AOrbitPlayer::OnTime);
}

void AOrbitPlayer::OnMove(const FInputActionValue& Value)
{
	Stick = Value.Get<FVector2D>().GetClampedToMaxSize(1);
}

void AOrbitPlayer::OnLook(const FInputActionValue& Value)
{
	const FVector2D V = Value.Get<FVector2D>();
	AddControllerYawInput(float(V.X) * 0.14f);
	AddControllerPitchInput(float(V.Y) * 0.14f);
	if (V.SizeSquared() > 1) { SinceLook = 0; }
}

void AOrbitPlayer::OnTurn(const FInputActionValue& Value)
{
	const FVector2D V = Value.Get<FVector2D>();
	const float Dt = GetWorld()->GetDeltaSeconds();
	AddControllerYawInput(float(V.X) * 150 * Dt);
	AddControllerPitchInput(float(V.Y) * 100 * Dt);
	if (V.SizeSquared() > 0.05) { SinceLook = 0; }
}

void AOrbitPlayer::OnZoom(const FInputActionValue& Value)
{
	Zoom = FMath::Clamp(Zoom - Value.Get<float>() * 40, 160.0f, 900.0f);
}

void AOrbitPlayer::OnView()
{
	Shot = (Shot + 1) % 3;
	GetMesh()->SetOwnerNoSee(Shot == 2);
}

void AOrbitPlayer::OnWeather()
{
	if (AOrbitSky* Sky = AOrbitSky::Get(GetWorld())) { Sky->SetWeather(EOrbitWeather((uint8(Sky->Weather) + 1) % 3)); }
}

void AOrbitPlayer::OnTime()
{
	if (AOrbitSky* Sky = AOrbitSky::Get(GetWorld())) { Sky->SetHour(Sky->Hour + 1); }
}

void AOrbitPlayer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Riding)
	{
		Drive(DeltaSeconds);
		return;
	}
	const float Push = float(Stick.Size());
	if (Push > 0.05f)
	{
		// The keyboard always gives a full push, which is a jog. A stick can ask for a walk.
		const float Pace = bStroll ? Walk : bRun ? Sprint : FMath::Lerp(Walk, Jog, FMath::Clamp((Push - 0.5f) * 2, 0.0f, 1.0f));
		UCharacterMovementComponent* M = GetCharacterMovement();
		M->MaxWalkSpeed = Pace;
		M->MaxAcceleration = GetVelocity().Size2D() < Jog ? 900 : 500;               // a sprint takes about a second to reach
		const FRotationMatrix Way(FRotator(0, GetControlRotation().Yaw, 0));
		AddMovementInput(Way.GetUnitAxis(EAxis::X) * Stick.Y + Way.GetUnitAxis(EAxis::Y) * Stick.X);
	}
	PlaceCamera(DeltaSeconds);
}

void AOrbitPlayer::PlaceCamera(float DeltaSeconds)
{
	const FRotator Look = GetControlRotation();
	const FVector Eyes = GetActorLocation() + FVector(0, 0, 72);
	if (Shot == 2)
	{
		Camera->SetWorldLocationAndRotation(Eyes + FRotationMatrix(FRotator(0, GetActorRotation().Yaw, 0)).GetUnitAxis(EAxis::X) * 12, Look);
		return;
	}
	// The body may jerk up a step; the camera glides. Sideways it follows closely.
	const FVector To = GetActorLocation() + FVector(0, 0, 62);
	Head.X = FMath::FInterpTo(Head.X, To.X, DeltaSeconds, 18.0);
	Head.Y = FMath::FInterpTo(Head.Y, To.Y, DeltaSeconds, 18.0);
	Head.Z = FMath::FInterpTo(Head.Z, To.Z, DeltaSeconds, 9.0);
	if (FVector::DistSquared(Head, To) > FMath::Square(300.0)) { Head = To; }

	const FRotationMatrix Way(Look);
	const float Behind = Shot == 1 ? Zoom * 2.2f : Zoom;
	const FVector Shoulder = Way.GetUnitAxis(EAxis::Y) * (Shot == 1 ? 0 : 38);
	const FVector Goal = Head + Shoulder - Way.GetUnitAxis(EAxis::X) * Behind + FVector(0, 0, 14);
	FHitResult Hit;
	FCollisionQueryParams Skip(SCENE_QUERY_STAT(OrbitCamera), false, this);
	const bool bBlocked = GetWorld()->SweepSingleByChannel(Hit, Head, Goal, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(14), Skip);
	const float Free = bBlocked ? FMath::Max(Hit.Time, 0.08f) : 1;
	// In at once, so that no wall is ever between the eye and the body; out slowly, once the way has been free for a moment.
	Near = bBlocked ? 0 : Near + DeltaSeconds;
	if (Free < Share) { Share = Free; }
	else if (bBlocked || Near > 0.25f) { Share = FMath::FInterpTo(Share, Free, DeltaSeconds, 4.0f); }
	Camera->SetWorldLocationAndRotation(FMath::Lerp(Head, Goal, Share), Look);
	GetMesh()->SetOwnerNoSee(Share * Behind < 45);
}

// ---- Vehicles --------------------------------------------------------------------------------------------------------------------------

void AOrbitPlayer::OnUse()
{
	if (Riding) { GetOut(); return; }
	if (AOrbitVehicle* V = VehicleInReach()) { GetIn(V); }
}

void AOrbitPlayer::OnFlip()
{
	if (!Riding || FMath::Abs(Riding->SpeedKmh()) > 10) { return; }
	orbit::vehicle::raise(Riding->State);
	const float Nose = float(Riding->Nose().Rotation().Yaw);
	Riding->SetActorLocationAndRotation(Riding->GetActorLocation() + FVector(0, 0, 40), OrbitVehicleAxes::FromNoseYaw(Nose), false, nullptr, ETeleportType::ResetPhysics);
}

AOrbitVehicle* AOrbitPlayer::VehicleInReach() const
{
	AOrbitVehicle* Best = nullptr;
	double Nearest = 180;                                       // centimetres from the side of the vehicle
	for (TActorIterator<AOrbitVehicle> It(GetWorld()); It; ++It)
	{
		const orbit::Vec3 Size = It->Shape().size;
		const FVector At = It->GetActorTransform().InverseTransformPositionNoScale(GetActorLocation());
		const FVector Outside(FMath::Max(FMath::Abs(At.X) - Size.x * 50, 0.0), FMath::Max(FMath::Abs(At.Y) - Size.z * 50, 0.0), FMath::Max(FMath::Abs(At.Z) - 200, 0.0));
		if (Outside.Size() < Nearest)
		{
			Nearest = Outside.Size();
			Best = *It;
		}
	}
	return Best;
}

void AOrbitPlayer::GetIn(AOrbitVehicle* Vehicle)
{
	Riding = Vehicle;
	if (Vehicle->GetMode() == EOrbitVehicleMode::Guided) { Vehicle->SetMode(EOrbitVehicleMode::Free, Vehicle->Nose() * Vehicle->State.speed * 100); }
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	SetActorEnableCollision(false);
	const orbit::Vec3 Seat = Vehicle->Shape().driver;
	AttachToActor(Vehicle, FAttachmentTransformRules::KeepWorldTransform);
	SetActorRelativeLocation(OrbitMap::ToUnreal(Seat));
	SetActorRelativeRotation(FRotator(0, -90, 0));
	GetMesh()->SetVisibility(false, true);                       // until there is a sitting pose
	CarEye = Camera->GetComponentLocation();
	SinceLook = 10;
}

void AOrbitPlayer::GetOut()
{
	AOrbitVehicle* V = Riding;
	if (!V) { return; }
	const FVector Speed = V->GetVelocity();
	V->Controls = {};
	V->Controls.handbrake = true;
	Riding = nullptr;
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	// The driver sits on the right. If a wall is there, the other side, then behind, then on the roof.
	const orbit::Vec3 Size = V->Shape().size, Seat = V->Shape().driver;
	const float Side = Size.x * 50 + 45;
	const FVector Places[] = {{Side, Seat.z * 100, 100}, {-Side, Seat.z * 100, 100}, {0, Size.z * 50 + 60, 100}, {0, 0, Size.y * 100 + 100}};
	const FCollisionShape Shape = GetCapsuleComponent()->GetCollisionShape();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(OrbitGetOut), false, this);
	for (const FVector& P : Places)
	{
		FVector At = V->GetActorTransform().TransformPositionNoScale(P);
		FHitResult Down;
		if (GetWorld()->LineTraceSingleByChannel(Down, At + FVector(0, 0, 60), At - FVector(0, 0, 250), ECC_Pawn, Params)) { At.Z = Down.ImpactPoint.Z + 94; }
		if (!GetWorld()->OverlapBlockingTestByChannel(At, FQuat::Identity, ECC_Pawn, Shape, Params))
		{
			SetActorLocationAndRotation(At, FRotator(0, V->Nose().Rotation().Yaw, 0), false, nullptr, ETeleportType::ResetPhysics);
			break;
		}
	}
	SetActorEnableCollision(true);
	GetMesh()->SetVisibility(true, true);
	GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	GetCharacterMovement()->Velocity = Speed;
	Head = GetActorLocation() + FVector(0, 0, 62);
}

void AOrbitPlayer::Drive(float DeltaSeconds)
{
	if (!IsValid(Riding)) { Riding = nullptr; return; }
	orbit::vehicle::Controls& C = Riding->Controls;
	orbit::vehicle::pedals(C, float(Stick.Y), Riding->State.speed);
	C.steer = float(Stick.X);
	C.handbrake = bBrakeByHand;
	PlaceCarCamera(DeltaSeconds);
}

void AOrbitPlayer::PlaceCarCamera(float DeltaSeconds)
{
	SinceLook += DeltaSeconds;
	const orbit::Vec3 Size = Riding->Shape().size;
	const FVector Middle = Riding->GetActorLocation() + FVector(0, 0, Size.y * 78);
	const float Speed = FMath::Abs(Riding->State.speed);
	// Left alone, the view swings back behind the vehicle, faster at speed. In reverse it looks where the vehicle goes.
	if (SinceLook > 1.2f && Speed > 1.5f)
	{
		const float Behind = float(Riding->Nose().Rotation().Yaw) + (Riding->State.speed < -1.5f ? 180 : 0);
		FRotator Look = GetControlRotation();
		Look.Yaw = FMath::FInterpTo(Look.Yaw, Look.Yaw + FRotator::NormalizeAxis(Behind - Look.Yaw), DeltaSeconds, FMath::Clamp(Speed * 0.25f, 0.8f, 3.5f));
		Look.Pitch = FMath::FInterpTo(FRotator::NormalizeAxis(Look.Pitch), -9.0f, DeltaSeconds, 1.5f);
		if (Controller) { Controller->SetControlRotation(Look); }
	}
	const FRotator Look = GetControlRotation();
	if (Shot == 2)
	{
		const FVector Eyes = Riding->GetActorTransform().TransformPositionNoScale(OrbitMap::ToUnreal(Riding->Shape().driver) + FVector(0, -8, 68));
		Camera->SetWorldLocationAndRotation(Eyes, Look);
		Camera->SetFieldOfView(80);
		return;
	}
	const float Far = (Size.z * 100 * 0.95f + 190) * (Shot == 1 ? 1.6f : 1.0f);
	const FVector Wish = Middle - Look.Vector() * Far + FVector(0, 0, 35);
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(OrbitCarCamera), false, this);
	Params.AddIgnoredActor(Riding);
	const bool bBlocked = GetWorld()->SweepSingleByChannel(Hit, Middle, Wish, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(16), Params);
	CarEye = bBlocked ? Hit.Location : Wish;
	Camera->SetWorldLocationAndRotation(CarEye, Look);
	Camera->SetFieldOfView(FMath::FInterpTo(Camera->FieldOfView, 75 + FMath::Clamp(Speed - 12, 0.0f, 20.0f) * 0.6f, DeltaSeconds, 2.0f));
}
