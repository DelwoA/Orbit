#pragma once
// What a square looks like to the rules of the plants, and the tools they share. Places are metres from the north west corner of the
// square, x to the east and y (of a Vec2) to the south.
#include "OrbitCore/Trees.h"

namespace orbit::trees
{
using T = TreePart;

inline const TreeShape& shapeOf(T p) { return TreeShapes[static_cast<size_t>(p)]; }
inline Vec3 up(Vec2 p, float y) { return {p.x, y, p.y}; }
inline float angleOf(Vec2 d) { return std::atan2(d.y, d.x); }
/** The yaw of a part whose +z looks in this direction. */
inline float facing(Vec2 d) { return std::atan2(-d.x, d.y); }

/** Slow noise from 0 to 1 over the world, with spots of about `metres`. */
float noise(Vec2 world, float metres, uint32_t salt);

struct Box
{
	Vec2 at, half;
	float yaw = 0;
	/** Metres from a point to its edge; negative inside. */
	float gap(Vec2 p) const;
};

/** Numbers of things, sorted by the cells they touch: whatever is within `margin` of a point is in the cell of that point. */
class Cells
{
public:
	Cells(float size, float margin) : size_(size), margin_(margin), across(static_cast<int>(std::ceil(ChunkSize / size))), all(static_cast<size_t>(across * across)) {}
	void add(int number, Vec2 low, Vec2 high);
	std::span<const int> near(Vec2 p) const;

private:
	int cell(float v) const { return std::clamp(static_cast<int>(std::floor(v / size_)), 0, across - 1); }
	float size_, margin_;
	int across;
	std::vector<std::vector<int>> all;
};

/** The paddies are cut into plots with bunds between them. */
struct Plot
{
	enum class Stage : uint8_t { Young, Green, Ripe, Fallow, Marsh };
	static constexpr float Long = 24, Wide = 16, Bund = 0.8f;
	Vec2 inside;                                              // where the point lies in it, 0 to Long + Bund and 0 to Wide + Bund
	float yaw = 0;
	uint64_t seed = 0;
	Stage stage = Stage::Green;
	bool onBund() const { return inside.x > Long || inside.y > Wide; }
};
Plot plotAt(Vec2 world);

class Site
{
public:
	enum Kind { House, Shop, Office, Warehouse, Shed, Temple, Supermarket, School, Fuel };       // as in pipeline/buildings.py
	struct Home { Box box; float low, top; int kind, row, front, floors; float gap; uint32_t seed; };
	struct Wall { Vec2 a, b; int style; float high; int seed; };
	struct Mark { int what; Vec2 at; float y, yaw, size; };

	Site(const Arrays& chunk, int cx, int cz);

	/** A seed for a place in the world, to 10 cm: a plant looks the same whatever else is in the square. */
	Rng seed(Vec2 p, uint64_t what) const;
	Vec2 world(Vec2 p) const { return p + corner; }
	bool inside(Vec2 p, float margin) const { return p.x >= margin && p.y >= margin && p.x <= ChunkSize - margin && p.y <= ChunkSize - margin; }
	float ground(Vec2 p) const { return land.at(p.x, p.y); }
	/** The way up and how steep it is. */
	Vec2 slope(Vec2 p) const;
	/** Metres from a place to the edge of the road, negative on it; at most 4 either way. */
	float road(Vec2 p) const { return -distance(p, 0); }
	/** The same for paved yards. */
	float yard(Vec2 p) const { return -distance(p, 2); }
	/** Whether a circle touches a road. */
	bool overRoad(Vec2 p, float radius) const;
	float cover(Vec2 p) const { return soilAt(p, 0); }          // 0 to 1: under trees
	float paddy(Vec2 p) const { return soilAt(p, 1); }
	float bare(Vec2 p) const { return soilAt(p, 2); }
	bool paddyNear(Vec2 p, float reach) const;
	/** How deep the water is here; negative: how far the ground is above it; -100 where there is none. */
	float depth(Vec2 p) const;
	bool waterNear(Vec2 p, float reach) const;
	/** Metres to the nearest house, at most 12. */
	float house(Vec2 p, const Home** which = nullptr) const;
	const Home* nearest(Vec2 p, float reach, int kind) const;
	/** Metres to the nearest garden wall, at most 3, and where on it. */
	float wall(Vec2 p, Vec2* on = nullptr) const;
	/** Before the front of a house, where its porch, its steps and its door are; or in the way in through a gate. */
	bool inTheWay(Vec2 p, float radius) const;
	/** The height of the underside of a viaduct above this place, or 1e9. */
	float deck(Vec2 p, float radius) const;

