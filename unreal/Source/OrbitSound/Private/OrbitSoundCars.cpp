// Which vehicles one hears, and what their engines, tyres and horns are told.
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "OrbitPlayer.h"
#include "OrbitSky.h"
#include "OrbitSound.h"
#include "OrbitSoundShared.h"
#include "OrbitTraffic.h"
#include "OrbitVehicle.h"
#include "OrbitVoice.h"
#include "OrbitWorld.h"

using namespace orbit::sound;
using orbit::vehicle::Kind;

namespace
{
constexpr float CarsWithin = 170, FullWithin = 6;            // metres
constexpr uint32 Physics = 0x80000000;                       // marks the ids of vehicles that do not belong to the traffic

/** How far a vehicle carries beside the others. */
float Carries(Kind K)
{
	switch (K)
	{
	case Kind::Bus: case Kind::Lorry: return 1.5f;
	case Kind::Tuktuk: return 1.2f;
	case Kind::Pulsar: case Kind::Scooter: case Kind::Van: return 1.0f;
	default: return 0.7f;
	}
}
}

void UOrbitSound::Cars(float Dt)
{
	for (auto It = CarNow.CreateIterator(); It; ++It)
	{
		// It is remembered for a while: when the physics takes a vehicle over, it keeps its own voice.
		if ((It.Value().Seen += Dt) > 3) { It.RemoveCurrent(); }
	}
	FromTraffic(Dt);
	FromPhysics(Dt);
	Give(Dt);
}

void UOrbitSound::Where(FCar& Car, const FVector& At, float Dt) const
{
	Car.Spot.At = At + FVector(0, 0, 80);
	const float Was = Car.Distance;
	Car.Distance = float(FVector::Dist(Car.Spot.At, Ear)) * 0.01f;
	const bool bJump = Car.bFresh || FMath::Abs(Car.Distance - Was) > 15 || EarSpeed.IsZero();
	const float Leaving = bJump ? 0 : (Car.Distance - Was) / Dt;
	Car.Input.leaving = bJump ? 0 : FMath::FInterpTo(Car.Input.leaving, Leaving, Dt, 12);
	Car.Input.distance = Car.Distance;
	Car.Input.behind = float(-(Ear - Car.Spot.At).GetSafeNormal() | Car.Nose);
	Car.Input.wet = Now.wet;
	Car.Input.inside = 0;
	Car.Input.airspeed = 0;
	Car.Seen = 0;
	Car.bFresh = false;
}

void UOrbitSound::FromTraffic(float Dt)
{
	const AOrbitTraffic* Traffic = AOrbitTraffic::Get(GetWorld());
	const orbit::Traffic* Rules = Traffic ? Traffic->Cars() : nullptr;
	const AOrbitWorld* World = AOrbitWorld::Get(GetWorld());
	if (!Rules || !World) { return; }
	const orbit::Vec3 Here = OrbitMap::FromUnreal(Ear);
	for (const orbit::TrafficCar& C : Rules->cars())
	{
		if (orbit::length(C.at - Here) > CarsWithin) { continue; }
		FCar& Car = CarNow.FindOrAdd(C.id);
		const bool bNew = Car.bFresh;
		Car.Kind = C.kind;
		Car.Look = C.look;
		Car.Nose = FVector(FMath::Cos(C.heading), FMath::Sin(C.heading), 0);
		Where(Car, OrbitMap::ToUnreal(C.at), Dt);
		Car.Engine.step(orbit::vehicle::model(C.kind), C.speed, C.acceleration, C.engine, Dt);
		VoiceInput& In = Car.Input;
		In.rpm = Car.Engine.rpm;
		In.load = Car.Engine.load;
		In.running = C.engine;
		In.cranking = false;
		In.reverse = C.speed < -0.1f;
		In.speed = FMath::Abs(C.speed);
		In.slide = 0;
		In.grounded = 1;
		In.braking = C.brake && In.speed > 0.2f ? orbit::clamp01(-C.acceleration / 5) : 0;
		if (C.horn != orbit::Horn::None) { Car.HornFor = C.horn == orbit::Horn::Long ? Dice.range(0.8f, 1.4f) : Dice.range(0.16f, 0.32f); }
		In.horn = Car.HornFor > 0;
		Car.HornFor -= Dt;
		In.tune = C.tune;
		if ((Car.SinceGround += Dt) > 0.4f && Car.Voice >= 0)
		{
			Car.SinceGround = 0;
			In.surface = World->GroundFacts(Car.Spot.At.X, Car.Spot.At.Y).Surface;
		}
		if (C.doors != Car.bDoors && !bNew) { Play(C.doors ? TEXT("DoorBusOpen") : TEXT("DoorBusShut"), Car.Spot.At, 0.45f, Group::Vehicles, 4); }
		Car.bDoors = C.doors;
		if (C.bumped) { Play(TEXT("CrashSmall"), Car.Spot.At, 0.6f, Group::Vehicles, 6, Dice.range(0.9f, 1.1f)); }
	}
}

