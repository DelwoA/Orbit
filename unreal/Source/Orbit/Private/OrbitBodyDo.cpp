// orbit.Do: makes the player walk, climb, drive and fight without hands, for tests and pictures.
//
//   orbit.Do go 2 run; jump; wait 1; film climb 12 0.1       actions one after the other, with ";" or new lines between them
//   orbit.Do @player.txt                                     the same from a file next to the tour file, or with a full path
//
// The words, with their numbers in metres, seconds and degrees, stand in AOrbitBodyDo::Do in the order: moving, looking, vehicles, harm, fights.
// Pictures go to the folder of -out. "expect" writes "ok" or "WRONG" to the log and to checks.txt in the same folder. While it runs, time goes in steps of 1/30 s, however slow the Mac is.
#include "OrbitBodyDo.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Containers/Ticker.h"
#include "EngineUtils.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "TimerManager.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "OrbitBoarding.h"
#include "OrbitFight.h"
#include "OrbitLog.h"
#include "OrbitPeople.h"
#include "OrbitPlayer.h"
#include "OrbitSky.h"
#include "OrbitSolids.h"
#include "OrbitTraffic.h"
#include "OrbitVehicle.h"
#include "OrbitWorld.h"
#include "UnrealClient.h"

namespace
{
constexpr double FrameSeconds = 1.0 / 30;
const TCHAR* const DoingNames[] = {TEXT("foot"), TEXT("act"), TEXT("climb"), TEXT("swim"), TEXT("down"), TEXT("rise"), TEXT("board"), TEXT("ride")};

FString Folder()
{
	FString Out;
	FParse::Value(FCommandLine::Get(), TEXT("-out="), Out);
	return Out.IsEmpty() ? FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Tour")) : Out;
}

/** From outside the ticking of the world: what an actor sets there about the time is forgotten at the end of its tick. */
void FixedSteps(bool bOn)
{
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([bOn](float)
	{
		FApp::SetFixedDeltaTime(FrameSeconds);
		FApp::SetUseFixedTimeStep(bOn);
		return false;
	}));
}

/** Keeps the real keyboard, mouse and gamepad away from the game: somebody who works on the Mac meanwhile would play along. */
class FHandsOff : public IInputProcessor
{
public:
	virtual void Tick(const float, FSlateApplication&, TSharedRef<ICursor>) override {}
	virtual bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent&) override { return true; }
	virtual bool HandleKeyUpEvent(FSlateApplication&, const FKeyEvent&) override { return true; }
	virtual bool HandleAnalogInputEvent(FSlateApplication&, const FAnalogInputEvent&) override { return true; }
	virtual bool HandleMouseMoveEvent(FSlateApplication&, const FPointerEvent&) override { return true; }
	virtual bool HandleMouseButtonDownEvent(FSlateApplication&, const FPointerEvent&) override { return true; }
	virtual bool HandleMouseButtonUpEvent(FSlateApplication&, const FPointerEvent&) override { return true; }
	virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication&, const FPointerEvent&) override { return true; }
	virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication&, const FPointerEvent&, const FPointerEvent*) override { return true; }
	virtual const TCHAR* GetDebugName() const override { return TEXT("OrbitHandsOff"); }
};

FAutoConsoleCommandWithWorldAndArgs DoCommand(TEXT("orbit.Do"), TEXT("Makes the player do things without hands, see OrbitBodyDo.cpp"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || Args.IsEmpty()) { return; }
		FActorSpawnParameters How;
		How.ObjectFlags |= RF_Transient;
		World->SpawnActor<AOrbitBodyDo>(How)->Take(FString::Join(Args, TEXT(" ")));
	}));
}

AOrbitBodyDo::AOrbitBodyDo()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
}

void AOrbitBodyDo::Take(FString Text)
{
	if (Text.StartsWith(TEXT("@")))
	{
		FString File = Text.Mid(1), Tour;
		if (FPaths::IsRelative(File) && FParse::Value(FCommandLine::Get(), TEXT("-tour="), Tour)) { File = FPaths::Combine(FPaths::GetPath(Tour), File); }
		if (!FFileHelper::LoadFileToString(Text, *File)) { UE_LOG(LogOrbit, Error, TEXT("Cannot read %s"), *File); return; }
	}
	Text.ReplaceInline(TEXT("\r"), TEXT(""));
	Text.ReplaceInline(TEXT(";"), TEXT("\n"));
	Text.ParseIntoArray(Lines, TEXT("\n"));
	IFileManager::Get().MakeDirectory(*Folder(), true);
	IFileManager::Get().Delete(*FPaths::Combine(Folder(), TEXT("checks.txt")));
}

