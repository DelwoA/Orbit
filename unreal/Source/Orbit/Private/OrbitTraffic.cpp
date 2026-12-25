#include "OrbitTraffic.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "OrbitFight.h"
#include "OrbitLog.h"
#include "OrbitMap.h"
#include "OrbitPeople.h"
#include "OrbitPlayer.h"
#include "OrbitSky.h"
#include "OrbitVehicle.h"
#include "OrbitWorld.h"

static TAutoConsoleVariable<int32> CVarDriving(TEXT("orbit.Traffic"), 60, TEXT("Vehicles that drive at the busiest hour"), ECVF_Scalability);
static TAutoConsoleVariable<int32> CVarParked(TEXT("orbit.Parked"), 35, TEXT("Vehicles that stand beside the road"), ECVF_Scalability);
static TAutoConsoleVariable<float> CVarReach(TEXT("orbit.TrafficMetres"), 300, TEXT("How far from the camera there is traffic"), ECVF_Scalability);

namespace
{
constexpr int32 NewInOneFrame = 2;               // a vehicle has some twenty parts, and to make one takes about a millisecond
constexpr double LooseKeepCm = 25000;            // what physics moves stays until the player is this far away
constexpr int32 LooseMost = 16;                  // more than these only while the player sees them: each one costs physics 120 times a second

orbit::RoadUser UserOf(const AOrbitVehicle& V, const FVector& Speed)
{
	const orbit::Vec3 Size = V.Shape().size;
	return {V.GetUniqueID(), orbit::RoadUser::Kind::Vehicle, OrbitMap::FromUnreal(V.GetActorLocation()), {float(Speed.X * 0.01), float(Speed.Y * 0.01)},
		FMath::DegreesToRadians(OrbitVehicleAxes::NoseYaw(V.GetActorRotation())), {Size.z * 0.5f, Size.x * 0.5f}};
}

struct FPaint { float Often; FLinearColor Colour; };

/** Paints one sees here, with how often. Three-wheelers, buses and lorries have their own. */
FLinearColor Paint(orbit::vehicle::Kind Kind, uint32 Look)
{
	using orbit::vehicle::Kind;
	const FRandomStream R(int32(Look * 7919u + 13u));
	const auto Pick = [&R](std::initializer_list<FPaint> List)
	{
		float Left = R.FRand(), Sum = 0;
		for (const FPaint& P : List) { Sum += P.Often; }
		Left *= Sum;
		for (const FPaint& P : List) { if ((Left -= P.Often) <= 0) { return P.Colour; } }
		return List.begin()->Colour;
	};
	switch (Kind)
	{
	case Kind::Tuktuk: return Pick({{34, {0.38f, 0.012f, 0.010f}}, {22, {0.010f, 0.045f, 0.24f}}, {18, {0.012f, 0.13f, 0.035f}}, {12, {0.010f, 0.010f, 0.011f}}, {8, {0.62f, 0.32f, 0.01f}}, {6, {0.05f, 0.22f, 0.30f}}});
	case Kind::Bus: return Pick({{45, {0.32f, 0.012f, 0.010f}}, {30, {0.55f, 0.56f, 0.56f}}, {15, {0.02f, 0.10f, 0.34f}}, {10, {0.55f, 0.30f, 0.02f}}});
	case Kind::Lorry: return Pick({{40, {0.03f, 0.10f, 0.28f}}, {30, {0.55f, 0.54f, 0.50f}}, {20, {0.50f, 0.20f, 0.02f}}, {10, {0.03f, 0.18f, 0.08f}}});
	case Kind::Pulsar: case Kind::Scooter: return Pick({{40, {0.012f, 0.012f, 0.013f}}, {30, {0.35f, 0.012f, 0.012f}}, {20, {0.012f, 0.05f, 0.30f}}, {10, {0.40f, 0.41f, 0.42f}}});
	default: return Pick({{34, {0.62f, 0.62f, 0.60f}}, {20, {0.33f, 0.34f, 0.35f}}, {14, {0.016f, 0.016f, 0.018f}}, {10, {0.10f, 0.105f, 0.11f}}, {8, {0.24f, 0.012f, 0.014f}},
		{7, {0.014f, 0.035f, 0.13f}}, {4, {0.08f, 0.17f, 0.22f}}, {3, {0.17f, 0.13f, 0.08f}}});
	}
}
}

