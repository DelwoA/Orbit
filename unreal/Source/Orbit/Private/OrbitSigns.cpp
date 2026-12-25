#include "OrbitSigns.h"

#include "OrbitLog.h"
#include "OrbitMap.h"
#include "OrbitParts.h"
#include "OrbitCore/Kit.h"
#include "OrbitSquare.h"

#include <algorithm>

namespace
{
/** An unknown kind becomes a grocery, of which there are most. */
orbit::ShopKind KindOf(float Number)
{
	return Number >= 0 && Number < orbit::ShopKindCount ? orbit::ShopKind(uint8(Number)) : orbit::ShopKind::Grocery;
}

constexpr size_t BoardColumns = 8, ShopColumns = 16, ExtraColumns = 6, StreetColumns = 5;

/** Beside a front (+z of its yaw looks at the street): metres to the right of somebody who looks at it, and out towards the street. */
orbit::Vec3 Beside(orbit::Vec3 Foot, float Yaw, float Along, float Up, float Out)
{
	const float C = FMath::Cos(Yaw), S = FMath::Sin(Yaw);
	return Foot + orbit::Vec3{C * Along - S * Out, Up, S * Along + C * Out};
}

void AddPost(FOrbitSquareData& To, orbit::Vec3 Foot, float Height)
{
	orbit::Part P;
	P.id = uint16(orbit::Kit::SteelPost);
	P.range = orbit::Range::Middle;
	P.at = Foot - orbit::Vec3{0, 0.2f, 0};
	P.size = {0.7f, (Height + 0.2f) / 2.7f, 0.7f};
	P.colour = {0.45f, 0.46f, 0.46f};
	P.wear = 0.6f;
	orbit::Placed One;
	One.parts.push_back(P);
	OrbitParts::Add(To, One);
}

/** Whether a post can stand here: off the road, and not in a wall or a house. Metres from the corner of the square. */
bool Stands(const FOrbitSquareData& In, float X, float Z)
{
	const std::span<const uint8_t> Control = In.Arrays.bytes("ctrl");
	const int32 I = int32(X * 2), J = int32(Z * 2), Side = OrbitSquare::ControlSize;
	if (X < 0 || Z < 0 || I >= Side || J >= Side || Control.size() != size_t(Side * Side * 3)) { return false; }
	if (Control[size_t(J * Side + I) * 3] > 128 - 0.4f * 31.75f) { return false; }     // 128 at the edge of the road, 31.75 for a metre
	return std::none_of(In.Solids.begin(), In.Solids.end(), [X, Z](const orbit::Solid& B)
	{
		const float U = X - B.at.x, V = Z - B.at.z, C = FMath::Cos(B.yaw), D = FMath::Sin(B.yaw);
		return FMath::Abs(U * C + V * D) < B.half.x + 0.3f && FMath::Abs(V * C - U * D) < B.half.z + 0.3f;
	});
}
}

const FOrbitSigns& FOrbitSigns::Get()
{
	static const FOrbitSigns All;
	return All;
}

FOrbitSigns::FOrbitSigns()
{
	orbit::Arrays A;
	if (!OrbitMap::Read(TEXT("signs.bin"), A)) { return; }
	const std::span<const float> B = A.floats("boards"), S = A.floats("shops"), E = A.floats("extras"), R = A.floats("streets");
	const std::span<const int32_t> Q = A.ints("squares");
	for (size_t I = 0; I + BoardColumns <= B.size(); I += BoardColumns)
	{
		Boards.Add({int32(B[I]), FBox2f(FVector2f(B[I + 1], B[I + 2]), FVector2f(B[I + 3], B[I + 4])), B[I + 5], B[I + 6], ELight(uint8(B[I + 7]))});
	}
	for (size_t I = 0; I + ShopColumns <= S.size(); I += ShopColumns)
	{
		Shops.Add({int32(S[I]), S[I + 1], S[I + 2], S[I + 3], orbit::ShopHours{S[I + 4], S[I + 5], S[I + 6] > 0, S[I + 7] > 0}, S[I + 8], FLinearColor(S[I + 9], S[I + 10], S[I + 11]),
			KindOf(S[I + 12]), EFront(uint8(S[I + 13])), int32(S[I + 14]), int32(S[I + 15])});
	}
	for (size_t I = 0; I + ExtraColumns <= E.size(); I += ExtraColumns) { Extras.Add({int32(E[I]), E[I + 1], E[I + 2], E[I + 3], E[I + 4], EHangs(uint8(E[I + 5]))}); }
	for (size_t I = 0; I + 4 <= Q.size(); I += 4) { Squares.Add(FIntPoint(Q[I], Q[I + 1]), {Q[I + 2], Q[I + 3]}); }
	for (size_t I = 0; I + StreetColumns <= R.size(); I += StreetColumns)
	{
		const FStreetBoard One{int32(R[I]), FVector2f(R[I + 1], R[I + 2]), R[I + 3], R[I + 4]};
		Streets.FindOrAdd(OrbitMap::SquareOf(FVector(One.At.X * 100, One.At.Y * 100, 0))).Add(One);
	}
	UE_LOG(LogOrbit, Log, TEXT("%d boards, %d shops, %d small boards"), Boards.Num(), Shops.Num(), Extras.Num());
}

