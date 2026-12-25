#include "UiSaves.h"

#include "Components/PrimitiveComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Misc/Paths.h"
#include "OrbitLog.h"
#include "OrbitMap.h"
#include "OrbitVehicle.h"
#include "UiFiles.h"

using orbit::Vec3;

namespace
{
constexpr int32 Version = 1;

void Put(FJsonObject& O, const TCHAR* Key, std::initializer_list<double> Numbers)
{
	TArray<TSharedPtr<FJsonValue>> List;
	for (const double N : Numbers) { List.Add(MakeShared<FJsonValueNumber>(N)); }
	O.SetArrayField(Key, List);
}

/** Exactly so many numbers, all of them real ones that lie between the limits. */
template <int32 N> bool Take(const FJsonObject& O, const TCHAR* Key, double Least, double Most, float (&Out)[N])
{
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!O.TryGetArrayField(Key, List) || List->Num() != N) { return false; }
	for (int32 i = 0; i < N; ++i)
	{
		double V = 0;
		if (!(*List)[i] || !(*List)[i]->TryGetNumber(V) || !FMath::IsFinite(V) || V < Least || V > Most) { return false; }
		Out[i] = float(V);
	}
	return true;
}

bool Parse(const FJsonObject& O, FUiSave& S)
{
	double Written = 0;
	int32 Format = 0;
	float At[4], Clock[3], Played[1];
	if (!O.TryGetNumberField(TEXT("version"), Format) || Format != Version) { return false; }
	if (!Take(O, TEXT("at"), -6000, 6000, At) || !Take(O, TEXT("clock"), 0, 366, Clock) || !Take(O, TEXT("played"), 0, 1e9, Played)) { return false; }
	if (!O.TryGetNumberField(TEXT("written"), Written) || !(Written > 0 && Written < 1e11)) { return false; }
	S.At = {At[0], At[1], At[2]};
	S.Yaw = At[3];
	S.Hour = FMath::Clamp(Clock[0], 0.0f, 23.999f);
	S.Day = FMath::Clamp(int32(Clock[1]), 1, 365);
	S.Weather = FMath::Clamp(int32(Clock[2]), 0, 2);
	S.Played = Played[0];
	S.Written = FDateTime::FromUnixTimestamp(int64(Written));
	O.TryGetStringField(TEXT("area"), S.Area);

	// The rest may be missing or wrong: then the game goes on without the vehicle or the mark, which is better than no game.
	const TSharedPtr<FJsonObject>* V = nullptr;
	if (O.TryGetObjectField(TEXT("vehicle"), V))
	{
		FString Kind;
		float Place[4], Colour[3], Power[1], Wheels[orbit::vehicle::MaxWheels * 4];
		if ((*V)->TryGetStringField(TEXT("kind"), Kind) && orbit::vehicle::find(TCHAR_TO_UTF8(*Kind), S.Kind) && Take(**V, TEXT("at"), -6000, 6000, Place) && Take(**V, TEXT("colour"), 0, 1, Colour))
		{
			S.bVehicle = true;
			S.VehicleAt = {Place[0], Place[1], Place[2]};
			S.VehicleYaw = Place[3];
			S.Colour = FLinearColor(Colour[0], Colour[1], Colour[2]);
			(*V)->TryGetBoolField(TEXT("riding"), S.bRiding);
			(*V)->TryGetBoolField(TEXT("lights"), S.bLights);
			(*V)->TryGetBoolField(TEXT("drowned"), S.bDrowned);
			(*V)->TryGetBoolField(TEXT("engine_dead"), S.Damage.engineDead);
			if (Take(**V, TEXT("power"), 0, 1, Power)) { S.Damage.power = Power[0]; }
			if (Take(**V, TEXT("wheels"), -1, 1, Wheels))
			{
				for (int32 i = 0; i < orbit::vehicle::MaxWheels; ++i)
				{
					const float* W = Wheels + i * 4;
					S.Damage.wheels[size_t(i)] = {W[0] > 0.5f, W[1] > 0.5f, W[2], W[3]};
				}
			}
		}
	}
	float Goal[2];
	if (Take(O, TEXT("goal"), -6000, 6000, Goal))
	{
		S.bGoal = true;
		S.Goal = {Goal[0], Goal[1]};
		O.TryGetStringField(TEXT("goal_name"), S.GoalName);
		O.TryGetBoolField(TEXT("goal_by_road"), S.bGoalByRoad);
	}
	const TArray<TSharedPtr<FJsonValue>>* Found = nullptr;
	if (O.TryGetArrayField(TEXT("found"), Found))
	{
		for (const TSharedPtr<FJsonValue>& F : *Found) { uint32 K = 0; if (F && F->TryGetNumber(K)) { S.Found.Add(K); } }
	}
	return true;
}
}