	Vec2 corner;
	HeightField land;
	std::vector<Home> homes;
	std::vector<Wall> walls;
	std::vector<Mark> marks;
	std::vector<Box> porches, gates;                           // where nothing with a trunk may stand
	std::vector<Vec2> poles;
	Cells homeCells{16, 13}, wallCells{8, 3}, wayCells{16, 4};

private:
	float distance(Vec2 p, int channel) const;
	float soilAt(Vec2 p, int channel) const;
	std::span<const uint8_t> ctrl, soil;
	std::span<const float> level;
	std::vector<float> decks;                                 // the lowest deck over each cell of 4 m
};

/** Where plants stand already. */
class Taken
{
public:
	bool free(Vec2 p, float radius, float gap) const;
	void add(Vec2 p, float radius);

private:
	struct Round { Vec2 at; float radius; };
	std::vector<Round> all;
	Cells cells{8, 4};
};

/** Puts plants on the land of one square. */
class Planter
{
public:
	Planter(const TreesInput& input, bool distant) : in(input), far(distant), site(input.chunk, input.cx, input.cz) {}
	Placed build();

private:
	struct Tree { T id; Vec2 at; float size; };               // for what lies under it

	// Trees.cpp
	void trees();
	void canopy();
	void bigTree(Vec2 at, float height, float turn, int species);
	bool plant(T id, Vec2 at, float height, float turn, Rng& r, bool fit = true);
	bool fits(T id, Vec2 at, float size, float wide) const;
	bool trunkFree(Vec2 at, float radius) const;
	void row(T id, Vec2 at, float height, Rng& r);
	void boTrees();
	void palmsAtFronts();

	// TreesGarden.cpp
	void readSolids();
	void shrubs();
	void hedges();
	void homes();
	void alongWalls();
	void onParts();
	void litter();
	void flowerBed(Vec2 from, Vec2 to, float back, uint64_t key);

	// TreesWild.cpp
	void undergrowth();
	void paddies();
	void water();

	/** The highest thing one can stand on here, or 1e9 when something high is in the way. */
	float standing(Vec2 p, float radius) const;
	/** Whether something without a trunk fits: off the road, out of houses, walls, doorways and other plants. */
	bool room(T id, Vec2 p, float size, float fromRoad = 0.35f) const;
	void put(T id, Vec3 at, float yaw, Range range, Vec3 size, Color colour, float wear, float pitch = 0);
	/** On the ground, sunk where the ground falls away; litter lies along the slope. */
	void small(T id, Vec2 p, float size, Rng& r, Range range, float wear = 0.1f);
	bool grow(T id, Vec2 p, float size, Rng& r, Range range, float fromRoad = 0.35f, float wear = 0.1f);
	Color tint(T id, Rng& r) const;

	const TreesInput& in;
	const bool far;
	Site site;
	Placed out;
	Taken taken, trunks;
	std::vector<Tree> planted;
	Taken crowns;                                             // of the big trees, the same from near and far
	std::vector<Box> doorways, blocks;
	std::vector<float> blockTop, blockLow;
	Cells blockCells{8, 2}, doorCells{16, 2};
};
}
