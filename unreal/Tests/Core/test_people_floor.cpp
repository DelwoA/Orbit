// What people stand on before the shops of the real map: landings, steps and pavements. The part with the map is skipped when the map is not there.
#include "../../Source/Orbit/Private/OrbitPeopleFloor.h"
#include "OrbitCore/Building.h"
#include "check.h"
#include "test_building_help.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace orbit;
using OrbitPeopleFloor::FDown;

namespace
{
/** Boxes on level or real land, looked at from above. */
struct Ground
{
	std::vector<Solid> boxes;
	HeightFn land = [](float, float) { return 0.0f; };

	static Vec3 into(const Solid& s, Vec3 d)
	{
		const float cy = std::cos(s.yaw), sy = std::sin(s.yaw), cp = std::cos(s.pitch), sp = std::sin(s.pitch), along = -d.x * sy + d.z * cy;
		return {d.x * cy + d.z * sy, d.y * cp + along * sp, -d.y * sp + along * cp};
	}
	bool inside(Vec3 p) const
	{
		return std::any_of(boxes.begin(), boxes.end(), [p](const Solid& s) { const Vec3 d = into(s, p - s.at); return std::abs(d.x) < s.half.x && std::abs(d.y) < s.half.y && std::abs(d.z) < s.half.z; });
	}
	FDown down(float x, float z, float from, float to) const
	{
		FDown best;
		if (inside({x, from, z})) { best.bInside = true; return best; }
		best.Y = to;
		if (const float y = land(x, z); y <= from && y >= to) { best = {true, false, y, 1}; }
		for (const Solid& s : boxes)
		{
			const Vec3 a = into(s, Vec3{x, from, z} - s.at), w = into(s, {0, to - from, 0});
			const float p[3] = {a.x, a.y, a.z}, d[3] = {w.x, w.y, w.z}, h[3] = {s.half.x, s.half.y, s.half.z};
			float in = 0, out = 1, up = 0;
			for (int k = 0; k < 3; ++k)
			{
				if (std::abs(d[k]) < 1e-6f) { if (std::abs(p[k]) >= h[k]) { out = -1; } continue; }
				const float t = (-std::copysign(h[k], d[k]) - p[k]) / d[k];
				if (t > in) { in = t; up = std::abs(d[k]) / (from - to); }
				out = std::min(out, (std::copysign(h[k], d[k]) - p[k]) / d[k]);
			}
			if (in < out && from + (to - from) * in > best.Y) { best = {true, false, from + (to - from) * in, up}; }
		}
		return best;
	}
	/** Where the feet of somebody are whom the rules have at this place. */
	float feet(float x, float z) const
	{
		FDown found;
		const float y = land(x, z);
		return OrbitPeopleFloor::Find(y, [&](float dx, float dz, float from, float to) { return down(x + dx, z + dz, from, to); }, found) ? found.Y : y;
	}
};

Solid box(Vec3 lo, Vec3 hi, float yaw = 0) { return {(lo + hi) * 0.5f, (hi - lo) * 0.5f, yaw, 0}; }
}

TEST(people_floor_steps_landings_and_walls)
{
	Ground g;
	CHECK_NEAR(g.feet(0, 0), 0, 0.001);
	g.boxes = {box({-2, -1, -2}, {2, 0.15f, 2})};
	CHECK_NEAR(g.feet(0, 0), 0.15, 0.001);                                         // a pavement
	g.boxes = {box({-2, -1, -2}, {2, 0.9f, 2}), box({-2, -1, 2}, {2, 0.6f, 2.31f}), box({-2, -1, 2.31f}, {2, 0.3f, 2.62f})};
	CHECK_NEAR(g.feet(0, 0), 0.9, 0.001);                                          // a landing of ninety centimetres
	CHECK_NEAR(g.feet(0, 1.95f), 0.9, 0.001);                                      // its edge
	CHECK_NEAR(g.feet(1.95f, -1.95f), 0.9, 0.001);                                 // its corner
	CHECK_NEAR(g.feet(0, 2.15f), 0.6, 0.001);                                      // the steps before it
	CHECK_NEAR(g.feet(0, 2.45f), 0.3, 0.001);
	CHECK_NEAR(g.feet(0, 3), 0, 0.001);
	for (const float yaw : {0.0f, 0.5f, 0.785f, 1.57f})
	{
		g.boxes = {box({-3, -1, -0.1f}, {3, 1.2f, 0.1f}, yaw)};
		CHECK_NEAR(g.feet(0, 0), 0, 0.001);                                        // nobody stands on a garden wall
	}
	g.boxes = {box({-3, -1, -3}, {3, 6, 3})};
	CHECK_NEAR(g.feet(0, 0), 0, 0.001);                                            // in a house without a room there is no better place
	g.boxes = {box({-3, 2.6f, -3}, {3, 2.8f, 3})};
	CHECK_NEAR(g.feet(0, 0), 0, 0.001);                                            // under an awning
}