TConstArrayView<FOrbitSigns::FShop> FOrbitSigns::ShopsOf(FIntPoint Square) const
{
	const TPair<int32, int32>* Which = Squares.Find(Square);
	return Which && Which->Key >= 0 && Which->Value >= 0 && Which->Key + Which->Value <= Shops.Num() ? MakeConstArrayView(Shops).Mid(Which->Key, Which->Value) : TConstArrayView<FShop>();
}

int32 FOrbitSigns::Pages() const
{
	int32 Count = 0;
	for (const FBoard& B : Boards) { Count = FMath::Max(Count, B.Page + 1); }
	return Count;
}

void FOrbitSigns::Put(FOrbitSquareData& To, const FBoard& Board, orbit::Vec3 At, float Yaw, float Pitch, FVector2f Size, float Thick, orbit::Range Range, float Until, float Seed) const
{
	FOrbitBatch& B = To.Batches.FindOrAdd({orbit::PartSet::Signs, Range, uint16(Board.Page)});
	B.Places.Emplace(OrbitParts::Turn(Yaw, Pitch), OrbitMap::ToUnreal(At), FVector(Size.X, Thick, Size.Y));
	// The last but one is read by OrbitSign in Shaders/Sign.ush.
	const float Code = Board.Light == ELight::None || Board.Light == ELight::Off ? 0.0f : FMath::RoundToFloat(Until * 4) + 0.5f;
	B.Data.Append({Board.Rect.Min.X, Board.Rect.Min.Y, Board.Rect.Max.X, Board.Rect.Max.Y, Board.Light == ELight::Lamps ? -Code : Code, Seed});
}

