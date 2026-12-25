#include "OrbitRain.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "OrbitLog.h"
#include "OrbitMeshes.h"
#include "OrbitSky.h"

static TAutoConsoleVariable<int32> CVarRainLooks(TEXT("orbit.RainLooks"), 48, TEXT("Cells round the camera in which is looked for a roof, for each frame with rain"), ECVF_Scalability);

namespace
{
constexpr int32 Streaks = 6000, Splashes = 3000;
constexpr float Cell = 60;                                       // centimetres, as RoofCell in Rain.ush
constexpr int32 Cells = 32;                                      // on each side: a little more than the box of the rain
constexpr float Unknown = -1e7f;
constexpr double Above = 6000;                                   // where the look starts: higher than any house

int32 Wrapped(int32 V) { return ((V % Cells) + Cells) % Cells; }
}

AOrbitRain::AOrbitRain()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	Drops = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Drops"));
	RootComponent = Drops;
	Drops->SetMobility(EComponentMobility::Movable);
	Drops->SetCastShadow(false);
	Drops->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Drops->bAffectDistanceFieldLighting = false;
	Drops->bAffectDynamicIndirectLighting = false;
	Drops->SetVisibility(false);
}

void AOrbitRain::BeginPlay()
{
	Super::BeginPlay();
	UMaterialInterface* Look = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Land/M_Rain.M_Rain"));
	if (!Look)
	{
		UE_LOG(LogOrbit, Error, TEXT("M_Rain is missing: run Scripts/python.sh land.py materials"));
		SetActorTickEnabled(false);
		return;
	}
	Heights.Init(Unknown, Cells * Cells);
	Known.Init(FIntPoint(MAX_int32, MAX_int32), Cells * Cells);
	Roofs = UTexture2D::CreateTransient(Cells, Cells, PF_R32_FLOAT, TEXT("Roofs"),
		TConstArrayView64<uint8>(reinterpret_cast<const uint8*>(Heights.GetData()), Heights.Num() * int64(sizeof(float))));
	Roofs->SRGB = false;
	Roofs->Filter = TF_Nearest;
	Roofs->UpdateResource();
	MakeDrops(Look);
	UMaterialInstanceDynamic* Own = UMaterialInstanceDynamic::Create(Look, this);
	Own->SetTextureParameterValue(TEXT("Roofs"), Roofs);
	Drops->SetStaticMesh(Mesh);
	Drops->SetMaterial(0, Own);
}

/** Every card has all its corners at the same point; UV 0 is the corner, UV 1 and 2 are random numbers, UV 3 is the kind. */
void AOrbitRain::MakeDrops(UMaterialInterface* Look)
{
	FOrbitSheet Sheet;
	Sheet.MoreUv.SetNum(3);
	FRandomStream Random(5);
	for (int32 N = 0; N < Streaks + Splashes; ++N)
	{
		const FVector2f Place(Random.FRand(), Random.FRand()), Luck(Random.FRand(), Random.FRand()), Kind(N < Streaks ? 0.0f : 1.0f, 0);
		const int32 First = Sheet.Points.Num();
		for (int32 K = 0; K < 4; ++K)
		{
			const FVector2f At(float(K & 1), float(K >> 1));
			// Not quite one point: the builder throws triangles without a surface away.
			Sheet.Points.Add(FVector3f(At.X, At.Y, 0));
			Sheet.Uv.Add(At);
			Sheet.MoreUv[0].Add(Place);
			Sheet.MoreUv[1].Add(Luck);
			Sheet.MoreUv[2].Add(Kind);
		}
		Sheet.Index.Append({First, First + 2, First + 1, First + 1, First + 2, First + 3});
	}
	Mesh = OrbitMeshes::Make(this, Sheet, Look);
	// The shader moves the cards all round the camera.
	Mesh->SetPositiveBoundsExtension(FVector(900, 900, 600));
	Mesh->SetNegativeBoundsExtension(FVector(900, 900, 600));
	Mesh->CalculateExtendedBounds();
}

void AOrbitRain::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const AOrbitSky* Sky = AOrbitSky::Get(GetWorld());
	const APlayerController* P = GetWorld()->GetFirstPlayerController();
	const bool bRains = Sky && Sky->RainNow() > 0.01f && P && P->PlayerCameraManager;
	Drops->SetVisibility(bRains);
	if (!bRains) { return; }
	const FVector Eye = P->PlayerCameraManager->GetCameraLocation();
	SetActorLocation(Eye);
	LookUp(Eye);
}

/** Looks down from the sky on some cells: first those that are new, then the others again, because shops and houses load while you walk. */
void AOrbitRain::LookUp(const FVector& Eye)
{
	const FIntPoint Middle(FMath::FloorToInt32(Eye.X / Cell), FMath::FloorToInt32(Eye.Y / Cell));
	const FIntPoint First = Middle - FIntPoint(Cells / 2, Cells / 2);
	const auto WorldCell = [&First](int32 Slot)
	{
		const int32 X = Slot % Cells, Y = Slot / Cells;
		return First + FIntPoint(Wrapped(X - First.X), Wrapped(Y - First.Y));
	};
	int32 Left = FMath::Clamp(CVarRainLooks.GetValueOnGameThread(), 1, Cells * Cells);
	bool bChanged = false;
	const auto Look = [&](int32 Slot)
	{
		const FIntPoint At = WorldCell(Slot);
		const FVector2D Place((At.X + 0.5) * Cell, (At.Y + 0.5) * Cell);
		FHitResult Hit;
		const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, FVector(Place, Eye.Z + Above), FVector(Place, Eye.Z - Above), ECC_WorldStatic);
		const float Height = bHit ? float(Hit.Location.Z) : Unknown;
		bChanged = bChanged || Heights[Slot] != Height;
		Heights[Slot] = Height;
		Known[Slot] = At;
		--Left;
	};
	for (int32 Slot = 0; Slot < Cells * Cells; ++Slot)
	{
		if (Known[Slot] == WorldCell(Slot)) { continue; }
		if (Left > 0) { Look(Slot); }
		else if (Heights[Slot] != Unknown) { Heights[Slot] = Unknown; bChanged = true; }     // the height of a cell that is left behind
	}
	while (Left > 0)
	{
		Look(Next);
		Next = (Next + 1) % (Cells * Cells);
	}
	if (!bChanged) { return; }
	const uint32 Size = Heights.Num() * sizeof(float);
	uint8* Copy = static_cast<uint8*>(FMemory::Malloc(Size));
	FMemory::Memcpy(Copy, Heights.GetData(), Size);
	Roofs->UpdateTextureRegions(0, 1, new FUpdateTextureRegion2D(0, 0, 0, 0, Cells, Cells), Cells * sizeof(float), sizeof(float), Copy,
		[](uint8* Data, const FUpdateTextureRegion2D* Regions) { FMemory::Free(Data); delete Regions; });
}