void AOrbitBodyDo::BeginPlay()
{
	Super::BeginPlay();
	if (!FSlateApplication::IsInitialized()) { return; }
	HandsOff = MakeShared<FHandsOff>();
	FSlateApplication::Get().RegisterInputPreProcessor(HandsOff, 0);
}

void AOrbitBodyDo::EndPlay(const EEndPlayReason::Type Reason)
{
	if (HandsOff && FSlateApplication::IsInitialized()) { FSlateApplication::Get().UnregisterInputPreProcessor(HandsOff); }
	HandsOff.Reset();
	Super::EndPlay(Reason);
}

AOrbitPlayer* AOrbitBodyDo::Player()
{
	APlayerController* C = GetWorld()->GetFirstPlayerController();
	if (!C) { return nullptr; }
	if (AOrbitPlayer* P = Cast<AOrbitPlayer>(C->GetPawn())) { return P; }
	// A tour flies a camera about: give it a body.
	APawn* Camera = C->GetPawn();
	if (!Camera) { return nullptr; }
	FActorSpawnParameters How;
	How.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AOrbitPlayer* P = GetWorld()->SpawnActor<AOrbitPlayer>(Camera->GetActorLocation(), FRotator(0, C->GetControlRotation().Yaw, 0), How);
	const FRotator Look = C->GetControlRotation();
	C->Possess(P);
	C->SetControlRotation(Look);
	Camera->Destroy();
	return P;
}

/** In front of the player, on the ground. */
FVector AOrbitBodyDo::Ahead(const AOrbitPlayer& P, float Metres, float Right) const
{
	const FRotationMatrix Way(FRotator(0, P.GetControlRotation().Yaw, 0));
	const FVector At = P.GetActorLocation() + (Way.GetUnitAxis(EAxis::X) * Metres + Way.GetUnitAxis(EAxis::Y) * Right) * 100;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(OrbitDo), false, &P);
	for (const AActor* A : Made) { if (A) { Params.AddIgnoredActor(A); } }          // a vehicle can be put into a wall, not only on top of it
	return GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 300), At - FVector(0, 0, 600), ECC_Pawn, Params) ? Hit.ImpactPoint : At - FVector(0, 0, 92);
}

void AOrbitBodyDo::Box(AOrbitPlayer& P, const TArray<FString>& W)
{
	const auto Number = [&W](int32 N, float Else) { return W.IsValidIndex(N) ? FCString::Atof(*W[N]) : Else; };
	const float High = Number(1, 1.2f), Deep = Number(2, 0.2f), Wide = Number(3, 3), Far = Number(4, 1.5f);
	const FVector At = Ahead(P, Far + Deep / 2);
	AActor* Wall = GetWorld()->SpawnActor<AActor>();
	UStaticMeshComponent* Shown = NewObject<UStaticMeshComponent>(Wall);
	Shown->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Wall->SetRootComponent(Shown);
	Shown->SetMobility(EComponentMobility::Movable);
	Shown->SetCollisionProfileName(TEXT("BlockAll"));
	Shown->RegisterComponent();
	Wall->SetActorTransform(FTransform(FRotator(0, P.GetControlRotation().Yaw, 0), At + FVector(0, 0, High * 50 - 10), FVector(Deep, Wide, High + 0.2f)));
	Made.Add(Wall);
}

void AOrbitBodyDo::Picture(const FString& Name)
{
	const FString File = FPaths::Combine(Folder(), Name + TEXT(".png"));
	IFileManager::Get().Delete(*File, false, true, true);
	FScreenshotRequest::RequestScreenshot(File, false, false);
}

