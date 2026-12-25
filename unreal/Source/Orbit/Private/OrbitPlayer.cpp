#include "OrbitPlayer.h"

#include "Camera/CameraTypes.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputActionValue.h"
#include "OrbitBoarding.h"
#include "OrbitBody.h"
#include "OrbitClimb.h"
#include "OrbitInput.h"
#include "OrbitLog.h"
#include "OrbitPersonLook.h"
#include "OrbitSky.h"
#include "OrbitVehicle.h"
#include "OrbitWorld.h"

namespace moves = orbit::moves;

namespace
{
constexpr float Half = 90, Skin = 2.2f;          // of the capsule, and how far it floats above the ground
constexpr float BodyLow = -Half - Skin;
}

AOrbitPlayer::AOrbitPlayer(const FObjectInitializer& Init) : Super(Init), Climbing(MakeUnique<FOrbitClimb>()), Boarding(MakeUnique<FOrbitBoarding>())
{
	PrimaryActorTick.bCanEverTick = true;
	bUseControllerRotationYaw = false;
	GetCapsuleComponent()->InitCapsuleSize(30, Half);
	UCharacterMovementComponent* M = GetCharacterMovement();
	M->bOrientRotationToMovement = true;
	M->MaxWalkSpeed = Jog;
	M->JumpZVelocity = 440;
	M->AirControl = 0.25f;
	M->GravityScale = 1.15f;
	M->MaxStepHeight = 45;
	M->SetWalkableFloorAngle(52);
	M->bEnablePhysicsInteraction = true;
	M->Mass = 70;
	M->bUseFlatBaseForFloorChecks = true;        // does not slide off the edge of a kerb
	USkeletalMeshComponent* Shown = GetMesh();
	Shown->SetRelativeLocationAndRotation(FVector(0, 0, BodyLow), FRotator(0, -90, 0));
	Shown->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Shown->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

AOrbitPlayer::AOrbitPlayer(FVTableHelper& Helper) : Super(Helper) {}
AOrbitPlayer::~AOrbitPlayer() = default;

void AOrbitPlayer::BeginPlay()
{
	Super::BeginPlay();
	Clips = UOrbitClips::Get(this);
	Body = UOrbitBody::Wear(*GetMesh(), TEXT("player_body"));
	FOrbitPersonLook Look;                                                     // the blue shirt and the jeans of the pictures
	Look.Skin = FVector4f(0.60f, 0.58f, 0.57f, 0);
	Look.Upper = Look.Lower = Look.Second = Look.Face = FVector4f(0, 0, 0, 0);              // the fourth number is how much of another colour there is
	Look.Dress(*GetMesh());
	OnCharacterMovementUpdated.AddDynamic(this, &AOrbitPlayer::OnMoved);
}

const FOrbitClip* AOrbitPlayer::Clip(FName Name) const { return Clips ? Clips->Find(Name) : nullptr; }

// ---- Keys ------------------------------------------------------------------------------------------------------------------------------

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
	C->BindActionValueLambda(I->Move, ETriggerEvent::Triggered, [this](const FInputActionValue& V) { Hands.Stick = V.Get<FVector2D>().GetClampedToMaxSize(1); });
	C->BindActionValueLambda(I->Move, ETriggerEvent::Completed, [this](const FInputActionValue&) { Hands.Stick = FVector2D::ZeroVector; });
	C->BindAction(I->Look, ETriggerEvent::Triggered, this, &AOrbitPlayer::OnLook);
	C->BindAction(I->Turn, ETriggerEvent::Triggered, this, &AOrbitPlayer::OnTurn);
	C->BindActionValueLambda(I->Zoom, ETriggerEvent::Triggered, [this](const FInputActionValue& V) { View.Closer(V.Get<float>() * 40); });
	const auto Held = [this, C](const UInputAction* Action, bool FOrbitHands::* Key)
	{
		C->BindActionValueLambda(Action, ETriggerEvent::Started, [this, Key](const FInputActionValue&) { Hands.*Key = true; });
		C->BindActionValueLambda(Action, ETriggerEvent::Completed, [this, Key](const FInputActionValue&) { Hands.*Key = false; });
	};
	Held(I->Run, &FOrbitHands::bRun);
	Held(I->Stroll, &FOrbitHands::bStroll);
	Held(I->Guard, &FOrbitHands::bGuard);
	Held(I->Jump, &FOrbitHands::bJump);
	Held(I->Horn, &FOrbitHands::bHorn);
	C->BindAction(I->Jump, ETriggerEvent::Started, this, &AOrbitPlayer::PressJump);
	C->BindAction(I->Use, ETriggerEvent::Started, this, &AOrbitPlayer::PressUse);
	C->BindAction(I->Flip, ETriggerEvent::Started, this, &AOrbitPlayer::PressFlip);
	C->BindActionValueLambda(I->Attack, ETriggerEvent::Started, [this](const FInputActionValue&) { PressAttack(false); });
	C->BindActionValueLambda(I->Kick, ETriggerEvent::Started, [this](const FInputActionValue&) { PressAttack(true); });
	C->BindActionValueLambda(I->Lights, ETriggerEvent::Started, [this](const FInputActionValue&) { if (Riding) { Riding->bLights = !Riding->bLights; } });
	C->BindAction(I->View, ETriggerEvent::Started, this, &AOrbitPlayer::OnView);
	C->BindAction(I->Weather, ETriggerEvent::Started, this, &AOrbitPlayer::OnWeather);
	C->BindAction(I->Time, ETriggerEvent::Started, this, &AOrbitPlayer::OnTime);
}

void AOrbitPlayer::OnLook(const FInputActionValue& Value)
{
	const FVector2D V = Value.Get<FVector2D>();
	AddControllerYawInput(float(V.X) * 0.14f * View.Settings.MouseSpeed);
	AddControllerPitchInput(float(V.Y) * 0.14f * View.Settings.MouseSpeed * (View.Settings.bInvert ? -1 : 1));
	if (V.SizeSquared() > 1) { SinceLook = 0; }
}

