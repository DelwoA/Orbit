// Climbing on the houses of the real map. Skipped when the map is not there.
// ORBIT_CLIMB_AT="x z yaw" prints what the climber feels and does at one place; the yaw is the way he looks, in degrees from east to south.
#include "OrbitCore/Building.h"
#include "OrbitCore/Climb.h"
#include "check.h"
#include "test_building_help.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>

using namespace orbit;

namespace
{
/** The solids of one square, each turned as the game turns it. */
struct Town
{
	Arrays map;                                                                    // `land` looks into it
	std::vector<Solid> boxes;
	HeightField land;

	static Vec3 into(const Solid& s, Vec3 d)
	{
		const float cy = std::cos(s.yaw), sy = std::sin(s.yaw), cp = std::cos(s.pitch), sp = std::sin(s.pitch);
		const float along = -d.x * sy + d.z * cy;
		return {d.x * cy + d.z * sy, d.y * cp + along * sp, -d.y * sp + along * cp};
	}
	static Vec3 back(const Solid& s, Vec3 d) { Part p; p.yaw = s.yaw; p.pitch = s.pitch; return place(p, d); }
	float ground(Vec3 p) const { return land.at(p.x, p.z); }

	Touch ray(Vec3 a, Vec3 b) const
	{
		Touch best;
		const Vec3 way = b - a;
		float nearest = 1.0001f;
		for (int k = 1; k <= 20; ++k)
		{
			const float u = static_cast<float>(k) / 20;
			const Vec3 p = a + way * u;
			if (p.y < ground(p)) { nearest = u; best = {true, {p.x, ground(p), p.z}, {0, 1, 0}}; break; }
		}
		for (const Solid& s : boxes)
		{
			const Vec3 from = into(s, a - s.at), d = into(s, way);
			const float p[3] = {from.x, from.y, from.z}, w[3] = {d.x, d.y, d.z}, h[3] = {s.half.x, s.half.y, s.half.z};
			float in = -1, out = 1;
			int side = -1;
			bool misses = false;
			for (int k = 0; k < 3 && !misses; ++k)
			{
				if (std::abs(w[k]) < 1e-9f) { misses = std::abs(p[k]) >= h[k]; continue; }
				const float t0 = (-(w[k] > 0 ? h[k] : -h[k]) - p[k]) / w[k], t1 = ((w[k] > 0 ? h[k] : -h[k]) - p[k]) / w[k];
				if (t0 > in) { in = t0; side = k; }
				out = std::min(out, t1);
			}
			if (misses || in >= out || out <= 0 || in >= nearest) { continue; }
			nearest = std::max(in, 0.0f);
			if (in < 0 || side < 0) { return {true, a, {}}; }                          // it began inside something
			const float turn = w[side] > 0 ? -1.0f : 1.0f;
			best = {true, a + way * in, back(s, {side == 0 ? turn : 0, side == 1 ? turn : 0, side == 2 ? turn : 0})};
		}
		return best;
	}
	bool inside(Vec3 p) const
	{
		for (const Solid& s : boxes)
		{
			const Vec3 d = into(s, p - s.at);
			if (std::abs(d.x) < s.half.x && std::abs(d.y) < s.half.y && std::abs(d.z) < s.half.z) { return true; }
		}
		return false;
	}
	bool stands(Vec3 feet) const
	{
		for (float h = 0.08f; h < 1.8f; h += 0.12f)
		{
			if (inside(feet + Vec3{0, h, 0})) { return false; }
			if (h < 0.2f || h > 1.6f) { continue; }
			for (int k = 0; k < 8; ++k) { const Vec2 r = turned(static_cast<float>(k) * Pi / 4) * 0.28f; if (inside(feet + Vec3{r.x, h, r.y})) { return false; } }
		}
		return true;
	}
	Solids solids() const { return {[this](Vec3 a, Vec3 b) { return ray(a, b); }, [this](Vec3 p) { return stands(p); }}; }
};

bool load(int cx, int cz, Town& out, BuildingInfo& info)
{
	const std::string file = building_test::chunkFile(cx, cz);
	Arrays& a = out.map;
	if (!std::filesystem::exists(file) || !building_test::load(file, a)) { return false; }
	out.land = HeightField{a.floats("height")};
	const HeightFn ground = [&out](float x, float z) { return out.land.at(std::clamp(x, 0.0f, 255.99f), std::clamp(z, 0.0f, 255.99f)); };
	const std::span<const float> rows = a.floats("bld");
	Placed made;
	for (size_t n = 0; n + Building::Columns <= rows.size(); n += Building::Columns)
	{
		build(Building::read(rows.subspan(n, Building::Columns)), a.floats("rects"), a.ints("signs"), {static_cast<float>(cx) * ChunkSize, 0, static_cast<float>(cz) * ChunkSize}, ground, BuildingDetail::Full, made, info);
	}
	out.boxes = std::move(made.solids);
	return true;
}

const char* const Ways[] = {"none", "vault", "jump", "hang", "pull", "wall"};
}