AOrbitTraffic::AOrbitTraffic()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
}

AOrbitTraffic* AOrbitTraffic::Get(const UWorld* World)
{
	if (!World) { return nullptr; }
	TActorIterator<AOrbitTraffic> It(World);
	return It ? *It : nullptr;
}

void AOrbitTraffic::BeginPlay()
{
	Super::BeginPlay();
	orbit::Arrays Graph;
	const AOrbitWorld* World = AOrbitWorld::Get(GetWorld());
	const FBox2D Map = OrbitMap::Metres(World ? World->Info().Bounds : OrbitMap::FBounds());
	const orbit::RoadNet::Area Within{{float(Map.Min.X), float(Map.Min.Y)}, {float(Map.Max.X), float(Map.Max.Y)}};
	if (!OrbitMap::Read(TEXT("graph.bin"), Graph) || !Roads.read(Graph, &Within))
	{
		UE_LOG(LogOrbit, Error, TEXT("There is no road network, so there is no traffic"));
		SetActorTickEnabled(false);
		return;
	}
	Rules = MakeUnique<orbit::Traffic>(Roads);
	// The people need the roads and the vehicles, so they come with them.
	if (!AOrbitPeople::Get(GetWorld()))
	{
		FActorSpawnParameters How;
		How.ObjectFlags |= RF_Transient;
		GetWorld()->SpawnActor<AOrbitPeople>(How);
	}
}

void AOrbitTraffic::Look()
{
	const UWorld* World = GetWorld();
	const AOrbitSky* Sky = AOrbitSky::Get(World);
	const APlayerController* P = World->GetFirstPlayerController();
	if (P && P->PlayerCameraManager)
	{
		const FVector Eye = P->PlayerCameraManager->GetCameraLocation(), Way = P->PlayerCameraManager->GetCameraRotation().Vector().GetSafeNormal2D();
		Now.eye = OrbitMap::FromUnreal(Eye);
		if (!Way.IsNearlyZero()) { Now.look = {float(Way.X), float(Way.Y)}; }
	}
	Now.clock = float(FMath::Fmod(World->GetTimeSeconds(), 60.0));             // as OrbitSky tells the materials of the traffic lights
	if (Sky)
	{
		Now.hour = Sky->Hour;
		Now.rain = Sky->RainNow();
		Now.day = Sky->Day % 7;
	}
	// Only what stands still hides somebody. A look that vehicles stop would end in the cabin round the driver's eyes, or at the bus one asks about.
	Now.hidden = [World, Eye = OrbitMap::ToUnreal(Now.eye)](orbit::Vec3 At)
	{
		return World->LineTraceTestByObjectType(Eye, OrbitMap::ToUnreal(At) + FVector(0, 0, 150), FCollisionObjectQueryParams(ECC_WorldStatic));
	};
	if (const AOrbitWorld* Land = AOrbitWorld::Get(World)) { Now.ground = [Land](orbit::Vec2 At) { return float(Land->GroundHeight(At.x * 100, At.y * 100) * 0.01); }; }

	// Only now, when it is known where the player looks from: after a journey the old place is far away.
	Loose.RemoveAll([this](const TObjectPtr<AOrbitVehicle>& V)
	{
		if (!IsValid(V)) { return true; }
		const bool bNear = FVector::DistSquared(V->GetActorLocation(), OrbitMap::ToUnreal(Now.eye)) < FMath::Square(LooseKeepCm);
		if (V == Expected)
		{
			if (bNear) { Expected = nullptr; }
			return false;
		}
		if (V->bDriven || bNear) { return false; }
		Put(V);
		return true;
	});
	const AOrbitPlayer* Me = P ? Cast<AOrbitPlayer>(P->GetPawn()) : nullptr;
	if (Me && Me->GetRiding()) { Last = Me->GetRiding(); }
	for (int32 N = 0; N < Loose.Num() && Loose.Num() > LooseMost;)              // the oldest first
	{
		AOrbitVehicle* V = Loose[N];
		if (V->bDriven || V == Last || orbit::wouldSee(Now, OrbitMap::FromUnreal(V->GetActorLocation()), 40, 250)) { ++N; continue; }
		Put(V);
		Loose.RemoveAt(N);
	}

	Free.Reset();
	const auto OnFoot = [this](uint32 Id, orbit::RoadUser::Kind Kind, const AActor& Who)
	{
		const FVector Speed = Who.GetVelocity();
		Free.Add({Id, Kind, OrbitMap::FromUnreal(Who.GetActorLocation() - FVector(0, 0, 90)), {float(Speed.X * 0.01), float(Speed.Y * 0.01)},
			FMath::DegreesToRadians(float(Who.GetActorRotation().Yaw)), {0.25f, 0.25f}});
	};
	if (Me && !Me->GetRiding()) { OnFoot(1, orbit::RoadUser::Kind::Player, *Me); }
	for (TActorIterator<AOrbitFightBody> It(World); It; ++It) { OnFoot(It->GetUniqueID(), orbit::RoadUser::Kind::Person, **It); }          // who was pulled out of a vehicle
	for (const AOrbitVehicle* V : Loose) { Free.Add(UserOf(*V, V->GetVelocity())); }
}

