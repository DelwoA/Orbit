// What the place, the hour and the weather sound like.
#include "Algo/AllOf.h"
#include "AudioDevice.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "OrbitPlayer.h"
#include "OrbitSky.h"
#include "OrbitSound.h"
#include "OrbitSoundShared.h"
#include "OrbitTraffic.h"
#include "OrbitVehicle.h"
#include "OrbitWorld.h"
#include "Sound/ReverbEffect.h"

using namespace orbit::sound;
using PlaceKind = orbit::Place::Kind;

namespace
{
constexpr float Earshot = 500;                               // metres, for a bell

/** What the flash of the lightning is now, or -1 while AOrbitSky does not tell. */
template <class SkyType> float FlashOf(const SkyType& Sky)
{
	if constexpr (requires { Sky.FlashNow(); }) { return Sky.FlashNow(); }
	else { return -1; }
}
}

void UOrbitSound::LookAround()
{
	const AOrbitWorld* World = AOrbitWorld::Get(GetWorld());
	if (!World) { return; }
	Around = {};
	TSet<FIntPoint> There;
	World->ForEachSquare([this, &There, World](const FOrbitSquareData& Square)
	{
		const FVector Middle((Square.At.X + 0.5) * OrbitMap::SquareCm, (Square.At.Y + 0.5) * OrbitMap::SquareCm, 0);
		const double Away = FMath::Max(FMath::Abs(Middle.X - Ear.X), FMath::Abs(Middle.Y - Ear.Y)) - OrbitMap::SquareCm / 2;
		if (Away < 9000) { addBuildings(Square.Arrays.floats("bld"), OrbitMap::FromUnreal(Ear), Around); }
		if (Away > Earshot * 100) { return; }
		There.Add(Square.At);
		if (Places.Contains(Square.At)) { return; }
		Places.Add(Square.At).Making = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Data = World->SquareData(Square.At)]
		{
			TArray<FHeardPlace> Own;
			if (!Data) { return Own; }
			for (const orbit::Place& P : orbit::placesOf(Data->Arrays))
			{
				if (P.kind == PlaceKind::Home || P.kind == PlaceKind::Gate || P.kind == PlaceKind::Fuel) { continue; }
				Own.Add({P.kind, OrbitMap::ToUnreal(P.at) + FVector(0, 0, 160), P.seed});
			}
			return Own;
		}, UE::Tasks::ETaskPriority::BackgroundNormal);
	});
	settle(Around);
	Close.Reset();
	for (auto It = Places.CreateIterator(); It; ++It)
	{
		if (!There.Contains(It.Key())) { It.RemoveCurrent(); continue; }
		FHeardSquare& Square = It.Value();
		if (Square.Making.IsValid() && Square.Making.IsCompleted()) { Square.Found = MoveTemp(Square.Making.GetResult()); Square.Making = {}; }
		for (const FHeardPlace& P : Square.Found) { if (FVector::DistSquared2D(P.At, Ear) < FMath::Square(Earshot * 100)) { Close.Add(P); } }
	}

	// Trees and paddy within 48 m, from the coarse picture of the soil.
	float Trees = 0, Paddy = 0;
	int32 Asked = 0;
	for (int32 X = -3; X <= 3; ++X)
	{
		for (int32 Y = -3; Y <= 3; ++Y)
		{
			const FVector At = Ear + FVector(X * 1600, Y * 1600, 0);
			const TSharedPtr<const FOrbitSquareData, ESPMode::ThreadSafe> Square = World->SquareData(OrbitMap::SquareOf(At));
			const std::span<const uint8_t> Soil = Square ? Square->Arrays.bytes("soil") : std::span<const uint8_t>();
			++Asked;
			if (Soil.size() != 64 * 64 * 3) { continue; }
			const int32 K = FMath::Clamp(int32((At.X / OrbitMap::SquareCm - Square->At.X) * 64), 0, 63), L = FMath::Clamp(int32((At.Y / OrbitMap::SquareCm - Square->At.Y) * 64), 0, 63);
			Trees += Soil[size_t(L * 64 + K) * 3] / 255.0f;
			Paddy += Soil[size_t(L * 64 + K) * 3 + 1] / 255.0f;
		}
	}
	Around.trees = orbit::clamp01(Trees / Asked * 2);         // half a cover is already a wood to the ear
	Around.paddy = orbit::clamp01(Paddy / Asked * 1.6f);
	for (const float R : {12.0f, 30.0f, 60.0f})
	{
		for (int32 I = 0; I < 8; ++I)
		{
			const FVector At = Ear + FRotator(0, I * 45, 0).Vector() * R * 100;
			if (World->GroundFacts(At.X, At.Y).WaterLevel * 100 > World->GroundHeight(At.X, At.Y) + 5) { Around.water = FMath::Max(Around.water, 1 - R / 80); }
		}
	}
}

