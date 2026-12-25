#include "OrbitBeyond.h"

#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "OrbitLog.h"
#include "OrbitCore/Trees.h"
#include "OrbitMeshes.h"
#include "OrbitSquare.h"
#include "OrbitWorld.h"

namespace
{
constexpr double Radius = 6371000;                               // of the earth, in metres
constexpr double Step = 32;                                      // between two points along the edge of the map
constexpr int32 Fan = 16;                                        // steps round each corner

/** One point of the edge and the way out from there. */
struct FBorderPoint { FVector2D At, Out; };

/** The edge of the map, once round, with a fan at each corner. */
TArray<FBorderPoint> EdgeOf(const FBox2D& Map)
{
	const FVector2D Corners[] = {Map.Min, {Map.Max.X, Map.Min.Y}, Map.Max, {Map.Min.X, Map.Max.Y}};
	const FVector2D Outs[] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
	TArray<FBorderPoint> Edge;
	for (int32 Side = 0; Side < 4; ++Side)
	{
		const FVector2D From = Corners[Side], To = Corners[(Side + 1) % 4], Out = Outs[Side], Next = Outs[(Side + 1) % 4];
		const int32 Steps = FMath::Max(1, FMath::RoundToInt32(FVector2D::Distance(From, To) / Step));
		for (int32 I = 0; I <= Steps; ++I) { Edge.Add({FMath::Lerp(From, To, double(I) / Steps), Out}); }
		for (int32 I = 1; I < Fan; ++I)
		{
			const double Turn = HALF_PI * I / Fan;
			Edge.Add({To, Out * FMath::Cos(Turn) + Next * FMath::Sin(Turn)});
		}
	}
	return Edge;
}

/** The coast south of Mount Lavinia is nearly straight; the same line is in the material (land.py, beyond). */
bool IsSea(const FVector2D& P) { return P.X < -8070 + 0.33 * P.Y; }

/** Metres above the sea of what is seen from afar: the tops of the trees on low hills. */
double HeightAt(const FVector2D& P, double Border, double Out)
{
	if (IsSea(P)) { return 0; }
	const double Hills = 9 + 8 * FMath::PerlinNoise2D(P / 900) + 5 * FMath::PerlinNoise2D(P / 260);
	const double Trees = 9 * FMath::SmoothStep(20.0, 110.0, Out);
	return FMath::Lerp(Border, Hills, FMath::SmoothStep(0.0, 1200.0, Out)) + Trees;
}
}

AOrbitBeyond::AOrbitBeyond()
{
	Land = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Land"));
	RootComponent = Land;
	Land->SetMobility(EComponentMobility::Movable);              // it gets its mesh after the start
	Land->SetCastShadow(false);
	Land->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Land->bAffectDistanceFieldLighting = false;
}

void AOrbitBeyond::BeginPlay()
{
	Super::BeginPlay();
	AOrbitWorld* World = AOrbitWorld::Get(GetWorld());
	if (!World) { return; }
	const FBox2D Map = OrbitMap::Metres(World->Info().Bounds);
	AddWalls(OrbitMap::Open(World->Info().Bounds));
	AddTrees(*World, Map);
	UMaterialInterface* Look = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Land/M_Beyond.M_Beyond"));
	if (!Look)
	{
		UE_LOG(LogOrbit, Error, TEXT("M_Beyond is missing: run Scripts/python.sh land.py materials"));
		return;
	}
	const TArray<FBorderPoint> Edge = EdgeOf(Map);

	// The first ring lies inside the map and under its land, so that no gap shows between the two.
	TArray<double> Rings = {-8, 0, 40, 100, 180};
	while (Rings.Last() < 30000) { Rings.Add(Rings.Last() + FMath::Max(120.0, Rings.Last() * (Rings.Last() < 5000 ? 0.12 : 0.35))); }

	FOrbitSheet Sheet;
	for (const double Out : Rings)
	{
		for (const FBorderPoint& E : Edge)
		{
			const FVector2D P = E.At + E.Out * Out;
			const double Border = World->GroundHeight(E.At.X * 100, E.At.Y * 100) * 0.01;
			const double Height = Out <= 0 ? World->GroundHeight(P.X * 100, P.Y * 100) * 0.01 - 1.5 : HeightAt(P, Border, Out);
			// The earth is round: the sea has to end where the sky begins.
			Sheet.Points.Add(FVector3f(FVector(P, Height - P.SizeSquared() / (2 * Radius)) * 100));
		}
	}
	const int32 Round = Edge.Num();
	for (int32 R = 0; R + 1 < Rings.Num(); ++R)
	{
		for (int32 I = 0; I < Round; ++I)
		{
			const int32 A = R * Round + I, B = R * Round + (I + 1) % Round, C = A + Round, D = B + Round;
			Sheet.Index.Append({A, B, C, B, D, C});
		}
	}
	Mesh = OrbitMeshes::Make(this, Sheet, Look);
	Land->SetStaticMesh(Mesh);
}

