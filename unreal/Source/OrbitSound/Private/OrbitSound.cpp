#include "OrbitSound.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AudioDevice.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "OrbitPlayer.h"
#include "OrbitSky.h"
#include "OrbitSoundShared.h"
#include "OrbitVehicle.h"
#include "OrbitVoice.h"
#include "Sound/ReverbEffect.h"
#include "Sound/SoundWave.h"
#include "SubmixEffects/AudioMixerSubmixEffectDynamicsProcessor.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY(LogOrbitSound);

using namespace orbit::sound;

namespace
{
TAutoConsoleVariable<int32> CVarReport(TEXT("orbit.Sound.Report"), 0, TEXT("1: writes every five seconds what plays and how long it takes"));

// For tests without ears. What the player would hear goes to Saved/BouncedWavFiles/<name>.wav.
FAutoConsoleCommandWithWorldAndArgs RecordCommand(TEXT("orbit.Sound.Record"), TEXT("Records everything one hears: seconds, name of the file"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
	{
		if (!World) { return; }
		const float Seconds = Words.IsEmpty() ? 20 : FMath::Clamp(FCString::Atof(*Words[0]), 1.0f, 600.0f);
		const FString Name = Words.IsValidIndex(1) ? Words[1] : FString(TEXT("orbit"));
		UAudioMixerBlueprintLibrary::StartRecordingOutput(World, Seconds);
		FTimerHandle Handle;
		World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(World, [World, Name]
		{
			UAudioMixerBlueprintLibrary::StopRecordingOutput(World, EAudioRecordingExportType::WavFile, Name, TEXT(""));
			UE_LOG(LogOrbitSound, Display, TEXT("Recorded %s"), *Name);
		}), Seconds, false);
	}));
FAutoConsoleCommandWithWorldAndArgs SkyCommand(TEXT("orbit.Sound.Sky"), TEXT("Sets the hour, and rain or clear, at once"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
	{
		AOrbitSky* Sky = World ? AOrbitSky::Get(World) : nullptr;
		if (!Sky || Words.IsEmpty()) { return; }
		Sky->SetHour(FCString::Atof(*Words[0]));
		Sky->SetWeather(Words.IsValidIndex(1) && Words[1] == TEXT("rain") ? EOrbitWeather::Rain : EOrbitWeather::Clear, true);
	}));
FAutoConsoleCommandWithWorldAndArgs AtCommand(TEXT("orbit.Sound.At"), TEXT("Runs a console command some seconds later: seconds, command"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
	{
		if (!World || Words.Num() < 2) { return; }
		const FString Line = FString::Join(TArrayView<const FString>(Words).RightChop(1), TEXT(" "));
		FTimerHandle Handle;
		World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(World, [World, Line] { GEngine->Exec(World, *Line); }), FMath::Max(FCString::Atof(*Words[0]), 0.01f), false);
	}));

// Everything was made with room to spare. This brings the whole to a usual loudness; the limiter catches a crash beside a horn.
constexpr float Makeup = 3;

/** 1 for most of the way, 0 where nothing is heard any more. */
float Fade(float Distance, float Far) { return 1 - orbit::smooth(Far * 0.7f, Far, Distance); }
}