void AOrbitPlayer::OnTurn(const FInputActionValue& Value)
{
	const FVector2D V = Value.Get<FVector2D>();
	const float Dt = GetWorld()->GetDeltaSeconds() * View.Settings.StickSpeed;
	AddControllerYawInput(float(V.X) * 150 * Dt);
	AddControllerPitchInput(float(V.Y) * 100 * Dt * (View.Settings.bInvert ? -1 : 1));
	if (V.SizeSquared() > 0.05) { SinceLook = 0; }
}

void AOrbitPlayer::OnView()
{
	View.Shot = EOrbitShot((uint8(View.Shot) + 1) % uint8(EOrbitShot::Count));
}

void AOrbitPlayer::OnWeather()
{
	if (AOrbitSky* Sky = AOrbitSky::Get(GetWorld())) { Sky->SetWeather(EOrbitWeather((uint8(Sky->Weather) + 1) % 3)); }
}

void AOrbitPlayer::OnTime()
{
	if (AOrbitSky* Sky = AOrbitSky::Get(GetWorld())) { Sky->SetHour(Sky->Hour + 1); }
}

void AOrbitPlayer::PressJump()
{
	const FVector Way = StickWay();
	const FVector Toward = Way.SizeSquared() > 0.09 ? Way : GetActorForwardVector();
	switch (Doing)
	{
	case EOrbitDoing::Foot:
	{
		const bool bGround = GetCharacterMovement()->IsMovingOnGround();
		if (Fight.guard && bGround)
		{
			// With the fists up it is a step aside.
			if (!Fight.dodge()) { return; }
			const bool bLeft = Way.SizeSquared() > 0.09 ? (Way | GetActorRightVector()) < 0 : FMath::RandBool();
			DodgeWay = Way.SizeSquared() > 0.09 ? Way.GetSafeNormal2D() : GetActorRightVector() * (bLeft ? -1 : 1);
			if (Body) { Body->Ask.Play(Clip(bLeft ? TEXT("dodge_left") : TEXT("dodge_right")), 0.08f, 1.5f); }
			return;
		}
		if (Fight.busy()) { return; }
		// Strolling to the edge of a roof and jump: climb down.
		if (bGround && Hands.bStroll && Climbing->Lower(*this, Toward)) { TryClimb(FVector::ZeroVector, 0, true); return; }
		if (TryClimb(Toward, 0.35f, true) || !bGround) { return; }
		Jump();
		bJumped = true;
		if (Body) { Body->Ask.Play(Clip(TEXT("jump")), 0.1f, 1.35f, 0.12f); }
		OnNoise.Broadcast(EOrbitNoise::Jump, FeetAt(), 0.4f);
		return;
	}
	case EOrbitDoing::Swim: TryClimb(Toward, 0.35f, false); return;
	default: return;                                                          // Climbs() and Drives() look at the key themselves
	}
}

void AOrbitPlayer::PressUse()
{
	if (Doing == EOrbitDoing::Ride) { GetOut(); return; }
	if (Doing != EOrbitDoing::Foot && Doing != EOrbitDoing::Swim) { return; }
	AOrbitVehicle* V = VehicleInReach();
	if (!V || !Body || GetCharacterMovement()->IsFalling()) { return; }
	Fight.stop();
	Doing = EOrbitDoing::Board;
	Boarding->Enter(*this, *V);
}

void AOrbitPlayer::PressFlip()
{
	if (!Riding || FMath::Abs(Riding->SpeedKmh()) > 10) { return; }
	orbit::vehicle::raise(Riding->State);
	const float Nose = float(Riding->Nose().Rotation().Yaw);
	Riding->SetActorLocationAndRotation(Riding->GetActorLocation() + FVector(0, 0, 40), OrbitVehicleAxes::FromNoseYaw(Nose), false, nullptr, ETeleportType::ResetPhysics);
}

FVector AOrbitPlayer::StickWay() const
{
	const FRotationMatrix Way(FRotator(0, GetControlRotation().Yaw, 0));
	return Way.GetUnitAxis(EAxis::X) * Hands.Stick.Y + Way.GetUnitAxis(EAxis::Y) * Hands.Stick.X;
}

// ---- Each frame ------------------------------------------------------------------------------------------------------------------------

FVector AOrbitPlayer::FeetAt() const { return GetActorLocation() - FVector(0, 0, Half + Skin); }

FVector AOrbitPlayer::HipsAt() const
{
	return Doing == EOrbitDoing::Down || Doing == EOrbitDoing::Rise || Doing == EOrbitDoing::Board ? GetMesh()->GetSocketLocation(TEXT("pelvis")) : GetActorLocation();
}

float AOrbitPlayer::WaterOver(const FVector& Place) const
{
	const AOrbitWorld* World = AOrbitWorld::Get(GetWorld());
	return World ? World->GroundFacts(Place.X, Place.Y).WaterLevel * 100 - float(Place.Z) : -1e5f;
}

void AOrbitPlayer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);
	SinceLook += Dt;
	Hurt = FMath::Max(Hurt - Dt * 1.4f, 0.0f);
	SinceTry += Dt;
	if (Fight.step(Dt) && Doing == EOrbitDoing::Foot) { Lands(); }
	Breath.step(Dt, Doing == EOrbitDoing::Ride ? 0 : float(GetVelocity().Size2D()) * 0.01f, Doing == EOrbitDoing::Swim);
	if ((Doing == EOrbitDoing::Foot || Doing == EOrbitDoing::Act || Doing == EOrbitDoing::Rise || Doing == EOrbitDoing::Swim) && HitByVehicle()) { return; }
	switch (Doing)
	{
	case EOrbitDoing::Foot: OnFoot(Dt); break;
	case EOrbitDoing::Act: Acts(Dt); break;
	case EOrbitDoing::Climb: Climbs(Dt); break;
	case EOrbitDoing::Swim: Swims(Dt); break;
	case EOrbitDoing::Down: Lies(Dt); break;
	case EOrbitDoing::Rise: Rises(Dt); break;
	case EOrbitDoing::Board: Boards(Dt); break;
	case EOrbitDoing::Ride: Drives(Dt); break;
	}
	// Fell through a gap: back onto the ground.
	if (const AOrbitWorld* World = AOrbitWorld::Get(GetWorld()); World && GetActorLocation().Z < World->GroundHeight(GetActorLocation().X, GetActorLocation().Y) - 2500)
	{
		UE_LOG(LogOrbit, Warning, TEXT("The player fell out of the world at %s"), *GetActorLocation().ToString());
		Travel(FVector(GetActorLocation().X, GetActorLocation().Y, World->GroundHeight(GetActorLocation().X, GetActorLocation().Y)), float(GetActorRotation().Yaw));
	}
}

