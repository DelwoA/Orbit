#pragma once
// The map: what it knows (places, streets, houses, water, the road network) and how it is drawn, for the big map and the small one.
// It is read on a worker thread and never changes afterwards. Places are metres on the map: x to the east, y here is z of the world, to the south.

#include "CoreMinimal.h"
#include "OrbitCore/RoadNet.h"
#include "OrbitMap.h"
#include "UiPen.h"
#include "UiRules.h"

enum class EUiGroup : uint8 { None, Food, Shop, Bank, Faith, School, Fuel, Bus, Health, Town, Count };

struct FUiPlace
{
	FString Name, Sinhala, Tamil;
	FString Small;                               // all names in small letters, for searching
	FName Kind;                                  // restaurant, temple, bus ...
	EUiGroup Group = EUiGroup::None;
	orbit::Vec2 At;
	int32 Landmark = -1;                         // in FOrbitWorldInfo: one can travel to its exact spot
	bool bWater = false;

	/** In the language of the menus when it is known, otherwise as the map data has it. */
	const FString& Shown() const;
};

struct FUiStreet
{
	FString Name, Sinhala, Tamil, Small;
	orbit::Vec2 At;                              // the middle of its longest stretch
	int32 Rank = 1;
	const FString& Shown() const;
};

inline orbit::Vec2 ToMap(const FVector& P) { return OrbitMap::FromUnreal(P).flat(); }
inline FVector2f ToPen(orbit::Vec2 P) { return FVector2f(P.x, P.y); }
inline orbit::Vec2 FromPen(FVector2f P) { return {P.X, P.Y}; }

/** What is drawn on a map this time. */
struct FUiMapLook
{
	bool bNames = true;
	float Night = 0;                             // 0 day, 1 night: a white map would blind
	EUiGroup Only = EUiGroup::None;              // the chosen filter; None shows everything that has room
	bool bMarks = true;
	float MarkSize = 13;                         // radius
	TConstArrayView<orbit::Vec3> Way;
	const FSlateBrush* Sheet = nullptr;          // the whole map as a picture, for far away
	const FSlateBrush* Ground = nullptr;         // only the ground, for near by
	int32 Chosen = -1;
};

class FUiAtlas
{
public:
	/** Slow. Call it on a worker thread. */
	bool Load();

	FOrbitWorldInfo Info;
	TArray<FUiPlace> Places;                     // towns first, then the more important kinds
	TArray<FUiStreet> Streets;                   // by the number in world.json; the first has no name
	orbit::RoadNet Net;

	/** The street somebody is on, or -1. */
	int32 StreetAt(orbit::Vec2 P) const;
	/** The nearest town or named area. */
	const FUiPlace* AreaAt(orbit::Vec2 P) const;
	/** Best first. Numbers below Places.Num() are places, the others streets. */
	TArray<int32> Search(const FString& Typed, EUiGroup Only, orbit::Vec2 From, int32 Most) const;

	/** The map inside a frame. Afterwards the caller draws the player and closes the frame with Pen.Unclip(). */
	void Draw(FUiPen& Pen, const FUiBox& Frame, const orbit::ui::View& View, const FUiMapLook& Look) const;
	/** The place whose mark was drawn last under this spot, or -1. */
	int32 PlaceUnder(FVector2f At) const;

	/** A round sign for a kind of place. Each has its own drawing, so nobody has to tell colours apart. */
	static void Mark(FUiMesh& Mesh, FVector2f At, float Radius, EUiGroup Group, bool bChosen = false);
	static FName GroupName(EUiGroup Group);

	static const orbit::ui::Box Whole;           // the part of the world that has a map

private:
	struct FLine { int32 First = 0, Count = 0; };
	struct FShape { std::span<const float> Points; std::span<const int32_t> Lines, Squares; };
	struct FChain { int32 Street; int32 Rank; TArray<orbit::Vec2> Points; TArray<float> Along; orbit::ui::Box Box; };

	bool LoadPlaces();
	void MakeLines();
	void MakeChains();
	void DrawShapes(FUiPen& Pen, const orbit::ui::View& View, const orbit::ui::Box& Seen, FLinearColor Dim) const;
	void DrawRoads(FUiPen& Pen, const orbit::ui::View& View, const orbit::ui::Box& Seen, FLinearColor Dim) const;
	void DrawStreetNames(FUiPen& Pen, const FUiBox& Frame, const orbit::ui::View& View, const orbit::ui::Box& Seen, const FUiMapLook& Look, orbit::ui::Taken& Taken) const;
	void DrawPlaces(FUiPen& Pen, const FUiBox& Frame, const orbit::ui::View& View, const orbit::ui::Box& Seen, const FUiMapLook& Look, orbit::ui::Taken& Taken) const;

	orbit::Arrays Shapes;
	std::span<const float> Houses;
	std::span<const int32_t> HouseSquares;
	FShape Lake, Shore, Stream, Contour, Path;
	TArray<orbit::Vec2> Points;                  // of the roads, with fewer points than the network has
	TArray<FLine> Near, Far;                     // for each edge
	TArray<orbit::ui::Box> Boxes;
	TArray<int32> ByRank;                        // edges, lanes first
	TArray<FChain> Chains;
	struct FDrawn { FVector2f At; float Radius; int32 Place; };
	mutable TArray<FDrawn> Drawn;
};