void UOrbitSound::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	if (!World.GetAudioDeviceRaw()) { return; }               // -nosound
	FActorSpawnParameters How;
	How.ObjectFlags |= RF_Transient;
	Holder = World.SpawnActor<AActor>(How);
	if (!Holder) { return; }
	USceneComponent* Root = NewObject<USceneComponent>(Holder);
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	Load();
	if (Families.IsEmpty())
	{
		UE_LOG(LogOrbitSound, Warning, TEXT("No sounds in /Game/Sound: run unreal/Scripts/python.sh sound.py. Vehicles can be heard all the same."));
	}

	for (int32 I = 0; I < int32(Bed::Count); ++I) { BedSources.Add(MakeSource(false, 0)); }
	for (int32 I = 0; I < MostShots; ++I) { ShotSources.Add(MakeSource(true, 1)); }
	for (int32 I = 0; I < 3; ++I) { FixedSources.Add(MakeSource(true, 0.6f)); FixedSources.Last()->bIsUISound = true; }
	BedTold.SetNum(int32(Bed::Count));
	ShotNow.SetNum(MostShots);
	FixedNow.SetNum(3);
	for (int32 I = 0; I <= MostCars; ++I)
	{
		UOrbitVoice* V = NewObject<UOrbitVoice>(Holder);
		V->bOverrideAttenuation = true;
		V->bAllowSpatialization = true;
		V->AttenuationOverrides = SoundInSpace(0.7f);
		V->SetupAttachment(Root);
		V->RegisterComponent();
		V->Open(I == 0 ? 48000 : 24000);
		if (UAudioComponent* A = V->GetAudioComponent()) { A->SetLowPassFilterEnabled(true); }
		Voices.Add(V);
	}
	VoiceOf.SetNumZeroed(Voices.Num());
	VoiceTold.SetNum(Voices.Num());
	for (TObjectPtr<UReverbEffect>& R : Rooms) { R = NewObject<UReverbEffect>(this); }
	Limiter = NewObject<USubmixEffectDynamicsProcessorPreset>(this);
	FSubmixEffectDynamicsProcessorSettings L;
	L.DynamicsProcessorType = ESubmixEffectDynamicsProcessorType::Limiter;
	L.ThresholdDb = -3;
	L.KneeBandwidthDb = 3;
	L.LinkMode = ESubmixEffectDynamicsChannelLinkMode::Peak;
	L.LookAheadMsec = 4;
	L.AttackTimeMsec = 3;
	L.ReleaseTimeMsec = 180;
	Limiter->SetSettings(L);
	UAudioMixerBlueprintLibrary::AddMasterSubmixEffect(&World, Limiter);
	bReady = true;
}

void UOrbitSound::Deinitialize()
{
	if (Player) { Player->OnNoise.RemoveAll(this); }
	if (const UWorld* World = GetWorld(); bReady && World)
	{
		if (FAudioDevice* Device = World->GetAudioDeviceRaw()) { Device->DeactivateReverbEffect(TEXT("Orbit")); }
		UAudioMixerBlueprintLibrary::RemoveMasterSubmixEffect(World, Limiter);
	}
	bReady = false;
	Super::Deinitialize();
}

void UOrbitSound::Load()
{
	TArray<FAssetData> Found;
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
#if WITH_EDITOR
	Registry.ScanPathsSynchronous({TEXT("/Game/Sound")});     // the editor's build may still be looking through the disk; a packaged game has a list
#endif
	Registry.GetAssetsByPath(TEXT("/Game/Sound"), Found);
	for (const FAssetData& A : Found)
	{
		FString Name = A.AssetName.ToString();
		USoundWave* Wave = Cast<USoundWave>(A.GetAsset());
		if (!Wave) { continue; }
		while (Name.Len() > 1 && FChar::IsDigit(Name[Name.Len() - 1])) { Name.LeftChopInline(1); }
		Families.FindOrAdd(FName(*Name)).Waves.Add(Wave);
	}
}

FSoundAttenuationSettings SoundInSpace(float Echo)
{
	// Only the direction is left to Unreal: how loud and how dull a sound is, UOrbitSound works out.
	FSoundAttenuationSettings S;
	S.bAttenuate = false;
	S.bSpatialize = true;
	S.bAttenuateWithLPF = false;
	S.bEnableListenerFocus = false;
	S.NonSpatializedRadiusStart = 400;                        // what is right beside one is heard with both ears
	S.NonSpatializedRadiusEnd = 60;
	S.bEnableReverbSend = Echo > 0;
	S.ReverbSendMethod = EReverbSendMethod::Manual;
	S.ManualReverbSendLevel = Echo;
	return S;
}

