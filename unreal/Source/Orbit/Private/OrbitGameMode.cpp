#include "OrbitGameMode.h"

#include "Engine/World.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "OrbitBeyond.h"
#include "OrbitGrass.h"
#include "OrbitRain.h"
#include "OrbitLamps.h"
#include "OrbitPlayer.h"
#include "OrbitSky.h"
#include "OrbitTour.h"
#include "OrbitTraffic.h"
#include "OrbitWorld.h"

AOrbitGameMode::AOrbitGameMode()
{
	// A tour needs only a camera that stays where it is put.
	const bool bTour = FCString::Strifind(FCommandLine::Get(), TEXT("-tour=")) != nullptr;
	DefaultPawnClass = bTour ? ADefaultPawn::StaticClass() : AOrbitPlayer::StaticClass();
}

void AOrbitGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	FActorSpawnParameters How;
	How.ObjectFlags |= RF_Transient;
	GetWorld()->SpawnActor<AOrbitWorld>(How);
	GetWorld()->SpawnActor<AOrbitBeyond>(How);
	GetWorld()->SpawnActor<AOrbitSky>(How);
	GetWorld()->SpawnActor<AOrbitLamps>(How);
	GetWorld()->SpawnActor<AOrbitGrass>(How);
	GetWorld()->SpawnActor<AOrbitRain>(How);
	GetWorld()->SpawnActor<AOrbitTraffic>(How);
	FString Tour;
	if (FParse::Value(FCommandLine::Get(), TEXT("-tour="), Tour)) { GetWorld()->SpawnActor<AOrbitTour>(How)->File = Tour; }
}

void AOrbitGameMode::StartPlay()
{
	Super::StartPlay();
	if (AOrbitWorld* World = AOrbitWorld::Get(GetWorld()))
	{
		const TArray<FOrbitPlace>& Places = World->Info().Landmarks;
		World->LoadNow(Places.IsEmpty() ? FVector::ZeroVector : Places[0].At);
	}
}

void AOrbitGameMode::RestartPlayer(AController* NewPlayer)
{
	// The first place in the list is the clock tower. StartPlay may not have run yet, so the list can still be empty: then the origin.
	const AOrbitWorld* World = AOrbitWorld::Get(GetWorld());
	FOrbitWorldInfo Own;
	if (World && World->Info().Landmarks.IsEmpty()) { Own.Load(); }
	const TArray<FOrbitPlace>& Places = World && !World->Info().Landmarks.IsEmpty() ? World->Info().Landmarks : Own.Landmarks;
	const FTransform At = Places.IsEmpty() ? FTransform(FVector(0, 0, 5000)) : FTransform(FRotator(0, Places[0].Yaw, 0), Places[0].At + FVector(0, 0, 200));
	RestartPlayerAtTransform(NewPlayer, At);
}