/** What the rules drive is on rails, so it would stop whatever runs into it like a wall. The physics takes it a moment before it is hit. */
void AOrbitTraffic::Loosen(float DeltaSeconds)
{
	TArray<AOrbitVehicle*> Hit;
	for (const auto& S : Shown)
	{
		AOrbitVehicle* V = S.Value;
		if (!V) { continue; }
		const orbit::RoadUser User = UserOf(*V, V->Nose() * V->State.speed * 100);
		const auto Comes = [&User, DeltaSeconds](const orbit::RoadUser& U) { return U.kind == orbit::RoadUser::Kind::Vehicle && orbit::willHit(U, User, 0.1f + DeltaSeconds); };
		if (V->GetMode() == EOrbitVehicleMode::Free || Free.ContainsByPredicate(Comes)) { Hit.Add(V); }
	}
	for (AOrbitVehicle* V : Hit)
	{
		if (V->GetMode() == EOrbitVehicleMode::Guided) { V->SetMode(EOrbitVehicleMode::Free, V->Nose() * V->State.speed * 100); }
		Release(V);
		Free.Add(UserOf(*V, V->GetVelocity()));
	}
}

void AOrbitTraffic::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Rules) { return; }
	const AOrbitWorld* World = AOrbitWorld::Get(GetWorld());
	if (!World) { return; }

	// Fronts and gates of the squares that are there now.
	TSet<FIntPoint> There;
	World->ForEachSquare([this, &There](const FOrbitSquareData& S)
	{
		if (!S.bNear) { return; }
		There.Add(S.At);
		if (!RoadsRead.Contains(S.At))
		{
			RoadsRead.Add(S.At);
			Roads.readSquare(S.At.X, S.At.Y, S.Arrays);
		}
		if (!Squares.Contains(S.At)) { Rules->addSquare(S.At.X, S.At.Y, orbit::placesOf(S.Arrays)); }
	});
	for (const FIntPoint& At : Squares) { if (!There.Contains(At)) { Rules->removeSquare(At.X, At.Y); } }
	Squares = MoveTemp(There);

	Look();
	Loosen(DeltaSeconds);

	orbit::TrafficSettings How;
	How.most = CVarDriving.GetValueOnGameThread();
	How.parked = CVarParked.GetValueOnGameThread();
	How.radius = CVarReach.GetValueOnGameThread();
	Rules->set(How);
	TArray<orbit::RoadUser> Everybody = Free;
	Everybody.Append(Walkers);
	// A long frame is cut into steps that the rules can stand.
	for (float Left = FMath::Min(DeltaSeconds, 0.4f); Left > 1e-4f; Left -= 0.1f) { Rules->step(FMath::Min(Left, 0.1f), Now, std::span<const orbit::RoadUser>(Everybody.GetData(), size_t(Everybody.Num()))); }

	TSet<uint32> Here;
	int32 New = 0;
	for (const orbit::TrafficCar& C : Rules->cars())
	{
		Here.Add(C.id);
		if (!Shown.Contains(C.id))
		{
			if (New >= NewInOneFrame) { continue; }
			++New;
			if (AOrbitVehicle* V = Take(C)) { Shown.Add(C.id, V); }
		}
		Show(C, DeltaSeconds);
	}
	for (auto It = Shown.CreateIterator(); It; ++It)
	{
		if (Here.Contains(It.Key())) { continue; }
		Put(It.Value());
		It.RemoveCurrent();
	}
}