UAudioComponent* UOrbitSound::MakeSource(bool bInSpace, float Echo)
{
	UAudioComponent* A = NewObject<UAudioComponent>(Holder);
	A->bAutoActivate = false;
	A->bAutoDestroy = false;
	A->bAllowSpatialization = bInSpace;
	A->bIsUISound = !bInSpace;                                // the layers go on, quietly, while the game is paused
	A->bOverrideAttenuation = bInSpace;
	if (bInSpace) { A->AttenuationOverrides = SoundInSpace(Echo); }
	A->bOverridePriority = true;
	A->Priority = bInSpace ? 1 : 10;
	A->SetupAttachment(Holder->GetRootComponent());
	A->RegisterComponent();
	A->SetLowPassFilterEnabled(true);
	return A;
}

USoundWave* UOrbitSound::Take(FName Name)
{
	FOrbitTakes* F = Families.Find(Name);
	if (!F || F->Waves.IsEmpty()) { return nullptr; }
	int32 I = Dice.below(F->Waves.Num());
	if (I == F->Last) { I = (I + 1) % F->Waves.Num(); }       // never the same one twice
	F->Last = I;
	return F->Waves[I];
}

void UOrbitSound::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!bReady) { return; }
	TRACE_CPUPROFILER_EVENT_SCOPE(UOrbitSound_Tick);
	const double Begun = FPlatformTime::Seconds();
	double Last = Begun;
	const auto Took = [this, &Last](const TCHAR* Part)
	{
		const double At = FPlatformTime::Seconds();
		if (At - Last > Worst) { Worst = At - Last; WorstPart = Part; }
		Last = At;
	};
	const bool bPaused = GetWorld()->IsPaused();
	Paused = FMath::FInterpConstantTo(Paused, bPaused ? 1.0f : 0.0f, Dt, 4);
	Mix(Dt);
	if (!bPaused && Dt > 0)
	{
		Clock += Dt;
		Listen(Dt);
		if ((SinceAround += Dt) > 1) { SinceAround = 0; LookAround(); }
		Took(TEXT("places"));
		Self(Dt);
		Took(TEXT("player"));
		Cars(Dt);
		Took(TEXT("vehicles"));
		People();
		Took(TEXT("people"));
		Weather(Dt);
		Fixed(Dt);
		Echoes(Dt);
		Took(TEXT("weather and echo"));
		TraceWalls();
		Took(TEXT("walls"));
	}
	else { Fixed(0); }                                       // a radio plays on while the game is paused, and follows the sliders
	Shots(bPaused ? 0 : Dt);
	Took(TEXT("short sounds"));
	Layers(Dt);
	Took(TEXT("layers"));
	Report(Dt, FPlatformTime::Seconds() - Begun);
}

void UOrbitSound::Listen(float Dt)
{
	const APlayerController* Control = GetWorld()->GetFirstPlayerController();
	if (!Control || !Control->PlayerCameraManager) { return; }
	const FVector Was = Ear;
	Ear = Control->PlayerCameraManager->GetCameraLocation();
	EarYaw = float(Control->PlayerCameraManager->GetCameraRotation().Yaw);
	const FVector Moved = Ear - Was;
	// A cut to another place is not a speed.
	EarSpeed = Moved.SizeSquared() > FMath::Square(1000.0) ? FVector::ZeroVector : Moved / Dt;
	if (Moved.SizeSquared() > FMath::Square(3000.0)) { SinceAround = 10; }
}

void UOrbitSound::Mix(float Dt)
{
	// OrbitUi owns the sliders. Without it everything plays as it was made.
	static const TCHAR* Names[] = {TEXT("orbit.Volume.Effects"), TEXT("orbit.Volume.Vehicles"), TEXT("orbit.Volume.Surroundings"), TEXT("orbit.Volume.Music"), TEXT("orbit.Volume.Voices")};
	static_assert(UE_ARRAY_COUNT(Names) == int32(Group::Count));
	const auto Slider = [](const TCHAR* Name, float Else)
	{
		const IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name);
		return V ? V->GetFloat() : Else;
	};
	Volumes V;
	V.master = Slider(TEXT("orbit.Volume.Master"), V.master);
	for (int32 I = 0; I < int32(Group::Count); ++I) { V.group[size_t(I)] = Slider(Names[I], V.group[size_t(I)]); }
	for (int32 I = 0; I < int32(Group::Count); ++I) { Gains[I] = Makeup * gainOf(V, Group(I), Paused); }
}

