#pragma once
// What a square looks like to the rules of the street: the land, the roads and what already stands somewhere. Places are metres from
// the north west corner of the square, x to the east and y (of a Vec2) to the south.
#include "OrbitCore/Street.h"

namespace orbit
{
/** The ground a thing covers. */
struct Flat
{
	Vec2 at, half;
	float yaw = 0;
};
bool meet(const Flat& a, const Flat& b);

/** Mixes numbers to a seed, so that a thing looks the same whatever else is in the square. */
uint64_t seedOf(uint64_t a, uint64_t b, uint64_t c = 0);

class StreetSite
{
public:
	struct House { Flat box; int kind; int row; };
	struct Way { int edge; std::vector<Vec2> p; std::vector<float> s; float half; int rank; bool oneway; float total() const { return s.back(); } };
	struct OnWay { Vec2 at, along; };                         // a point of a road and the direction of its points there
	enum HouseKind { House_, Shop, Office, Warehouse, Shed, Temple, Supermarket, School, Fuel };       // as in pipeline/buildings.py

	explicit StreetSite(const StreetInput& in);

	Vec2 local(float x, float z) const { return {x - corner.x, z - corner.y}; }
	bool inside(Vec2 p, float margin = 0) const { return p.x >= margin && p.y >= margin && p.x < ChunkSize - margin && p.y < ChunkSize - margin; }
	float ground(Vec2 p) const { return land.at(p.x, p.y); }
	/** Metres from a place to the nearest road edge, negative on the road, at most 8. Bridges do not count. */
	float gap(Vec2 p) const;
	/** The nearest place that is at least `least` metres from the road: the map files and the road graph round their bends a little differently. */
	Vec2 offRoad(Vec2 p, float least) const;
	bool underBridge(Vec2 p) const;
	bool wet(Vec2 p) const;
	/** Whether the map has paved ground here: a pavement or the yard of a shop. */
	bool paved(Vec2 p) const;
	int count(Vec2 p, float reach, bool shopsOnly) const;
	const House* closest(Vec2 p, float reach, int kind) const;
	OnWay on(const Way& w, float s) const;

	/** Whether something can stand here: inside the square, beside the road, on dry land, clear of houses, walls, gates and other things. */
	bool free(const Flat& f, float fromRoad = 0.12f, float margin = 3.5f) const;
	bool onHouse(const Flat& f) const;
	void take(const Flat& f) { taken.push_back(f); }

	Vec2 corner;
	HeightField land;
	std::vector<House> houses;
	std::vector<Way> ways;                                    // roads on the ground near this square

private:
	struct Piece { Vec2 a, b; float half; };
	static constexpr int Cells = 22;
	static constexpr float CellSize = 16.0f, Around = 48.0f, Seen = 8.0f;

	std::span<const uint8_t> ctrl;
	std::span<const float> level;
	std::vector<Piece> pieces, bridges;
	std::vector<std::vector<int>> grid;
	std::vector<Flat> taken;
};
}
