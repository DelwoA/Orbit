#include "OrbitTour.h"

#include "Camera/PlayerCameraManager.h"
#include "ContentStreaming.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMemory.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "OrbitLog.h"
#include "OrbitSky.h"
#include "OrbitWorld.h"
#include "RHIGlobals.h"
#include "RenderTimer.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "ShaderCompiler.h"
#include "UnrealClient.h"

/** Without the editor all shaders are compiled long before. */
static bool ShadersReady()
{
#if WITH_EDITOR
	return !GShaderCompilingManager || !GShaderCompilingManager->IsCompiling();
#else
	return true;
#endif
}

AOrbitTour::AOrbitTour()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AOrbitTour::BeginPlay()
{
	Super::BeginPlay();
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Stops))
	{
		UE_LOG(LogOrbit, Error, TEXT("Cannot read the tour %s"), *File);
		FPlatformMisc::RequestExitWithStatus(false, 2);
		return;
	}
	FParse::Value(FCommandLine::Get(), TEXT("-out="), Out);
	FParse::Value(FCommandLine::Get(), TEXT("-measure="), MeasureSeconds);
	if (Out.IsEmpty()) { Out = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Tour")); }
	IFileManager::Get().MakeDirectory(*Out, true);
}

void AOrbitTour::Go()
{
	const TSharedPtr<FJsonObject> Stop = Stops[At]->AsObject();
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	AOrbitWorld* World = AOrbitWorld::Get(GetWorld());
	AOrbitSky* Sky = AOrbitSky::Get(GetWorld());
	if (!Stop || !Player || !Player->GetPawn() || !World || !Sky) { return; }

	double X = 0, Z = 0, Up = 1.7, Yaw = 0, Pitch = 0, Fov = 75, Value = 0;
	FString Word;
	Stop->TryGetNumberField(TEXT("x"), X);
	Stop->TryGetNumberField(TEXT("z"), Z);
	Stop->TryGetNumberField(TEXT("up"), Up);
	Stop->TryGetNumberField(TEXT("yaw"), Yaw);
	Stop->TryGetNumberField(TEXT("pitch"), Pitch);
	Stop->TryGetNumberField(TEXT("fov"), Fov);
	if (Stop->TryGetNumberField(TEXT("hour"), Value)) { Hour = float(Value); }
	if (Stop->TryGetNumberField(TEXT("day"), Value)) { Sky->Day = int32(Value); }
	if (Stop->TryGetNumberField(TEXT("settle"), Value)) { SettleSeconds = Value; }
	if (Stop->TryGetStringField(TEXT("weather"), Word))
	{
		Sky->SetWeather(Word == TEXT("rain") ? EOrbitWeather::Rain : Word == TEXT("cloudy") ? EOrbitWeather::Cloudy : EOrbitWeather::Clear, true);
	}
	if (Stop->TryGetStringField(TEXT("run"), Word))
	{
		TArray<FString> Commands;
		Word.ParseIntoArray(Commands, TEXT("|"));
		for (const FString& Command : Commands) { GEngine->Exec(GetWorld(), *Command.TrimStartAndEnd()); }
	}
	Stop->TryGetBoolField(TEXT("clock"), bClock);
	Sky->bRunning = bClock;
	Sky->SetHour(Hour);

	const FVector Ground(X * 100, Z * 100, 0);
	World->LoadNow(Ground);
	double Floor = World->GroundHeight(Ground.X, Ground.Y);
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Ground + FVector(0, 0, Floor + 3000), Ground + FVector(0, 0, Floor - 3000), ECC_WorldStatic)) { Floor = FMath::Min(Hit.Location.Z, Floor + 200); }
	Player->GetPawn()->SetActorLocation(Ground + FVector(0, 0, Floor + Up * 100), false, nullptr, ETeleportType::TeleportPhysics);
	Player->SetControlRotation(FRotator(Pitch, Yaw, 0));
	if (Player->PlayerCameraManager)
	{
		Player->PlayerCameraManager->SetFOV(float(Fov));
		Player->PlayerCameraManager->SetGameCameraCutThisFrame();
	}
	Player->SetIgnoreMoveInput(true);
	Player->SetIgnoreLookInput(true);
	Step = EStep::Load;
}

