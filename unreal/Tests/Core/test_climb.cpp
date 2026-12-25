#include "check.h"
#include "OrbitCore/Climb.h"

#include <vector>

using namespace orbit;

namespace
{
struct Box { Vec3 from, to; float speed = 0; };

/** A world of boxes on a floor at height 0. */
struct Yard
{
	std::vector<Box> boxes;

	bool inside(Vec3 p) const
	{
		if (p.y < 0) { return true; }
		for (const Box& b : boxes) { if (p.x > b.from.x && p.x < b.to.x && p.y > b.from.y && p.y < b.to.y && p.z > b.from.z && p.z < b.to.z) { return true; } }
		return false;
	}

	Solids solids() const
	{
		return {[this](Vec3 a, Vec3 b)
		{
			Touch best;
			float nearest = 1;
			const Vec3 d = b - a;
			const auto one = [&](const Box& box)
			{
				float in = 0, out = 1;
				Vec3 n;
				const float p[3] = {a.x, a.y, a.z}, w[3] = {d.x, d.y, d.z}, lo[3] = {box.from.x, box.from.y, box.from.z}, hi[3] = {box.to.x, box.to.y, box.to.z};
				for (int k = 0; k < 3; ++k)
				{
					if (std::abs(w[k]) < 1e-9f) { if (p[k] <= lo[k] || p[k] >= hi[k]) { return; } continue; }
					float t0 = (lo[k] - p[k]) / w[k], t1 = (hi[k] - p[k]) / w[k];
					if (t0 > t1) { std::swap(t0, t1); }
					if (t0 > in) { in = t0; n = Vec3{k == 0 ? 1.0f : 0, k == 1 ? 1.0f : 0, k == 2 ? 1.0f : 0} * (w[k] > 0 ? -1.0f : 1.0f); }
					out = std::min(out, t1);
				}
				if (in < out && in > 0 && in < nearest) { nearest = in; best = {true, a + d * in, n, box.speed}; }
			};
			one({{-100, -10, -100}, {100, 0, 100}});
			for (const Box& box : boxes) { one(box); }
			return best;
		},
		[this](Vec3 feet)
		{
			// A capsule, roughly: rings of 0.28 m at several heights.
			for (float h = 0.03f; h < 1.78f; h += 0.1f)
			{
				if (inside(feet + Vec3{0, h, 0})) { return false; }
				if (h < 0.2f || h > 1.6f) { continue; }
				for (int k = 0; k < 8; ++k) { const Vec2 r = turned(static_cast<float>(k) * Pi / 4) * 0.28f; if (inside(feet + Vec3{r.x, h, r.y})) { return false; } }
			}
			return true;
		}};
	}
};

struct Result { bool ended = false; ClimbWay last = ClimbWay::None; float seconds = 0; int inWall = 0; bool pulled = false; };

/** Goes on for at most `limit` seconds with the same wish, and counts the steps in which the hips or the head are inside something. */
Result run(Climb& c, const Yard& y, ClimbWish wish, float limit = 20)
{
	const Solids s = y.solids();
	Result r;
	while (c.going() && r.seconds < limit)
	{
		c.step(1.0f / 60, wish, s);
		r.seconds += 1.0f / 60;
		if (c.going()) { r.last = c.way(); }
		r.pulled |= c.way() == ClimbWay::Pull;
		r.inWall += y.inside(c.feet + Vec3{0, 0.95f, 0}) || y.inside(c.feet + Vec3{0, 1.6f, 0});
	}
	r.ended = !c.going();
	return r;
}

constexpr Vec2 North{0, 1};                      // towards larger z: every wall below stands at z 1
const ClimbWish Up{{0, 1}}, Nothing{};

/** The wall of a house at z 1, `high` metres, with a roof one can stand on. */
Yard house(float high) { return {{{{-5, 0, 1}, {5, high, 9}}}}; }
}

TEST(climb_a_garden_wall_is_vaulted_to_the_other_side)
{
	const Yard y{{{{-5, 0, 1}, {5, 1.1f, 1.15f}}}};
	Climb c;
	CHECK(c.start({0, 0, 0.5f}, North, y.solids()));
	CHECK(c.way() == ClimbWay::Vault);
	const Result r = run(c, y, Nothing, 3);
	CHECK(r.ended);
	CHECK(r.inWall == 0);
	CHECK(c.speed.z > 2);                                                      // on over it: there is nothing to stand on
	CHECK(y.solids().stands(c.feet));
}

TEST(climb_a_low_roof_ends_standing_on_it)
{
	const Yard y = house(1.1f);
	Climb c;
	CHECK(c.start({0, 0, 0.4f}, North, y.solids()));
	run(c, y, Nothing, 3);
	CHECK(!c.going());
	CHECK(c.feet.y > 1.1f && c.feet.y < 1.2f);
	CHECK(c.feet.z > 1.2f);
	CHECK(c.speed.z < 1.5f);
}