void UOrbitSound::Layers(float Dt)
{
	const Beds Want = bedsAt(Around, Now, Ears);
	const float Soft = FMath::Lerp(20000.0f, 2600.0f, Ears.car);
	int32 Playing = 0;
	for (int32 I = 0; I < BedSources.Num(); ++I)
	{
		float& Level = BedNow[size_t(I)];
		Level = FMath::FInterpTo(Level, Want[size_t(I)], Dt, 1.2f);
		UAudioComponent& Source = *BedSources[I];
		const bool bPlays = Source.IsPlaying();
		if (Level < 0.003f)
		{
			if (bPlays && Want[size_t(I)] < 0.003f) { Source.Stop(); }
			continue;
		}
		if (++Playing > MostBeds) { if (bPlays) { Source.Stop(); } continue; }
		const bool bOwnRoof = Bed(I) == Bed::RainCar || Bed(I) == Bed::RainInside;
		Tell(Source, BedTold[I], Level * Gain(Group::Surroundings), bOwnRoof ? 20000.0f : Soft);
		if (bPlays) { continue; }
		USoundWave* Wave = Take(FName(*FString::Printf(TEXT("Bed%hs"), BedNames[I])));
		if (!Wave) { continue; }
		Source.SetSound(Wave);
		Source.Play(Dice.unit() * 40);                        // each time from somewhere else
	}
}

void UOrbitSound::Weather(float Dt)
{
	const AOrbitSky* Sky = AOrbitSky::Get(GetWorld());
	if (!Sky) { return; }
	const AOrbitTraffic* Traffic = AOrbitTraffic::Get(GetWorld());
	Now.hour = Sky->Hour;
	Now.dayOfYear = Sky->Day;
	Now.weekday = Sky->Day % 7;                               // as the traffic counts
	Now.poya = Traffic && Traffic->Scene().poya;
	Now.night = Sky->Night();
	Now.rain = Sky->RainNow();
	Now.wet = Sky->Wet();
	// The wind comes in gusts; three slow waves that never meet again are enough.
	const float Gust = (FMath::Sin(Clock * 0.11f) + FMath::Sin(Clock * 0.047f + 1) + FMath::Sin(Clock * 0.29f + 2)) / 3;
	Now.wind = orbit::clamp01(0.30f + 0.45f * Now.rain + 0.22f * Gust);

	// Thunder: some seconds after the flash.
	const float Flash = FlashOf(*Sky);
	SinceFlash += Dt;
	const bool bFlash = Flash >= 0 ? Flash > 0.9f && SinceFlash > 0.5f : Now.rain > 0.8f && Dice.chance(Dt * 0.03f);
	if (bFlash)
	{
		SinceFlash = 0;
		const Thunder T = thunder(Dice);
		const FVector At = Ear + FRotator(20, Dice.range(-180, 180), 0).Vector() * 6000;
		Play(T.near ? TEXT("ThunderNear") : TEXT("ThunderFar"), At, T.level * 0.9f, Group::Surroundings, 60, Dice.range(0.9f, 1.05f), T.delay, T.cut);
	}

	Calls.clear();
	Animals.step(Around, Now, Dt, Calls);
	const double Ground = Ear.Z - Ears.high * 100;
	for (const CallNow& C : Calls)
	{
		const FVector At = FVector(Ear.X, Ear.Y, Ground) + OrbitMap::ToUnreal(C.from);
		Play(FName(*FString::Printf(TEXT("Call%hs"), CallNames[int32(C.call)])), At, C.level * 0.55f * (1 - 0.7f * Ears.car), Group::Surroundings, 9, C.pitch);
	}
}

