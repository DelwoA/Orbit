#pragma once
// The inside of the shops one can walk into: which goods and furniture stand where. The models come from pipeline/unreal/inside.py.
//
// All of it is invented (class D). The kind of a shop comes from its board. Only the size of the room comes from the building.
#include "OrbitCore/Building.h"
#include "OrbitCore/Parts.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace orbit
{
#define ORBIT_INSIDE_PARTS(X) \
	X(ShelfGroceryA) \
	X(ShelfGroceryB) \
	X(ShelfGroceryC) \
	X(ShelfGroceryWide) \
	X(ShelfDrinks) \
	X(ShelfDrinksWide) \
	X(ShelfMarketA) \
	X(ShelfMarketB) \
	X(ShelfMarketWide) \
	X(ShelfMarketWideB) \
	X(CoolerDrinks) \
	X(CoolerWater) \
	X(ShelfMedicineA) \
	X(ShelfMedicineB) \
	X(ShelfMedicineWide) \
	X(ShelfCloth) \
	X(ShelfSaree) \
	X(ShelfRolls) \
	X(RailWall) \
	X(RailWallWide) \
	X(WallPhones) \
	X(WallPhonesWide) \
	X(ShelfPhones) \
	X(WallTv) \
	X(WallTvB) \
	X(ShelfElectronics) \
	X(ShelfElectronicsWide) \
	X(ShelfPaint) \
	X(ShelfTools) \
	X(WallTools) \
	X(ShelfBolts) \
	X(PipeRack) \
	X(RackBread) \
	X(ShelfBakery) \
	X(ShelfBooksA) \
	X(ShelfBooksB) \
	X(ShelfBooksWide) \
	X(ShelfStationery) \
	X(ShelfStationeryWide) \
	X(BagsWall) \
	X(ShelfFiles) \
	X(ShelfFilesWide) \
	X(CabinetFiles) \
	X(ShelfShoesA) \
	X(ShelfShoesB) \
	X(ShelfShoesWide) \
	X(ShelfShoeBoxes) \
	X(RackTyres) \
	X(RackTyresSmall) \
	X(ShelfOil) \
	X(WallRims) \
	X(BarberStation) \
	X(BarberStationNarrow) \
	X(ShelfSalon) \
	X(WallJewel) \
	X(WallJewelWide) \
	X(CounterGrocery) \
	X(CounterPharmacy) \
	X(CounterStationery) \
	X(CounterPhones) \
	X(CounterWood) \
	X(CounterWoodShort) \
	X(CheckoutDesk) \
	X(CounterReception) \
	X(DeskOffice) \
	X(CaseShortEats) \
	X(CaseBakery) \
	X(CaseBakeryB) \
	X(CaseRice) \
	X(SackRice) \
	X(SackRedRice) \
	X(SackDhal) \
	X(SackGram) \
	X(SackChilli) \
	X(SackPotato) \
	X(SackOnion) \
	X(RiceBags) \
	X(EggTrays) \
	X(CrateOnions) \
	X(CratePotatoes) \
	X(CrateCoconuts) \
	X(FreezerChest) \
	X(NewsStand) \
	X(GondolaFood) \
	X(GondolaHome) \
	X(GondolaDrinks) \
	X(GondolaShort) \
	X(BasketStack) \
	X(StandVegA) \
	X(StandVegB) \
	X(StandVegC) \
	X(StandFruit) \
	X(PumpkinPile) \
	X(MelonPile) \
	X(CoconutPile) \
	X(RailClothes) \
	X(RailDresses) \
	X(MannequinDress) \
	X(MannequinShirt) \
	X(MannequinSaree) \
	X(TableCloth) \
	X(CementStack) \
	X(BucketStack) \
	X(WireRolls) \
	X(PaintStack) \
	X(CartonStack) \
	X(CartonStackBig) \
	X(ChairPlastic) \
	X(ChairPlasticStack) \
	X(TableFour) \
	X(TableTwo) \
	X(StoolPlastic) \
	X(StoolRound) \
	X(ChairOffice) \
	X(BenchWait) \
	X(BenchTry) \
	X(TeaUrn) \
	X(WashBasin) \
	X(BarberChair) \
	X(Photocopier) \
	X(Fridge) \
	X(FridgeTall) \
	X(Washer) \
	X(SpeakerStack) \
	X(Compressor) \
	X(TyreChanger) \
	X(TyreStack) \
	X(TyreStackSmall) \
	X(WaterTub) \
	X(WaterDispenser) \
	X(CounterJewel) \
	X(SafeBox) \
	X(RackSlippers) \
	X(MirrorFloor) \
	X(RackMagazines) \
	X(PlantPot) \
	X(Till) \
	X(Computer) \
	X(Scales) \
	X(JarRow) \
	X(JarRowSmall) \
	X(SachetString) \
	X(SachetStringLong) \
	X(BananaHang) \
	X(ShirtsHigh) \
	X(ShirtsHighNarrow) \
	X(ShrineShelf) \
	X(CalendarA) \
	X(CalendarB) \
	X(Clock) \
	X(Certificate) \
	X(NoticeCredit) \
	X(NoticeSmoking) \
	X(NoticeCards) \
	X(NoticePrices) \
	X(PosterFood) \
	X(PosterCare) \
	X(PosterTea) \
	X(PosterTyre) \
	X(MenuBoard) \
	X(SalonPrices) \
	X(CrossSign) \
	X(FanWall) \
	X(FanStand) \
	X(CeilingFan) \
	X(LampTube) \
	X(LampLed) \
	X(LampBulb) \
	X(Bucket) \
	X(Dustbin) \
	X(Broom) \
	X(TowelRail) \
	X(EmptyBottles)

#define X(name) name,
/** On a wall: the back is at z 0, the goods look along +z. On the floor: the middle is at x 0 and z 0, the customer stands at +z.
 *  From the ceiling: the ceiling is at y 0. Slots "frame" and "wood" take the colour of the instance. */
enum class Inside : uint16_t { ORBIT_INSIDE_PARTS(X) };
#undef X
#define X(name) +1
inline constexpr size_t InsideCount = 0 ORBIT_INSIDE_PARTS(X);
#undef X

struct InsideBounds { Vec3 lo, hi; };
ORBITCORE_API extern const char* const InsideNames[InsideCount];
ORBITCORE_API extern const InsideBounds InsideSizes[InsideCount];

/** In the order of `rooms` in storefronts.json. */
enum class ShopKind : uint8_t { Grocery, Supermarket, Pharmacy, Textiles, PhoneShop, Hardware, Bakery, EatingHouse, Salon, Vegetables, BooksShop, Electronics, TyreShop, Office, Shoes, Jeweller };
inline constexpr size_t ShopKindCount = 16;
ORBITCORE_API extern const char* const ShopKindNames[ShopKindCount];

/** The ground of a room that goods may use, in the room's own axes: x along the street, +z towards it, 0 in the middle. */
struct InsideGround
{
	float side = 0.06f, back = 0.02f, front = 0.18f;          // kept free along the walls: linings and an open shutter stand there
	std::vector<float> doors{0};                              // x of the middle of each way in from the street
	std::vector<float> backDoors;                             // x of the middle of each door in the back wall
	bool lamps = false, fans = false;                         // hang lamps and a fan too. The buildings already do
};

/** The ground of one room of a building, with its doors. */
ORBITCORE_API InsideGround insideGround(const BuildingInfo& info, const BuildingInfo::Room& room);

/** What others need to know about a furnished room. Places are metres from the corner of the chunk. */
struct InsideInfo
{
	struct Spot
	{
		Vec3 at;                                              // the feet, or the seat of the chair
		float yaw = 0;                                        // looks along +z, as in Part
		bool sits = false;
	};
	std::vector<Spot> keepers, customers;
	std::vector<Vec3> lamps;                                  // where light comes from, a little below the ceiling
};

/** Furnishes a room. Adds parts of PartSet::Inside, boxes to bump into and places for people to what is there already.
 *  The same room, kind and seed give the same shop every time. */
ORBITCORE_API void furnish(const BuildingInfo::Room& room, ShopKind kind, uint32_t seed, const InsideGround& ground, Placed& out, InsideInfo& info);
}