void UOrbitSound::FromPhysics(float Dt)
{
	if ((SinceFree += Dt) > 0.25f)
	{
		SinceFree = 0;
		Free.Reset();
		for (TActorIterator<AOrbitVehicle> It(GetWorld()); It; ++It) { if (!It->IsHidden() && It->GetMode() == EOrbitVehicleMode::Free) { Free.Add(*It); } }
	}
	for (const TWeakObjectPtr<AOrbitVehicle>& Held : Free)
	{
		const AOrbitVehicle* V = Held.Get();
		if (!V || V->IsHidden() || V->GetMode() != EOrbitVehicleMode::Free || FVector::DistSquared(V->GetActorLocation(), Ear) > FMath::Square(CarsWithin * 100)) { continue; }
		const uint32 Id = V->GetUniqueID() | Physics;
		if (!CarNow.Contains(Id))
		{
			// Was it a vehicle of the traffic a moment ago? Then it keeps its looks, and with them its engine and its horn.
			FCar New;
			New.Kind = V->Kind;
			New.Look = V->GetUniqueID();
			for (const TPair<uint32, FCar>& Old : CarNow)
			{
				if (!(Old.Key & Physics) && Old.Value.Seen > 0 && Old.Value.Kind == V->Kind && FVector::DistSquared2D(Old.Value.Spot.At, V->GetActorLocation()) < FMath::Square(400.0)) { New.Look = Old.Value.Look; }
			}
			CarNow.Add(Id, New);
		}
		FCar& Car = CarNow[Id];
		Car.Nose = V->Nose();
		Car.Spot.Own = V;
		Where(Car, V->GetActorLocation(), Dt);
		const orbit::vehicle::VehicleState& S = V->State;
		VoiceInput& In = Car.Input;
		In.rpm = S.rpm();
		In.load = S.load;
		In.running = S.running;
		In.cranking = !S.running && S.starting > 0;
		In.reverse = S.gear < 0;
		In.speed = FMath::Abs(S.speed);
		In.braking = In.speed > 0.2f ? V->Controls.brake : 0;
		const int32 Wheels = V->Shape().wheelCount;
		int32 On = 0;
		bool bStop = false;
		In.slide = 0;
		for (int32 I = 0; I < Wheels; ++I)
		{
			const orbit::vehicle::WheelState& W = S.wheels[size_t(I)];
			bStop |= S.atStop[size_t(I)];
			if (!W.onGround) { continue; }
			++On;
			if (W.slide > In.slide || On == 1) { In.surface = W.surface; }
			In.slide = FMath::Max(In.slide, W.slide);
		}
		In.grounded = Wheels > 0 ? float(On) / Wheels : 0;
		if (bStop && !Car.bStop) { Play(TEXT("Bottom"), Car.Spot.At, 0.45f, Group::Vehicles, 5, Dice.range(0.9f, 1.1f)); }
		Car.bStop = bStop;
		const bool bOwn = V == Riding;
		In.horn = bOwn && Player && Player->Hands.bHorn;
		if (bOwn)
		{
			In.inside = Ears.car;
			In.airspeed = In.speed * (Player && Player->View.Shot == EOrbitShot::Eyes ? 1.0f : 0.6f);
		}
	}
}