/** The walking component has moved the capsule. It takes a step at once; the body takes a moment for it. */
void AOrbitPlayer::Moved(float DeltaSeconds, FVector OldLocation, FVector OldVelocity)
{
	const UCharacterMovementComponent* M = GetCharacterMovement();
	const FVector Way = GetActorLocation() - OldLocation;
	if (M->IsMovingOnGround() && Way.SizeSquared() < 100 * 100)
	{
		const FVector N = M->CurrentFloor.HitResult.ImpactNormal;
		const double Slope = N.Z > 0.3 ? -(N.X * Way.X + N.Y * Way.Y) / N.Z : 0;
		const float Jumped = float(Way.Z - Slope);
		if (FMath::Abs(Jumped) > 2) { StepOff = FMath::Clamp(StepOff - Jumped, -45.0f, 45.0f); }
	}
	StepOff *= FMath::Exp(-DeltaSeconds * (6 + float(GetVelocity().Size2D()) * 0.02f));
	GetMesh()->SetRelativeLocation(FVector(0, 0, BodyLow + StepOff));
}

/** Sets how the feet push off, for this ground and pace. */
void AOrbitPlayer::Ground(float Grip, float Fastest)
{
	UCharacterMovementComponent* M = GetCharacterMovement();
	const float Speed = float(GetVelocity().Size2D());
	M->MaxWalkSpeed = Fastest;
	M->MaxAcceleration = (Speed < Jog ? 900 : 500) * Grip;                     // a sprint takes about a second to reach
	M->BrakingDecelerationWalking = 1000 * Grip * Grip;
	M->GroundFriction = 6 * Grip * Grip;
	M->RotationRate = FRotator(0, FMath::GetMappedRangeValueClamped(FVector2f(100, Sprint), FVector2f(480, 230), Speed) * FMath::Lerp(0.6f, 1.0f, Grip), 0);
}

void AOrbitPlayer::OnFoot(float Dt)
{
	UCharacterMovementComponent* M = GetCharacterMovement();
	const FVector Feet = FeetAt(), Wish = StickWay();
	const float Deep = WaterOver(Feet);
	if (Deep > moves::SwimDepth * 100) { StartSwim(); return; }
	if (M->IsFalling()) { Jolt.Step(*GetMesh(), Dt); InAir(Dt); return; }
	Air = 0;
	bJumped = false;
	const bool bFights = Fights(Dt);
	if (Doing != EOrbitDoing::Foot || (bFights && (Fight.busy() || Pushed.Size() > 20))) { return; }
	BumpInto();

	if (const AOrbitWorld* World = AOrbitWorld::Get(GetWorld()))
	{
		const FOrbitGroundFacts Facts = World->GroundFacts(Feet.X, Feet.Y);
		const bool bLand = FMath::Abs(World->GroundHeight(Feet.X, Feet.Y) - Feet.Z) < 25;              // a floor or a roof is dry and firm
		Foothold = FMath::FInterpTo(Foothold, bLand ? orbit::footing(Facts.Surface, Facts.Wet) : 1.0f, Dt, 8);
	}
	const FVector Way = Wish.GetSafeNormal2D(), N = M->CurrentFloor.HitResult.ImpactNormal;
	const float Speed = float(GetVelocity().Size2D());
	orbit::Ask Ask;
	Ask.push = float(Wish.Size());
	Ask.run = Hands.bRun;
	Ask.stroll = Hands.bStroll;
	Ask.guard = Fight.guard;
	Ask.water = Deep * 0.01f;
	Ask.uphill = N.Z > 0.3 ? float(-(N | Way) / N.Z) : 0;
	Ask.health = Fight.health;
	const float Pace = orbit::pace(Ask, Breath) * 100;
	RanFor = Speed > 450 ? RanFor + Dt : 0;
	Ground(Foothold, FMath::Max(Pace, 60.0f));
	if (Fight.alert <= 0 && !Fight.guard) { M->bOrientRotationToMovement = true; }

	if (Pace > 0)
	{
		AddMovementInput(Way, 1, true);
		// A hard turn at a run on mud: the feet slip away.
		if (Foothold < 0.5f && RanFor > 0.4f && (GetVelocity().GetSafeNormal2D() | Way) < 0.3 && Act(TEXT("stumble"), 0.15f, 1.1f, 1, false)) { return; }
	}
	else if (RanFor > 0.6f && Speed > 480)
	{
		if (const FOrbitClip* Stop = Clip(TEXT("run_stop")); Stop && Stop->Travel.Num() > 4)
		{
			const float First = Stop->TravelAt(0.1f).X * 10;                       // the speed the movement begins with
			if (First > 100 && Act(TEXT("run_stop"), 0.18f, 1, FMath::Clamp(Speed / First, 0.6f, 1.6f), true)) { RanFor = 0; return; }
		}
	}
	ShowOnFoot(Dt);
}

