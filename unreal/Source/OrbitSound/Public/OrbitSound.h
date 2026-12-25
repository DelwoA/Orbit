#pragma once

#include "CoreMinimal.h"
#include "OrbitCore/SoundPlaces.h"
#include "OrbitCore/SoundVehicle.h"
#include "OrbitCore/TrafficTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "Tasks/Task.h"

#include "OrbitSound.generated.h"

class AOrbitPlayer;
class AOrbitVehicle;
class UAudioComponent;
class UOrbitVoice;
class UReverbEffect;
class USubmixEffectDynamicsProcessorPreset;
class USoundWave;
enum class EOrbitNoise : uint8;

/** Several recordings of the same thing: StepGrass0, StepGrass1 and so on. */
USTRUCT()
struct FOrbitTakes
{
	GENERATED_BODY()
	UPROPERTY() TArray<TObjectPtr<USoundWave>> Waves;
	int32 Last = -1;
};

/**
 * Everything one hears. It starts with the world, finds the player, the traffic, the weather and the map by itself, and nothing has to call it.
 * Loudness and dullness of each sound are worked out here once a frame; Unreal's own distance curves are not used.
 */
UCLASS()
class ORBITSOUND_API UOrbitSound : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UOrbitSound, STATGROUP_Tickables); }

	/** For whatever makes a noise somewhere: `Name` is a family of data/work/unreal/sound/sound.json without its number. `Near` are the metres within which it has its full loudness. */
	void Play(FName Name, const FVector& At, float Level, orbit::sound::Group Group, float Near = 2, float Pitch = 1, float Delay = 0, float Cut = 20000);
	/** A person cries out: `bHurt` for a groan, else a shout. */
	void Cry(const FVector& At, bool bWoman, bool bHurt, float Level, float Pitch = 1);

