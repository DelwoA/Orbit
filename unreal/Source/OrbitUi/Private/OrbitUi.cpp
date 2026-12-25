#include "OrbitUi.h"

#include "Async/Async.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "ContentStreaming.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "OrbitLog.h"
#include "OrbitPlayer.h"
#include "OrbitSky.h"
#include "OrbitTraffic.h"
#include "OrbitUpdates.h"
#include "OrbitVehicle.h"
#include "OrbitWorld.h"
#include "UiAtlas.h"
#include "UiHud.h"
#include "UiInput.h"
#include "UiOptions.h"
#include "UiSaves.h"
#include "UiScreen.h"
#include "UiTexts.h"
#include "UiWay.h"
#include "UnrealClient.h"

using orbit::Vec2;

namespace
{
constexpr float SaveEvery = 120;                             // seconds
constexpr float ArriveMetres = 22, FoundMetres = 30;
constexpr float FirstHour = 16.2f;
constexpr int32 FirstDay = 359;

/** The place behind the title: over the roofs, with the clock tower on the right of the menu. */
const FVector TitleAt(-232600, -39500, 0);
constexpr double TitleUp = 3000;                             // over the ground
const FRotator TitleLook(-11, -106, 0);
constexpr float TitleHour = 16.9f;

/** Shows how the title looks when there is news, for pictures. */
class FSampleUpdates : public IOrbitUpdates
{
	virtual EOrbitUpdate State() const override { return EOrbitUpdate::Found; }
	virtual FString Version() const override { return TEXT("0.4.0"); }
	virtual float Percent() const override { return 0; }
	virtual FText Note() const override { return TXT("example_update", "Buses stop at their stops."); }
	virtual void Act() override {}
	virtual int32 Megabytes() const override { return 640; }
};

FAutoConsoleCommandWithWorldAndArgs ScreenCommand(TEXT("orbit.Screen"),
	TEXT("Opens a screen: Title [update], Slots [new], Options [page number], Credits, Pause, Map [at x z scale | search words | filter group | place name], Photo, ")
	TEXT("Hud [drive | walk | hurt], None. Anywhere among the words: in=en, si or ta; size=1 to 1.5; preset=0 to 3, or 4 for custom graphics; way=x,z for a way by road to a place in metres on the map."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UOrbitUi* Ui = UOrbitUi::Get(World);
		if (!Ui || Args.IsEmpty()) { return; }
		if (Ui->IsTour())
		{
			// Every stop starts from the same.
			OrbitTexts::SetLanguage(TEXT("en"));
			Ui->Options().TextSize = 1;
			Ui->Options().bCustom = false;
			Ui->ClearGoal();
		}
		TArray<FString> Words;
		for (const FString& A : Args)
		{
			FString Key, Value, X, Z;
			if (!A.Split(TEXT("="), &Key, &Value)) { Words.Add(A); }
			else if (Key == TEXT("in")) { OrbitTexts::SetLanguage(Value); }       // not "language": Unreal itself takes every command with that in it
			else if (Key == TEXT("preset"))
			{
				const int32 To = FCString::Atoi(*Value);
				Ui->Options().bCustom = To > 3;
				if (To <= 3) { FUiOptions::SetPreset(FMath::Max(To, 0)); }
				Ui->UseOptions();
			}
			else if (Key == TEXT("size")) { Ui->Options().TextSize = FMath::Clamp(FCString::Atof(*Value), 1.0f, 1.5f); }
			else if (Key == TEXT("way") && Value.Split(TEXT(","), &X, &Z)) { Ui->SetGoal({FCString::Atof(*X), FCString::Atof(*Z)}, FString(), true); }
		}
		if (Words.Num()) { Ui->Show(*Words[0], FString::Join(TArrayView<const FString>(Words).RightChop(1), TEXT(" "))); }
	}));
}

// ---- Life --------------------------------------------------------------------------------------------------------------------------------

UOrbitUi* UOrbitUi::Get(const UObject* Object)
{
	const UWorld* World = Object ? Object->GetWorld() : nullptr;
	const UGameInstance* Game = World ? World->GetGameInstance() : nullptr;
	return Game ? Game->GetSubsystem<UOrbitUi>() : nullptr;
}

bool UOrbitUi::ShouldCreateSubsystem(UObject* Outer) const
{
	return !IsRunningCommandlet() && FApp::CanEverRender() && FSlateApplication::IsInitialized();
}

