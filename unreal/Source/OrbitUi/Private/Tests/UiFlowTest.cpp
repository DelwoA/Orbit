// Plays the start of a game as a person would: new game, a vehicle, pause, the map, travelling, back to the title, and on with the saved game.
// It needs a program that runs without -tour, and its own folder for the saves, so that it never touches real ones:
//   -saves=<folder> -ExecCmds="Automation RunTests Orbit.Flow; Quit"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "OrbitPlayer.h"
#include "OrbitSky.h"
#include "OrbitUi.h"
#include "OrbitVehicle.h"
#include "OrbitWorld.h"
#include "UiAtlas.h"
#include "UiFiles.h"
#include "UiInput.h"
#include "UiSaves.h"
#include "UiWay.h"
#include "UnrealClient.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
UOrbitUi* TheUi()
{
	for (const FWorldContext& C : GEngine->GetWorldContexts())
	{
		if (C.WorldType == EWorldType::Game) { return UOrbitUi::Get(C.World()); }
	}
	return nullptr;
}

struct FFlow
{
	FAutomationTestBase* Test = nullptr;
	int32 Step = 0;
	double Since = 0;
	orbit::Vec2 SavedAt;
	float SavedHour = 0;
	bool bRode = false;
	TArray<FKey> Down;

	bool bKeys() const { return FSlateApplication::Get().GetActiveTopLevelWindow() == TheUi()->Window(); }
	/** The key when the window is in front, otherwise what the key means: a test must not take the keyboard away from somebody. */
	void Press(const FKey& Key, EUiAct Act)
	{
		if (!bKeys()) { TheUi()->Act(Act); return; }
		Hold(Key);
		Release();
	}
	void Hold(const FKey& Key)
	{
		FSlateApplication::Get().ProcessKeyDownEvent(FKeyEvent(Key, FModifierKeysState(), 0, false, 0, 0));
		Down.Add(Key);
	}
	void Release()
	{
		for (const FKey& K : Down) { FSlateApplication::Get().ProcessKeyUpEvent(FKeyEvent(K, FModifierKeysState(), 0, false, 0, 0)); }
		Down.Reset();
	}
	void Picture(const TCHAR* Name) { FScreenshotRequest::RequestScreenshot(OrbitFiles::Folder() / FString(Name) + TEXT(".png"), true, false); }
	static IConsoleVariable* Rings() { return IConsoleManager::Get().FindConsoleVariable(TEXT("orbit.FarRings")); }
	void Next() { ++Step; Since = FPlatformTime::Seconds(); }