void AOrbitPlayer::ShowOnFoot(float Dt)
{
	if (!Body) { return; }
	FOrbitBodyAsk& Ask = Body->Ask;
	const FVector Speed = GetCharacterMovement()->IsMovingOnGround() ? FVector(GetVelocity().X, GetVelocity().Y, 0) : FVector::ZeroVector;
	const float Going = float(Speed.Size2D());
	// Leaning: into the bend, ahead when speeding up, back when slowing down.
	const FVector Pull = GetActorTransform().InverseTransformVectorNoScale((Speed - SpeedWas) / FMath::Max(Dt, 0.004f)) * 0.01;
	SpeedWas = Speed;
	FVector2f Goal(FMath::Clamp(float(Pull.X) * 0.014f, -0.10f, 0.16f) + FMath::SmoothStep(Jog, Sprint, Going) * 0.06f, FMath::Clamp(float(Pull.Y) * 0.016f, -0.17f, 0.17f));
	if (Going < 25) { Goal = FVector2f::ZeroVector; }
	Lean += (Goal - Lean) * (1 - FMath::Exp(-Dt * 7));

	// The knees.
	DipSpeed += (Dip * -170 - DipSpeed * 19) * Dt;
	Dip = FMath::Clamp(Dip + DipSpeed * Dt, -38.0f, 6.0f);

	Ask.bFeet = true;
	Ask.Velocity = Speed;
	Ask.Lean = Lean;
	Ask.HipsShift = FVector(0, 0, Dip);
	Ask.Bow = FVector2f(-Dip * 0.007f, 0);
	Ask.Breath = Breath.heavy();
	Ask.Wide = 1 - FMath::SmoothStep(0.3f, 0.65f, Foothold);
	Ask.Limp = 1 - FMath::SmoothStep(18.0f, 30.0f, Fight.health);
	Ask.FreeLimbs();
	Ask.Grip = 0;
	Ask.Fists = Fight.alert > 0 || Fight.guard ? 1 : 0;
	// The head turns with the camera while there is time for it.
	Ask.bLook = Going < 250;
	Ask.LookAt = GetActorLocation() + FVector(0, 0, 70) + GetControlRotation().Vector() * 1000;

	const FOrbitBodyTell& Told = Body->Tell();
	for (int32 F = 0; F < 2; ++F) { if (Told.bSteps[F] && !Ask.Clip) { OnNoise.Broadcast(WaterOver(FeetAt()) > 8 ? EOrbitNoise::Splash : EOrbitNoise::Step, Told.Feet[F], FMath::Clamp(Going / Sprint, 0.1f, 1.0f)); } }

	if (Fight.alert > 0 || Fight.guard) { Still = 0; if (Going > 25) { Ask.Stand(0.2f); } return; }
	if (Going > 15 || Ask.Breath > 0.3f || Dip < -4) { Still = 0; Ask.Stand(0.3f); return; }
	Still += Dt;
	if (Ask.Clip) { if (Told.bEnded || Ask.Clip->bLoop) { Ask.Stand(0.5f); } }
	else if (Still > 9)
	{
		// Standing about: now and then something else.
		static const TCHAR* const Variations[] = {TEXT("idle_shift"), TEXT("idle_look"), TEXT("idle_arms")};
		Ask.Play(Clip(Variations[FMath::RandHelper(UE_ARRAY_COUNT(Variations))]), 0.6f);
		Still = -float(Ask.Clip ? Ask.Clip->Seconds : 0);
	}
	if (Ask.Clip) { Ask.bLook = false; }
}

void AOrbitPlayer::InAir(float Dt)
{
	Air += Dt;
	const FVector Way = StickWay();
	// Who jumps at a wall gets hold of it on the way.
	if (Way.SizeSquared() > 0.09 && Air > 0.12f && SinceTry > 0.07f)
	{
		SinceTry = 0;
		if (TryClimb(Way, 0.75f, bJumped)) { return; }
	}
	AddMovementInput(Way, 1, true);
	if (!Body || (Air < 0.12f && !bJumped)) { return; }
	FOrbitBodyAsk& Ask = Body->Ask;
	Ask.bFeet = false;
	Ask.Lean *= FMath::Exp(-Dt * 4);
	Ask.HipsShift = FVector::ZeroVector;
	Ask.Bow = FVector2f::ZeroVector;
	if (!bJumped || (Ask.Clip == Clip(TEXT("jump")) && Body->Tell().bEnded) || Air > 0.7f) { Ask.Keep(Clip(TEXT("fall")), 0.35f); }
}

void AOrbitPlayer::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	const FVector V = GetVelocity();
	const float Down = float(-V.Z) * 0.01f, Along = float(V.Size2D()) * 0.01f;
	const bool bWater = WaterOver(FeetAt()) > 60;
	OnNoise.Broadcast(bWater ? EOrbitNoise::Splash : EOrbitNoise::Land, FeetAt(), FMath::Clamp(Down / 12, 0.05f, 1.0f));
	const orbit::Landing How = bWater ? orbit::Landing::Soft : orbit::landing(Down, Along);
	Air = 0;
	if (Doing != EOrbitDoing::Foot) { return; }
	if (!bWater) { if (const float Harm = orbit::fallHarm(Down); Harm > 0) { HurtBy(Harm); } }
	if (Body) { Body->Ask.Stand(0.12f); }
	switch (How)
	{
	case orbit::Landing::Step: break;
	case orbit::Landing::Soft: DipSpeed = -Down * 55; break;
	case orbit::Landing::Roll: if (Act(TEXT("roll"), 0.1f, 1.15f, FMath::Clamp(Along / 4.5f, 0.7f, 1.3f), false)) { break; } [[fallthrough]];
	case orbit::Landing::Hard:
		View.Shake(FMath::Clamp((Down - 5) * 0.06f, 0.1f, 0.4f));
		if (!Act(Down > 8.5f ? TEXT("land_three") : TEXT("land_hard"), 0.08f, 1.2f, 1, true)) { DipSpeed = -Down * 60; }
		break;
	case orbit::Landing::Fall: KnockDown(FVector(V.X, V.Y, -60), 0); break;
	}
	Still = 0;
}

// ---- Movements that move the body ------------------------------------------------------------------------------------------------------

bool AOrbitPlayer::Act(FName Name, float Blend, float Pace, float Scale, bool bCanStop)
{
	const FOrbitClip* C = Clip(Name);
	if (!C || !Body) { return false; }
	Doing = EOrbitDoing::Act;
	Acted = C;
	ActTime = 0;
	ActPace = Pace;
	ActScale = Scale;
	bActStops = bCanStop;
	const FVector Way = GetVelocity().Size2D() > 60 ? GetVelocity() : GetActorForwardVector();
	ActYaw = float(Way.Rotation().Yaw);
	Body->Ask.Play(C, Blend, Pace);
	Body->Ask.bFeet = true;
	Body->Ask.bLook = false;
	Body->Ask.HipsShift = FVector::ZeroVector;
	Body->Ask.Bow = FVector2f::ZeroVector;
	Dip = DipSpeed = 0;
	return true;
}