void UOrbitUi::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	bTour = FCString::Strifind(FCommandLine::Get(), TEXT("-tour=")) != nullptr;
	Set = MakeShared<FUiOptions>();
	if (!bTour) { Set->Load(); Updates = IOrbitUpdates::Get(); }
	Path = MakeShared<FUiWay>();
	Last = MakeShared<FUiSave>();
	Keys = MakeShared<FUiInput>(*this);
	Hud = MakeShared<FUiHud>(*this);
	Host = SNew(SOrbitUi, this);
	FSlateApplication::Get().RegisterInputPreProcessor(Keys);
}

void UOrbitUi::Deinitialize()
{
	// The world is going already: what is written is how the player was a second ago.
	if (bPlaying && !bTour && Slot >= 0 && Last->Written.GetTicks() > 0) { OrbitSaves::Write(OrbitSaves::Path(Slot), *Last); }
	bPlaying = false;
	if (!bTour) { Set->Save(); }                             // the options may still be open
	Stack.Reset();
	if (Loading.IsValid()) { Loading.Wait(); }
	if (FSlateApplication::IsInitialized()) { FSlateApplication::Get().UnregisterInputPreProcessor(Keys); }
	if (UGameViewportClient* View = GetGameInstance()->GetGameViewportClient()) { View->RemoveViewportWidgetContent(Host.ToSharedRef()); }
	Host.Reset();
	Super::Deinitialize();
}

TStatId UOrbitUi::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UOrbitUi, STATGROUP_Tickables); }

void UOrbitUi::Begin(UWorld& World)
{
	In = &World;
	bPlaying = false;
	Stack.Reset();
	TitleEye = nullptr;
	Own = nullptr;
	*Path = {};
	if (UGameViewportClient* View = World.GetGameViewport())
	{
		View->RemoveViewportWidgetContent(Host.ToSharedRef());
		View->AddViewportWidgetContent(Host.ToSharedRef(), 100);
	}
	LoadPictures();

	// The network of the traffic is 48 MB. Only without traffic does the map read its own.
	if (Loading.IsValid()) { Loading.Wait(); }
	bAtlas = false;
	Map = MakeShared<FUiAtlas>();
	Loading = Async(EAsyncExecution::Thread, [Atlas = Map, bOwn = AOrbitTraffic::Get(&World) == nullptr] { return Atlas->Load(bOwn); });

	if (bTour)
	{
		// Always the same, whatever this Mac speaks or somebody set.
		Set->Language = TEXT("en");
		Set->Apply(Controller());
		return;
	}
	if (Set->bFirst)
	{
		FUiOptions::SetPreset(FUiOptions::PresetForThisMac());
		Set->bFirst = false;
		Set->Save();
	}
	Set->Apply(Controller());
	// For trying things out: straight into a game that is not saved.
	if (FParse::Param(FCommandLine::Get(), TEXT("notitle"))) { bPlaying = true; Changed(); }
	else { OpenTitle(); }
}

void UOrbitUi::LoadPictures()
{
	const auto Load = [](const TCHAR* Name, TObjectPtr<UTexture2D>& Picture, TSharedPtr<FSlateBrush>& Brush)
	{
		Picture = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Ui/%s.%s"), Name, Name));
		if (!Picture) { UE_LOG(LogOrbit, Warning, TEXT("There is no picture %s for the map"), Name); return; }
		Brush = MakeShared<FSlateBrush>();
		Brush->SetResourceObject(Picture);
		Brush->ImageSize = FVector2f(Picture->GetSizeX(), Picture->GetSizeY());
		Brush->DrawAs = ESlateBrushDrawType::Image;
	};
	Load(TEXT("Sheet"), SheetPicture, SheetBrush);
	Load(TEXT("Ground"), GroundPicture, GroundBrush);
}

void UOrbitUi::FinishAtlas()
{
	const bool bRead = Loading.Get();
	Loading.Reset();
	if (!bRead) { UE_LOG(LogOrbit, Error, TEXT("The map cannot be read from Content/World/ui")); return; }
	const AOrbitTraffic* Traffic = AOrbitTraffic::Get(In.Get());
	Map->Finish(Traffic ? &Traffic->Net() : nullptr);
	bAtlas = true;
}