void FOrbitSigns::AddShops(FOrbitSquareData& To, const orbit::BuildingInfo& Info) const
{
	const TConstArrayView<FShop> Here = ShopsOf(To.At);
	for (const orbit::BuildingInfo::Board& Place : Info.boards)
	{
		const FShop* Shop = Here.IsValidIndex(Place.sign) ? &Here[Place.sign] : nullptr;
		const FBoard* Picture = Shop ? Board(Shop->Board) : nullptr;
		if (!Picture || Place.width <= 0 || Place.height <= 0) { continue; }
		// A picture that nearly has the shape of its frame fills it; any other keeps its shape in the middle.
		const float Fits = FMath::Min(Place.width / Picture->Width, Place.height / Picture->Height);
		FVector2f Size(Picture->Width * Fits, Picture->Height * Fits);
		if (Size.X > Place.width * 0.8f) { Size.X = Place.width; }
		if (Size.Y > Place.height * 0.8f) { Size.Y = Place.height; }
		const orbit::Vec3 At = Beside(Place.at, Place.yaw, 0, (Place.height - Size.Y) / 2, 0.004f);
		Put(To, *Picture, At, Place.yaw, 0, Size, 0.02f, orbit::Range::Far, Shop->LightUntil, FMath::Frac(Place.sign * 0.618f));
	}
	for (const orbit::BuildingInfo::Shop& Front : Info.shops)
	{
		if (!Here.IsValidIndex(Front.sign)) { continue; }
		const FShop& Shop = Here[Front.sign];
		TArray<FBox2f, TInlineAllocator<16>> Covered;
		for (int32 N = 0; N < Shop.Extras && Extras.IsValidIndex(Shop.FirstExtra + N); ++N)
		{
			const FExtra& E = Extras[Shop.FirstExtra + N];
			const FBoard* Picture = Board(E.Board);
			const bool bStands = E.Hangs == EHangs::StandsBefore;
			// What stands in front of a shop needs room before the road. What hangs inside needs a shop one can look into.
			if (!Picture || FMath::Abs(E.Along) > Front.width * 0.5f || (bStands && Front.room < E.Out + 0.5f) || (E.Out < 0 && Front.inside < 0)) { continue; }
			FVector2f Size(Picture->Width, Picture->Height);
			float Along = E.Along, Out = E.Out;
			if (E.Hangs == EHangs::OnGlass || E.Hangs == EHangs::Glued)
			{
				const std::optional<orbit::Glued> Place = orbit::glue(Front, E.Along, Size.X, E.Hangs == EHangs::OnGlass);
				if (!Place) { continue; }
				Size *= Place->scale;
				Along = Place->along;
				Out += Place->out;
				// Nobody glues one thing over another.
				const FBox2f Spot(FVector2f(Along - Size.X / 2, E.Up), FVector2f(Along + Size.X / 2, E.Up + Size.Y));
				if (Covered.ContainsByPredicate([&Spot](const FBox2f& Other) { return Other.Intersect(Spot); })) { continue; }
				Covered.Add(Spot);
			}
			const bool bFrame = bStands && E.Up <= 0;
			const float Thick = bStands ? 0.04f : FMath::Abs(E.Turn) > 1 ? 0.08f : E.Out > 0.02f ? 0.02f : 0.002f;
			Put(To, *Picture, Beside(Front.foot, Front.yaw, Along, E.Up, Out), Front.yaw + E.Turn, bFrame ? 0.22f : 0, Size, Thick,
				Thick > 0.03f ? orbit::Range::Middle : orbit::Range::Near, Shop.LightUntil, FMath::Frac((Front.sign + N) * 0.618f));
			if (bStands && !bFrame) { AddPost(To, Beside(Front.foot, Front.yaw, E.Along, 0, E.Out), E.Up + Picture->Height); }
		}
	}
}

void FOrbitSigns::AddStreet(FOrbitSquareData& To, const orbit::HeightFn& Ground) const
{
	const TArray<FStreetBoard>* Here = Streets.Find(To.At);
	if (!Here) { return; }
	for (const FStreetBoard& S : *Here)
	{
		const FBoard* Picture = Board(S.Board);
		if (!Picture) { continue; }
		orbit::Vec3 Foot{S.At.X - To.At.X * orbit::ChunkSize, 0, S.At.Y - To.At.Y * orbit::ChunkSize};
		// Where roads meet, the side of one can be the middle of another. Such a sign moves to the nearest free place, or is left out.
		bool bFree = Stands(To, Foot.x, Foot.z);
		for (float Away = 0.5f; Away < 5 && !bFree; Away += 0.5f)
		{
			for (int32 N = 0; N < 12 && !bFree; ++N)
			{
				const float X = Foot.x + Away * FMath::Cos(N * UE_TWO_PI / 12), Z = Foot.z + Away * FMath::Sin(N * UE_TWO_PI / 12);
				if (Stands(To, X, Z)) { Foot.x = X; Foot.z = Z; bFree = true; }
			}
		}
		if (!bFree) { continue; }
		Foot.y = Ground(Foot.x, Foot.z);
		Put(To, *Picture, Foot + orbit::Vec3{0, S.Up, 0}, S.Yaw, 0, FVector2f(Picture->Width, Picture->Height), 0.02f, orbit::Range::Middle, 0, 0.5f);
		for (const float Side : {-0.35f, 0.35f}) { AddPost(To, Beside(Foot, S.Yaw, Side * Picture->Width, 0, -0.06f), S.Up + Picture->Height); }
	}
}