void AOrbitBodyDo::Expect(const AOrbitPlayer& P, const TArray<FString>& W)
{
	const FString What = W.IsValidIndex(1) ? W[1] : FString(), Doing = DoingNames[int32(P.GetDoing())];
	const float Up = float(P.GetActorLocation().Z - Mark.Z) * 0.01f, Far = float(FVector::Dist2D(P.GetActorLocation(), Mark)) * 0.01f, Than = W.IsValidIndex(2) ? FCString::Atof(*W[2]) : 0;
	bool bRight;
	if (What == TEXT("up")) { bRight = Up > Than; }
	else if (What == TEXT("far")) { bRight = Far > Than; }
	else if (What == TEXT("within")) { bRight = Far < Than; }
	else if (What == TEXT("health")) { bRight = P.GetHealth() < Than; }
	else if (What == TEXT("strength")) { bRight = P.GetHealth() > Than; }
	else if (What == TEXT("dark") || What == TEXT("light"))
	{
		const APlayerController* C = Cast<APlayerController>(P.GetController());
		bRight = (C && C->PlayerCameraManager && C->PlayerCameraManager->bEnableFading && C->PlayerCameraManager->FadeAmount > 0.5f) == (What == TEXT("dark"));
	}
	else if (What == TEXT("felled"))
	{
		// expect felled <how many who fight or were pulled out lie on the ground>
		int32 Count = 0;
		for (TActorIterator<AOrbitFightBody> It(GetWorld()); It; ++It) { Count += It->IsDown(); }
		bRight = Count == int32(Than);
	}
	else if (What == TEXT("speed"))
	{
		const float Fast = P.GetRiding() ? FMath::Abs(P.GetRiding()->SpeedKmh()) : float(P.GetVelocity().Size()) * 0.036f;
		bRight = Fast > Than;
		UE_LOG(LogOrbit, Display, TEXT("Do: %.0f km/h"), Fast);
	}
	else if (What == TEXT("engine")) { bRight = P.GetRiding() && P.GetRiding()->State.running == (W.IsValidIndex(2) && W[2] == TEXT("on")); }
	else if (What == TEXT("upright")) { bRight = P.GetRiding() && P.GetRiding()->GetActorUpVector().Z > 0.9; }
	else if (What == TEXT("low"))
	{
		// expect low <metres>: no vehicle that "car" made is higher than that above the land, and there is one
		float Most = -1;
		for (const AActor* A : Made)
		{
			if (!Cast<AOrbitVehicle>(A)) { continue; }
			const FVector At = A->GetActorLocation();
			Most = FMath::Max(Most, float(At.Z - AOrbitWorld::Get(GetWorld())->GroundHeight(At.X, At.Y)) * 0.01f);
		}
		bRight = Most >= -0.5f && Most < Than;
		UE_LOG(LogOrbit, Display, TEXT("Do: the highest vehicle is %.2f m above the land"), Most);
	}
	else if (What == TEXT("pushed"))
	{
		// expect pushed <more metres than> <fewer metres than>
		const float Moved = Parked.IsValid() ? float(FVector::Dist(Parked->GetActorLocation(), ParkedAt)) * 0.01f : -1;
		bRight = Moved > Than && Moved < (W.IsValidIndex(3) ? FCString::Atof(*W[3]) : 1000);
		UE_LOG(LogOrbit, Display, TEXT("Do: the parked vehicle was moved by %.2f m"), Moved);
	}
	else if (What == TEXT("aboard") || What == TEXT("drivers"))
	{
		// expect aboard <how many people sit in the parked vehicle>; expect drivers <how many who were pulled out are still there>
		int32 Count = 0;
		if (What == TEXT("drivers")) { for (TActorIterator<AOrbitFightBody> It(GetWorld()); It; ++It) { ++Count; } }
		else if (const AOrbitPeople* People = AOrbitPeople::Get(GetWorld())) { Count = People->Aboard(Parked.Get()); }
		bRight = Count == int32(Than);
		UE_LOG(LogOrbit, Display, TEXT("Do: there are %d"), Count);
	}
	else if (What == TEXT("aside"))
	{
		// Nobody who was pulled out of a vehicle is in the road, and there is somebody.
		int32 Count = 0;
		bRight = true;
		for (TActorIterator<AOrbitFightBody> It(GetWorld()); It; ++It, ++Count)
		{
			const orbit::Vec3 At = OrbitMap::FromUnreal(It->GetActorLocation());
			const float Gap = AOrbitTraffic::Get(GetWorld())->Net().gap({At.x, At.z});
			UE_LOG(LogOrbit, Display, TEXT("Do: one is %.1f m beside the road"), Gap);
			bRight &= Gap > 0;
		}
		bRight &= Count > 0;
	}
	else { bRight = Doing == What; }
	Note(bRight, FString::Printf(TEXT("expect %s: %s, %.2f m up, %.2f m away, health %.0f"), *FString::Join(TArrayView<const FString>(W).RightChop(1), TEXT(" ")), *Doing, Up, Far, P.GetHealth()));
}

