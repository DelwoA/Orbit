#include "OrbitGrass.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "OrbitCore/Trees.h"
#include "OrbitParts.h"
#include "OrbitWorld.h"

static TAutoConsoleVariable<float> CVarGrassMetres(TEXT("orbit.GrassMetres"), 70, TEXT("How far grass is drawn; 0 switches it off"), ECVF_Scalability);

namespace
{
constexpr double TileCm = orbit::GrassTile * 100;
constexpr int32 MostTasks = 2;                                  // tiles grown at the same time
constexpr float CloseShare = 0.45f;                             // most tufts are drawn only up to this part of the distance
constexpr int32 OneInFar = 3;                                   // the others, which are drawn all the way

double Away(FIntPoint Tile, const FVector& From)
{
	const FVector2D Low(Tile.X * TileCm, Tile.Y * TileCm);
	return FVector2D(FMath::Max3(Low.X - From.X, 0.0, From.X - Low.X - TileCm), FMath::Max3(Low.Y - From.Y, 0.0, From.Y - Low.Y - TileCm)).Size();
}
}

AOrbitGrass::AOrbitGrass()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Static);
}

void AOrbitGrass::EndPlay(const EEndPlayReason::Type Reason)
{
	for (TPair<FIntPoint, FTile>& T : Tiles) { T.Value.Task.Wait(); }
	Tiles.Empty();
	Super::EndPlay(Reason);
}

void AOrbitGrass::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AOrbitWorld* World = AOrbitWorld::Get(GetWorld());
	const APlayerController* P = GetWorld()->GetFirstPlayerController();
	if (!World || !P || !P->PlayerCameraManager) { return; }
	const FVector Eye = P->PlayerCameraManager->GetCameraLocation();
	const float Reach = CVarGrassMetres.GetValueOnGameThread() * 100;

	int32 Growing = 0;
	for (auto It = Tiles.CreateIterator(); It; ++It)
	{
		FTile& T = It.Value();
		const bool bReady = T.Task.IsCompleted();
		// A little further than where they come, so that a step back and forth changes nothing. A new setting begins again.
		if (bReady && (Away(It.Key(), Eye) > Reach + TileCm / 2 || Reach != ShownReach))
		{
			for (const TWeakObjectPtr<UInstancedStaticMeshComponent>& C : T.Shown) { if (C.IsValid()) { C->DestroyComponent(); } }
			It.RemoveCurrent();
			continue;
		}
		Growing += !bReady;
	}
	ShownReach = Reach;
	if (Reach <= 0) { return; }

	for (TPair<FIntPoint, FTile>& T : Tiles)
	{
		if (!T.Value.bShown && T.Value.Task.IsCompleted())
		{
			Show(T.Key, T.Value, *World, Reach);
			break;                                              // one in each frame
		}
	}

	TArray<FIntPoint> Wanted;
	const FIntPoint Middle(FMath::FloorToInt32(Eye.X / TileCm), FMath::FloorToInt32(Eye.Y / TileCm));
	const int32 Rings = FMath::CeilToInt32(Reach / TileCm);
	for (int32 Y = -Rings; Y <= Rings; ++Y)
	{
		for (int32 X = -Rings; X <= Rings; ++X)
		{
			const FIntPoint At = Middle + FIntPoint(X, Y);
			if (Away(At, Eye) < Reach && !Tiles.Contains(At)) { Wanted.Add(At); }
		}
	}
	Wanted.Sort([&Eye](const FIntPoint& A, const FIntPoint& B) { return Away(A, Eye) < Away(B, Eye); });
	for (const FIntPoint& At : Wanted)
	{
		if (Growing >= MostTasks) { return; }
		const FIntPoint Square(FMath::FloorToInt32(double(At.X) / orbit::GrassTiles), FMath::FloorToInt32(double(At.Y) / orbit::GrassTiles));
		const TSharedPtr<const FOrbitSquareData, ESPMode::ThreadSafe> Data = World->SquareData(Square);
		if (!Data || !Data->bOk) { continue; }                  // its square comes first
		++Growing;
		Tiles.Add(At).Task = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Data, Square, In = At - Square * orbit::GrassTiles]
		{
			TRACE_CPUPROFILER_EVENT_SCOPE(OrbitGrassGrow);
			std::vector<orbit::GrassTuft> Tufts;
			orbit::growGrass(Data->Arrays, Square.X, Square.Y, In.X, In.Y, Tufts);
			TSharedRef<FMade, ESPMode::ThreadSafe> Made = MakeShared<FMade, ESPMode::ThreadSafe>();
			for (size_t N = 0; N < Tufts.size(); ++N)
			{
				const orbit::GrassTuft& T = Tufts[N];
				// Any first part of the tufts is spread evenly.
				FOrbitBatch& B = Made->FindOrAdd({T.part, N * OneInFar >= Tufts.size()});
				B.Places.Emplace(OrbitParts::Turn(T.yaw, 0), OrbitMap::ToUnreal(T.at), FVector(T.size));
				const orbit::Color C = T.colour();
				B.Data.Append({C.r, C.g, C.b, 0.2f, float(N % 61) / 61, 0.0f});
			}
			return Made;
		}, UE::Tasks::ETaskPriority::BackgroundNormal);
	}
}

void AOrbitGrass::Show(FIntPoint At, FTile& Tile, AOrbitWorld& World, float Reach)
{
	Tile.bShown = true;
	const FIntPoint Square(FMath::FloorToInt32(double(At.X) / orbit::GrassTiles), FMath::FloorToInt32(double(At.Y) / orbit::GrassTiles));
	for (const TPair<FKey, FOrbitBatch>& M : *Tile.Task.GetResult())
	{
		UStaticMesh* Mesh = World.MeshOf(orbit::PartSet::Trees, M.Key.Part);
		if (!Mesh) { continue; }
		const float Limit = M.Key.bClose ? Reach * CloseShare : Reach;
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
		C->SetMobility(EComponentMobility::Static);
		C->SetStaticMesh(Mesh);
		C->SetNumCustomDataFloats(OrbitSquare::DataFloats);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetCanEverAffectNavigation(false);
		C->SetCullDistances(int32(Limit * 0.8f), int32(Limit));
		C->SetWorldPositionOffsetDisableDistance(3000);
		C->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;
		C->SetCastShadow(M.Key.bClose);                         // far away the ground is as dark as its shadows would be
		C->bAffectDistanceFieldLighting = false;
		C->SetupAttachment(RootComponent);
		C->SetRelativeLocation(FVector(Square.X * OrbitMap::SquareCm, Square.Y * OrbitMap::SquareCm, 0));
		C->PreAllocateInstancesMemory(M.Value.Places.Num());
		C->AddInstances(M.Value.Places, false, false, false);
		C->SetCustomData(0, M.Value.Places.Num() - 1, M.Value.Data, false);
		C->RegisterComponent();
		Tile.Shown.Add(C);
	}
}