void AOrbitTour::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Now = FPlatformTime::Seconds();
	switch (Step)
	{
	case EStep::Go:
		if (At >= Stops.Num()) { Report(); return; }
		Go();
		Since = Now;
		return;
	case EStep::Load:
	{
		const AOrbitWorld* World = AOrbitWorld::Get(GetWorld());
		if (World && World->IsSettled() && ShadersReady()) { Step = EStep::Settle; Since = Now; Drawn = 0; }
		return;
	}
	case EStep::Settle:
		// Seconds are not enough: on a busy Mac six of them can be four frames, and then light, clouds and textures are still on their way.
		++Drawn;
		if (Now - Since > SettleSeconds && Drawn >= LeastFrames && (IStreamingManager::Get().GetNumWantingResources() == 0 || Now - Since > SettleSeconds + LongestWait))
		{
			UE_LOG(LogOrbit, Display, TEXT("%s: settled after %.0f s and %d frames, %d textures still missing"), *Stops[At]->AsObject()->GetStringField(TEXT("name")), Now - Since, Drawn, IStreamingManager::Get().GetNumWantingResources());
			Frames.Reset(); Gpu.Reset(); Game.Reset(); Render.Reset();
			Step = MeasureSeconds > 0 ? EStep::Measure : EStep::Picture;
			Since = Now;
		}
		return;
	case EStep::Measure:
		Frames.Add(DeltaSeconds * 1000);
		Gpu.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()));
		Game.Add(FPlatformTime::ToMilliseconds(GGameThreadTime));
		Render.Add(FPlatformTime::ToMilliseconds(GRenderThreadTime));
		if (Now - Since > MeasureSeconds) { Step = EStep::Picture; }
		return;
	case EStep::Picture:
	{
		const FString Name = Stops[At]->AsObject()->GetStringField(TEXT("name"));
		Picture = FPaths::Combine(Out, Name + TEXT(".png"));
		IFileManager::Get().Delete(*Picture, false, true, true);
		FScreenshotRequest::RequestScreenshot(Picture, false, false);
		TSharedRef<FJsonObject> R = MakeShared<FJsonObject>();
		R->SetStringField(TEXT("name"), Name);
		const auto Put = [&R](const TCHAR* Key, TArray<float>& All)
		{
			if (All.IsEmpty()) { return; }
			All.Sort();
			float Sum = 0;
			for (float V : All) { Sum += V; }
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetNumberField(TEXT("mean"), Sum / All.Num());
			O->SetNumberField(TEXT("median"), All[All.Num() / 2]);
			O->SetNumberField(TEXT("p95"), All[All.Num() * 95 / 100]);
			O->SetNumberField(TEXT("p99"), All[All.Num() * 99 / 100]);
			O->SetNumberField(TEXT("worst"), All.Last());
			O->SetNumberField(TEXT("count"), All.Num());
			R->SetObjectField(Key, O);
		};
		Put(TEXT("frame_ms"), Frames);
		Put(TEXT("gpu_ms"), Gpu);
		Put(TEXT("game_ms"), Game);
		Put(TEXT("render_ms"), Render);
		const FPlatformMemoryStats Memory = FPlatformMemory::GetStats();
		R->SetNumberField(TEXT("memory_gb"), double(Memory.UsedPhysical) / (1ull << 30));
		Results.Add(MakeShared<FJsonValueObject>(R));
		Step = EStep::Wait;
		Since = Now;
		return;
	}
	case EStep::Wait:
		if (IFileManager::Get().FileSize(*Picture) > 0 || Now - Since > 20)
		{
			if (IFileManager::Get().FileSize(*Picture) <= 0) { UE_LOG(LogOrbit, Error, TEXT("No picture %s"), *Picture); }
			++At;
			Step = EStep::Go;
		}
		return;
	case EStep::End:
		return;
	}
}

void AOrbitTour::Report()
{
	Step = EStep::End;
	FString Text;
	FJsonSerializer::Serialize(Results, TJsonWriterFactory<>::Create(&Text));
	FFileHelper::SaveStringToFile(Text, *FPaths::Combine(Out, TEXT("timings.json")));
	UE_LOG(LogOrbit, Display, TEXT("Tour finished: %d pictures in %s"), Results.Num(), *Out);
	// At once: with the memory of this Mac full, a tidy end took up to five minutes, and the next one waits for the turn. -tidy tries how a player quits.
	FPlatformMisc::RequestExit(!FParse::Param(FCommandLine::Get(), TEXT("tidy")));
}