void UOrbitUi::Tick(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	if (!World || !World->HasBegunPlay() || !Controller()) { return; }
	if (In != World) { Begin(*World); }
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);
	if (Loading.IsValid() && Loading.IsReady()) { FinishAtlas(); }

	WatchPlayer();
	WatchGoal(Dt);
	Keys->Step(Dt);
	if (!Stack.IsEmpty())
	{
		const TSharedRef<FUiScreen> Top = Stack.Last();      // it may close itself
		Top->Age += Dt;
		Top->Step(Dt);
	}
	Hud->Step(Dt);
	StepCover(Dt);

	if (IsPlaying())
	{
		Played += Dt;
		SinceWritten += Dt;
		SinceLook += Dt;
		if (SinceLook > 1)
		{
			SinceLook = 0;
			WatchPlaces();
			if (Slot >= 0) { Snapshot(*Last); }
		}
		if (SinceWritten > SaveEvery) { SaveNow(); }
	}
	if (bTour) { WatchPictures(); }
}

void UOrbitUi::WatchPictures()
{
	// A tour takes its pictures without the interface, unless a stop asked for a screen.
	if (bInPicture && FScreenshotRequest::IsScreenshotRequested() && !FScreenshotRequest::ShouldShowUI())
	{
		const FString File = FScreenshotRequest::GetFilename();
		FScreenshotRequest::RequestScreenshot(File, true, false);
	}
}

// ---- What the player does ----------------------------------------------------------------------------------------------------------------

APlayerController* UOrbitUi::Controller() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetFirstPlayerController() : nullptr;
}

AOrbitPlayer* UOrbitUi::Player() const
{
	const APlayerController* C = Controller();
	return C && bPlaying ? Cast<AOrbitPlayer>(C->GetPawn()) : nullptr;
}

void UOrbitUi::WatchPlayer()
{
	const APlayerController* C = Controller();
	if (const AOrbitPlayer* P = Player())
	{
		HereAt = ToMap(P->HipsAt());
		Looking = FMath::DegreesToRadians(float(C->GetControlRotation().Yaw));
		if (AOrbitVehicle* V = P->GetRiding()) { Own = V; }
	}
	else if (C && C->PlayerCameraManager)
	{
		HereAt = ToMap(C->PlayerCameraManager->GetCameraLocation());
		Looking = FMath::DegreesToRadians(float(C->PlayerCameraManager->GetCameraRotation().Yaw));
	}
	// Left far behind, it goes back to the traffic and is somebody else's: hidden, or already on its way in another colour.
	if (Own.IsValid() && Own->GetMode() == EOrbitVehicleMode::Guided) { Own = nullptr; }
}

void UOrbitUi::WatchPlaces()
{
	if (!bAtlas || !Player()) { return; }
	TArray<int32> Near;
	Map->PlacesNear(HereAt, FoundMetres, Near);
	for (const int32 P : Near) { if (!Map->Places[P].Name.IsEmpty()) { FoundPlaces.Add(FUiAtlas::KeyOf(Map->Places[P])); } }
}

// ---- The way -----------------------------------------------------------------------------------------------------------------------------

void UOrbitUi::SetGoal(Vec2 To, const FString& Name, bool bByRoad)
{
	*Path = {};
	Path->bOn = true;
	Path->bByRoad = bByRoad;
	Path->To = To;
	Path->Name = Name;
	if (bByRoad) { FindRoute(); }
}

void UOrbitUi::ClearGoal() { *Path = {}; }

void UOrbitUi::FindRoute()
{
	FUiWay& W = *Path;
	W.Off = 0;
	if (!bAtlas || !Map->Net) { return; }                    // WatchGoal asks again
	W.From = HereAt;
	// Only somebody who drives minds which way they face.
	const AOrbitPlayer* P = Player();
	const FVector Nose = P && P->GetRiding() ? P->GetRiding()->Nose() : FVector::ZeroVector;
	const float Heading = float(FMath::Atan2(Nose.Y, Nose.X));
	orbit::RoadNet::Route New = Map->Net->route(HereAt, W.To, Nose.IsNearlyZero() ? nullptr : &Heading);
	if (New.found)
	{
		W.Route = MoveTemp(New);
		W.Progress = {};
	}
	else if (!W.Route.found)                                 // far from all roads the old way stays, to come back to
	{
		W.bByRoad = false;
		Say(TXT("way_none", "No road goes there. The mark stays on the map."));
	}
}

void UOrbitUi::WatchGoal(float Dt)
{
	FUiWay& W = *Path;
	if (!W.bOn || !W.bByRoad || !bAtlas) { return; }
	if (!W.Route.found) { FindRoute(); return; }
	W.Progress = orbit::ui::follow(W.Route.line, W.Progress, HereAt);
	W.Off = W.Progress.off > 30 ? W.Off + Dt : 0;
	if (orbit::length(W.To - HereAt) < ArriveMetres && Player())
	{
		Say(W.Name.IsEmpty() ? TXT("way_there", "You are there.") : FText::Format(TXT("way_there_name", "You are there: {0}"), FText::FromString(W.Name)));
		ClearGoal();
	}
	else if (W.Off > 2.5f && orbit::length(HereAt - W.From) > 40) { FindRoute(); }       // the same place would give the same way
}