void AOrbitBodyDo::Note(bool bRight, const FString& Text)
{
	Wrong += bRight ? 0 : 1;
	const FString Found = (bRight ? TEXT("ok ") : TEXT("WRONG ")) + Text;
	UE_LOG(LogOrbit, Display, TEXT("Do: %s"), *Found);
	// The packaged game writes no log.
	FFileHelper::SaveStringToFile(Found + LINE_TERMINATOR, *FPaths::Combine(Folder(), TEXT("checks.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
}

/** Does one action, and gives the seconds until the next one. */
float AOrbitBodyDo::Do(AOrbitPlayer& P, const TArray<FString>& W)
{
	const FString& Verb = W[0];
	const auto Number = [&W](int32 N, float Else) { return W.IsValidIndex(N) ? FCString::Atof(*W[N]) : Else; };
	const auto Has = [&W](const TCHAR* Word) { return W.Contains(Word); };
	FOrbitHands& H = P.Hands;
	AController* C = P.GetController();
	if (Verb == TEXT("wait")) { H.Stick = FVector2D::ZeroVector; return Number(1, 1); }
	if (Verb == TEXT("go"))
	{
		H.Stick = FVector2D(0, 1);
		H.bRun = Has(TEXT("run"));
		H.bStroll = Has(TEXT("stroll"));
		if (Has(TEXT("walk"))) { H.Stick.Y = 0.5; }
		return Number(1, 1);
	}
	if (Verb == TEXT("push")) 
	{
		H.Stick = FVector2D(Number(1, 0), Number(2, 0));
		H.bRun = Has(TEXT("run"));
		H.bStroll = Has(TEXT("stroll"));
		return Number(3, 1);
	}
	if (Verb == TEXT("look")) { C->SetControlRotation(FRotator(Number(2, -8), Number(1, 0), 0)); return 0; }
	if (Verb == TEXT("turn")) { C->SetControlRotation(C->GetControlRotation() + FRotator(Number(2, 0), Number(1, 0), 0)); return 0; }
	if (Verb == TEXT("face")) { P.SetActorRotation(FRotator(0, P.GetControlRotation().Yaw + Number(1, 0), 0)); return 0; }
	if (Verb == TEXT("jump")) { H.bJump = true; P.PressJump(); return Number(1, 0.1f); }
	if (Verb == TEXT("letgo")) { H = FOrbitHands(); return 0; }
	if (Verb == TEXT("key"))
	{
		// key <T|Y|C ...>: presses it, as a hand would
		APlayerController* Hand = Cast<APlayerController>(C);
		const FKey Key(*(W.IsValidIndex(1) ? W[1] : FString()));
		if (!Hand || !Key.IsValid()) { Note(false, TEXT("key: there is none of that name")); return 0; }
		Hand->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.0f));
		GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(Hand, [Hand, Key] { Hand->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.0f)); }));
		return 0.2f;
	}
	if (Verb == TEXT("horn")) { H.bHorn = true; return Number(1, 1); }
	if (Verb == TEXT("lights")) { if (AOrbitVehicle* V = P.GetRiding()) { V->bLights = !V->bLights; } return 0; }
	if (Verb == TEXT("tip")) { if (AOrbitVehicle* V = P.GetRiding()) { V->SetActorLocationAndRotation(V->GetActorLocation() + FVector(0, 0, 150), FRotator(Number(1, 170), V->GetActorRotation().Yaw, 0), false, nullptr, ETeleportType::ResetPhysics); } return 0; }
	if (Verb == TEXT("hour")) { if (AOrbitSky* Sky = AOrbitSky::Get(GetWorld())) { Sky->SetHour(Number(1, 12)); } return 0; }
	if (Verb == TEXT("run")) { GEngine->Exec(GetWorld(), *FString::JoinBy(TArrayView<const FString>(W).RightChop(1), TEXT(" "), [](const FString& Word) { return Word; })); return 0; }
	if (Verb == TEXT("guard")) { H.bGuard = !Has(TEXT("off")); return 0; }
	if (Verb == TEXT("use")) { P.PressUse(); return 0; }
	if (Verb == TEXT("flip")) { P.PressFlip(); return 0; }
	if (Verb == TEXT("view")) { P.View.Shot = Has(TEXT("eyes")) ? EOrbitShot::Eyes : Has(TEXT("far")) ? EOrbitShot::Far : EOrbitShot::Shoulder; return 0; }
	if (Verb == TEXT("zoom")) { P.View.Closer(-10000); P.View.Closer(900 - Number(1, 3) * 100); return 0; }
	if (Verb == TEXT("shot")) { Picture(W.IsValidIndex(1) ? W[1] : TEXT("shot")); return 0.07f; }
	if (Verb == TEXT("film")) { Film = {W.IsValidIndex(1) ? W[1] : FString(TEXT("film")), int32(Number(2, 10)), 0, Number(3, 0.1f), 0}; return 0; }
	if (Verb == TEXT("box")) { Box(P, W); return 0; }
	if (Verb == TEXT("clear"))
	{
		for (AActor* A : Made) { if (A && !(P.GetRiding() == A)) { A->Destroy(); } }
		Made.Reset();
		return 0;
	}
	if (Verb == TEXT("place"))
	{
		FVector At(Number(1, 0) * 100, Number(2, 0) * 100, 0);
		if (AOrbitWorld* World = AOrbitWorld::Get(GetWorld())) { World->LoadNow(At); At.Z = World->GroundHeight(At.X, At.Y); }
		P.Travel(At, Number(3, 0));
		bSettled = false;
		return 0.5f;
	}
	if (Verb == TEXT("seek"))
	{
		// seek <dog|cow|bread> [metres] [seconds]: stands that far from the nearest dog, cow or bread van of the street and looks at it. Waits so long for one to come.
		const AOrbitPeople* People = AOrbitPeople::Get(GetWorld());
		const AOrbitTraffic* Traffic = AOrbitTraffic::Get(GetWorld());
		const FVector Here = P.GetActorLocation();
		TOptional<FVector> Found;
		const auto Nearer = [&](const orbit::Vec3& At)
		{
			const FVector There = OrbitMap::ToUnreal(At);
			if (!Found || FVector::DistSquared2D(Here, There) < FVector::DistSquared2D(Here, *Found)) { Found = There; }
		};
		if (Has(TEXT("bread")))
		{
			if (Traffic && Traffic->Cars()) { for (const orbit::TrafficCar& Car : Traffic->Cars()->cars()) { if (Car.role == orbit::TrafficRole::Bread) { Nearer(Car.at); } } }
		}
		else if (People && People->Rules())
		{
			const orbit::PersonKind Kind = Has(TEXT("cow")) ? orbit::PersonKind::Cow : orbit::PersonKind::Dog;
			for (const orbit::CrowdPerson& One : People->Rules()->people()) { if (One.kind == Kind) { Nearer(One.at); } }
		}
		if (!Found && Sought < Number(3, 0)) { ++Sought; --Line; return 1; }
		Sought = 0;
		Note(Found.IsSet(), Found ? FString::Printf(TEXT("%s: %.0f m away"), *FString::Join(W, TEXT(" ")), FVector::Dist2D(Here, *Found) * 0.01) : FString::Join(W, TEXT(" ")) + TEXT(": none"));
		if (!Found) { return 0; }
		const FVector Way = (*Found - Here).GetSafeNormal2D();
		FVector At = *Found - Way * Number(2, 4) * 100;
		At.Z = AOrbitWorld::Get(GetWorld())->GroundHeight(At.X, At.Y);
		P.Travel(At, float(Way.Rotation().Yaw));
		bSettled = false;
		return 0.5f;
	}
	if (Verb == TEXT("mark")) { Mark = P.GetActorLocation(); return 0; }
	if (Verb == TEXT("expect")) { Expect(P, W); return 0; }
	if (Verb == TEXT("car"))
	{
		// car <kind> <metres ahead> <metres to the right> [degrees that the nose is turned from the way the camera looks] [km/h] [driver]
		orbit::vehicle::Kind Kind = orbit::vehicle::Kind::CorollaE80;
		if (W.IsValidIndex(1) && !orbit::vehicle::find(TCHAR_TO_UTF8(*W[1]), Kind)) { UE_LOG(LogOrbit, Error, TEXT("Do: no vehicle %s"), *W[1]); }
		const float Nose = float(C->GetControlRotation().Yaw) + Number(4, 0), Fast = Number(5, 0) / 3.6f;
		if (AOrbitVehicle* V = AOrbitVehicle::Make(GetWorld(), Kind, Ahead(P, Number(2, 3), Number(3, 0)), Nose, FLinearColor(0.35f, 0.02f, 0.02f), EOrbitVehicleMode::Guided))
		{
			if (!Has(TEXT("driver"))) { FOrbitBoarding::Free(*V, V->Nose() * Fast * 100); }      // with a driver it is on rails, like the traffic
			V->Controls.handbrake = Fast == 0;
			Made.Add(V);
		}
		return 0.1f;
	}
	if (Verb == TEXT("park"))
	{
		// park <kind> <metres ahead> <metres to the right> [degrees that the nose is turned] [empty|angry]: as the traffic parks, so nothing but a push moves it
		orbit::vehicle::Kind Kind = orbit::vehicle::Kind::CorollaE80;
		if (W.IsValidIndex(1) && !orbit::vehicle::find(TCHAR_TO_UTF8(*W[1]), Kind)) { UE_LOG(LogOrbit, Error, TEXT("Do: no vehicle %s"), *W[1]); }
		Parked = nullptr;
		AOrbitTraffic* Traffic = AOrbitTraffic::Get(GetWorld());
		ParkedId = Traffic ? Traffic->Park(Kind, Ahead(P, Number(2, 8), Number(3, 0)), float(C->GetControlRotation().Yaw) + Number(4, 0), Has(TEXT("empty")) ? 0 : 2, Has(TEXT("angry")) ? 6 : 5) : 0;
		if (!ParkedId) { UE_LOG(LogOrbit, Error, TEXT("Do: there is no room to park")); }
		return 0.2f;
	}
	if (Verb == TEXT("cars"))
	{
		for (TActorIterator<AOrbitVehicle> It(GetWorld()); It; ++It)
		{
			const FVector At = P.GetActorTransform().InverseTransformPosition(It->GetActorLocation()) * 0.01, Speed = It->GetVelocity() * 0.036;
			if (It->IsHidden() || At.Size() > 60) { continue; }
			UPrimitiveComponent* Solid = CastChecked<UPrimitiveComponent>(It->GetRootComponent());
			UE_LOG(LogOrbit, Display, TEXT("Do: %s %s at %s, %.1f km/h, %.1f in its own mind, door %.1f, free %d, simulates %d, awake %d, height of the wheels %.2f"), ANSI_TO_TCHAR(It->Shape().name), It->bDriven ? TEXT("driven") : TEXT(""), *At.ToCompactString(),
				Speed.Size(), It->SpeedKmh(), It->DoorOpen, It->GetMode() == EOrbitVehicleMode::Free, Solid->IsSimulatingPhysics(), Solid->IsAnyRigidBodyAwake(), It->State.wheels[0].travel);
		}
		return 0;
	}
	if (Verb == TEXT("fall")) { P.KnockDown(C->GetControlRotation().Vector() * Number(1, 3) * 100 + FVector(0, 0, 100), Number(2, 0)); return 0; }
	if (Verb == TEXT("lift")) { P.SetActorLocation(P.GetActorLocation() + FVector(0, 0, Number(1, 3) * 100), false, nullptr, ETeleportType::TeleportPhysics); return 0; }
	if (Verb == TEXT("harm")) { P.HurtBy(Number(1, 10)); return 0; }
	if (Verb == TEXT("attack")) { P.PressAttack(false); return Number(1, 0); }
	if (Verb == TEXT("kick")) { P.PressAttack(true); return Number(1, 0); }
	if (Verb == TEXT("foe"))
	{
		// foe <metres ahead> [metres to the right] [stands|flees] [weak]
		const FVector At = Ahead(P, Number(1, 2), Number(2, 0)) + FVector(0, 0, 92);
		FActorSpawnParameters How;
		How.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AOrbitFightBody* Foe = GetWorld()->SpawnActor<AOrbitFightBody>(At, FRotator(0, (P.GetActorLocation() - At).Rotation().Yaw, 0), How);
		Foe->Temper = Has(TEXT("stands")) ? AOrbitFightBody::ETemper::Stands : Has(TEXT("flees")) ? AOrbitFightBody::ETemper::Flees : AOrbitFightBody::ETemper::Fights;
		if (Has(TEXT("weak"))) { Foe->Fight.health = 12; }
		Made.Add(Foe);
		return 0;
	}
	if (Verb == TEXT("quit")) { bQuit = true; return 0; }
	UE_LOG(LogOrbit, Error, TEXT("Do: nobody knows how to %s"), *Verb);
	return 0;
}

