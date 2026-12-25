#include "OrbitTour.h"

#include "Algo/Count.h"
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
#include "OrbitMap.h"
#include "OrbitSky.h"
#include "OrbitTraffic.h"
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

	double X = 0, Z = 0, Yaw = 0, Pitch = 0, Fov = 75, Value = 0;
	Up = 1.7;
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
	if (FindWay(*Stop, {float(X), float(Z)})) { Look(Way[0] + FVector(0, 0, Up * 100), (OnTheWay(1200) - Way[0]).Rotation()); }
	else { Look(Ground + FVector(0, 0, Floor + Up * 100), FRotator(Pitch, Yaw, 0)); }
	if (Player->PlayerCameraManager)
	{
		Player->PlayerCameraManager->SetFOV(float(Fov));
		Player->PlayerCameraManager->SetGameCameraCutThisFrame();
	}
	Player->SetIgnoreMoveInput(true);
	Player->SetIgnoreLookInput(true);
	Step = EStep::Load;
}

void AOrbitTour::Look(const FVector& Eye, const FRotator& Turn)
{
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	Player->GetPawn()->SetActorLocation(Eye, false, nullptr, ETeleportType::TeleportPhysics);
	Player->SetControlRotation(Turn);
}

/** The way for "ride_to". False without one. */
bool AOrbitTour::FindWay(const FJsonObject& Stop, orbit::Vec2 From)
{
	Way.Reset();
	Slow.Reset();
	Along = Long = 0;
	const TArray<TSharedPtr<FJsonValue>>* To = nullptr;
	if (!Stop.TryGetArrayField(TEXT("ride_to"), To) || To->Num() != 2) { return false; }
	Stop.TryGetNumberField(TEXT("speed"), Speed);
	if (const AOrbitTraffic* Traffic = AOrbitTraffic::Get(GetWorld()))
	{
		for (const orbit::Vec3& P : Traffic->Net().route(From, {float((*To)[0]->AsNumber()), float((*To)[1]->AsNumber())}).line) { Way.Add(OrbitMap::ToUnreal(P)); }
	}
	for (int32 I = 1; I < Way.Num(); ++I) { Long += FVector::Dist(Way[I - 1], Way[I]); }
	if (Way.Num() < 2)
	{
		UE_LOG(LogOrbit, Error, TEXT("No road leads from %.0f %.0f to that place"), From.x, From.y);
		Way.Reset();
	}
	return !Way.IsEmpty();
}

FVector AOrbitTour::OnTheWay(double Cm) const
{
	for (int32 I = 1; I < Way.Num(); ++I)
	{
		const double Leg = FVector::Dist(Way[I - 1], Way[I]);
		if (Cm < Leg) { return FMath::Lerp(Way[I - 1], Way[I], Cm / Leg); }
		Cm -= Leg;
	}
	return Way.Last();
}

void AOrbitTour::Measured(FJsonObject& Into)
{
	if (!Way.IsEmpty())
	{
		Into.SetNumberField(TEXT("metres"), Long / 100);
		for (const int32 Limit : {33, 50, 100})
		{
			Into.SetNumberField(FString::Printf(TEXT("over_%d_ms"), Limit), Algo::CountIf(Frames, [Limit](float Ms) { return Ms > Limit; }));
		}
		Into.SetArrayField(TEXT("slow"), Slow);
	}
	const auto Put = [&Into](const TCHAR* Key, TArray<float>& All)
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
		Into.SetObjectField(Key, O);
	};
	Put(TEXT("frame_ms"), Frames);
	Put(TEXT("gpu_ms"), Gpu);
	Put(TEXT("game_ms"), Game);
	Put(TEXT("render_ms"), Render);
	const FPlatformMemoryStats Memory = FPlatformMemory::GetStats();
	Into.SetNumberField(TEXT("memory_gb"), double(Memory.UsedPhysical) / (1ull << 30));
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
			Step = MeasureSeconds > 0 || !Way.IsEmpty() ? EStep::Measure : EStep::Picture;
			Since = Now;
		}
		return;
	case EStep::Measure:
		Frames.Add(DeltaSeconds * 1000);
		Gpu.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()));
		Game.Add(FPlatformTime::ToMilliseconds(GGameThreadTime));
		Render.Add(FPlatformTime::ToMilliseconds(GRenderThreadTime));
		if (Way.IsEmpty())
		{
			if (Now - Since > MeasureSeconds) { Step = EStep::Picture; }
			return;
		}
		if (Frames.Last() > 50 && Slow.Num() < 200)
		{
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetNumberField(TEXT("metre"), Along / 100);
			O->SetNumberField(TEXT("frame_ms"), Frames.Last());
			O->SetNumberField(TEXT("game_ms"), Game.Last());
			O->SetNumberField(TEXT("render_ms"), Render.Last());
			O->SetNumberField(TEXT("gpu_ms"), Gpu.Last());
			Slow.Add(MakeShared<FJsonValueObject>(O));
		}
		Along += Speed * 100 * DeltaSeconds;
		{
			const FVector Here = OnTheWay(Along), Ahead = OnTheWay(FMath::Min(Along + 1200, Long)) - Here;
			Look(Here + FVector(0, 0, Up * 100), Ahead.IsNearlyZero(100) ? GetWorld()->GetFirstPlayerController()->GetControlRotation() : Ahead.Rotation());
		}
		if (Along >= Long) { Step = EStep::Picture; }
		return;
	case EStep::Picture:
	{
		const FString Name = Stops[At]->AsObject()->GetStringField(TEXT("name"));
		Picture = FPaths::Combine(Out, Name + TEXT(".png"));
		IFileManager::Get().Delete(*Picture, false, true, true);
		FScreenshotRequest::RequestScreenshot(Picture, false, false);
		TSharedRef<FJsonObject> R = MakeShared<FJsonObject>();
		R->SetStringField(TEXT("name"), Name);
		Measured(*R);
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
