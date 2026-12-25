#pragma once

#include "CoreMinimal.h"
#include "OrbitCore/Hours.h"
#include "OrbitCore/Inside.h"

struct FOrbitSquareData;

/** The shops and the pictures on their boards, from signs.bin (pipeline/unreal/pack_signs.py). Read once; after that every thread may look. */
class ORBIT_API FOrbitSigns
{
public:
	enum class ELight : uint8 { None, Off, Lamps, Inside, Letters, Halo };
	enum class EFront : uint8 { Open, Glass, Wall, Shutter };
	enum class EHangs : uint8 { OnTheWall, StandsBefore, OnGlass, Glued };

	struct FBoard
	{
		int32 Page;
		FBox2f Rect;                                          // on the page, 0 to 1
		float Width, Height;                                  // metres
		ELight Light;
	};
	struct FShop
	{
		int32 Board;
		float Bottom, Wear, LightUntil;                       // metres, 0 to 1, hour
		orbit::ShopHours Hours;
		float RoomLight;                                      // 0 to 1
		FLinearColor RoomColour;
		orbit::ShopKind Room;
		EFront Front;
		int32 FirstExtra, Extras;
	};
	/** A small board, seen from the middle of the shop's front. */
	struct FExtra
	{
		int32 Board;
		float Along, Up, Out, Turn;
		EHangs Hangs;
	};
	struct FStreetBoard { int32 Board; FVector2f At; float Yaw, Up; };                 // metres in the world

	static const FOrbitSigns& Get();

	/** In the order of the signs of that square of the map. */
	TConstArrayView<FShop> ShopsOf(FIntPoint Square) const;
	const FBoard* Board(int32 Index) const { return Boards.IsValidIndex(Index) ? &Boards[Index] : nullptr; }

	/** How many pictures the boards are on: /Game/Signs/Page000 and so on. */
	int32 Pages() const;

	/** Hangs the boards of all buildings of a square. The sign numbers in `Info` count the signs of the square. */
	void AddShops(FOrbitSquareData& To, const orbit::BuildingInfo& Info) const;
	/** Road names, directions and towns, on posts of their own. */
	void AddStreet(FOrbitSquareData& To, const orbit::HeightFn& Ground) const;

private:
	FOrbitSigns();
	/** `At` is the middle of the lower edge of the front, in metres from the corner of the square. */
	void Put(FOrbitSquareData& To, const FBoard& Board, orbit::Vec3 At, float Yaw, float Pitch, FVector2f Size, float Thick, orbit::Range Range, float Until, float Seed) const;

	TArray<FBoard> Boards;
	TArray<FShop> Shops;
	TArray<FExtra> Extras;
	TMap<FIntPoint, TPair<int32, int32>> Squares;                                     // first shop, how many
	TMap<FIntPoint, TArray<FStreetBoard>> Streets;
};
