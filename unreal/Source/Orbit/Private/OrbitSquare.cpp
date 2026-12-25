#include "OrbitSquare.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "OrbitLog.h"
#include "OrbitCore/Street.h"
#include "OrbitCore/Trees.h"
#include "OrbitMap.h"
#include "OrbitParts.h"
#include "OrbitSigns.h"
#include "OrbitSolids.h"
#include "OrbitWorld.h"
#include "TextureResource.h"

#include <numeric>

using namespace OrbitSquare;

namespace
{
/** Three bytes for each pixel become four in the order of PF_B8G8R8A8: the first number ends up in red. */
void Widen(std::span<const uint8_t> From, int32 Pixels, uint8* To)
{
	for (int32 I = 0; I < Pixels; ++I)
	{
		To[I * 4 + 2] = From[I * 3];
		To[I * 4 + 1] = From[I * 3 + 1];
		To[I * 4] = From[I * 3 + 2];
		To[I * 4 + 3] = 255;
	}
}

/** The control map with its smaller copies behind it. The surface (green) is a kind, not an amount, so it is picked and not averaged. */
void BuildControl(std::span<const uint8_t> From, TArray64<uint8>& Out)
{
	int64 Total = 0;
	for (int32 M = 0; M < ControlMips; ++M) { Total += FMath::Square(int64(ControlSize >> M)) * 4; }
	Out.SetNumUninitialized(Total);
	Widen(From, ControlSize * ControlSize, Out.GetData());
	const uint8* Big = Out.GetData();
	for (int32 M = 1; M < ControlMips; ++M)
	{
		const int32 Side = ControlSize >> M, Wide = Side * 2;
		uint8* Small = const_cast<uint8*>(Big) + int64(Wide) * Wide * 4;
		for (int32 Y = 0; Y < Side; ++Y)
		{
			for (int32 X = 0; X < Side; ++X)
			{
				const uint8* A = Big + (int64(Y) * 2 * Wide + X * 2) * 4;
				const uint8* B = A + Wide * 4;
				uint8* To = Small + (int64(Y) * Side + X) * 4;
				for (int32 C = 0; C < 4; ++C) { To[C] = uint8((A[C] + A[C + 4] + B[C] + B[C + 4] + 2) / 4); }
				To[1] = FMath::Max(FMath::Max(A[1], A[5]), FMath::Max(B[1], B[5]));
			}
		}
		Big = Small;
	}
}

UTexture2D* MakeTexture(const TArray64<uint8>& Pixels, int32 Size, int32 Mips, TextureFilter Filter)
{
	UTexture2D* T = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8);
	T->SRGB = false;
	T->Filter = Filter;
	T->AddressX = T->AddressY = TA_Clamp;
	T->NeverStream = true;
	const uint8* From = Pixels.GetData();
	for (int32 M = 0; M < Mips; ++M)
	{
		const int32 Side = Size >> M;
		const int64 Bytes = int64(Side) * Side * 4;
		if (M > 0)
		{
			FTexture2DMipMap* Mip = new FTexture2DMipMap(Side, Side, 1);
			T->GetPlatformData()->Mips.Add(Mip);
		}
		FByteBulkData& Bulk = T->GetPlatformData()->Mips[M].BulkData;
		Bulk.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Bulk.Realloc(Bytes), From, Bytes);
		Bulk.Unlock();
		From += Bytes;
	}
	T->UpdateResource();
	return T;
}