void UOrbitSound::Fixed(float Dt)
{
	const auto Nearest = [this](Source What, std::initializer_list<PlaceKind> Kinds, float Within) -> const FHeardPlace*
	{
		const FHeardPlace* Best = nullptr;
		double Least = FMath::Square(Within * 100);
		for (const FHeardPlace& P : Close)
		{
			const double D = FVector::DistSquared(P.At, Ear);
			if (D < Least && std::find(Kinds.begin(), Kinds.end(), P.Kind) != Kinds.end() && sourceLevel(What, P.Seed, Now) > 0.01f) { Least = D; Best = &P; }
		}
		return Best;
	};
	struct FWhat { Source What; std::initializer_list<PlaceKind> Kinds; float Within, Near, Level; Group Sort; };
	static const FWhat All[3] = {
		{Source::Radio, {PlaceKind::Shop, PlaceKind::TeaShop, PlaceKind::Stall}, 60, 2.5f, 0.22f, Group::Music},
		{Source::Generator, {PlaceKind::Shop, PlaceKind::Office, PlaceKind::Supermarket}, 120, 4, 0.35f, Group::Surroundings},
		{Source::School, {PlaceKind::School}, 250, 14, 0.5f, Group::Surroundings}};
	for (int32 I = 0; I < 3; ++I)
	{
		const FWhat& W = All[I];
		FFixed& F = FixedNow[I];
		if (SinceAround == 0)                                 // once a second, right after LookAround
		{
			const FHeardPlace* P = Nearest(W.What, W.Kinds, W.Within);
			F.Want = P && P->Seed == F.Seed ? sourceLevel(W.What, P->Seed, Now) : 0;
			if (P && P->Seed != F.Seed && F.Level < 0.01f)
			{
				// The last one has faded out: now this one.
				F.Seed = P->Seed;
				F.Spot = {};
				F.Spot.At = P->At;
				F.Spot.Wall = F.Spot.Blocked = SoundWall(*GetWorld(), Ear, P->At, nullptr, Player, Riding);
				FixedSources[I]->Stop();
				FixedSources[I]->SetWorldLocation(P->At);
				F.Want = sourceLevel(W.What, P->Seed, Now);
			}
		}
		F.Level = FMath::FInterpConstantTo(F.Level, F.Want, Dt, 0.8f);
		UAudioComponent& Source = *FixedSources[I];
		if (F.Level <= 0) { if (Source.IsPlaying()) { Source.Stop(); } continue; }
		F.Spot.Blocked = FMath::FInterpTo(F.Spot.Blocked, F.Spot.Wall, Dt, 4);
		Tell(Source, F.Told, F.Spot, F.Level * W.Level * Gain(W.Sort), W.Near, 20000, W.Within);
		if (Source.IsPlaying()) { continue; }
		if (USoundWave* Wave = Take(I == 0 ? TEXT("Radio") : I == 1 ? TEXT("Generator") : TEXT("School")))
		{
			Source.SetSound(Wave);
			Source.Play(Dice.unit() * 30);
		}
	}

	if ((BellWait -= Dt) <= 0)
	{
		BellWait = Dice.range(3.0f, 4.5f);
		if (const FHeardPlace* Temple = Nearest(Source::TempleBell, {PlaceKind::Temple}, Earshot))
		{
			Play(TEXT("TempleBell"), Temple->At + FVector(0, 0, 400), 0.5f * sourceLevel(Source::TempleBell, Temple->Seed, Now), Group::Surroundings, 12, 1);
		}
	}

	// The clock tower strikes the hour.
	const AOrbitWorld* World = AOrbitWorld::Get(GetWorld());
	const float Hour = Now.hour;
	if (World && HourWas >= 0 && FMath::FloorToInt32(Hour) != FMath::FloorToInt32(HourWas) && FMath::Fmod(Hour - HourWas + 24, 24.0f) < 0.2f)
	{
		const int32 Strikes = (FMath::FloorToInt32(Hour) + 11) % 12 + 1;
		const FVector Tower = World->Info().ClockTower;
		if (!Tower.IsZero() && FVector::Dist2D(Tower, Ear) < 60000)
		{
			const FVector At(Tower.X, Tower.Y, World->GroundHeight(Tower.X, Tower.Y) + 1400);
			for (int32 I = 0; I < Strikes; ++I) { Play(TEXT("Chime"), At, 0.7f, Group::Surroundings, 14, 1, 0.01f + I * 2.2f); }
		}
	}
	HourWas = Hour;
}