// ---- Screens -----------------------------------------------------------------------------------------------------------------------------

void UOrbitUi::Say(const FText& Message, float For) { Hud->Say(Message, For); }
void UOrbitUi::Subtitle(const FText& Who, const FText& What, float For) { Hud->Subtitle(Who, What, For); }

void UOrbitUi::Show(FName Screen, const FString& Argument)
{
	if (bTour)
	{
		// Every stop starts from nothing, and the map has to be there at once.
		CloseAll();
		Hud->Example(FString());
		bInPicture = Screen != TEXT("None");
		if (Loading.IsValid()) { Loading.Wait(); FinishAtlas(); }
	}
	if (Screen == TEXT("None")) { if (bPlaying || bTour) { CloseAll(); } return; }
	if (Screen == TEXT("Hud")) { Hud->Example(Argument); return; }
	if (!Stack.IsEmpty() && Stack.Last()->Name() == Screen) { Stack.Last()->Take(Argument); return; }

	struct FKnown { const TCHAR* Name; TSharedRef<FUiScreen> (*Make)(UOrbitUi&); };
	static const FKnown Known[] = {{TEXT("Title"), MakeTitle}, {TEXT("Pause"), MakePause}, {TEXT("Slots"), MakeSlots}, {TEXT("Credits"), MakeCredits}, {TEXT("Options"), MakeOptions}, {TEXT("Map"), MakeMap}, {TEXT("Photo"), MakePhoto}};
	for (const FKnown& K : Known)
	{
		if (Screen != K.Name) { continue; }
		if (Screen == TEXT("Pause")) { SaveNow(); }
		if (Screen == TEXT("Title") && bTour) { Updates = Argument == TEXT("update") ? MakeShared<FSampleUpdates>() : TSharedPtr<IOrbitUpdates>(); }
		const TSharedRef<FUiScreen> New = K.Make(*this);
		Open(New);
		if (!Argument.IsEmpty()) { New->Take(Argument); }
		return;
	}
	UE_LOG(LogOrbit, Warning, TEXT("There is no screen %s"), *Screen.ToString());
}

void UOrbitUi::Open(const TSharedRef<FUiScreen>& Screen)
{
	Stack.Add(Screen);
	Changed();
}

void UOrbitUi::Back()
{
	if (Stack.IsEmpty() || (Stack.Num() == 1 && !bPlaying && !bTour)) { return; }
	const TSharedRef<FUiScreen> Top = Stack.Pop();
	Top->Closed();
	Changed();
}

void UOrbitUi::CloseAll()
{
	while (!Stack.IsEmpty()) { Stack.Pop()->Closed(); }
	Changed();
}

void UOrbitUi::Resume()
{
	if (bPlaying) { CloseAll(); }
}

void UOrbitUi::Changed()
{
	Keys->Forget();
	APlayerController* C = Controller();
	if (bTour || !C) { return; }
	const bool bOpen = !Stack.IsEmpty(), bCursor = bOpen && Stack.Last()->ShowsCursor();
	UGameplayStatics::SetGamePaused(GetWorld(), bOpen && Stack.Last()->Pauses());
	C->FlushPressedKeys();
	Host->SetVisibility(bCursor ? EVisibility::Visible : EVisibility::HitTestInvisible);
	C->SetShowMouseCursor(bCursor);
	if (bCursor)
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(Host);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		C->SetInputMode(Mode);
	}
	else { C->SetInputMode(FInputModeGameOnly()); }          // the game holds the mouse, also for the photo mode; FUiInput takes the keys before it
}

void UOrbitUi::Act(EUiAct What)
{
	if (Stack.IsEmpty() || bCovering) { return; }
	if (What == EUiAct::Pause) { Resume(); return; }         // the button that opened the menu closes it, from any page of it
	const TSharedRef<FUiScreen> Top = Stack.Last();
	Top->Act(What);
}
void UOrbitUi::Mouse(const FUiMouse& What) { if (!Stack.IsEmpty() && !bCovering) { const TSharedRef<FUiScreen> Top = Stack.Last(); Top->Mouse(What); } }
void UOrbitUi::Typed(TCHAR Letter) { if (Typing() && !bCovering) { const TSharedRef<FUiScreen> Top = Stack.Last(); Top->Typed(Letter); } }
bool UOrbitUi::Typing() const { return !Stack.IsEmpty() && Stack.Last()->Typing(); }
bool UOrbitUi::Flies() const { return !Stack.IsEmpty() && Stack.Last()->Flies(); }

