#include "OrbitBeyond.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "OrbitLog.h"
#include "OrbitMeshes.h"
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
	const AOrbitWorld* World = AOrbitWorld::Get(GetWorld());
	if (!World) { return; }
	const OrbitMap::FBounds Squares = World->Info().Bounds;
	const FBox2D Map(FVector2D(Squares.Min) * 256.0, FVector2D(Squares.Max) * 256.0);
	AddWalls(Map);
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

void AOrbitBeyond::AddWalls(const FBox2D& Map)
{
	constexpr double Inside = 3, Thick = 5, Tall = 300;          // metres; thick and tall are halves
	const FVector2D Middle = Map.GetCenter(), Half = Map.GetExtent();
	for (const FVector2D Way : {FVector2D(1, 0), FVector2D(-1, 0), FVector2D(0, 1), FVector2D(0, -1)})
	{
		const FVector2D At = Middle + Way * (Half - Inside + Thick);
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