TEST(climb_edges_from_knee_to_jump_height_all_end_on_top)
{
	for (float high = 0.5f; high <= 3.3f; high += 0.1f)
	{
		const Yard y = house(high);
		Climb c;
		CHECK(c.start({0, 0, 0.45f}, North, y.solids()));
		const Result r = run(c, y, Up, 6);
		CHECK(r.ended);
		CHECK(r.inWall == 0);
		CHECK(std::abs(c.feet.y - high) < 0.1f);
		CHECK(y.solids().stands(c.feet));
	}
}

TEST(climb_up_a_two_storey_shop_to_its_roof)
{
	const Yard y = house(7.2f);
	Climb c;
	CHECK(c.start({0, 0, 0.45f}, North, y.solids()));
	CHECK(c.way() == ClimbWay::Wall);
	const Result r = run(c, y, Up);
	CHECK(r.ended);
	CHECK(r.pulled);
	CHECK(r.inWall == 0);
	CHECK(std::abs(c.feet.y - 7.2f) < 0.1f);
}

TEST(climb_stops_under_a_window_hood_and_goes_round_it)
{
	Yard y = house(7.2f);
	y.boxes.push_back({{-0.8f, 3.0f, 0.45f}, {0.8f, 3.1f, 1}});
	Climb c;
	CHECK(c.start({0, 0, 0.5f}, North, y.solids()) && c.way() == ClimbWay::Wall);
	Result r = run(c, y, Up, 5);
	CHECK(!r.ended);
	CHECK(r.inWall == 0);
	CHECK(c.feet.y + 1.75f < 3.0f);
	r = run(c, y, {{1, 0}}, 2.5f);
	CHECK(r.inWall == 0);
	const float aside = c.feet.x;
	CHECK(std::abs(aside) > 1.1f);
	r = run(c, y, Up);
	CHECK(r.ended && r.inWall == 0);
	CHECK(std::abs(c.feet.y - 7.2f) < 0.1f);
}

TEST(climb_hangs_when_there_is_no_room_above_and_lets_go)
{
	Yard y = house(2.6f);
	y.boxes.push_back({{-5, 3.3f, 0.9f}, {5, 3.5f, 9}});                       // a slab 0.7 m above the edge
	Climb c;
	CHECK(c.start({0, 0, 0.5f}, North, y.solids()));
	const Result r = run(c, y, Up, 4);
	CHECK(!r.ended);
	CHECK(r.last == ClimbWay::Hang && !r.pulled);
	CHECK(c.hold);
	c.step(0.02f, {{0, 0}, true}, y.solids());
	CHECK(!c.going());
	CHECK(c.speed.z < -2);                                                     // away from the wall
	CHECK(y.solids().stands(c.feet));
}

TEST(climb_along_an_edge_stops_where_it_ends)
{
	const Yard y{{{{-2, 0, 1}, {2, 2.6f, 9}}}};
	Climb c;
	CHECK(c.start({0, 0, 0.5f}, North, y.solids()));
	run(c, y, Nothing, 1);
	CHECK(c.way() == ClimbWay::Hang);
	run(c, y, {{1, 0}}, 8);
	CHECK(c.way() == ClimbWay::Hang);
	CHECK(std::abs(c.feet.x) > 1.4f && std::abs(c.feet.x) <= 1.75f);
	CHECK(std::max(std::abs(c.left.x), std::abs(c.right.x)) < 2);              // both hands still on the wall
}

TEST(climb_from_a_roof_down_to_the_ground)
{
	const Yard y = house(5);
	const Solids s = y.solids();
	Climb c;
	CHECK(!c.lower({0, 5.02f, 4}, {0, -1}, s));                                // far from the edge
	CHECK(c.lower({0, 5.02f, 1.4f}, {0, -1}, s));
	CHECK(c.way() == ClimbWay::Hang);
	const Result r = run(c, y, {{0, -1}});
	CHECK(r.ended);
	CHECK(r.inWall == 0);
	CHECK(c.feet.y < 0.2f);
	CHECK(s.stands(c.feet + Vec3{0, 0.03f, 0}));
}

TEST(climb_refuses_what_cannot_be_climbed)
{
	Climb c;
	const Yard empty;
	CHECK(!c.start({0, 0, 0}, North, empty.solids()));
	CHECK(!c.start({0, 0, 0}, {}, empty.solids()));
	const Yard post{{{{-0.08f, 0, 0.6f}, {0.08f, 3, 0.76f}}}};
	CHECK(!c.start({0, 0, 0}, North, post.solids()));                          // too thin for two hands side by side
	const Yard bus{{{{-5, 0, 0.6f}, {5, 1.1f, 3}, 6}}};
	CHECK(!c.start({0, 0, 0}, North, bus.solids()));
	Yard low = house(1.0f);
	low.boxes.push_back({{-5, 1.9f, 1}, {5, 6, 9}});                           // a gap of 0.9 m: a body does not fit
	CHECK(!c.start({0, 0, 0.5f}, North, low.solids()));
	CHECK(!c.going());
}

TEST(climb_falls_when_the_edge_drives_away)
{
	Yard y = house(2.6f);
	Climb c;
	CHECK(c.start({0, 0, 0.5f}, North, y.solids()));
	run(c, y, Nothing, 1);
	CHECK(c.way() == ClimbWay::Hang);
	y.boxes.clear();
	c.step(1.0f / 60, Nothing, y.solids());
	CHECK(!c.going());
}