/** Water lies flat on every square of 4 m that has a level. A level belongs to a corner: the highest one of the four counts. */
void BuildWater(std::span<const float> Level, FOrbitSheet& Out)
{
	constexpr int32 Side = orbit::HeightField::Side;
	if (Level.size() != size_t(Side * Side)) { return; }
	for (int32 Z = 0; Z < Side - 1; ++Z)
	{
		for (int32 X = 0; X < Side - 1; ++X)
		{
			const int32 At = Z * Side + X;
			const float H = FMath::Max(FMath::Max(Level[At], Level[At + 1]), FMath::Max(Level[At + Side], Level[At + Side + 1]));
			if (H < -900) { continue; }
			const int32 First = Out.Points.Num();
			for (const FIntPoint C : {FIntPoint(0, 0), FIntPoint(1, 0), FIntPoint(0, 1), FIntPoint(1, 1)})
			{
				Out.Points.Emplace((X + C.X) * 400.0f, (Z + C.Y) * 400.0f, H * 100.0f);
				Out.Uv.Emplace((X + C.X) * 4.0f, (Z + C.Y) * 4.0f);
			}
			Out.Index.Append({First, First + 2, First + 1, First + 1, First + 2, First + 3});
		}
	}
}

/** Road markings. The colour carries how worn they are and what they are: 0 a line, 0.5 a zebra crossing, 1 a stop line. */
void BuildPaint(const orbit::StreetPlaced& From, FOrbitSheet& Out)
{
	for (const orbit::PaintVertex& V : From.paint)
	{
		Out.Points.Emplace(OrbitMap::ToUnreal(V.at));
		Out.Uv.Emplace(V.across, V.along);
		Out.Colour.Emplace(V.wear, int32(V.kind) * 0.5f, 0, 1);
	}
	for (size_t N = 0; N + 2 < From.paintIndex.size(); N += 3)
	{
		const int32 A = From.paintIndex[N], B = From.paintIndex[N + 1], C = From.paintIndex[N + 2];
		if (!Out.Points.IsValidIndex(A) || !Out.Points.IsValidIndex(B) || !Out.Points.IsValidIndex(C)) { continue; }
		const FVector3f Up = FVector3f::CrossProduct(Out.Points[C] - Out.Points[A], Out.Points[B] - Out.Points[A]);
		Out.Index.Append(Up.Z > 0 ? TArray<int32>{A, B, C} : TArray<int32>{A, C, B});
	}
}

/** What stands in the shops one can walk into. */
void AddGoods(FOrbitSquareData& Out)
{
	const TConstArrayView<FOrbitSigns::FShop> Shops = FOrbitSigns::Get().ShopsOf(Out.At);
	orbit::Placed Goods;
	for (const orbit::BuildingInfo::Room& Room : Out.Buildings.rooms)
	{
		const orbit::ShopKind Kind = Shops.IsValidIndex(Room.sign) ? Shops[Room.sign].Room : orbit::ShopKind::Grocery;
		// The place decides what is on the shelves, so a new shop next door changes nothing here.
		const uint32 Seed = HashCombineFast(GetTypeHash(Out.At), GetTypeHash(FIntPoint(FMath::RoundToInt32(Room.at.x * 10), FMath::RoundToInt32(Room.at.z * 10))));
		orbit::furnish(Room, Kind, Seed, orbit::insideGround(Out.Buildings, Room), Goods, Out.Inside);
	}
	OrbitParts::Add(Out, Goods);
}

/** Houses, shops, schools and temples with everything on them. Returns their parts. */
orbit::Placed AddBuildings(FOrbitSquareData& Out, const orbit::HeightFn& Ground)
{
	const std::span<const float> Rows = Out.Arrays.floats("bld"), Rects = Out.Arrays.floats("rects");
	const FOrbitSigns& Signs = FOrbitSigns::Get();
	// The builder gets the place of each sign in the square instead of its old number.
	std::vector<int32_t> Numbers(size_t(Signs.ShopsOf(Out.At).Num()));
	std::iota(Numbers.begin(), Numbers.end(), 0);
	const orbit::Vec3 Corner{Out.At.X * orbit::ChunkSize, 0, Out.At.Y * orbit::ChunkSize};
	orbit::Placed Made;
	for (size_t N = 0; N + orbit::Building::Columns <= Rows.size(); N += orbit::Building::Columns)
	{
		orbit::build(orbit::Building::read(Rows.subspan(N, orbit::Building::Columns)), Rects, Numbers, Corner, Ground,
			Out.bNear ? orbit::BuildingDetail::Full : orbit::BuildingDetail::Far, Made, Out.Buildings);
	}
	OrbitParts::Add(Out, Made);
	if (Out.bNear)
	{
		Signs.AddShops(Out, Out.Buildings);
		AddGoods(Out);
	}
	return Made;
}