FString OrbitSaves::Path(int32 Slot)
{
	return OrbitFiles::Folder() / FString::Printf(TEXT("slot%d.json"), Slot + 1);
}

bool OrbitSaves::Write(const FString& Path, const FUiSave& S)
{
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetNumberField(TEXT("version"), Version);
	O->SetNumberField(TEXT("written"), double(S.Written.ToUnixTimestamp()));
	O->SetStringField(TEXT("area"), S.Area);
	Put(*O, TEXT("played"), {S.Played});
	Put(*O, TEXT("at"), {S.At.x, S.At.y, S.At.z, S.Yaw});
	Put(*O, TEXT("clock"), {S.Hour, double(S.Day), double(S.Weather)});
	if (S.bVehicle)
	{
		const TSharedRef<FJsonObject> V = MakeShared<FJsonObject>();
		V->SetStringField(TEXT("kind"), UTF8_TO_TCHAR(orbit::vehicle::model(S.Kind).name));
		Put(*V, TEXT("at"), {S.VehicleAt.x, S.VehicleAt.y, S.VehicleAt.z, S.VehicleYaw});
		Put(*V, TEXT("colour"), {S.Colour.R, S.Colour.G, S.Colour.B});
		V->SetBoolField(TEXT("riding"), S.bRiding);
		V->SetBoolField(TEXT("lights"), S.bLights);
		V->SetBoolField(TEXT("drowned"), S.bDrowned);
		V->SetBoolField(TEXT("engine_dead"), S.Damage.engineDead);
		Put(*V, TEXT("power"), {S.Damage.power});
		TArray<TSharedPtr<FJsonValue>> Wheels;
		for (const orbit::vehicle::WheelDamage& W : S.Damage.wheels)
		{
			for (const double N : {W.lost ? 1.0 : 0.0, W.flat ? 1.0 : 0.0, double(W.bend), double(W.buckle)}) { Wheels.Add(MakeShared<FJsonValueNumber>(N)); }
		}
		V->SetArrayField(TEXT("wheels"), Wheels);
		O->SetObjectField(TEXT("vehicle"), V);
	}
	if (S.bGoal)
	{
		Put(*O, TEXT("goal"), {S.Goal.x, S.Goal.y});
		O->SetStringField(TEXT("goal_name"), S.GoalName);
		O->SetBoolField(TEXT("goal_by_road"), S.bGoalByRoad);
	}
	TArray<TSharedPtr<FJsonValue>> Found;
	for (const uint32 K : S.Found) { Found.Add(MakeShared<FJsonValueNumber>(K)); }
	O->SetArrayField(TEXT("found"), Found);
	// Two of these in a row would push out the last good one.
	if (FUiSave Check; !Parse(*O, Check))
	{
		UE_LOG(LogOrbit, Error, TEXT("This game makes no sense and is not written: at %.0f %.0f %.0f"), S.At.x, S.At.y, S.At.z);
		return false;
	}
	return OrbitFiles::Write(Path, O);
}

TOptional<FUiSave> OrbitSaves::Read(const FString& Path)
{
	FUiSave S;
	const TSharedPtr<FJsonObject> Data = OrbitFiles::Read(Path, [&S](const FJsonObject& O)
	{
		S = {};
		int32 Format = 0;
		if (O.TryGetNumberField(TEXT("version"), Format) && Format > Version) { return OrbitFiles::EVerdict::Newer; }
		return Parse(O, S) ? OrbitFiles::EVerdict::Good : OrbitFiles::EVerdict::Damaged;
	});
	return Data ? TOptional<FUiSave>(MoveTemp(S)) : TOptional<FUiSave>();
}

bool OrbitSaves::IsFree(const FString& Path) { return !OrbitFiles::Exists(Path); }

void OrbitSaves::Delete(int32 Slot)
{
	OrbitFiles::Remove(Path(Slot));
}

int32 OrbitSaves::Newest()
{
	int32 Best = -1;
	FDateTime When(0);
	for (int32 i = 0; i < Slots; ++i)
	{
		if (const TOptional<FUiSave> S = Read(Path(i)); S && S->Written > When) { When = S->Written; Best = i; }
	}
	return Best;
}

AOrbitVehicle* OrbitSaves::MakeVehicle(UWorld* World, const FUiSave& From)
{
	const FVector Ground = OrbitMap::ToUnreal(From.VehicleAt) + FVector(0, 0, 5);
	AOrbitVehicle* V = AOrbitVehicle::Make(World, From.Kind, Ground, From.VehicleYaw, From.Colour, EOrbitVehicleMode::Free);
	if (!V) { return nullptr; }
	V->bLights = From.bLights;
	V->State.drowned = From.bDrowned;
	V->State.damage = From.Damage;
	V->State.running = !From.bDrowned && !From.Damage.engineDead;
	return V;
}
