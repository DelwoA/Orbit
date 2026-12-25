#pragma once
// What the rules of the world hand to the game: modelled parts with a place, and simple shapes to bump into.
#include "OrbitCore/Math.h"

#include <vector>

namespace orbit
{
/** Each set has its own list of names, in the order of its enum, for example KitNames in Kit.h. The model is data/work/unreal/<set>/<name>.glb.
 *  Signs has no names: the number is a page of pictures. */
enum class PartSet : uint8_t { Kit, Street, Trees, Signs, Inside };

/** How far away a part is still drawn. */
enum class Range : uint8_t { Far, Middle, Near };             // always, about 250 m, about 70 m

struct Part
{
	PartSet set = PartSet::Kit;
	Range range = Range::Far;
	uint16_t id = 0;
	Vec3 at;                                                  // metres from the north west corner of the chunk; y is above the sea
	float yaw = 0;                                            // turns x towards z, about the vertical axis: applied last
	float pitch = 0;                                          // turns y towards z, about the part's own x axis: applied after the size
	Vec3 size{1, 1, 1};                                       // along the part's own axes, before it is turned
	Color colour;
	float wear = 0;                                           // 0 new, 1 very worn
	float seed = 0;                                           // 0 to 1, so that two equal parts do not look the same
	float extra = 0;                                          // what it means depends on the part
};

/** A box that people and vehicles cannot pass. */
struct Solid
{
	Vec3 at;                                                  // the middle, metres from the corner of the chunk
	Vec3 half;                                                // half its size along its own axes
	float yaw = 0;                                            // as in Part
	float pitch = 0;
};

struct Placed
{
	std::vector<Part> parts;
	std::vector<Solid> solids;
};

/** Where a point of a part, given in the part's own axes, ends up. */
inline Vec3 place(const Part& p, Vec3 own)
{
	const Vec3 s{own.x * p.size.x, own.y * p.size.y, own.z * p.size.z};
	const float cp = std::cos(p.pitch), sp = std::sin(p.pitch), cy = std::cos(p.yaw), sy = std::sin(p.yaw);
	const Vec3 t{s.x, s.y * cp - s.z * sp, s.y * sp + s.z * cp};
	return p.at + Vec3{t.x * cy - t.z * sy, t.y, t.x * sy + t.z * cy};
}
}