private:
	// How many of each there are: together never more than 40 sources.
	static constexpr int32 MostCars = 9, MostShots = 12, MostBeds = 12;

	/** Something at a place, and the wall between it and the listener. */
	struct FSpot
	{
		FVector At = FVector::ZeroVector;
		const AActor* Own = nullptr;             // what the trace must not hit; only compared, never followed
		float Blocked = 0, Wall = 0;             // as heard now, and as the last trace found it
	};
	/** What an audio component was told last, so that it is told only what has changed. */
	struct FTold { float Volume = -1, Dull = -1; };

	struct FShot { FSpot Spot; FTold Told; float Level = 0, Near = 2, Cut = 20000; orbit::sound::Group Group{}; };
	struct FLater { FName Name; FVector At; float Level, Near, Pitch, Cut, Wait; orbit::sound::Group Group; };

	/** One vehicle that could be heard. */
	struct FCar
	{
		orbit::vehicle::Kind Kind{};
		uint32 Look = 0;
		FSpot Spot;
		FVector Nose = FVector::ForwardVector;
		orbit::sound::EngineGuess Engine;
		orbit::sound::VoiceInput Input;
		float Distance = 0, HornFor = 0, Seen = 0, Rank = 0, SinceGround = 10;
		int32 Voice = -1;
		bool bDoors = false, bStop = false, bFresh = true;
	};

	/** A thing with a fixed place that plays all the time: a radio, a generator, a school yard. */
	struct FFixed { FSpot Spot; FTold Told; float Level = 0, Want = 0, Near = 3; uint32 Seed = 0; };
	struct FHeardPlace { orbit::Place::Kind Kind; FVector At; uint32 Seed; };
	/** The places of one square. Finding them takes some milliseconds, so another thread does it. */
	struct FHeardSquare { UE::Tasks::TTask<TArray<FHeardPlace>> Making; TArray<FHeardPlace> Found; };

	// OrbitSound.cpp
	void Load();
	UAudioComponent* MakeSource(bool bInSpace, float Echo);
	USoundWave* Take(FName Name);
	void Listen(float Dt);
	void Mix(float Dt);
	void TraceWalls();
	void Shots(float Dt);
	float Gain(orbit::sound::Group Group) const { return Gains[int32(Group)]; }
	/** Volume and dullness for a sound at a place. */
	void Tell(UAudioComponent& Source, FTold& Told, const FSpot& Spot, float Level, float Near, float Cut, float Far) const;
	static void Tell(UAudioComponent& Source, FTold& Told, float Volume, float Cut);
	void Report(float Dt, double Seconds);

	// OrbitSoundPlaces.cpp
	void LookAround();
	void Layers(float Dt);
	void Fixed(float Dt);
	void Weather(float Dt);
	void Echoes(float Dt);

	// OrbitSoundCars.cpp
	void Cars(float Dt);
	void FromTraffic(float Dt);
	void FromPhysics(float Dt);
	void Where(FCar& Car, const FVector& At, float Dt) const;
	void Give(float Dt);

	// OrbitSoundPeople.cpp
	void People();

	// OrbitSoundSelf.cpp
	void Self(float Dt);
	void OnNoise(EOrbitNoise Noise, const FVector& At, float Strength);
	void Step(const FVector& At, float Strength);

	UPROPERTY(Transient) TMap<FName, FOrbitTakes> Families;
	UPROPERTY(Transient) TObjectPtr<AActor> Holder;                     // an actor of our own that the sources hang on
	UPROPERTY(Transient) TArray<TObjectPtr<UAudioComponent>> BedSources;
	UPROPERTY(Transient) TArray<TObjectPtr<UAudioComponent>> ShotSources;
	UPROPERTY(Transient) TArray<TObjectPtr<UAudioComponent>> FixedSources;
	UPROPERTY(Transient) TArray<TObjectPtr<UOrbitVoice>> Voices;        // the first one is for the vehicle the player drives
	UPROPERTY(Transient) TObjectPtr<UReverbEffect> Rooms[2];
	UPROPERTY(Transient) TObjectPtr<USubmixEffectDynamicsProcessorPreset> Limiter;
	UPROPERTY(Transient) TObjectPtr<AOrbitPlayer> Player;
	UPROPERTY(Transient) TObjectPtr<AOrbitVehicle> Riding;

	TArray<FShot> ShotNow;
	TArray<FLater> Waiting;
	TArray<FFixed> FixedNow;
	TArray<FTold> BedTold;
	TMap<uint32, FCar> CarNow;                   // by TrafficCar::id, or by the number of the object for what physics moves
	TArray<uint32> VoiceOf;                      // which car each voice is, 0 for none
	TArray<FTold> VoiceTold;
	TArray<TWeakObjectPtr<AOrbitVehicle>> Free;  // moved by physics
	TMap<FIntPoint, FHeardSquare> Places;        // of the squares round the listener
	TArray<FHeardPlace> Close;                   // of these, the ones within earshot

	TMap<uint32, float> PhaseWas;                // of the steps of people close by

	orbit::sound::Around Around;
	orbit::sound::Moment Now;
	orbit::sound::Ears Ears;
	orbit::sound::Beds BedNow{};
	orbit::sound::Caller Animals{1};
	std::vector<orbit::sound::CallNow> Calls;
	std::array<float, 4> Reach{30, 30, 30, 30};
	float RoofAt = 30;
	float Gains[int32(orbit::sound::Group::Count)] = {};
	orbit::Rng Dice{7};

	FVector Ear = FVector::ZeroVector, EarSpeed = FVector::ZeroVector;
	float EarYaw = 0, Paused = 0, SinceAround = 10, SinceRoom = 0, SinceFree = 10, SinceFlash = 100, Clock = 0;
	float BreathWait = 0, BellWait = 0, HourWas = -1, SinceBelt = 0;
	int32 TraceTurn = 0, RoomTurn = 0, RoomNow = 0;
	bool bReady = false, bBreathIn = true, bWasRiding = false, bBelt = false;

	// For orbit.Sound.Report
	double Spent = 0, Worst = 0, SinceReport = 0;
	const TCHAR* WorstPart = TEXT("");
	int32 Frames = 0, MostSources = 0;
};