void AOrbitBodyDo::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AOrbitPlayer* P = Player();
	const AOrbitWorld* World = AOrbitWorld::Get(GetWorld());
	if (!P || !World) { return; }
	if (!bSettled)
	{
		// Pictures of a street that is still being built are of no use. It can also not take for ever.
		Waited += FApp::GetCurrentTime() - FApp::GetLastTime() > 0 ? DeltaSeconds : 0;
		if ((!World->IsSettled() && Waited < 40) || Waited < 1.5f) { return; }
		bSettled = true;
		Waited = 0;
		FixedSteps(true);
	}
	Watch(*P);
	if (ParkedId && !Parked.IsValid())
	{
		if (const AOrbitTraffic* Traffic = AOrbitTraffic::Get(GetWorld())) { Parked = Traffic->VehicleOf(ParkedId); }
		if (Parked.IsValid()) { ParkedAt = Parked->GetActorLocation(); ParkedId = 0; }
	}
	if (Film.Left > 0)
	{
		Film.Until -= DeltaSeconds;
		if (Film.Until <= 0)
		{
			Picture(FString::Printf(TEXT("%s_%02d"), *Film.Name, Film.Next++));
			Film.Until += Film.Every;
			--Film.Left;
		}
	}
	Wait -= DeltaSeconds;
	while (Wait <= 0 && bSettled)
	{
		if (Line >= Lines.Num() || bQuit) { if (Film.Left <= 0) { End(); } return; }
		FString Text = Lines[Line++];
		if (int32 Comment; Text.FindChar(TEXT('#'), Comment)) { Text.LeftInline(Comment); }
		TArray<FString> Words;
		Text.ParseIntoArrayWS(Words);
		if (Words.IsEmpty()) { continue; }
		P->Hands.bJump = P->Hands.bJump && Words[0] == TEXT("jump");           // a key is down for one action
		P->Hands.bHorn = false;
		Wait = Do(*P, Words);
		UE_LOG(LogOrbit, Verbose, TEXT("Do: %s"), *Text);
	}
}