/** Trees and plants. They keep out of doors, walls and everything that stands in the street. */
void AddPlants(FOrbitSquareData& Out, orbit::Placed&& Houses, const orbit::StreetPlaced& Beside)
{
	orbit::TreesInput In{Out.Arrays, Out.At.X, Out.At.Y};
	if (!Out.bNear)
	{
		OrbitParts::Add(Out, orbit::buildTreesFar(In));
		return;
	}
	Houses.parts.insert(Houses.parts.end(), Beside.parts.begin(), Beside.parts.end());
	In.hedges = Beside.hedges;
	In.doors = Out.Buildings.doors;
	In.solids = Out.Solids;                                 // of the houses and the street
	In.parts = Houses.parts;
	const orbit::Placed Plants = orbit::buildTrees(In);     // before Add, which makes Solids longer
	OrbitParts::Add(Out, Plants);
}

/** The road network, read once and then only looked at, so every worker may use it. */
const orbit::StreetRoads& Roads()
{
	static const orbit::StreetRoads All = []
	{
		orbit::StreetRoads R;
		orbit::Arrays Graph;
		if (!OrbitMap::Read(TEXT("graph.bin"), Graph) || !R.read(Graph)) { UE_LOG(LogOrbit, Error, TEXT("The road network cannot be read")); }
		return R;
	}();
	return All;
}

/** Wires hang in pieces: more where they sag more. */
void AddWires(const std::vector<orbit::Curve>& Curves, FOrbitSquareData& Out)
{
	if (Curves.empty()) { return; }
	FOrbitBatch& Batch = Out.Batches.FindOrAdd({orbit::PartSet::Street, orbit::Range::Middle, OrbitParts::Line});
	for (const orbit::Curve& C : Curves)
	{
		const int32 Pieces = FMath::Clamp(FMath::CeilToInt32(FMath::Sqrt(FMath::Max(C.sag, 0.0f)) * 8), 1, 12);
		const FLinearColor Tint = C.kind == orbit::Curve::Kind::Bare ? FLinearColor(0.32f, 0.33f, 0.34f) : C.kind == orbit::Curve::Kind::Stay ? FLinearColor(0.22f, 0.21f, 0.20f) : FLinearColor(0.012f, 0.012f, 0.012f);
		FVector From = OrbitMap::ToUnreal(C.from);
		for (int32 N = 1; N <= Pieces; ++N)
		{
			const FVector To = OrbitMap::ToUnreal(C.at(float(N) / Pieces));
			const FVector Along = To - From;
			Batch.Places.Emplace(FRotationMatrix::MakeFromX(Along).ToQuat(), From, FVector(Along.Size() / 100, C.radius, C.radius));
			Batch.Data.Append({Tint.R, Tint.G, Tint.B, 0.5f, 0.5f, 0.0f});
			From = To;
		}
	}
}
}