void AOrbitPlayer::Acts(float Dt)
{
	UCharacterMovementComponent* M = GetCharacterMovement();
	M->bOrientRotationToMovement = false;
	M->GroundFriction = M->BrakingDecelerationWalking = 0;
	SetActorRotation(FRotator(0, FMath::FixedTurn(float(GetActorRotation().Yaw), ActYaw, Dt * 400), 0));
	const float Was = ActTime;
	ActTime += Dt * ActPace;
	const FVector2f Way = (Acted->TravelAt(ActTime) - Acted->TravelAt(Was)) * ActScale / Dt;
	if (M->IsMovingOnGround()) { M->Velocity = FRotator(0, ActYaw, 0).RotateVector(FVector(Way.X, Way.Y, 0)); }
	if (Body)
	{
		Body->Ask.Velocity = GetVelocity();
		Body->Ask.Lean *= FMath::Exp(-Dt * 6);
		Body->Ask.Breath = Breath.heavy();
	}
	const float U = ActTime / Acted->Seconds;
	const bool bWants = Hands.Stick.SizeSquared() > 0.09;
	if (U >= 1 || (bActStops && bWants && ActTime > 0.25f) || (U > 0.75f && bWants) || (M->IsFalling() && ActTime > 0.3f)) { EndAct(); }
}

void AOrbitPlayer::EndAct()
{
	Doing = EOrbitDoing::Foot;
	Acted = nullptr;
	SpeedWas = GetVelocity();
	if (Body) { Body->Ask.Stand(0.3f); }
}

// ---- Climbing --------------------------------------------------------------------------------------------------------------------------

/** With no direction: Climbing has found something already. */
bool AOrbitPlayer::TryClimb(const FVector& Toward, float Square, bool bWalls)
{
	if (!Toward.IsZero() && !Climbing->Start(*this, Toward, Square, bWalls)) { return false; }
	Doing = EOrbitDoing::Climb;
	bJumped = Hands.bJump;                                                     // the key that began it is not also the leap away from the wall
	Fight.stop();
	Acted = nullptr;
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	StepOff = 0;
	OnNoise.Broadcast(EOrbitNoise::Grab, GetActorLocation() + FVector(0, 0, 60), 0.5f);
	return true;
}

void AOrbitPlayer::Climbs(float Dt)
{
	// The stick means up and down the wall when the camera looks at it, and that way over the ground otherwise.
	const FRotationMatrix Wall(FRotator(0, Climbing->Yaw(), 0));
	const FVector Way = StickWay();
	const FVector2D Stick(Way | Wall.GetUnitAxis(EAxis::Y), Way | Wall.GetUnitAxis(EAxis::X));
	const bool bLeap = Hands.bJump && SinceTry > 0.3f && !bJumped;
	if (!Hands.bJump) { bJumped = false; }                                     // the key that began it has to come up first
	else if (SinceTry <= 0.3f) { bJumped = true; }
	const orbit::ClimbWay Was = Climbing->Way();
	const bool bGoes = Climbing->Step(Dt, *this, Stick, bLeap);
	GetMesh()->SetRelativeLocation(FVector(0, 0, BodyLow));
	if (bGoes)
	{
		if (Climbing->Way() != Was) { OnNoise.Broadcast(EOrbitNoise::Grab, GetActorLocation() + FVector(0, 0, 60), 0.5f); }
		if (Body && Clips) { Climbing->Show(Dt, *Clips, Body->Ask); }
		return;
	}
	Doing = EOrbitDoing::Foot;
	UCharacterMovementComponent* M = GetCharacterMovement();
	M->SetMovementMode(MOVE_Falling);
	M->Velocity = Climbing->Speed();
	SpeedWas = M->Velocity;
	Air = 0;
	SinceTry = -0.35f;                                                         // does not grab the same edge again at once
	bJumped = false;
	if (Body)
	{
		Body->Ask.FreeLimbs(5);
		Body->Ask.Grip = 0;
		if (Was == orbit::ClimbWay::Vault || Was == orbit::ClimbWay::Pull) { Body->Ask.Stand(0.25f); }
		else { Body->Ask.Keep(Clip(TEXT("fall")), 0.3f); }
	}
}

// ---- Water -----------------------------------------------------------------------------------------------------------------------------

void AOrbitPlayer::StartSwim()
{
	Doing = EOrbitDoing::Swim;
	Fight.stop();
	Acted = nullptr;
	UCharacterMovementComponent* M = GetCharacterMovement();
	if (GetVelocity().Z < -250) { OnNoise.Broadcast(EOrbitNoise::Splash, GetActorLocation(), FMath::Clamp(float(-GetVelocity().Z) / 900, 0.3f, 1.0f)); }
	M->SetMovementMode(MOVE_Flying);
	M->BrakingDecelerationFlying = 120;
	M->bOrientRotationToMovement = true;
	M->RotationRate = FRotator(0, 170, 0);
	M->MaxAcceleration = 260;
	StepOff = Dip = DipSpeed = 0;
	Still = 0;
}