void AOrbitBeyond::AddWalls(const FBox2D& Open)
{
	constexpr double Thick = 5, Tall = 300;                      // metres, halves
	const FVector2D Middle = Open.GetCenter(), Half = Open.GetExtent();
	for (const FVector2D Way : {FVector2D(1, 0), FVector2D(-1, 0), FVector2D(0, 1), FVector2D(0, -1)})
	{
		const FVector2D At = Middle + Way * (Half + Thick);
		UBoxComponent* Wall = NewObject<UBoxComponent>(this);
		Wall->SetMobility(EComponentMobility::Movable);
		Wall->SetBoxExtent(FVector(Way.X != 0 ? Thick : Half.X, Way.Y != 0 ? Thick : Half.Y, Tall) * 100);
		Wall->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		// Not one of the still things: those hide what is behind them, and the traffic would put cars there in plain view.
		Wall->SetCollisionObjectType(ECC_WorldDynamic);
		// It stops bodies only: not the camera, not a look, and not the look of the rain for roofs.
		for (const ECollisionChannel Free : {ECC_Camera, ECC_Visibility, ECC_WorldStatic}) { Wall->SetCollisionResponseToChannel(Free, ECR_Ignore); }
		Wall->SetupAttachment(RootComponent);
		Wall->SetRelativeLocation(FVector(At, 0) * 100);
		Wall->RegisterComponent();
	}
}

void AOrbitBeyond::AddTrees(AOrbitWorld& World, const FBox2D& Map)
{
	using T = orbit::TreePart;
	// Big round crowns that close the view, with palms that stand out above them. Nobody comes near, so the light versions will do.
	const T Kinds[] = {T::RainTree, T::Mango, T::WildTall, T::Jak, T::Mahogany, T::CoconutTall, T::CoconutStraight, T::Bamboo};
	const float Shares[] = {0.16f, 0.17f, 0.15f, 0.14f, 0.08f, 0.10f, 0.10f, 0.10f};
	const double Rows[] = {4, 11, 20, 32, 48};                   // metres outside the edge
	TArray<FOrbitBatch> Batches;
	Batches.SetNum(UE_ARRAY_COUNT(Kinds));
	FRandomStream Rng(7);
	for (const double Row : Rows)
	{
		const double Apart = Row < 15 ? 7 : 10;
		for (const FBorderPoint& E : EdgeOf(Map))
		{
			// The edge has a point every 32 m, so several trees for each, and many points at each corner, so one.
			const FVector2D Side(-E.Out.Y, E.Out.X);
			const bool bCorner = FMath::Min(FMath::Abs(E.Out.X), FMath::Abs(E.Out.Y)) > 0.01;
			for (double Along = 0; Along < (bCorner ? 1 : Step); Along += Apart)
			{
				const double Out = Row + Rng.FRandRange(-3.0f, 3.0f);
				const FVector2D P = E.At + Side * (Along + Rng.FRandRange(-2.5f, 2.5f)) + E.Out * Out;
				float Dice = Rng.FRand();
				int32 Kind = 0;
				while (Kind + 1 < UE_ARRAY_COUNT(Kinds) && Dice >= Shares[Kind]) { Dice -= Shares[Kind++]; }
				const double Border = World.GroundHeight(P.X * 100, P.Y * 100) * 0.01, Wide = Rng.FRandRange(0.9f, 1.3f);
				Batches[Kind].Places.Add(FTransform(FRotator(0, Rng.FRandRange(0, 360), 0), FVector(P, HeightAt(P, Border, FMath::Max(Out, 0.0)) - 0.8) * 100, FVector(Wide, Wide, Rng.FRandRange(0.85f, 1.25f))));
				const float Light = Rng.FRandRange(0.75f, 1.05f);
				Batches[Kind].Data.Append({Light, Light, Light * 0.95f, Rng.FRandRange(0, 0.4f), Rng.FRand(), 0});
			}
		}
	}
	for (int32 N = 0; N < Batches.Num(); ++N)
	{
		UStaticMesh* Tree = World.MeshOf(orbit::PartSet::Trees, uint16(orbit::lightOf(Kinds[N])));
		if (!Tree || Batches[N].Places.IsEmpty()) { continue; }
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
		C->SetMobility(EComponentMobility::Movable);
		C->SetStaticMesh(Tree);
		C->SetNumCustomDataFloats(OrbitSquare::DataFloats);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetCanEverAffectNavigation(false);
		C->SetWorldPositionOffsetDisableDistance(1);
		C->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;
		C->bAffectDistanceFieldLighting = false;
		C->SetCullDistances(0, 200000);
		C->SetupAttachment(RootComponent);
		C->PreAllocateInstancesMemory(Batches[N].Places.Num());
		C->AddInstances(Batches[N].Places, false, false, false);
		C->SetCustomData(0, Batches[N].Places.Num() - 1, Batches[N].Data, false);
		C->RegisterComponent();
	}
}