TSharedRef<FOrbitSquareData, ESPMode::ThreadSafe> FOrbitSquareData::Make(FIntPoint At, bool bNear)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(OrbitSquareMake);
	const double Start = FPlatformTime::Seconds();
	TSharedRef<FOrbitSquareData, ESPMode::ThreadSafe> Out = MakeShared<FOrbitSquareData, ESPMode::ThreadSafe>();
	Out->At = At;
	Out->bNear = bNear;
	if (!OrbitMap::Read(OrbitMap::SquareFile(At), Out->Arrays)) { return Out; }
	const orbit::Arrays& A = Out->Arrays;
	const std::span<const uint8_t> Control = A.bytes("ctrl"), Ground = A.bytes("soil");
	if (Control.size() != size_t(ControlSize * ControlSize * 3) || Ground.size() != size_t(SoilSize * SoilSize * 3) || A.floats("height").size() != 65 * 65)
	{
		UE_LOG(LogOrbit, Error, TEXT("Square %d %d has no ground"), At.X, At.Y);
		return Out;
	}
	const orbit::HeightField Height{A.floats("height")};
	if (bNear)
	{
		BuildControl(Control, Out->Control);
		Out->Soil.SetNumUninitialized(SoilSize * SoilSize * 4);
		Widen(Ground, SoilSize * SoilSize, Out->Soil.GetData());
	}
	BuildWater(A.floats("water"), Out->Water);

	const orbit::HeightFn Land = [&Height](float X, float Z) { return Height.at(FMath::Clamp(X, 0.0f, 255.99f), FMath::Clamp(Z, 0.0f, 255.99f)); };
	orbit::Placed Houses = AddBuildings(*Out, Land);
	const orbit::StreetInput Street{A, Roads(), At.X, At.Y, Control};
	orbit::StreetPlaced Beside = bNear ? orbit::buildStreet(Street) : orbit::buildStreetFar(Street);
	for (const orbit::Signal& S : Beside.signals)
	{
		// The material switches the lenses by itself, see Kind 5 in Shaders/Surface.ush.
		if (S.part >= 0 && size_t(S.part) < Beside.parts.size()) { Beside.parts[size_t(S.part)].extra = 1000.0f * int32(S.lens) + 100.0f * S.turn + FMath::Fmod(S.ahead, 60.0f); }
	}
	OrbitParts::Add(*Out, Beside);
	AddPlants(*Out, MoveTemp(Houses), Beside);
	AddWires(Beside.curves, *Out);
	BuildPaint(Beside, Out->Paint);
	if (bNear) { FOrbitSigns::Get().AddStreet(*Out, Land); }
	Out->Lights = Beside.lights;
	Out->Dials = Beside.dials;
	for (const orbit::Solid& S : Out->Solids)
	{
		const int32 X = FMath::Clamp(int32(S.at.x / 64), 0, PiecesAcross - 1), Z = FMath::Clamp(int32(S.at.z / 64), 0, PiecesAcross - 1);
		Out->Pieces[Z * PiecesAcross + X].Add(S);
	}
	Out->bOk = true;
	Out->Seconds = FPlatformTime::Seconds() - Start;
	return Out;
}

AOrbitSquare::AOrbitSquare()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Static);
}

void AOrbitSquare::Take(TSharedRef<FOrbitSquareData, ESPMode::ThreadSafe> NewData, AOrbitWorld& World)
{
	Data = NewData;
	Owner_ = &World;
	Step = 0;
	NewData->Batches.GetKeys(Waiting);
	ShowDials();
}

bool AOrbitSquare::Advance(double UntilSeconds)
{
	AOrbitWorld* World = Owner_.Get();
	if (!Data || !World) { return true; }
	while (true)
	{
		if (Step == 0 && !Data->Control.IsEmpty())
		{
			ControlTexture = MakeTexture(Data->Control, ControlSize, ControlMips, TF_Trilinear);
			SoilTexture = MakeTexture(Data->Soil, SoilSize, 1, TF_Bilinear);
			Data->Control.Empty();
			Data->Soil.Empty();
		}
		else if (Step == 1) { ShowSheet(Data->Water, World->WaterMaterial, TEXT("Water")); Data->Water = {}; }
		else if (Step == 2) { ShowSheet(Data->Paint, World->PaintMaterial, TEXT("Paint")); Data->Paint = {}; }
		else if (Step > 2 && Step < 3 + PiecesAcross * PiecesAcross) { ShowSolids(Step - 3); }
		else if (Step > 2)
		{
			if (Waiting.IsEmpty()) { return true; }
			const FOrbitPartKey Key = Waiting.Pop(EAllowShrinking::No);
			ShowBatch(Key, Data->Batches.FindChecked(Key));
			Data->Batches.Remove(Key);
		}
		++Step;
		if (FPlatformTime::Seconds() > UntilSeconds) { return Step >= 3 + PiecesAcross * PiecesAcross && Waiting.IsEmpty(); }
	}
}