TSharedPtr<SWindow> UOrbitUi::Window() const
{
	const UGameViewportClient* View = GetGameInstance()->GetGameViewportClient();
	return View ? const_cast<UGameViewportClient*>(View)->GetWindow() : nullptr;
}
const FGeometry& UOrbitUi::ScreenGeometry() const { return Host->Seen; }

bool UOrbitUi::IsReady() const
{
	const AOrbitWorld* World = AOrbitWorld::Get(GetWorld());
	return !Loading.IsValid() && World && World->IsSettled();
}

void UOrbitUi::Paint(FUiPen& Pen)
{
	if (!In.IsValid()) { return; }
	if (!Flies()) { Hud->Paint(Pen); Pen.Up(); Pen.Alpha = 1; }
	if (!Stack.IsEmpty()) { const TSharedRef<FUiScreen> Top = Stack.Last(); Top->Paint(Pen); Pen.Up(); Pen.Alpha = 1; }
	Hud->PaintMessages(Pen);
	if (CoverNow > 0)
	{
		Pen.Up();
		Pen.Alpha = FMath::SmoothStep(0.0f, 1.0f, CoverNow);
		Pen.Fill(FUiBox(0, 0, Pen.Size.X, Pen.Size.Y), OrbitStyle::Ink);
		Pen.Up();
		Pen.Text({104, 214}, CoverTitle, {EUiFont::Heavy, 92 / Pen.TextSize, OrbitStyle::Paper}, EUiAlign::Left, Pen.Size.X - 208);
	}
}

void UOrbitUi::UseOptions() { Set->Apply(Controller()); }

// ---- Going to places ---------------------------------------------------------------------------------------------------------------------

void UOrbitUi::Cover(const FText& Title, TFunction<void()> Then)
{
	if (bCovering) { return; }
	bCovering = true;
	CoverStep = ECover::Closing;
	CoverTitle = Title;
	CoverThen = MoveTemp(Then);
}

void UOrbitUi::StepCover(float Dt)
{
	if (!bCovering) { return; }
	switch (CoverStep)
	{
	case ECover::Closing:
		CoverNow = FMath::Min(CoverNow + Dt / 0.25f, 1.0f);
		if (CoverNow >= 1) { CoverStep = ECover::Closed; CoverFrames = 0; }
		break;
	case ECover::Closed:
		// Loading holds the program up, so the cover has to be on the screen before.
		if (++CoverFrames < 3) { break; }
		CoverThen();
		CoverThen = nullptr;
		CoverStep = ECover::Opening;
		CoverHeld = 0;
		break;
	case ECover::Opening:
		if (!IsReady()) { break; }
		// The boards and walls of the new place are blurred until their pictures have come from the disk. Not for ever: with little memory some never come.
		CoverHeld += FMath::Min(Dt, 0.1f);
		if (CoverHeld < 0.5f || (CoverHeld < 5 && CoverNow >= 1 && IStreamingManager::Get().GetNumWantingResources() > 0)) { break; }
		CoverNow = FMath::Max(CoverNow - Dt / 0.6f, 0.0f);
		if (CoverNow <= 0) { bCovering = false; }
		break;
	}
}