void UOrbitSound::Give(float Dt)
{
	const uint32 Own = Riding ? Riding->GetUniqueID() | Physics : 0;
	TArray<TPair<float, uint32>, TInlineAllocator<128>> List;
	for (TPair<uint32, FCar>& C : CarNow)
	{
		FCar& Car = C.Value;
		const bool bSpeaks = Car.Seen == 0 && (Car.Input.running || Car.Input.cranking || Car.Input.horn || Car.Input.tune || Car.Input.speed > 1);
		Car.Rank = bSpeaks ? Carries(Car.Kind) * FullWithin / FMath::Max(Car.Distance, FullWithin) * (0.6f + 0.4f * orbit::clamp01(Car.Input.speed / 12)) : 0;
		if (Car.Input.horn) { Car.Rank *= 5; }
		if (Car.Input.tune) { Car.Rank *= 3; }
		if (Car.Voice >= 0) { Car.Rank *= 1.35f; }            // who speaks goes on speaking, unless another is clearly louder
		if (C.Key != Own && Car.Rank > 0.02f) { List.Emplace(Car.Rank, C.Key); }
	}
	List.Sort([](const auto& A, const auto& B) { return A.Key > B.Key; });
	if (List.Num() > MostCars) { List.SetNum(MostCars); }

	const auto Wanted = [&](int32 I) { return I == 0 ? VoiceOf[0] == Own : List.ContainsByPredicate([&](const auto& L) { return L.Value == VoiceOf[I]; }); };
	for (int32 I = 0; I < Voices.Num(); ++I)
	{
		if (!VoiceOf[I] || Wanted(I)) { continue; }
		FCar* Car = CarNow.Find(VoiceOf[I]);
		Voices[I]->Hush();
		if (!Voices[I]->IsSilent() && Car) { continue; }
		if (Car) { Car->Voice = -1; }
		VoiceOf[I] = 0;
	}
	const auto Begin = [this](int32 I, uint32 Id, FCar& Car)
	{
		VoiceOf[I] = Id;
		VoiceTold[I] = {};
		Car.Voice = I;
		Car.Spot.Wall = Car.Spot.Blocked = I == 0 ? 0 : SoundWall(*GetWorld(), Ear, Car.Spot.At, Car.Spot.Own, Player, Riding);
		Voices[I]->Become(Car.Kind, Car.Look, Car.Input);
	};
	if (FCar* Car = Own ? CarNow.Find(Own) : nullptr; Car && !VoiceOf[0])
	{
		if (Car->Voice > 0) { VoiceOf[Car->Voice] = 0; Voices[Car->Voice]->Hush(); }
		Begin(0, Own, *Car);
	}
	for (const TPair<float, uint32>& L : List)
	{
		FCar& Car = CarNow[L.Value];
		if (Car.Voice >= 0) { continue; }
		int32 Spare = INDEX_NONE;
		for (int32 I = 1; I < Voices.Num() && Spare == INDEX_NONE; ++I) { if (!VoiceOf[I] && Voices[I]->IsSilent()) { Spare = I; } }
		if (Spare == INDEX_NONE) { break; }
		Begin(Spare, L.Value, Car);
	}

	for (int32 I = 0; I < Voices.Num(); ++I)
	{
		FCar* Car = VoiceOf[I] ? CarNow.Find(VoiceOf[I]) : nullptr;
		if (!Car || !Wanted(I)) { continue; }
		Car->Spot.Blocked = FMath::FInterpTo(Car->Spot.Blocked, Car->Spot.Wall, Dt, 5);
		const Damped Wall = dampedBy(Car->Spot.Blocked);
		const float D = Car->Distance, Edge = 1 - orbit::smooth(CarsWithin * 0.65f, CarsWithin * 0.97f, D);
		Voices[I]->SetWorldLocation(Car->Spot.At);
		Voices[I]->Tell(Car->Input, FullWithin / FMath::Max(D, FullWithin) * Edge * Wall.level * Gain(Group::Vehicles) * (I > 0 ? 1 - 0.55f * Ears.car : 1));
		const float Cut = FMath::Min3(Wall.cut, SoundAir(D), I > 0 ? FMath::Lerp(20000.0f, 1800.0f, Ears.car) : 20000.0f);
		if (UAudioComponent* A = Voices[I]->GetAudioComponent()) { Tell(*A, VoiceTold[I], 1, Cut); }
	}
}