void AOrbitPlayer::Swims(float Dt)
{
	UCharacterMovementComponent* M = GetCharacterMovement();
	const FVector Feet = FeetAt(), Wish = StickWay();
	const float Deep = WaterOver(Feet);
	// Out of the water where there is ground to stand on.
	FHitResult Bottom;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(OrbitSwim), false, this);
	const bool bBottom = GetWorld()->LineTraceSingleByChannel(Bottom, Feet + FVector(0, 0, 80), Feet - FVector(0, 0, 60), ECC_Pawn, Params);
	if (Deep < 20 || (bBottom && WaterOver(Bottom.ImpactPoint) < moves::SwimDepth * 100 - 12))
	{
		Doing = EOrbitDoing::Foot;
		M->SetMovementMode(Deep < 20 ? MOVE_Falling : MOVE_Walking);
		if (Body) { Body->Ask.Stand(0.5f); }
		return;
	}
	orbit::Ask Ask;
	Ask.push = float(Wish.Size());
	Ask.run = Hands.bRun && Breath.left > 0.05f;
	Ask.water = Deep * 0.01f + 1;
	const float Pace = orbit::pace(Ask, Breath) * 100;
	M->MaxFlySpeed = FMath::Max(Pace, 130.0f);
	if (Pace > 0) { AddMovementInput(Wish.GetSafeNormal2D(), 1, true); }
	// The water carries the body: it comes up slowly after a jump.
	M->Velocity.Z = FMath::FInterpTo(float(M->Velocity.Z), FMath::Clamp((Deep - moves::SwimDepth * 100) * 3, -150.0f, 170.0f), Dt, 4);

	const float Going = float(GetVelocity().Size2D());
	// At a bank or a jetty that is too steep to walk out: hold on to it.
	if (Pace > 0 && Going < Pace * 0.4f && SinceTry > 0.25f)
	{
		SinceTry = 0;
		Still += 0.25f;
		if (Still > 0.5f && TryClimb(Wish, 0.5f, false)) { return; }
	}
	else if (Going > 60) { Still = 0; }
	if (!Body) { return; }
	FOrbitBodyAsk& B = Body->Ask;
	B.bFeet = false;
	B.bLook = false;
	B.Lean = B.Bow = FVector2f::ZeroVector;
	const bool bStrokes = Going > (B.Clip == Clip(TEXT("swim")) ? 25 : 45);
	// Lying in the water the head has to be where it is when the body stands in it.
	B.HipsShift.X = B.HipsShift.Y = 0;
	B.HipsShift.Z = FMath::FInterpTo(B.HipsShift.Z, bStrokes ? 30.0 : 0.0, Dt, 5);
	B.Breath = Breath.heavy();
	B.FreeLimbs();
	const FOrbitClip* Next = Clip(bStrokes ? TEXT("swim") : TEXT("tread_water"));
	const float Was = Body->Tell().Time;
	B.Keep(Next, 0.5f, bStrokes ? FMath::Clamp(Going / 120, 0.7f, 1.5f) : 1.0f);
	if (bStrokes && Next && Next->Seconds > 0 && FMath::FloorToInt32(Was / Next->Seconds * 2) != FMath::FloorToInt32((Was + Dt * B.Pace) / Next->Seconds * 2)) { OnNoise.Broadcast(EOrbitNoise::Stroke, GetActorLocation(), 0.4f); }
}

// ---- Vehicles --------------------------------------------------------------------------------------------------------------------------

/** Runs into the player, or not. */
bool AOrbitPlayer::HitByVehicle()
{
	const FVector Here = GetActorLocation();
	for (TActorIterator<AOrbitVehicle> It(GetWorld()); It; ++It)
	{
		if (It->IsHidden() || FVector::DistSquared(It->GetActorLocation(), Here) > FMath::Square(1000.0)) { continue; }
		const FVector Goes = It->GetMode() == EOrbitVehicleMode::Guided ? It->Nose() * It->State.speed * 100 : It->GetVelocity();
		const FVector Meets = Goes - GetVelocity();
		if (Goes.SizeSquared2D() < 150 * 150) { continue; }
		const orbit::Vec3 Size = It->Shape().size;
		const FVector At = It->GetActorTransform().InverseTransformPositionNoScale(Here);
		// Reach out a little further than the capsule, and as far as it comes in a frame and a half: else the capsule stops the vehicle before it counts as a hit.
		const FVector Comes = It->GetActorTransform().InverseTransformVectorNoScale(Meets).GetAbs() * FMath::Min(GetWorld()->GetDeltaSeconds(), 0.1f) * 1.5;
		constexpr double Wide = 33;
		if (FMath::Abs(At.X) > Size.x * 50 + Wide + Comes.X || FMath::Abs(At.Y) > Size.z * 50 + Wide + Comes.Y || At.Z < -120 || At.Z - Half > Size.y * 100) { continue; }
		// Only the side that comes nearer hits. Out of the middle of the box counts as the front or the back.
		const FVector Out = It->GetActorTransform().TransformVectorNoScale(FMath::Abs(At.X) - Size.x * 50 > FMath::Abs(At.Y) - Size.z * 50 ? FVector(FMath::Sign(At.X), 0, 0) : FVector(0, FMath::Sign(At.Y), 0));
		const float Hits = float(Meets | Out) * 0.01f;
		if (Hits < 1.2f) { continue; }
		OnNoise.Broadcast(EOrbitNoise::Thump, Here, FMath::Clamp(Hits / 14, 0.2f, 1.0f));
		View.Shake(FMath::Clamp(Hits * 0.07f, 0.2f, 0.8f));
		if (Hits < 2.6f)
		{
			if (Body) { Body->Reel(Out, 0.6f, false); }
			GetCharacterMovement()->Velocity = Out * (Hits * 100 + 60);
			return false;
		}
		// A bonnet takes the legs away: the body goes up and along, a little slower than the vehicle.
		KnockDown((Goes.GetSafeNormal() * 0.6 + Out * 0.4) * FMath::Min(Hits, 16.0f) * 80 + FVector(0, 0, FMath::Min(Hits * 20, 260.0f)), orbit::knockHarm(Hits));
		return true;
	}
	return false;
}