TEST(climb_real_place)
{
	const char* asked = std::getenv("ORBIT_CLIMB_AT");
	float x = 0, z = 0, yaw = 0;
	if (!asked || std::sscanf(asked, "%f %f %f", &x, &z, &yaw) != 3) { return; }
	const int cx = static_cast<int>(std::floor(x / ChunkSize)), cz = static_cast<int>(std::floor(z / ChunkSize));
	Town t;
	BuildingInfo info;
	CHECK(load(cx, cz, t, info));
	Vec3 at{x - static_cast<float>(cx) * ChunkSize, 0, z - static_cast<float>(cz) * ChunkSize};
	const Vec2 way = turned(yaw * Pi / 180);
	const Vec3 w{way.x, 0, way.y};
	// Walks up to the wall.
	at.y = t.ground(at);
	for (int k = 0; k < 100 && !t.ray(at + Vec3{0, 0.95f, 0}, at + Vec3{0, 0.95f, 0} + w * 0.4f).hit; ++k) { at += w * 0.05f; const Touch f = t.ray(at + Vec3{0, 0.6f, 0}, at - Vec3{0, 1, 0}); if (f.hit) { at.y = f.at.y; } }
	std::printf("  %zu boxes, feet at %.2f %.2f %.2f, ground %.2f\n", t.boxes.size(), at.x, at.y, at.z, t.ground(at));
	for (float h = 0.25f; h < 11; h += 0.25f)
	{
		const Vec3 p = at + Vec3{0, h, 0} - w * 0.6f;
		const Touch f = t.ray(p, p + w * 2);
		if (f.hit) { std::printf("  height %.2f: %.2f m in front, normal %.2f %.2f %.2f\n", h, length(f.at - p) - 0.6f, f.normal.x, f.normal.y, f.normal.z); }
		else { std::printf("  height %.2f: free\n", h); }
	}
	for (const Solid& s : t.boxes) { if (length(s.at.flat() - at.flat()) < 3 + std::max(s.half.x, s.half.z)) { std::printf("  box %.2f %.2f %.2f, half %.2f %.2f %.2f, yaw %.2f\n", s.at.x, s.at.y - at.y, s.at.z, s.half.x, s.half.y, s.half.z, s.yaw); } }
	Climb c;
	const Solids s = t.solids();
	std::printf("  starts: %d, %s\n", c.start(at, way, s), Ways[static_cast<int>(c.way())]);
	ClimbWay was = ClimbWay::None;
	for (int k = 0; k < 60 * 25 && c.going(); ++k)
	{
		c.step(1.0f / 60, {{0, 1}}, s);
		if (c.way() != was || k % 120 == 0) { std::printf("  %.1f s: %s, %.2f m up\n", k / 60.0, Ways[static_cast<int>(c.way())], c.feet.y - at.y); was = c.way(); }
	}
}

TEST(climb_real_houses_never_ends_in_a_wall)
{
	Town all;
	BuildingInfo info;
	if (!load(-9, -2, all, info)) { std::printf("  no map here, skipped\n"); return; }          // Piliyandala, by the clock tower
	int starts = 0, high = 0, inWall = 0, noRoom = 0;
	for (int n = 0; n < 1200; ++n)
	{
		Vec3 at{12.0f + static_cast<float>(n % 30) * 8, 0, 12.0f + static_cast<float>(n / 30 % 10) * 24};
		const Vec2 way = turned(static_cast<float>(n / 300) * Pi / 2 + 0.6f);
		Town t;                                                                               // only what is near, else this takes minutes
		t.land = all.land;
		for (const Solid& s : all.boxes) { if (length(s.at.flat() - at.flat()) < 12 + length(s.half)) { t.boxes.push_back(s); } }
		at.y = t.ground(at);
		const Touch front = t.ray(at + Vec3{0, 1, 0}, at + Vec3{way.x * 8, 1, way.y * 8});
		if (!front.hit || front.normal == Vec3{}) { continue; }
		at = front.at - Vec3{way.x * 0.6f, 1, way.y * 0.6f};
		const Touch floor = t.ray(at + Vec3{0, 0.8f, 0}, at - Vec3{0, 1, 0});
		if (floor.hit) { at.y = floor.at.y; }
		const Solids s = t.solids();
		Climb c;
		int inside = 0;
		if (!t.stands(at) || !c.start(at, way, s)) { continue; }
		++starts;
		for (int k = 0; k < 60 * 20 && c.going(); ++k)
		{
			c.step(1.0f / 60, {{0, 1}}, s);
			const bool in = t.inside(c.feet + Vec3{0, 0.95f, 0}) || t.inside(c.feet + Vec3{0, 1.6f, 0});
			if (in && !inside++) { std::printf("  inside: %s %.2f done, %.2f up, at %.1f %.1f %.1f\n", Ways[static_cast<int>(c.way())], c.done, c.feet.y - at.y, at.x - 2304, at.z - 512, std::atan2(way.y, way.x) * 180 / Pi); }
		}
		inWall += inside > 0;
		if (c.going()) { continue; }                                                          // under a hood or a balcony, where he has to go round
		high += c.feet.y - at.y > 5;
		if (!t.stands(c.feet)) { ++noRoom; std::printf("  no room: %.2f up, speed %.1f, at %.1f %.1f %.1f\n", c.feet.y - at.y, length(c.speed), at.x - 2304, at.z - 512, std::atan2(way.y, way.x) * 180 / Pi); }
	}
	std::printf("  %d climbs, %d of them higher than 5 m\n", starts, high);
	CHECK(starts > 50);
	CHECK(high > 5);
	CHECK(inWall == 0);
	CHECK(noRoom == 0);
}