TEST(people_floor_before_the_shops_of_the_map)
{
	int places = 0, high = 0, sunk = 0, hang = 0, shops = 0;
	float highest = 0;
	for (int cx = -11; cx <= -7; ++cx)
	{
		for (int cz = -4; cz <= -1; ++cz)
		{
			Arrays a;
			if (!building_test::load(building_test::chunkFile(cx, cz), a)) { continue; }
			const HeightField field{a.floats("height")};
			Ground g;
			g.land = [&field](float x, float z) { return field.at(std::clamp(x, 0.0f, 255.99f), std::clamp(z, 0.0f, 255.99f)); };
			const std::span<const float> rows = a.floats("bld");
			Placed made;
			BuildingInfo info;
			for (size_t n = 0; n + Building::Columns <= rows.size(); n += Building::Columns)
			{
				build(Building::read(rows.subspan(n, Building::Columns)), a.floats("rects"), a.ints("signs"), {static_cast<float>(cx) * ChunkSize, 0, static_cast<float>(cz) * ChunkSize}, g.land, BuildingDetail::Full, made, info);
			}
			g.boxes = std::move(made.solids);
			for (const BuildingInfo::Shop& shop : info.shops)
			{
				if (shop.foot.x < 8 || shop.foot.z < 8 || shop.foot.x > 248 || shop.foot.z > 248) { continue; }
				++shops;
				Ground near;                                                       // only what stands close, or this takes a minute
				near.land = g.land;
				std::copy_if(g.boxes.begin(), g.boxes.end(), std::back_inserter(near.boxes), [&shop](const Solid& s) { return length(s.at.flat() - shop.foot.flat()) < 12 + length(Vec2{s.half.x, s.half.z}); });
				const Vec2 out{-std::sin(shop.yaw), std::cos(shop.yaw)}, along{out.y, -out.x};
				for (float u = -0.4f; u <= 0.41f; u += 0.2f)
				{
					for (float far = 0.35f; far < std::min(shop.room, 4.0f); far += 0.15f)
					{
						const Vec2 p = shop.foot.flat() + out * far + along * (u * shop.width);
						const float land = near.land(p.x, p.y), feet = near.feet(p.x, p.y);
						const FDown under = near.down(p.x, p.y, feet + 0.05f, feet - 0.05f);
						// Somebody needs room here: a place under a wall or a pillar is for nobody.
						bool room = false;
						for (float up = 0.05f; up < 1.95f && !room; up += 0.05f) { room = !near.inside({p.x, land + up, p.y}) && !near.inside({p.x, land + up + 0.8f, p.y}) && !near.inside({p.x, land + up + 1.5f, p.y}); }
						if (!room) { continue; }
						++places;
						high += feet > land + 0.55f;
						highest = std::max(highest, feet - land);
						if (near.inside({p.x, feet + 0.06f, p.y}))
						{
							if (++sunk <= 5) { std::printf("  sunk at %.1f, %.1f: %.2f above the land\n", p.x + static_cast<float>(cx) * ChunkSize, p.y + static_cast<float>(cz) * ChunkSize, feet - land); }
						}
						else if (!under.bHit) { ++hang; }
					}
				}
			}
		}
	}
	if (shops == 0) { return; }
	std::printf("  %d shops, %d places, %d of them on a landing over 55 cm, the highest %.2f m; %d sunk, %d in the air\n", shops, places, high, highest, sunk, hang);
	CHECK(high > 100);
	CHECK(sunk == 0);
	CHECK(hang == 0);
}