AOrbitVehicle* AOrbitPlayer::VehicleInReach() const
{
	AOrbitVehicle* Best = nullptr;
	double Nearest = 250;                                       // centimetres from the side of the vehicle
	for (TActorIterator<AOrbitVehicle> It(GetWorld()); It; ++It)
	{
		if (It->IsHidden()) { continue; }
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

void AOrbitPlayer::Stride(const FVector& Way, float Pace, float Dt)
{
	Ground(Foothold, Pace);
	GetCharacterMovement()->bOrientRotationToMovement = true;
	AddMovementInput(Way, 1, true);
	ShowOnFoot(Dt);
}

void AOrbitPlayer::RideAlong(AOrbitVehicle& Vehicle)
{
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	StepOff = Dip = DipSpeed = 0;
	Lean = FVector2f::ZeroVector;
	GetMesh()->SetRelativeLocation(FVector(0, 0, BodyLow));
	if (GetAttachParentActor() != &Vehicle) { AttachToActor(&Vehicle, FAttachmentTransformRules::KeepWorldTransform); }
}

void AOrbitPlayer::Boards(float Dt)
{
	// Changed their mind on the way.
	if (Boarding->Now() == FOrbitBoarding::EStep::Walk && Hands.Stick.SizeSquared() > 0.25) { Boarding->Cancel(*this); }
	if (Boarding->Step(Dt, *this)) { return; }
	if (Boarding->InSeat() && Boarding->Vehicle()) { Sits(*Boarding->Vehicle()); return; }
	// The last step out: stands on the road now, or never got to the door.
	const bool bRode = GetAttachParentActor() != nullptr;
	if (bRode)
	{
		Body->HoldPose();
		LetGo();
		FHitResult Down;
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(OrbitStepOut), false, this);
		// Where the hips are: the movement leans away from the vehicle, and its root is still at the door sill.
		FVector At = GetMesh()->GetSocketLocation(TEXT("pelvis"));
		At.Z = GetActorLocation().Z;
		if (GetWorld()->LineTraceSingleByChannel(Down, At, At - FVector(0, 0, 250), ECC_Pawn, Params)) { At.Z = Down.ImpactPoint.Z + Half + Skin; }
		const AOrbitVehicle* V = Boarding->Vehicle();
		if (V && GetWorld()->OverlapBlockingTestByChannel(At, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(20, Half - 26), Params)) { StandBeside(*V, FVector::ZeroVector); }
		else { SetActorLocationAndRotation(At, FRotator(0, GetActorRotation().Yaw, 0), false, nullptr, ETeleportType::TeleportPhysics); }
		Body->Ask.Stand(0.35f);
		Body->Ask.bFeet = true;
		Body->BlendFromPhysics(0.35f);
	}
	else { Body->Ask.Stand(0.3f); }
	Body->Ask.FreeLimbs(6);
	Body->Ask.Grip = 0;
	Doing = EOrbitDoing::Foot;
}

void AOrbitPlayer::Sits(AOrbitVehicle& Vehicle)
{
	Riding = &Vehicle;
	Doing = EOrbitDoing::Ride;
	Vehicle.bDriven = true;
	Vehicle.Controls = {};
	NoseWas = float(Vehicle.Nose().Rotation().Yaw);
	RideSpeed = Vehicle.GetVelocity();
	SinceLook = 10;
}

void AOrbitPlayer::LetGo()
{
	if (Riding)
	{
		Riding->Controls = {};
		Riding->bDriven = false;
		Riding = nullptr;
	}
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	SetActorRotation(FRotator(0, GetActorRotation().Yaw, 0));
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	SpeedWas = FVector::ZeroVector;
	Air = 0;
}

void AOrbitPlayer::StandBeside(const AOrbitVehicle& V, const FVector& Speed)
{
	// The driver sits on the right. If a wall is there, the other side, then behind, then on the roof.
	const orbit::Vec3 Size = V.Shape().size, Seat = V.Shape().driver;
	const float Side = Size.x * 50 + 45;
	const FVector Places[] = {{Side, Seat.z * 100, 100}, {-Side, Seat.z * 100, 100}, {0, Size.z * 50 + 60, 100}, {0, 0, Size.y * 100 + 100}};
	const FCollisionShape Shape = GetCapsuleComponent()->GetCollisionShape();
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(OrbitGetOut), false, this);
	for (const FVector& P : Places)
	{
		FVector At = V.GetActorTransform().TransformPositionNoScale(P);
		FHitResult Down;
		if (GetWorld()->LineTraceSingleByChannel(Down, At + FVector(0, 0, 60), At - FVector(0, 0, 250), ECC_Pawn, Params)) { At.Z = Down.ImpactPoint.Z + Half + 4; }
		if (GetWorld()->OverlapBlockingTestByChannel(At, FQuat::Identity, ECC_Pawn, Shape, Params)) { continue; }
		SetActorLocationAndRotation(At, FRotator(0, V.Nose().Rotation().Yaw, 0), false, nullptr, ETeleportType::ResetPhysics);
		break;
	}
	GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	GetCharacterMovement()->Velocity = Speed;
	if (Body) { Body->Ask.Stand(0.2f); Body->Ask.FreeLimbs(8); Body->Ask.Grip = 0; }
	Doing = EOrbitDoing::Foot;
}

void AOrbitPlayer::GetOut()
{
	AOrbitVehicle* V = Riding;
	if (!V) { return; }
	const FVector Speed = V->GetVelocity();
	const bool bUpright = V->GetActorUpVector().Z > 0.5;
	if (bUpright && Speed.Size() > 400)
	{
		// Still rolling: out and over the road.
		const float Fast = float(Speed.Size()) * 0.01f;
		V->DoorOpen = V->Model().twoWheels ? 0 : 1;
		const FVector Out = V->Right();
		LetGo();
		SetActorLocation(GetActorLocation() + Out * 70, false, nullptr, ETeleportType::TeleportPhysics);
		KnockDown(Speed * 0.85 + Out * 240 + FVector(0, 0, 60), FMath::Clamp(Fast - 6, 0.0f, 30.0f) * 2.2f);
		return;
	}
	const orbit::Vec3 Size = V->Shape().size, Seat = V->Shape().driver;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(OrbitGetOut), false, this);
	Params.AddIgnoredActor(V);
	const FVector Door = V->GetActorTransform().TransformPositionNoScale(FVector(Size.x * 50 + 40, Seat.z * 100, 125));
	const bool bBlocked = GetWorld()->OverlapBlockingTestByChannel(Door, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(24, 72), Params);
	if (!bUpright || bBlocked || !Body || WaterOver(V->GetActorLocation()) > 90)
	{
		LetGo();
		V->Controls.handbrake = true;
		StandBeside(*V, Speed * 0.4);
		return;
	}
	V->bDriven = false;
	Riding = nullptr;
	Doing = EOrbitDoing::Board;
	Boarding->Leave(*this, *V);
}