UOrbitUi::FSpot UOrbitUi::SpotFor(Vec2 To, bool bVehicle) const
{
	FSpot S;
	S.Ground = FVector(To.x * 100, To.y * 100, 0);
	const AOrbitWorld* World = AOrbitWorld::Get(GetWorld());
	if (World && !bVehicle)
	{
		for (const FOrbitPlace& L : World->Info().Landmarks) { if (orbit::length(ToMap(L.At) - To) < 1) { S.Ground = L.At; S.Yaw = L.Yaw; return S; } }
	}
	const orbit::RoadNet* Net = bAtlas ? Map->Net : nullptr;
	// The nearest road may lie in the strip at the edge of the map, where nobody can go: then look further in.
	const FBox2D Walked = OrbitMap::Open(World ? World->Info().Bounds : OrbitMap::FBounds());
	orbit::RoadNet::Near N;
	for (int32 Step = 0; Net && Step < 12; ++Step)
	{
		const FVector2D Aim = Walked.ExpandBy(-10 - 50.0 * Step).GetClosestPointTo(FVector2D(To.x, To.y));
		const Vec2 At{float(Aim.X), float(Aim.Y)};
		N = bVehicle ? Net->nearestDriven(At, 600) : Net->nearest(At, 600);
		if (N.edge >= 0 && Walked.ExpandBy(-10).IsInside(FVector2D(N.at.x, N.at.z))) { break; }
		N.edge = -1;
	}
	if (N.edge < 0) { S.Ground = FVector(Walked.ExpandBy(-10).GetClosestPointTo(FVector2D(To.x, To.y)) * 100, 0); return S; }
	const orbit::RoadNet::Edge& Road = Net->edges()[size_t(N.edge)];
	const Vec2 Left = orbit::leftOf(N.along);
	if (bVehicle)
	{
		S.Ground = OrbitMap::ToUnreal(N.at) + FVector(Left.x, Left.y, 0) * Road.width * 25;
		S.Yaw = FMath::RadiansToDegrees(orbit::angleOf(N.along));
		return S;
	}
	const bool bLeft = orbit::dot(To - N.at.flat(), Left) > 0;
	const bool bHere = Net->verge(N.edge, N.s, bLeft).open, bThere = Net->verge(N.edge, N.s, !bLeft).open;
	const Vec2 Side = bLeft ? Left : Left * -1;
	const Vec2 At = bHere ? Net->beside(N.edge, N.s, bLeft).flat() : bThere ? Net->beside(N.edge, N.s, !bLeft).flat() : N.at.flat() + Side * (Road.width * 0.5f - 0.4f);
	const Vec2 Look = To - At;
	S.Ground = FVector(At.x * 100, At.y * 100, N.at.y * 100);
	S.Yaw = FMath::RadiansToDegrees(orbit::angleOf(orbit::length(Look) > 1 ? Look : N.along));
	return S;
}

FVector UOrbitUi::Floor(const FVector& At) const
{
	AOrbitWorld* World = AOrbitWorld::Get(GetWorld());
	if (!World) { return At; }
	World->LoadNow(At);
	const double Ground = World->GroundHeight(At.X, At.Y);
	FVector Out(At.X, At.Y, Ground);
	FHitResult Hit;
	const FVector From(At.X, At.Y, FMath::Max(At.Z, Ground) + 150);
	if (GetWorld()->LineTraceSingleByChannel(Hit, From, FVector(At.X, At.Y, Ground - 500), ECC_WorldStatic)) { Out.Z = Hit.Location.Z; }
	return Out;
}

void UOrbitUi::Travel(Vec2 To, const FText& Name)
{
	if (!bPlaying) { return; }
	Cover(Name, [this, To]
	{
		CloseAll();
		AOrbitPlayer* P = Player();
		if (!P) { return; }
		const FSpot S = SpotFor(To, P->GetRiding() != nullptr);
		P->Travel(Floor(S.Ground), S.Yaw);
		if (AOrbitTraffic* Traffic = AOrbitTraffic::Get(GetWorld())) { Traffic->Clear(); }
		// Otherwise the world would go back to loading what lies round the old place.
		Controller()->UpdateCameraManager(0);
	});
}

// ---- Games -------------------------------------------------------------------------------------------------------------------------------

void UOrbitUi::OpenTitle()
{
	UWorld* World = GetWorld();
	APlayerController* C = Controller();
	bPlaying = false;
	Slot = -1;
	ClearGoal();
	if (APawn* Old = C->GetPawn()) { C->UnPossess(); Old->Destroy(); }
	if (AOrbitVehicle* V = Own.Get()) { V->Destroy(); }
	Own = nullptr;

	const AOrbitWorld* Land = AOrbitWorld::Get(World);
	FActorSpawnParameters How;
	How.ObjectFlags |= RF_Transient;
	const FVector At = TitleAt + FVector(0, 0, (Land ? Land->GroundHeight(TitleAt.X, TitleAt.Y) : 1500) + TitleUp);
	ACameraActor* Eye = World->SpawnActor<ACameraActor>(At, TitleLook, How);
	Eye->GetCameraComponent()->SetFieldOfView(62);
	Eye->GetCameraComponent()->SetConstraintAspectRatio(false);
	TitleEye = Eye;
	C->SetViewTarget(Eye);
	C->PlayerCameraManager->StopCameraFade();                                                    // whoever leaves while passed out sees nothing else
	C->UpdateCameraManager(0);
	if (AOrbitSky* Sky = AOrbitSky::Get(World))
	{
		Sky->bRunning = false;
		Sky->Day = FirstDay;
		Sky->SetWeather(EOrbitWeather::Clear, true);
		Sky->SetHour(TitleHour);
	}
	Open(MakeTitle(*this));
}