void UOrbitSound::Tell(UAudioComponent& Source, FTold& Told, float Volume, float Cut)
{
	// Every call goes to the audio thread as a message, so only changes one could hear are sent.
	if (FMath::Abs(Volume - Told.Volume) > 0.02f * Told.Volume + 0.0005f) { Source.SetVolumeMultiplier(Volume); Told.Volume = Volume; }
	Cut = FMath::Clamp(Cut, 120.0f, 20000.0f);
	if (FMath::Abs(Cut - Told.Dull) > 0.04f * Told.Dull) { Source.SetLowPassFilterFrequency(Cut); Told.Dull = Cut; }
}

void UOrbitSound::Tell(UAudioComponent& Source, FTold& Told, const FSpot& Spot, float Level, float Within, float Cut, float Far) const
{
	const float D = float(FVector::Dist(Spot.At, Ear)) * 0.01f;
	const Damped Wall = dampedBy(Spot.Blocked);
	Tell(Source, Told, Level * Within / FMath::Max(D, Within) * Fade(D, Far) * Wall.level, FMath::Min3(Cut, Wall.cut, SoundAir(D)));
}

float SoundAir(float Metres) { return 20000 / (1 + Metres / 45); }

void UOrbitSound::Play(FName Name, const FVector& At, float Level, Group Sort, float Within, float Pitch, float Delay, float Cut)
{
	if (!bReady) { return; }
	if (Delay > 0) { Waiting.Add({Name, At, Level, Within, Pitch, Cut, Delay, Sort}); return; }
	const float D = float(FVector::Dist(At, Ear)) * 0.01f, Heard = Level * Within / FMath::Max(D, Within);
	if (Heard * Gain(Sort) < 0.003f) { return; }
	// A free source, or that of something quieter.
	int32 Slot = INDEX_NONE;
	float Least = Heard;
	for (int32 I = 0; I < ShotSources.Num(); ++I)
	{
		if (!ShotSources[I]->IsPlaying()) { Slot = I; break; }
		const FShot& S = ShotNow[I];
		const float Other = S.Level * S.Near / FMath::Max(float(FVector::Dist(S.Spot.At, Ear)) * 0.01f, S.Near);
		if (Other < Least) { Least = Other; Slot = I; }
	}
	USoundWave* Wave = Slot == INDEX_NONE ? nullptr : Take(Name);
	if (!Wave) { return; }
	UAudioComponent& Source = *ShotSources[Slot];
	Source.Stop();
	FShot& S = ShotNow[Slot];
	S = {};
	S.Spot.At = At;
	S.Level = Level;
	S.Near = Within;
	S.Cut = Cut;
	S.Group = Sort;
	S.Spot.Wall = S.Spot.Blocked = D > 3 ? SoundWall(*GetWorld(), Ear, At, nullptr, Player, Riding) : 0;
	Source.SetSound(Wave);
	Source.SetWorldLocation(At);
	Source.SetPitchMultiplier(Pitch);
	Tell(Source, S.Told, S.Spot, Level * Gain(Sort), Within, Cut, SoundFar(Within));
	Source.Play();
}

float SoundFar(float Within) { return FMath::Clamp(Within * 60, 40.0f, 1200.0f); }

float SoundWall(const UWorld& World, const FVector& Ear, const FVector& At, const AActor* Own, const AActor* Player, const AActor* Riding)
{
	FCollisionQueryParams P(SCENE_QUERY_STAT(OrbitSound), false);
	if (Player) { P.AddIgnoredActor(Player); }
	if (Riding) { P.AddIgnoredActor(Riding); }
	FHitResult Hit;
	const FVector Way = At - Ear;
	// It stops a little before the sound, which may lie on the ground or in a wall.
	const FVector To = Ear + Way * FMath::Max(0.0, 1 - 60 / FMath::Max(Way.Size(), 1.0)) + FVector(0, 0, 40);
	if (!World.LineTraceSingleByChannel(Hit, Ear, To, ECC_Visibility, P)) { return 0; }
	const AActor* Between = Hit.GetActor();
	return Between == Own || (Between && Between->IsA<AOrbitVehicle>()) ? 0.0f : 1.0f;         // sound goes round a car
}