void AOrbitPlayer::Drives(float Dt)
{
	if (!IsValid(Riding))
	{
		Riding = nullptr;
		LetGo();
		GetCharacterMovement()->SetMovementMode(MOVE_Falling);
		Doing = EOrbitDoing::Foot;
		return;
	}
	// A crash is a change of speed that no brake and no engine makes.
	const FVector Goes = Riding->GetVelocity();
	const float Change = float((Goes - RideSpeed).Size()) * 0.01f - 12 * Dt;
	if (Change > 2)
	{
		const FVector Way = (RideSpeed - Goes).GetSafeNormal();
		View.Shake(FMath::Clamp(Change * 0.07f, 0.1f, 0.9f));
		OnNoise.Broadcast(EOrbitNoise::Thump, GetActorLocation(), FMath::Clamp(Change / 9, 0.15f, 1.0f));
		if (Riding->Model().twoWheels && Change > 5)
		{
			// Over the bars.
			const FVector Fly = RideSpeed * 0.8 + FVector(0, 0, FMath::Min(Change * 22, 260.0f));
			KnockDown(Fly, orbit::knockHarm(Change * 0.7f));
			return;
		}
		if (Body) { Body->Reel(Way, FMath::Clamp(Change * 0.08f, 0.1f, 0.9f), true); }
		if (const float Harm = orbit::crashHarm(Change, Fight.health); Harm > 0) { HurtBy(Harm); }
	}
	RideSpeed = Goes;
	if (Riding->Model().twoWheels && Riding->State.fallen) { KnockDown(Goes * 0.9 + FVector(0, 0, 40), orbit::knockHarm(float(Goes.Size()) * 0.004f)); return; }
	Boarding->Ride(Dt, *this, *Riding);
	orbit::vehicle::Controls& C = Riding->Controls;
	orbit::vehicle::pedals(C, float(Hands.Stick.Y), Riding->State.speed);
	C.steer = float(Hands.Stick.X);
	C.handbrake = Hands.bJump;

	const float Nose = float(Riding->Nose().Rotation().Yaw), Speed = FMath::Abs(Riding->State.speed);
	if (Controller)
	{
		FRotator Look = GetControlRotation();
		// Through the eyes the view turns with the vehicle; from behind it swings back when left alone, faster at speed. In reverse it looks where the vehicle goes.
		if (View.Shot == EOrbitShot::Eyes) { Look.Yaw += FMath::FindDeltaAngleDegrees(NoseWas, Nose); }
		if (SinceLook > 1.2f && (Speed > 1.5f || View.Shot == EOrbitShot::Eyes))
		{
			const float Behind = Nose + (Riding->State.speed < -1.5f && View.Shot != EOrbitShot::Eyes ? 180 : 0);
			Look.Yaw = FMath::FInterpTo(Look.Yaw, Look.Yaw + FRotator::NormalizeAxis(Behind - Look.Yaw), Dt, View.Shot == EOrbitShot::Eyes ? 5.0f : FMath::Clamp(Speed * 0.25f, 0.8f, 3.5f));
			Look.Pitch = FMath::FInterpTo(FRotator::NormalizeAxis(Look.Pitch), -9.0f, Dt, 1.5f);
		}
		Controller->SetControlRotation(Look);
	}
	NoseWas = Nose;
}

// ---- The camera ------------------------------------------------------------------------------------------------------------------------

void AOrbitPlayer::CalcCamera(float DeltaSeconds, FMinimalViewInfo& Out)
{
	FOrbitCamera::FScene S;
	S.Self = this;
	S.Look = GetControlRotation();
	S.Speed = float(GetVelocity().Size());
	S.bGlance = Hands.bGuard && Doing == EOrbitDoing::Ride;
	const FVector Skull = GetMesh()->GetSocketLocation(TEXT("head"));
	S.Face = Skull + FVector(0, 0, 8) + FRotator(0, S.Look.Yaw, 0).Vector() * 11;
	S.Head = GetActorLocation() + FVector(0, 0, 62);
	switch (Doing)
	{
	case EOrbitDoing::Ride:
	{
		const orbit::Vec3 Size = Riding->Shape().size;
		S.Vehicle = Riding;
		S.Speed = FMath::Abs(Riding->State.speed) * 100;
		S.Head = Riding->GetActorLocation() + FVector(0, 0, Size.y * 78);
		S.Face = Riding->GetActorTransform().TransformPositionNoScale(OrbitMap::ToUnreal(Riding->Shape().driver) + FVector(0, -10, 68));
		S.Back = Size.z * 95 + 190;
		break;
	}
	case EOrbitDoing::Board: S.Vehicle = Boarding->Vehicle(); S.Back = 380; S.Head = HipsAt() + FVector(0, 0, 62); break;
	case EOrbitDoing::Climb: S.bGlide = true; S.Back = 390; S.Head = GetActorLocation() + FVector(0, 0, 80); break;
	case EOrbitDoing::Down:
	case EOrbitDoing::Rise: S.bGlide = true; S.Back = 380; S.Head = HipsAt() + FVector(0, 0, 75); break;
	case EOrbitDoing::Swim: S.Back = 340; S.Head = GetActorLocation() + FVector(0, 0, 75); break;
	default: S.Head.Z += StepOff; break;
	}
	View.Place(DeltaSeconds, *GetWorld(), S, Out);
	const bool bEyes = View.Shot == EOrbitShot::Eyes;
	GetMesh()->SetOwnerNoSee(!bEyes && View.Distance() < 45);
	if (GetMesh()->IsBoneHiddenByName(TEXT("head")) != bEyes)
	{
		if (bEyes) { GetMesh()->HideBoneByName(TEXT("head"), PBO_None); }
		else { GetMesh()->UnHideBoneByName(TEXT("head")); }
	}
}