/** Nobody may ever be inside a wall. */
void AOrbitBodyDo::Watch(const AOrbitPlayer& P)
{
	++Frames;
	const EOrbitDoing Doing = P.GetDoing();
	if (Doing == EOrbitDoing::Ride || Doing == EOrbitDoing::Board || Doing == EOrbitDoing::Down) { return; }
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(OrbitDoWatch), false, &P);
	TArray<FOverlapResult> Found;
	if (!GetWorld()->OverlapMultiByChannel(Found, P.GetActorLocation(), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(17, 62), Params)) { return; }
	const FOverlapResult* Hit = Found.FindByPredicate([](const FOverlapResult& R) { return R.bBlockingHit; });
	if (!Hit) { return; }
	if (Inside++ % 15 == 0)
	{
		UE_LOG(LogOrbit, Warning, TEXT("Do: WRONG inside %s while %s, line %d, at %s"), *GetNameSafe(Hit->GetComponent()), DoingNames[int32(Doing)], Line, *P.GetActorLocation().ToString());
	}
}

void AOrbitBodyDo::End()
{
	UE_LOG(LogOrbit, Display, TEXT("Do: finished, %d frames, %d of them inside something, %d expectations wrong"), Frames, Inside, Wrong);
	FixedSteps(false);
	if (AOrbitPlayer* P = Player()) { P->Hands = FOrbitHands(); }
	if (bQuit) { FPlatformMisc::RequestExit(true); }                        // at once: a tidy end takes minutes when the memory of this Mac is full
	Destroy();
}