void UOrbitUi::NewBody(const FSpot& At)
{
	APlayerController* C = Controller();
	AGameModeBase* Rules = GetWorld()->GetAuthGameMode();
	if (APawn* Old = C->GetPawn()) { C->UnPossess(); Old->Destroy(); }
	const FVector Ground = Floor(At.Ground);
	Rules->RestartPlayerAtTransform(C, FTransform(FRotator(0, At.Yaw, 0), Ground + FVector(0, 0, 120)));
	C->PlayerCameraManager->StopCameraFade();
	if (AOrbitPlayer* P = Cast<AOrbitPlayer>(C->GetPawn()))
	{
		P->Travel(Ground, At.Yaw);
		P->OnPassedOut.AddWeakLambda(this, [this] { Say(TXT("passed_out", "You passed out. Somebody takes you to a clinic."), 7); });
	}
	Set->Apply(C);
	C->UpdateCameraManager(0);
}

void UOrbitUi::Start(int32 InSlot, const FUiSave* From, const Vec2* Place)
{
	CloseAll();
	if (AOrbitVehicle* V = Own.Get()) { V->Destroy(); }
	Own = nullptr;
	ClearGoal();
	FoundPlaces.Reset();
	Slot = InSlot;
	SavedAt = 0;
	bSaveFailed = bToldLost = false;
	Played = 0;
	SinceWritten = SinceLook = 0;
	*Last = {};
	if (AOrbitSky* Sky = AOrbitSky::Get(GetWorld()))
	{
		Sky->Day = From ? From->Day : FirstDay;
		Sky->SetWeather(From ? EOrbitWeather(From->Weather) : EOrbitWeather::Clear, true);
		Sky->SetHour(From ? From->Hour : FirstHour);
		Sky->bRunning = true;
	}
	bPlaying = true;
	if (From) { Restore(*From); }
	else
	{
		const AOrbitWorld* World = AOrbitWorld::Get(GetWorld());
		const Vec2 First = Place ? *Place : World && World->Info().Landmarks.Num() ? ToMap(World->Info().Landmarks[0].At) : Vec2{};
		NewBody(SpotFor(First, false));
	}
	if (TitleEye.IsValid()) { TitleEye->Destroy(); }
	if (AOrbitTraffic* Traffic = AOrbitTraffic::Get(GetWorld())) { Traffic->Clear(); }
	WatchPlayer();
	SaveNow();
}

void UOrbitUi::NewGame(int32 InSlot)
{
	if (!MayEnd()) { return; }
	Cover(TXT("cover_start", "Piliyandala"), [this, InSlot] { Start(InSlot, nullptr, nullptr); });
}

void UOrbitUi::StartAt(Vec2 At, const FText& Name)
{
	int32 Free = -1;
	for (int32 i = OrbitSaves::Slots - 1; i >= 0; --i) { if (OrbitSaves::IsFree(OrbitSaves::Path(i))) { Free = i; } }
	Cover(Name, [this, At, Free]
	{
		Start(Free, nullptr, &At);
		if (Free < 0) { Say(TXT("save_full", "All three slots are full, so this game is not saved."), 8); }
	});
}

void UOrbitUi::Continue(int32 InSlot)
{
	const TOptional<FUiSave> S = OrbitSaves::Read(OrbitSaves::Path(InSlot));
	if (!S) { Say(TXT("save_broken", "This saved game cannot be read.")); return; }
	if (!MayEnd()) { return; }
	Cover(FText::FromString(S->Area), [this, InSlot, Game = *S] { Start(InSlot, &Game, nullptr); });
}

void UOrbitUi::ToTitle()
{
	if (!MayEnd()) { return; }
	Cover(TXT("cover_title", "Orbit"), [this]
	{
		CloseAll();
		if (AOrbitWorld* World = AOrbitWorld::Get(GetWorld())) { World->LoadNow(TitleAt); }
		OpenTitle();
		if (AOrbitTraffic* Traffic = AOrbitTraffic::Get(GetWorld())) { Traffic->Clear(); }
	});
}

void UOrbitUi::Quit()
{
	if (!MayEnd()) { return; }
	UKismetSystemLibrary::QuitGame(GetWorld(), Controller(), EQuitPreference::Quit, false);
}