void AOrbitSquare::ShowSheet(const FOrbitSheet& Sheet, UMaterialInterface* Material, const TCHAR* Name)
{
	if (Sheet.IsEmpty()) { return; }
	UStaticMesh* Mesh = OrbitMeshes::Make(this, Sheet, Material);
	Meshes.Add(Mesh);

	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, Name);
	C->SetMobility(EComponentMobility::Static);
	C->SetStaticMesh(Mesh);
	C->SetCastShadow(false);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->bAffectDistanceFieldLighting = false;
	C->SetupAttachment(RootComponent);
	C->RegisterComponent();
}

UInstancedStaticMeshComponent* AOrbitSquare::AddModel(UStaticMesh* Mesh, const FOrbitBatch& Batch, float Limit, TFunctionRef<void(UInstancedStaticMeshComponent&)> Setup)
{
	UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
	C->SetMobility(EComponentMobility::Static);
	C->SetStaticMesh(Mesh);
	C->SetNumCustomDataFloats(DataFloats);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetGenerateOverlapEvents(false);
	C->SetCanEverAffectNavigation(false);
	if (Limit > 0) { C->SetCullDistances(int32(Limit * 0.9f), int32(Limit)); }
	Setup(*C);
	C->SetupAttachment(RootComponent);
	C->PreAllocateInstancesMemory(Batch.Places.Num());
	C->AddInstances(Batch.Places, false, false, false);
	C->SetCustomData(0, Batch.Places.Num() - 1, Batch.Data, false);
	C->RegisterComponent();
	return C;
}

/**
 * How much sharper the page of some boards has to be than Unreal thinks. It takes a board for the whole page; with most of the page on other
 * boards it would load a picture too small to read.
 */
static float PageSharpness(const FOrbitBatch& Batch)
{
	double Least = 1, Sizes = 0, Squares = 0;                    // page widths for each metre of a board, and Unreal's mean size of them
	for (int32 I = 0; I < Batch.Places.Num(); ++I)
	{
		const FVector Size = Batch.Places[I].GetScale3D();
		const float* Rect = &Batch.Data[I * DataFloats];         // left, top, right and bottom on the page
		Least = FMath::Min(Least, double(Rect[2] - Rect[0]) / FMath::Max(Size.X, 0.01));
		Sizes += Size.GetAbsMax();
		Squares += FMath::Square(Size.GetAbsMax());
	}
	// Unreal is content with one dot of the picture for each of the screen, seen from the front. Letters on a board that is seen from the side need more.
	constexpr double Letters = 2.5;
	return float(FMath::Clamp(Letters * Sizes / FMath::Max(Squares * Least, 1e-6), 1.0, 64.0));
}