void UOrbitSound::Echoes(float Dt)
{
	// One trace each frame: ahead, right, behind, left, up. After five frames all are new.
	const UWorld* World = GetWorld();
	FCollisionQueryParams P(SCENE_QUERY_STAT(OrbitSound), false);
	if (Player) { P.AddIgnoredActor(Player); }
	if (Riding) { P.AddIgnoredActor(Riding); }
	RoomTurn = (RoomTurn + 1) % 5;
	const FVector Way = RoomTurn == 4 ? FVector::UpVector : FRotator(0, EarYaw + 90 * RoomTurn, 0).Vector();
	FHitResult Hit;
	const float Free_ = World->LineTraceSingleByChannel(Hit, Ear, Ear + Way * 3000, ECC_Visibility, P) ? Hit.Distance * 0.01f : 30;
	(RoomTurn == 4 ? RoofAt : Reach[size_t(RoomTurn)]) = Free_;

	const AOrbitWorld* Land = AOrbitWorld::Get(World);
	const bool bRoof = RoofAt < 12;
	const bool bWalls = bRoof && Algo::AllOf(Reach, [](float R) { return R < 9; });
	const bool bInCar = Riding && Player && Player->View.Shot == EOrbitShot::Eyes && !Riding->Model().twoWheels && Riding->Kind != orbit::vehicle::Kind::Tuktuk;
	Ears.roof = FMath::FInterpTo(Ears.roof, bRoof ? 1.0f : 0.0f, Dt, 4);
	Ears.room = FMath::FInterpTo(Ears.room, bWalls ? 1.0f : 0.0f, Dt, 4);
	Ears.car = FMath::FInterpTo(Ears.car, bInCar ? 1.0f : 0.0f, Dt, 6);
	Ears.high = Land ? FMath::Max(0.0f, float(Ear.Z - Land->GroundHeight(Ear.X, Ear.Y)) * 0.01f) : 0;

	if ((SinceRoom += Dt) < 0.5f) { return; }
	SinceRoom = 0;
	FAudioDevice* Device = World->GetAudioDeviceRaw();
	if (!Device) { return; }
	const Echo E = echoOf(Reach, bRoof, RoofAt);
	RoomNow = 1 - RoomNow;                                    // Unreal glides from one to the other
	UReverbEffect& R = *Rooms[RoomNow];
	R.DecayTime = E.seconds;
	R.DecayHFRatio = FMath::Lerp(0.4f, 0.95f, E.bright);
	R.GainHF = E.bright;
	R.ReflectionsDelay = FMath::Clamp(E.first, 0.0f, 0.3f);
	R.ReflectionsGain = 0.6f * E.level;
	R.LateDelay = FMath::Clamp(E.first, 0.0f, 0.1f);
	R.LateGain = E.level;
	R.Gain = 0.5f;
	R.Density = 0.9f;
	R.Diffusion = 0.8f;
	Device->ActivateReverbEffect(&R, TEXT("Orbit"), 1, FMath::Clamp(E.level * (1 - 0.8f * Ears.car), 0.0f, 1.0f), 0.5f);
}