void AOrbitTraffic::Show(const orbit::TrafficCar& Car, float DeltaSeconds)
{
	const TObjectPtr<AOrbitVehicle>* Found = Shown.Find(Car.id);
	AOrbitVehicle* V = Found ? Found->Get() : nullptr;
	if (!V) { return; }
	// The nose is -y: heading first, then nose up about x, then the left side (-x) up about y.
	const FQuat Yaw(OrbitVehicleAxes::FromNoseYaw(FMath::RadiansToDegrees(Car.heading)));
	const FQuat Pitch(FVector::ForwardVector, Car.pitch), Roll(FVector::RightVector, Car.roll);
	V->bLights = Car.lamps;
	V->Blinks = Car.left && Car.right ? 2 : Car.left ? -1 : Car.right ? 1 : 0;
	V->Controls.brake = Car.brake ? 0.5f : 0;
	V->Guide(FTransform(Yaw * Pitch * Roll, OrbitMap::ToUnreal(Car.at)), Car.speed, Car.steer);
}

AOrbitVehicle* AOrbitTraffic::Take(const orbit::TrafficCar& Car)
{
	const float Yaw = FMath::RadiansToDegrees(Car.heading);
	const FLinearColor Colour = Paint(Car.kind, Car.look);
	if (FSpare* S = Spare.Find(uint8(Car.kind)))
	{
		while (!S->Waiting.IsEmpty())
		{
			if (AOrbitVehicle* V = S->Waiting.Pop(EAllowShrinking::No).Get())
			{
				V->Renew(OrbitMap::ToUnreal(Car.at), Yaw, Colour);
				return V;
			}
		}
	}
	return AOrbitVehicle::Make(GetWorld(), Car.kind, OrbitMap::ToUnreal(Car.at), Yaw, Colour, EOrbitVehicleMode::Guided);
}

void AOrbitTraffic::Put(AOrbitVehicle* Vehicle)
{
	if (!IsValid(Vehicle)) { return; }
	Vehicle->Rest();
	Spare.FindOrAdd(uint8(Vehicle->Kind)).Waiting.Add(Vehicle);
}

const orbit::TrafficCar* AOrbitTraffic::CarOf(const AOrbitVehicle* Vehicle) const
{
	for (const auto& S : Shown) { if (S.Value == Vehicle) { return Rules->find(S.Key); } }
	return nullptr;
}

void AOrbitTraffic::Release(AOrbitVehicle* Vehicle)
{
	const uint32* Id = Shown.FindKey(Vehicle);
	if (Id)
	{
		Rules->take(*Id);
		Shown.Remove(uint32(*Id));
	}
	Loose.AddUnique(Vehicle);
}

void AOrbitTraffic::Expect(AOrbitVehicle* Vehicle)
{
	Release(Vehicle);
	Expected = Vehicle;
}

uint32 AOrbitTraffic::Park(orbit::vehicle::Kind Kind, const FVector& Ground, float NoseYaw, uint8 People, uint32 Look)
{
	if (!Rules) { return 0; }
	orbit::TrafficCar Car;
	Car.kind = Kind;
	Car.role = orbit::TrafficRole::Parked;
	Car.at = OrbitMap::FromUnreal(Ground);
	Car.heading = FMath::DegreesToRadians(NoseYaw);
	Car.look = Look;
	Car.people = People;
	return Rules->put(Car);
}

void AOrbitTraffic::Hold(const AOrbitVehicle* Vehicle)
{
	for (const auto& S : Shown) { if (S.Value == Vehicle) { Rules->hold(S.Key); return; } }
}

void AOrbitTraffic::Clear()
{
	if (Rules) { Rules->clear(); }
}