bool UOrbitUi::MayEnd()
{
	if (!Player() || bTour || SaveNow() || (Slot >= 0 && !bSaveFailed) || bToldLost) { return true; }
	bToldLost = true;
	Say(Slot < 0 ? TXT("leave_unsaved", "This game is not saved. Press again to leave it.")
		: TXT("leave_failed", "The game could not be saved. Is the disk full? Press again to leave all the same."), 8);
	return false;
}

bool UOrbitUi::SaveNow()
{
	const AOrbitPlayer* P = Player();
	// Nobody wants to go on from the moment before the clinic.
	if (!P || bTour || Slot < 0 || P->GetHealth() <= 0) { return false; }
	SinceWritten = 0;
	Snapshot(*Last);
	bSaveFailed = !OrbitSaves::Write(OrbitSaves::Path(Slot), *Last);
	if (bSaveFailed)
	{
		Say(TXT("save_failed", "The game could not be saved. Is the disk full?"), 8);
		return false;
	}
	bToldLost = false;
	SavedAt = FPlatformTime::Seconds();
	return true;
}

void UOrbitUi::Snapshot(FUiSave& S) const
{
	const AOrbitPlayer* P = Player();
	if (!P || P->GetHealth() <= 0) { return; }
	S = {};
	S.Written = FDateTime::UtcNow();
	S.Played = Played;
	S.At = OrbitMap::FromUnreal(P->HipsAt());
	S.Yaw = FRotator::NormalizeAxis(float(Controller()->GetControlRotation().Yaw));
	if (const FUiPlace* Area = bAtlas ? Map->AreaAt(HereAt) : nullptr) { S.Area = Area->Name; }
	if (const AOrbitSky* Sky = AOrbitSky::Get(GetWorld()))
	{
		S.Hour = Sky->Hour;
		S.Day = Sky->Day;
		S.Weather = int32(Sky->Weather);
	}
	if (const AOrbitVehicle* V = Own.Get())
	{
		S.bVehicle = true;
		S.bRiding = P->GetRiding() == V;
		S.Kind = V->Kind;
		S.VehicleAt = OrbitMap::FromUnreal(V->GetActorLocation());
		S.VehicleYaw = FRotator::NormalizeAxis(float(V->Nose().Rotation().Yaw));
		S.Colour = V->GetPaint();
		S.bLights = V->bLights;
		S.bDrowned = V->State.drowned;
		S.Damage = V->State.damage;
	}
	S.bGoal = Path->bOn;
	S.bGoalByRoad = Path->bByRoad;
	S.Goal = Path->To;
	S.GoalName = Path->Name;
	S.Found = FoundPlaces;
}

void UOrbitUi::Restore(const FUiSave& S)
{
	Played = S.Played;
	FoundPlaces = S.Found;
	FSpot Spot{OrbitMap::ToUnreal(S.At), S.Yaw};
	// A game that was saved nearer to the edge of the map than one can go now.
	const AOrbitWorld* Land = AOrbitWorld::Get(GetWorld());
	const FBox2D Walked = OrbitMap::Open(Land ? Land->Info().Bounds : OrbitMap::FBounds());
	const auto IsOpen = [&Walked](const orbit::Vec3& P) { return Walked.IsInside(FVector2D(P.x, P.z)); };
	if (!IsOpen(S.At)) { Spot = SpotFor(S.At.flat(), false); }
	if (S.bVehicle && IsOpen(S.VehicleAt))
	{
		const FVector Ground = OrbitMap::ToUnreal(S.VehicleAt);
		if (AOrbitWorld* World = AOrbitWorld::Get(GetWorld())) { World->LoadNow(Ground); }
		if (AOrbitVehicle* V = OrbitSaves::MakeVehicle(GetWorld(), S))
		{
			Own = V;
			// At once: the streets here are filled as soon as the camera arrives, and a car must not appear inside this one.
			if (AOrbitTraffic* Traffic = AOrbitTraffic::Get(GetWorld())) { Traffic->Expect(V); }
			if (S.bRiding)
			{
				Spot.Ground = Ground + V->Right() * (V->Shape().size.x * 50 + 70);
				Spot.Yaw = FRotator::NormalizeAxis(S.VehicleYaw - 60);      // looks at the door
			}
		}
	}
	NewBody(Spot);
	WatchPlayer();                                           // the way starts here, not at the title
	if (S.bGoal) { SetGoal(S.Goal, S.GoalName, S.bGoalByRoad); }
}
