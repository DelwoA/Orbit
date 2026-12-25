#pragma once
// The street: everything beside the road that is not a building or a plant. The models come from pipeline/unreal/street.py.
//
// Facts and inventions: roads, bus stops, traffic lights, crossings and the clock tower are from the open map (class B). Walls, gates,
// poles, wires, drains, signs and stalls are put where such things usually are (class C); how each one looks is invented (class D).
#include "OrbitCore/Chunk.h"
#include "OrbitCore/Parts.h"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace orbit
{
// The parts, and the axes along which the rules pull them to a size. Slots of pulled parts are mapped in metres of the world.
#define ORBIT_STREET_PARTS(X) \
	X(WallPlaster, "xy") \
	X(WallBlock, "xy") \
	X(WallPlinth, "x") \
	X(WallCoping, "x") \
	X(WallCopingRidge, "x") \
	X(WallBroken, "y") \
	X(WallGrilleA, "x") \
	X(WallGrilleB, "x") \
	X(WallBars, "xy") \
	X(WallPillar, "xyz") \
	X(PillarCap, "") \
	X(PillarCapPeak, "") \
	X(PillarBall, "") \
	X(PillarLamp, "") \
	X(SheetFence, "xy") \
	X(SheetPost, "y") \
	X(FencePost, "") \
	X(BarbedPanel, "x") \
	X(GateLeafSheet, "y") \
	X(GateLeafBars, "y") \
	X(GateLeafHalf, "y") \
	X(GateSliding, "y") \
	X(GateRail, "") \
	X(GateWicket, "y") \
	X(PoleTall, "") \
	X(PoleRound, "") \
	X(PoleLow, "") \
	X(PoleBands, "") \
	X(CrossArm, "") \
	X(LvRack, "") \
	X(AbcClamp, "") \
	X(Transformer, "") \
	X(FuseArm, "") \
	X(SwitchBox, "") \
	X(StayAnchor, "") \
	X(PhoneBox, "") \
	X(PhoneCabinet, "") \
	X(LampSodium, "") \
	X(LampLed, "") \
	X(Kerb, "") \
	X(KerbPainted, "") \
	X(KerbDropped, "") \
	X(DrainSlabs, "") \
	X(DrainSlabsGap, "") \
	X(DrainSlabsBroken, "") \
	X(DrainOpen, "") \
	X(Pavers, "") \
	X(PaversWorn, "") \
	X(ManholeCover, "") \
	X(WaterMeter, "") \
	X(SpeedHump, "x") \
	X(GuardRail, "") \
	X(KmStone, "") \
	X(CulvertParapet, "") \
	X(BridgeRailing, "") \
	X(BusShelter, "") \
	X(BusStopSign, "") \
	X(SignPost, "") \
	X(SignBendLeft, "") \
	X(SignBendRight, "") \
	X(SignCrossroads, "") \
	X(SignTJunction, "") \
	X(SignSideRoadLeft, "") \
	X(SignSideRoadRight, "") \
	X(SignLights, "") \
	X(SignCrossingAhead, "") \
	X(SignChildren, "") \
	X(SignHump, "") \
	X(SignNoEntry, "") \
	X(SignNoParking, "") \
	X(SignStop, "") \
	X(SignGiveWay, "") \
	X(SignCrossing, "") \
	X(SignSpeed, "") \
	X(TrafficPost, "") \
	X(TrafficArm, "x") \
	X(TrafficHead, "") \
	X(TrafficLens, "") \
	X(TrafficCountdown, "") \
	X(Umbrella, "") \
	X(LotteryBooth, "") \
	X(CoconutPile, "") \
	X(CoconutStall, "") \
	X(FruitStall, "") \
	X(KottuCart, "") \
	X(ThreeWheelBoard, "") \
	X(Dustbin, "") \
	X(RubbishBags, "") \
	X(RubbishHeap, "") \
	X(SandPile, "") \
	X(MetalPile, "") \
	X(CementBags, "") \
	X(BrickPile, "") \
	X(PostBox, "") \
	X(Shrine, "") \
	X(FlagString, "") \
	X(FlagBunting, "") \
	X(Banner, "") \
	X(Chair, "") \
	X(Crates, "") \
	X(LpgCage, "") \
	X(Bench, "") \
	X(ClockTower, "") \
	X(ClockHourHand, "") \
	X(ClockMinuteHand, "") \
	X(Stupa, "xyz") \
	X(BoTerrace, "xz") \
	X(BoRailing, "x") \
	X(OilLampStand, "") \
	X(FuelCanopy, "xz") \
	X(FuelIsland, "")

enum class StreetPart : uint16_t
{
#define X(name, axes) name,
	ORBIT_STREET_PARTS(X)
#undef X
	Count
};

/** File names, in the order of StreetPart. */
inline constexpr std::array<const char*, static_cast<size_t>(StreetPart::Count)> StreetNames{
#define X(name, axes) #name,
	ORBIT_STREET_PARTS(X)
#undef X
};

/** Places are metres in the world, not in a chunk. Read once from graph.bin and shared by all threads. */
class ORBITCORE_API StreetRoads
{
public:
	struct Edge
	{
		int a, b, first, count, rank;
		bool oneway, elevated;
		float width, length;
	};
	struct Leg { int edge; bool back; };                      // a way out of a junction; back: against the order of its points

	/** False when a table is missing or points outside another one; then there are no roads. */
	bool read(const Arrays& graph);

	std::span<const Edge> edges() const { return all; }
	std::span<const Vec3> points(const Edge& e) const { return {points_.data() + e.first, static_cast<size_t>(e.count)}; }
	std::span<const Leg> legs(int node) const;
	/** Edges with a point near this square of the map, each once, in order. */
	std::vector<int> near(int cx, int cz) const;

private:
	std::vector<Edge> all;
	std::vector<Vec3> points_;
	std::vector<int> legStart;
	std::vector<Leg> legs_;
	std::vector<std::vector<int>> cells;
	int cx0 = 0, cz0 = 0, across = 0, down = 0;
};

struct StreetInput
{
	const Arrays& chunk;
	const StreetRoads& roads;
	int cx = 0, cz = 0;                                       // which square, as in the file name
	/** `ctrl` of the chunk: 512 x 512 x 3 bytes. Empty is allowed: then the shops around say where a pavement is. */
	std::span<const uint8_t> ctrl;
};

/** A wire that hangs. A point u of the way (0 to 1) lies at lerp(from, to, u) minus 4 * sag * u * (1 - u). */
struct Curve
{
	enum class Kind : uint8_t { Bare, Black, Stay };           // aluminium, insulated or telephone, galvanised steel
	Vec3 from, to;
	float sag = 0, radius = 0.005f;
	Kind kind = Kind::Bare;
	Vec3 at(float u) const { return lerp(from, to, u) - Vec3{0, 4 * sag * u * (1 - u), 0}; }
};

struct StreetLight
{
	enum class Kind : uint8_t { Sodium, Led, Canopy, Shrine };
	Vec3 at;                                                  // it shines down, a shrine lamp to all sides
	Kind kind = Kind::Led;
};

/**
 * What a lens shows. Two groups of roads (turn 0 and 1) take 30 seconds each. With t = (clock + ahead - 30 * turn) mod 60 the light is
 * green while t < 24, amber while t < 27 and red after that. The countdown shows the whole seconds until the next change.
 */
struct Signal
{
	enum class Lens : uint8_t { Red, Amber, Green, Countdown };
	int part = 0;                                             // its place in `parts`
	Lens lens = Lens::Red;
	int turn = 0;
	float ahead = 0;
};

/** Hedges and sacred figs, for whoever plants them. */
struct Hedge { Vec3 from, to; float height; };
struct BoTree { Vec3 at; float size; };                       // the size of its terrace; the tree is about 7.5 + size metres high

/** The middle of a clock face. Its hands (parts ClockHourHand, ClockMinuteHand) turn about the z axis of a part with this yaw. */
struct Dial { Vec3 at; float yaw; };

/**
 * Paint on the road: triangles to draw as thin worn thermoplastic (off white, roughness 0.75), 12 mm over the land, with a depth offset
 * towards the eye. `across` runs from 0 to 1 over the width of a line and `along` in metres from its start: break the paint up with noise
 * over these two, more where `wear` is high, and more in the wheel tracks of a zebra crossing.
 */
struct PaintVertex
{
	enum class Kind : uint8_t { Line, Zebra, StopLine };
	Vec3 at;
	float across = 0, along = 0, wear = 0;
	Kind kind = Kind::Line;
};

struct StreetPlaced : Placed
{
	std::vector<Curve> curves;
	std::vector<StreetLight> lights;
	std::vector<Signal> signals;
	std::vector<Hedge> hedges;
	std::vector<BoTree> boTrees;
	std::vector<Dial> dials;
	std::vector<PaintVertex> paint;
	std::vector<int32_t> paintIndex;
};

/** One square with everything in it. */
ORBITCORE_API StreetPlaced buildStreet(const StreetInput& in);
/** The same square seen from more than 250 m: poles, long walls and landmarks. No solids, wires, lights or paint. */
ORBITCORE_API StreetPlaced buildStreetFar(const StreetInput& in);

/** Parts that lie on the carriageway on purpose. */
constexpr bool liesOnRoad(StreetPart p) { return p == StreetPart::SpeedHump || p == StreetPart::ManholeCover; }
}
