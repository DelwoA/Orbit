#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UiSaves.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
FUiSave Example()
{
	FUiSave S;
	S.At = {-2321.13f, 15.5f, -544.81f};
	S.Yaw = -145;
	S.Area = TEXT("Piliyandala \"Town\"");
	S.Hour = 21.25f;
	S.Day = 104;
	S.Weather = 2;
	S.Played = 4321;
	S.Written = FDateTime(2026, 12, 24, 18, 30, 5);
	S.bVehicle = S.bRiding = S.bLights = true;
	S.Kind = orbit::vehicle::Kind::Bus;
	S.VehicleAt = {-2300, 15, -500};
	S.VehicleYaw = 33;
	S.Colour = FLinearColor(0.8f, 0.1f, 0.05f);
	S.Damage.power = 0.6f;
	S.Damage.wheels[2].flat = true;
	S.Damage.wheels[1].bend = -0.2f;
	S.bGoal = S.bGoalByRoad = true;
	S.Goal = {100, -200};
	S.GoalName = TEXT("\u0db4\u0dd2\u0dc5\u0dd2\u0dba\u0db1\u0dca\u0daf\u0dbd");
	S.Found = {0u, 7u, 4294967295u};
	return S;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOrbitSavesTest, "Orbit.Ui.Saves", EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FOrbitSavesTest::RunTest(const FString&)
{
	const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("UiSavesTest")), Path = Folder / TEXT("slot.json");
	IFileManager& Files = IFileManager::Get();
	Files.DeleteDirectory(*Folder, false, true);
	const auto Spoil = [&](const TCHAR* Text) { FFileHelper::SaveStringToFile(Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM); };

	TestFalse(TEXT("nothing there"), OrbitSaves::Read(Path).IsSet());
	TestTrue(TEXT("so it is free"), OrbitSaves::IsFree(Path));

	// Everything comes back.
	const FUiSave First = Example();
	TestTrue(TEXT("written"), OrbitSaves::Write(Path, First));
	const TOptional<FUiSave> R = OrbitSaves::Read(Path);
	if (!TestTrue(TEXT("read"), R.IsSet())) { return false; }
	TestTrue(TEXT("place"), orbit::length(R->At - First.At) < 0.01f && FMath::IsNearlyEqual(R->Yaw, First.Yaw, 0.01f));
	TestTrue(TEXT("clock"), FMath::IsNearlyEqual(R->Hour, First.Hour, 0.001f) && R->Day == First.Day && R->Weather == First.Weather && FMath::IsNearlyEqual(R->Played, First.Played, 1.0));
	TestTrue(TEXT("words"), R->Area == First.Area && R->GoalName == First.GoalName);
	TestTrue(TEXT("vehicle"), R->bVehicle && R->bRiding && R->bLights && !R->bDrowned && R->Kind == First.Kind && FMath::IsNearlyEqual(R->VehicleYaw, 33.0f, 0.01f) && R->Colour.Equals(First.Colour, 0.001f));
	TestTrue(TEXT("damage"), FMath::IsNearlyEqual(R->Damage.power, 0.6f, 0.001f) && R->Damage.wheels[2].flat && !R->Damage.wheels[0].flat && FMath::IsNearlyEqual(R->Damage.wheels[1].bend, -0.2f, 0.001f));
	TestTrue(TEXT("goal"), R->bGoal && R->bGoalByRoad && orbit::length(R->Goal - First.Goal) < 0.01f);
	TestTrue(TEXT("found"), R->Found.Num() == 3 && R->Found.Includes(First.Found));
	TestTrue(TEXT("written at"), R->Written == First.Written);

	// A file that was cut short, by a crash or a full disk: the one before it counts.
	FUiSave Second = Example();
	Second.Played = 9999;
	TestTrue(TEXT("written again"), OrbitSaves::Write(Path, Second));
	FString Whole;
	FFileHelper::LoadFileToString(Whole, *Path);
	Spoil(*Whole.Left(Whole.Len() / 2));
	TOptional<FUiSave> Before = OrbitSaves::Read(Path);
	TestTrue(TEXT("the one before"), Before.IsSet() && FMath::IsNearlyEqual(Before->Played, First.Played, 1.0));

	// Writing over a broken file must not push out the good one before it.
	TestTrue(TEXT("written over a broken one"), OrbitSaves::Write(Path, Second));
	Spoil(TEXT(""));
	Before = OrbitSaves::Read(Path);
	TestTrue(TEXT("the good one is still there"), Before.IsSet() && FMath::IsNearlyEqual(Before->Played, First.Played, 1.0));

	// Files that are whole but make no sense.
	Files.DeleteDirectory(*Folder, false, true);
	OrbitSaves::Write(Path, First);
	for (const TCHAR* Bad : {TEXT("[]"), TEXT("null"), TEXT("{}"), TEXT("{\"version\": 99}"), TEXT("{\"version\": 1, \"at\": [1, 2]}"),
		TEXT("{\"version\": 1, \"written\": 1766600000, \"played\": [1], \"clock\": [12, 100, 0], \"at\": [1e30, 0, 0, 0]}"),
		TEXT("{\"version\": 1, \"written\": 1766600000, \"played\": [1], \"clock\": [12, 100, 0], \"at\": [\"x\", 0, 0, 0]}")})
	{
		Files.Delete(*(Path + TEXT(".before")));
		Spoil(Bad);
		TestFalse(FString::Printf(TEXT("refuses %s"), Bad), OrbitSaves::Read(Path).IsSet());
		// It may be from a newer version: a new game must not take its place without asking.
		TestFalse(FString::Printf(TEXT("%s is not an empty slot"), Bad), OrbitSaves::IsFree(Path));
	}

	// A game that a newer Orbit went on with: the older one before it must not come up in its place, or the next save would push the newer one out.
	Files.DeleteDirectory(*Folder, false, true);
	OrbitSaves::Write(Path, First);
	OrbitSaves::Write(Path, Second);
	Spoil(TEXT("{\"version\": 99, \"played\": [1, 2, 3]}"));
	TestFalse(TEXT("the one before does not stand in for a newer one"), OrbitSaves::Read(Path).IsSet());

	// Somebody who fell out of the world: such a game must not push out the good one, however often it is written.
	Files.DeleteDirectory(*Folder, false, true);
	OrbitSaves::Write(Path, First);
	FUiSave Fallen = Example();
	Fallen.At.y = -7000;
	AddExpectedError(TEXT("makes no sense"), EAutomationExpectedErrorFlags::Contains, 3);
	for (int32 N = 0; N < 3; ++N) { TestFalse(TEXT("does not write nonsense"), OrbitSaves::Write(Path, Fallen)); }
	const TOptional<FUiSave> Good = OrbitSaves::Read(Path);
	TestTrue(TEXT("the good one stays"), Good.IsSet() && FMath::IsNearlyEqual(Good->At.y, First.At.y, 0.01f));

	// A vehicle that this version does not have costs the vehicle and not the game.
	Spoil(TEXT("{\"version\": 1, \"written\": 1766600000, \"played\": [1], \"clock\": [12, 100, 0], \"at\": [1, 2, 3, 4], \"vehicle\": {\"kind\": \"spaceship\", \"at\": [0, 0, 0, 0], \"colour\": [1, 1, 1]}, \"found\": [\"x\", 5]}"));
	const TOptional<FUiSave> Odd = OrbitSaves::Read(Path);
	TestTrue(TEXT("goes on without the vehicle"), Odd.IsSet() && !Odd->bVehicle && Odd->Found.Contains(5u));

	Files.DeleteDirectory(*Folder, false, true);
	return true;
}

#endif