void AOrbitSquare::ShowBatch(const FOrbitPartKey& Key, const FOrbitBatch& Batch, TArray<TObjectPtr<UPrimitiveComponent>>* Made)
{
	UStaticMesh* Mesh = Owner_->MeshOf(Key.Set, Key.Id);
	if (!Mesh || Batch.Places.IsEmpty()) { return; }
	const bool bTree = Key.Set == orbit::PartSet::Trees;
	const orbit::TreeKind Kind = bTree ? orbit::kindOf(orbit::TreePart(Key.Id)) : orbit::TreeKind();
	const float Limit = bTree && Kind == orbit::TreeKind::Tree ? Owner_->TreeDistance() : Owner_->DrawDistance(Key.Range);
	UInstancedStaticMeshComponent* Solid = AddModel(Mesh, Batch, Limit, [&](UInstancedStaticMeshComponent& C)
	{
		if (Key.Set == orbit::PartSet::Signs) { C.StreamingDistanceMultiplier = PageSharpness(Batch); }
		if (bTree)
		{
			// Far leaves stand still, and shadows of leaves do not follow them: every moving shadow would have to be drawn again.
			C.SetWorldPositionOffsetDisableDistance(7000);
			C.ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;
			// The light version of a tree starts where the full one ends. Nanite looks at the start only when there is an end too.
			if (Kind == orbit::TreeKind::Light)
			{
				C.InstanceMinDrawDistance = int32(Owner_->TreeDistance());
				C.SetCullDistances(0, 10000000);
			}
		}
		// Lumen and distance field shadows see the walls and roofs. Thousands of small things would only cost time there.
		C.bAffectDistanceFieldLighting = Key.Range == orbit::Range::Far;
	});
	if (Made) { Made->Add(Solid); }
	if (UStaticMesh* Panes = Owner_->PanesOf(Key.Set, Key.Id))
	{
		// From further away the frame alone is enough.
		constexpr float PanesUntil = 9000;
		UInstancedStaticMeshComponent* Clear = AddModel(Panes, Batch, Limit > 0 ? FMath::Min(Limit, PanesUntil) : PanesUntil, [](UInstancedStaticMeshComponent& C)
		{
			C.SetCastShadow(false);
			C.bAffectDistanceFieldLighting = false;
		});
		if (Made) { Made->Add(Clear); }
	}
}

void AOrbitSquare::ShowSolids(int32 Piece)
{
	TArray<orbit::Solid>& Boxes = Data->Pieces[Piece];
	if (Boxes.IsEmpty()) { return; }
	AddSolids(Boxes);
	Boxes.Empty();
}

UPrimitiveComponent* AOrbitSquare::AddSolids(TConstArrayView<orbit::Solid> Boxes)
{
	UOrbitSolids* C = NewObject<UOrbitSolids>(this);
	C->Take(Boxes);
	C->SetupAttachment(RootComponent);
	C->RegisterComponent();
	return C;
}

void AOrbitSquare::ShowDials()
{
	for (const orbit::Dial& D : Data->Dials)
	{
		for (const orbit::StreetPart Part : {orbit::StreetPart::ClockHourHand, orbit::StreetPart::ClockMinuteHand})
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
			C->SetMobility(EComponentMobility::Movable);
			C->SetStaticMesh(Owner_->MeshOf(orbit::PartSet::Street, uint16(Part)));
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetupAttachment(RootComponent);
			C->SetRelativeLocation(OrbitMap::ToUnreal(D.at));
			C->RegisterComponent();
			Hands.Add(C);
		}
	}
}

bool AOrbitSquare::IsGateShut(int32 Gate, int32 Day, float Hour, const orbit::Vec3& Player, bool bJump) const
{
	const orbit::BuildingInfo& B = Data->Buildings;
	const orbit::BuildingInfo::Gate& G = B.gates[size_t(Gate)];
	const orbit::BuildingInfo::Shop& Shop = B.shops[size_t(G.shop)];
	const TConstArrayView<FOrbitSigns::FShop> Shops = FOrbitSigns::Get().ShopsOf(Data->At);
	const bool bShut = !orbit::isOpen(Shops.IsValidIndex(Shop.sign) ? Shops[Shop.sign].Hours : orbit::ShopHours(), Day, Hour);
	if (!bShut) { return false; }                                // it always opens by the hour, or somebody inside would stay there
	constexpr float Sees = 40, Doorway = 1.5f;
	const orbit::Vec3 Away = Player - G.solid.at;
	const float Far = orbit::length(Away);
	if (!bJump && Far < Sees) { return Shut[Gate]; }
	if (Far > Sees) { return true; }
	// After a jump in time the player may stand in the shop.
	const orbit::BuildingInfo::Room& Room = B.rooms[size_t(Shop.inside)];
	const orbit::Vec3 In = Player - Room.at;
	const float C = FMath::Cos(Room.yaw), S = FMath::Sin(Room.yaw);
	const bool bInside = FMath::Abs(In.x * C + In.z * S) < Room.half.x + 0.3f && FMath::Abs(In.z * C - In.x * S) < Room.half.z + 0.5f && In.y > -1 && In.y < Room.half.y * 2;
	return !bInside && Far > Doorway;
}