void UOrbitSound::TraceWalls()
{
	const int32 All = Voices.Num() + ShotSources.Num() + FixedSources.Num();
	int32 Left = 3;
	for (int32 Tried = 0; Tried < All && Left > 0; ++Tried)
	{
		const int32 I = TraceTurn = (TraceTurn + 1) % All;
		FSpot* Spot = nullptr;
		if (I < Voices.Num())
		{
			FCar* Car = VoiceOf[I] ? CarNow.Find(VoiceOf[I]) : nullptr;
			if (Car && I > 0) { Spot = &Car->Spot; }
		}
		else if (I < Voices.Num() + ShotSources.Num())
		{
			const int32 K = I - Voices.Num();
			if (ShotSources[K]->IsPlaying()) { Spot = &ShotNow[K].Spot; }
		}
		else if (FFixed& F = FixedNow[I - Voices.Num() - ShotSources.Num()]; F.Level > 0.001f) { Spot = &F.Spot; }
		if (!Spot) { continue; }
		Spot->Wall = FVector::DistSquared(Spot->At, Ear) < FMath::Square(300.0) ? 0 : SoundWall(*GetWorld(), Ear, Spot->At, Spot->Own, Player, Riding);
		--Left;
	}
}

void UOrbitSound::Shots(float Dt)
{
	for (int32 I = Waiting.Num() - 1; I >= 0; --I)
	{
		if ((Waiting[I].Wait -= Dt) > 0) { continue; }
		const FLater L = Waiting[I];
		Waiting.RemoveAtSwap(I);
		Play(L.Name, L.At, L.Level, L.Group, L.Near, L.Pitch, 0, L.Cut);
	}
	for (int32 I = 0; I < ShotSources.Num(); ++I)
	{
		if (!ShotSources[I]->IsPlaying()) { continue; }
		FShot& S = ShotNow[I];
		S.Spot.Blocked = FMath::FInterpTo(S.Spot.Blocked, S.Spot.Wall, Dt, 6);
		Tell(*ShotSources[I], S.Told, S.Spot, S.Level * Gain(S.Group), S.Near, S.Cut, SoundFar(S.Near));
	}
}

void UOrbitSound::Report(float Dt, double Seconds)
{
	Spent += Seconds;
	++Frames;
	if ((SinceReport += Dt) < 5) { return; }
	if (CVarReport.GetValueOnGameThread() > 0)
	{
		const auto Playing = [](const TArray<TObjectPtr<UAudioComponent>>& List) { int32 N = 0; for (const UAudioComponent* A : List) { N += A->IsPlaying(); } return N; };
		int32 Engines = 0;
		for (const UOrbitVoice* V : Voices) { Engines += !V->IsSilent(); }
		const int32 Sum = Voices.Num() + Playing(BedSources) + Playing(ShotSources) + Playing(FixedSources);
		MostSources = FMath::Max(MostSources, Sum);
		FString Heard;
		for (int32 I = 0; I < int32(Bed::Count); ++I) { if (BedNow[size_t(I)] > 0.004f) { Heard += FString::Printf(TEXT(" %hs %.2f"), BedNames[I], BedNow[size_t(I)]); } }
		UE_LOG(LogOrbitSound, Display, TEXT("%.3f ms a frame, worst part %.3f (%s). %d sources (most %d), %d vehicles heard of %d near. Shops %.2f homes %.2f trees %.2f paddy %.2f water %.2f, tin %.2f asbestos %.2f. Roof %.2f room %.2f, walls at %.0f %.0f %.0f %.0f m. Layers:%s"),
			Spent / Frames * 1000, Worst * 1000, WorstPart, Sum, MostSources, Engines, CarNow.Num(), Around.shops, Around.homes, Around.trees, Around.paddy, Around.water, Around.tin, Around.asbestos,
			Ears.roof, Ears.room, Reach[0], Reach[1], Reach[2], Reach[3], *Heard);
	}
	Spent = Worst = SinceReport = 0;
	Frames = 0;
}
