#pragma once
// Puts parts into a room so that nothing stands in anything else, in a wall or in the way. Only for the files Inside*.cpp.
#include "OrbitCore/Inside.h"

#include <initializer_list>
#include <span>

namespace orbit::inside
{
/** A box in the axes of the room, y from the floor. */
struct Space { float x0, y0, z0, x1, y1, z1; };

/** A line along which parts stand side by side: it starts at x, z, and yaw is that of the parts. */
struct Line { float x, z, yaw, length; };

/** Parts that may follow each other: 0.9 m and 1.2 m wide ones. */
using Few = std::initializer_list<Inside>;
struct Bays { std::vector<Inside> narrow, wide; };

constexpr float Aisle = 0.95f;                                // a way for people

class Maker
{
public:
	Maker(const BuildingInfo::Room& room, uint32_t seed, const InsideGround& ground, Placed& out, InsideInfo& info);

	/** Puts a part at x, z of the room when there is room for it. y is the height of its origin. */
	bool put(Inside id, float x, float z, float yaw, float y = 0, float stretch = 1);
	/** Something that hangs on a wall, `s` metres along it, where one can see it. */
	bool hang(Inside id, const Line& wall, float s, float y);
	/** Fills a line with bays and stretches them by at most 5 percent. Gives the parts it put, from the start of the line. */
	std::vector<size_t> row(const Line& line, const Bays& bays, size_t most = 99);
	/** Something small on top of a part that is there already. `along` is metres from its middle. */
	bool onTop(size_t part, Inside id, float along);
	/** Tries up to `count` of the parts, at places by chance along the walls: posters, clocks and so on. */
	void decorate(Few parts, float y, int count);
	/** Tries to stand loose things on the floor along the walls, from the street inwards. */
	void along(Few parts, int count, float from, float to);

	/** Ground that stays free for people. */
	void way(float ax, float az, float bx, float bz);
	void customer(float x, float z, float yaw, bool sits = false);
	void keeper(float x, float z, float yaw, bool sits = false);
	void light();

	Line left(float from, float to) const { return {x0, from, -Pi / 2, to - from}; }
	Line right(float from, float to) const { return {x1, from, Pi / 2, to - from}; }
	Line back(float from, float to) const { return {from, z0, 0, to - from}; }
	bool free(const Space& s) const;
	const Part& part(size_t k) const { return out.parts[k]; }
	Vec3 local(Vec3 world) const;
	size_t last() const { return out.parts.size() - 1; }
	float yaw() const { return room.yaw; }

	Rng r;
	const InsideGround& ground;
	float x0, x1, z0, z1, high;                               // the ground that may be used, and the ceiling
	float door;                                               // the way in that the plan leads to
	Color colour;                                             // of the furniture

private:
	/** What put, hang and row do. `width` is what a bay counts as: trims that lean over its neighbours by some millimetres do not matter. */
	bool set(Inside id, float x, float z, float yaw, float y, float stretch, float width, bool hung);
	Vec3 world(Vec3 own) const;

	const BuildingInfo::Room& room;
	Placed& out;
	InsideInfo& info;
	std::vector<Space> taken, ways;
	size_t first, limit;
};

inline const InsideBounds& sizeOf(Inside id) { return InsideSizes[static_cast<size_t>(id)]; }

void plan(Maker& m, ShopKind kind);
}