bool AOrbitSquare::IsRoomOpen(int32 Room) const
{
	if (!Data) { return false; }
	const orbit::BuildingInfo& B = Data->Buildings;
	for (int32 N = 0; N < Shut.Num(); ++N)
	{
		if (!Shut[N] && B.shops[size_t(B.gates[size_t(N)].shop)].inside == Room) { return true; }
	}
	return false;
}

bool AOrbitSquare::SetGates(int32 Day, float Hour, const FVector& Player, bool bMayWait)
{
	constexpr float Often = 0.01f, Jump = 0.3f;                 // hours: about once a second, and more than time ever moves in between
	const double Now = Day * 24.0 + Hour, Passed = FMath::Abs(Now - GatesAt);
	if (!Data || Data->Buildings.gates.empty() || Passed < Often) { return false; }
	const bool bFirst = GatesAt < 0;
	if (bMayWait && !bFirst && Passed <= Jump) { return false; }
	GatesAt = Now;
	const std::vector<orbit::BuildingInfo::Gate>& Gates = Data->Buildings.gates;
	if (bFirst) { Shut.Init(false, int32(Gates.size())); }
	const FVector Own = (Player - GetActorLocation()) * 0.01;
	const orbit::Vec3 At{float(Own.X), float(Own.Z), float(Own.Y)};
	TBitArray<> Next(false, Shut.Num());
	for (int32 N = 0; N < Next.Num(); ++N) { Next[N] = IsGateShut(N, Day, Hour, At, bFirst || Passed > Jump); }
	if (!bFirst && Next == Shut) { return false; }
	Shut = MoveTemp(Next);

	for (UPrimitiveComponent* Old : GateParts) { if (Old) { Old->DestroyComponent(); } }
	GateParts.Reset();
	TMap<FOrbitPartKey, FOrbitBatch> Batches;
	TArray<orbit::Solid> Boxes;
	for (int32 N = 0; N < Shut.Num(); ++N)
	{
		const orbit::BuildingInfo::Gate& G = Gates[size_t(N)];
		if (!Shut[N] || G.glass) { OrbitParts::Add(Batches, G.open); }
		if (Shut[N])
		{
			OrbitParts::Add(Batches, G.shut);
			Boxes.Add(G.solid);
		}
	}
	for (const TPair<FOrbitPartKey, FOrbitBatch>& B : Batches) { ShowBatch(B.Key, B.Value, &GateParts); }
	if (!Boxes.IsEmpty()) { GateParts.Add(AddSolids(Boxes)); }
	return !bFirst && Passed <= Jump;
}

void AOrbitSquare::SetClock(float Hour)
{
	for (int32 N = 0; N < Hands.Num(); ++N)
	{
		const orbit::Dial& D = Data->Dials[size_t(N / 2)];
		// The face looks along the part's z axis (y here). Seen from in front of it, clockwise is a turn about that axis against the usual sense.
		const float Turns = N % 2 == 0 ? Hour / 12 : FMath::Frac(Hour);
		Hands[N]->SetRelativeRotation(OrbitParts::Turn(D.yaw, 0) * FQuat(FVector::RightVector, UE_TWO_PI * Turns));
	}
}