	/** True when it is over. */
	bool Go()
	{
		UOrbitUi* Ui = TheUi();
		const double Now = FPlatformTime::Seconds(), Waited = Now - Since;
		if (Since == 0) { Since = Now; return false; }
		if (Waited > 120) { Test->AddError(FString::Printf(TEXT("Step %d takes longer than two minutes"), Step)); return true; }
		if (!Ui) { return false; }
		UWorld* World = Ui->GetWorld();
		AOrbitPlayer* P = Ui->Player();
		switch (Step)
		{
		case 0:                                              // the title, clear to see
			if (!Ui->IsReady() || Ui->IsBusy() || Waited < 4) { return false; }
			Test->TestTrue(TEXT("the title is open"), Ui->IsOpen() && !Ui->HasGame());
			Test->AddInfo(bKeys() ? TEXT("with real keys") : TEXT("without keys: the window is not in front"));
			Picture(TEXT("1 title"));
			Next();
			return false;
		case 1:
			if (Waited < 1) { return false; }
			Press(EKeys::Enter, EUiAct::Accept);             // New game
			Next();
			return false;
		case 2:
			if (!Ui->IsPlaying() || Waited < 5) { return false; }
			if (!Test->TestNotNull(TEXT("there is a player"), P)) { return true; }
			Test->TestEqual(TEXT("in the first slot"), Ui->CurrentSlot(), 0);
			Test->TestTrue(TEXT("saved at once"), IFileManager::Get().FileExists(*OrbitSaves::Path(0)));
			Test->TestFalse(TEXT("the world runs"), UGameplayStatics::IsGamePaused(World));
			Test->TestTrue(TEXT("on the ground"), FMath::Abs(P->GetActorLocation().Z - AOrbitWorld::Get(World)->GroundHeight(P->GetActorLocation().X, P->GetActorLocation().Y)) < 400);
			Picture(TEXT("2 start"));
			Next();
			return false;
		case 3:
		{
			if (Waited < 1) { return false; }
			FUiSave With;
			With.VehicleAt = OrbitMap::FromUnreal(P->GetActorLocation() + P->GetActorForwardVector() * 230 - FVector(0, 0, 85));
			With.VehicleYaw = float(P->GetActorRotation().Yaw) + 90;
			With.Colour = FLinearColor(0.02f, 0.2f, 0.5f);
			Test->TestNotNull(TEXT("a vehicle"), OrbitSaves::MakeVehicle(World, With));
			Next();
			return false;
		}
		case 4:
			if (Waited < 2) { return false; }
			if (bKeys()) { Hold(EKeys::F); }
			Next();
			return false;
		case 5:
			if (Waited > 0.15) { Release(); }
			if (!P->GetRiding() && Waited < 12) { return false; }
			bRode = P->GetRiding() != nullptr && P->GetDoing() == EOrbitDoing::Ride;
			if (!bRode && P->GetRiding() && Waited < 12) { return false; }
			if (!bRode) { Test->AddWarning(TEXT("nobody got into the vehicle, so it is not checked in the saved game")); }
			else { Hold(EKeys::W); }
			Next();
			return false;
		case 6:
			if (Waited < 4) { return false; }
			Picture(TEXT("3 drive"));
			Next();
			return false;
		case 7:
			if (Waited < 0.5) { return false; }
			Release();
			Next();
			return false;
		case 8:
			if (Waited < 0.5) { return false; }
			if (bKeys()) { Hold(EKeys::Escape); Release(); } else { Ui->Show(TEXT("Pause")); }
			Next();
			return false;
		case 9:
			if (Waited < 1) { return false; }
			Test->TestTrue(TEXT("the menu is open"), Ui->IsOpen());
			Test->TestTrue(TEXT("the world stands still"), UGameplayStatics::IsGamePaused(World));
			Picture(TEXT("4 pause"));
			Next();
			return false;
		case 10:
			if (Waited < 0.5) { return false; }
			Press(EKeys::Down, EUiAct::Down);
			Press(EKeys::Enter, EUiAct::Accept);             // Map
			Next();
			return false;
		case 11:
			if (Waited < 0.5) { return false; }
			Press(EKeys::Tab, EUiAct::First);
			Test->TestTrue(TEXT("the search takes letters"), Ui->Typing());
			for (const TCHAR C : FString(TEXT("kesbewa junction"))) { Ui->Typed(C); }
			Press(EKeys::Enter, EUiAct::Accept);             // the first that is found
			Next();
			return false;
		case 12:
			if (Waited < 0.5) { return false; }
			Press(EKeys::Enter, EUiAct::Accept);             // Show the way
			Next();
			return false;
		case 13:
			if (Waited < 1.5) { return false; }
			Test->TestTrue(TEXT("there is a way by road"), Ui->Way().bOn && Ui->Way().Route.found);
			Test->TestTrue(TEXT("and the game goes on"), Ui->IsPlaying());
			SavedAt = Ui->Way().To;
			Picture(TEXT("5 way"));
			Next();
			return false;
		case 14:
			if (Waited < 0.5) { return false; }
			Ui->Travel(SavedAt, FText::FromString(TEXT("Kesbewa Junction")));
			Next();
			return false;
		case 15:
			if (!Ui->IsPlaying() || Waited < 5) { return false; }
			Test->TestTrue(TEXT("travelled there"), orbit::length(Ui->Here() - SavedAt) < 80);
			Test->TestFalse(TEXT("arrived, so the way is over"), Ui->Way().bOn && orbit::length(Ui->Here() - SavedAt) < 20);
			Test->TestEqual(TEXT("still in the vehicle"), P->GetRiding() != nullptr, bRode);
			Picture(TEXT("6 there"));
			Next();
			return false;
		case 16:
			if (Waited < 1) { return false; }
			// Further to see, and then a way inside the same square: both need squares that were not wanted a moment ago.
			Rings()->Set(Rings()->GetInt() + 1, ECVF_SetByCode);
			Ui->Travel(Ui->Here(), FText::FromString(TEXT("the same place")));
			Next();
			return false;
		case 17:
			if (!Ui->IsPlaying() || Waited < 3) { return false; }
			Test->TestTrue(TEXT("the new squares are there"), AOrbitWorld::Get(World)->IsSettled());
			Rings()->Unset(ECVF_SetByCode);
			Next();
			return false;
		case 18:
			if (Waited < 1) { return false; }
			SavedAt = Ui->Here();
			SavedHour = AOrbitSky::Get(World)->Hour;
			Ui->ToTitle();
			Next();
			return false;
		case 19:
			if (!Ui->IsReady() || Ui->IsBusy() || Waited < 4) { return false; }
			Test->TestTrue(TEXT("back at the title"), Ui->IsOpen() && !Ui->HasGame());
			Test->TestNull(TEXT("without a player"), P);
			Picture(TEXT("7 title"));
			Next();
			return false;
		case 20:
			if (Waited < 1) { return false; }
			Press(EKeys::Enter, EUiAct::Accept);             // Continue
			Next();
			return false;
		case 21:
			if (!Ui->IsPlaying() || Waited < 5) { return false; }
			if (!Test->TestNotNull(TEXT("there is a player again"), P)) { return true; }
			Test->TestTrue(FString::Printf(TEXT("where the game was saved, %.1f m away"), orbit::length(Ui->Here() - SavedAt)), orbit::length(Ui->Here() - SavedAt) < 6);
			Test->TestTrue(TEXT("at the same time of day"), FMath::Abs(AOrbitSky::Get(World)->Hour - SavedHour) < 0.5f);
			Test->TestEqual(TEXT("with the vehicle"), Ui->OwnVehicle() != nullptr, bRode);
			if (Ui->OwnVehicle()) { Test->TestTrue(TEXT("of the same kind"), Ui->OwnVehicle()->Kind == orbit::vehicle::Kind::Tuktuk); }
			Picture(TEXT("8 continue"));
			Next();
			return false;
		case 22:
			// The university at the edge of the map: one arrives on this side of the wall.
			if (Waited < 1) { return false; }
			Ui->Travel({5114, -1705}, FText::FromString(TEXT("the edge of the map")));
			Next();
			return false;
		case 23:
		{
			if (!Ui->IsPlaying() || Waited < 5) { return false; }
			const orbit::Vec2 Here = Ui->Here();
			Test->TestTrue(FString::Printf(TEXT("inside the wall, at %.0f %.0f"), Here.x, Here.y), OrbitMap::Open(AOrbitWorld::Get(World)->Info().Bounds).IsInside(FVector2D(Here.x, Here.y)) && Here.x > 4300);
			Picture(TEXT("9 edge"));
			Next();
			return false;
		}
		default:
			return Waited > 1.5;
		}
	}
};
}

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FPlayFlow, TSharedRef<FFlow>, Flow);
bool FPlayFlow::Update() { return Flow->Go(); }

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUiFlowTest, "Orbit.Flow", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FUiFlowTest::RunTest(const FString&)
{
	FString Folder;
	const UOrbitUi* Ui = TheUi();
	if (!FParse::Value(FCommandLine::Get(), TEXT("-saves="), Folder) || !Ui || Ui->IsTour())
	{
		AddError(TEXT("This test needs -saves=<folder> and no tour"));
		return false;
	}
	const TSharedRef<FFlow> Flow = MakeShared<FFlow>();
	Flow->Test = this;
	ADD_LATENT_AUTOMATION_COMMAND(FPlayFlow(Flow));
	return true;
}

#endif
