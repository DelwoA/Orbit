#include "OrbitSigns.h"

#include "OrbitLog.h"
#include "OrbitMap.h"
#include "OrbitParts.h"
#include "OrbitCore/Kit.h"
#include "OrbitSquare.h"

#include <algorithm>

namespace
{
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
		Shops.Add({int32(S[I]), S[I + 1], S[I + 2], S[I + 3], S[I + 4], S[I + 5], S[I + 6] > 0, S[I + 7] > 0, S[I + 8], FLinearColor(S[I + 9], S[I + 10], S[I + 11]),
			int32(S[I + 12]), EFront(uint8(S[I + 13])), int32(S[I + 14]), int32(S[I + 15])});
	}
	for (size_t I = 0; I + ExtraColumns <= E.size(); I += ExtraColumns) { Extras.Add({int32(E[I]), E[I + 1], E[I + 2], E[I + 3], E[I + 4], E[I + 5] > 0}); }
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
		for (int32 N = 0; N < Shop.Extras && Extras.IsValidIndex(Shop.FirstExtra + N); ++N)
		{
			const FExtra& E = Extras[Shop.FirstExtra + N];
			const FBoard* Picture = Board(E.Board);
			// What stands in front of a shop needs room before the road. What hangs inside needs a shop one can look into.
			if (!Picture || FMath::Abs(E.Along) > Front.width * 0.5f || (E.bStands && Front.room < E.Out + 0.5f) || (E.Out < 0 && Front.inside < 0)) { continue; }
			const bool bFrame = E.bStands && E.Up <= 0;
			const float Thick = E.bStands ? 0.04f : FMath::Abs(E.Turn) > 1 ? 0.08f : E.Out > 0.02f ? 0.02f : 0.002f;
			Put(To, *Picture, Beside(Front.foot, Front.yaw, E.Along, E.Up, E.Out), Front.yaw + E.Turn, bFrame ? 0.22f : 0, FVector2f(Picture->Width, Picture->Height), Thick,
				Thick > 0.03f ? orbit::Range::Middle : orbit::Range::Near, Shop.LightUntil, FMath::Frac((Front.sign + N) * 0.618f));
			if (E.bStands && !bFrame) { AddPost(To, Beside(Front.foot, Front.yaw, E.Along, 0, E.Out), E.Up + Picture->Height); }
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
		// A place inside a wall or a house is no place for a sign.
		const bool bTaken = std::any_of(To.Solids.begin(), To.Solids.end(), [&Foot](const orbit::Solid& B)
		{
			const float X = Foot.x - B.at.x, Z = Foot.z - B.at.z, C = FMath::Cos(B.yaw), D = FMath::Sin(B.yaw);
			return FMath::Abs(X * C + Z * D) < B.half.x + 0.3f && FMath::Abs(Z * C - X * D) < B.half.z + 0.3f;
		});
		if (bTaken) { continue; }
		Foot.y = Ground(Foot.x, Foot.z);
		Put(To, *Picture, Foot + orbit::Vec3{0, S.Up, 0}, S.Yaw, 0, FVector2f(Picture->Width, Picture->Height), 0.02f, orbit::Range::Middle, 0, 0.5f);
		for (const float Side : {-0.35f, 0.35f}) { AddPost(To, Beside(Foot, S.Yaw, Side * Picture->Width, 0, -0.06f), S.Up + Picture->Height); }
	}
}
