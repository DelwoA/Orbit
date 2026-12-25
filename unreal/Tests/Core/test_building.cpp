#include "check.h"
#include "test_building_help.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <map>

using namespace orbit;

namespace
{
struct Built
{
	Building b;
	std::vector<float> rects;                                 // centre x, z and half sizes, in world metres
	Placed out;
	BuildingInfo info;
};

Vec2 own(const Building& b, Vec3 corner, Vec3 p)               // to the building's own axes
{
	const Vec2 d = p.flat() - (b.at - corner).flat(), x = turned(b.angle);
	return {dot(d, x), cross(x, d)};
}

/** A part as a box in the building's own axes: everything stands square to those. */
struct Seen { Vec3 lo, hi; Kit id; const Part* part; };
Seen seen(const Building& b, Vec3 corner, const Part& p)
{
	const KitBounds& k = KitSizes[p.id];
	Seen s{{1e9f, 1e9f, 1e9f}, {-1e9f, -1e9f, -1e9f}, static_cast<Kit>(p.id), &p};
	for (int i = 0; i < 8; ++i)
	{
		const Vec3 q = place(p, {i & 1 ? k.hi.x : k.lo.x, i & 2 ? k.hi.y : k.lo.y, i & 4 ? k.hi.z : k.lo.z});
		const Vec2 o = own(b, corner, q);
		s.lo = {std::min(s.lo.x, o.x), std::min(s.lo.y, q.y), std::min(s.lo.z, o.y)};
		s.hi = {std::max(s.hi.x, o.x), std::max(s.hi.y, q.y), std::max(s.hi.z, o.y)};
	}
	return s;
}

bool finite(Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
bool finite(const Built& h)
{
	bool ok = true;
	for (const Part& p : h.out.parts)
	{
		ok = ok && p.id < KitCount && KitNames[p.id][0] != 0 && finite(p.at) && finite(p.size) && std::isfinite(p.yaw) && std::isfinite(p.pitch) && finite(Vec3{p.colour.r, p.colour.g, p.colour.b}) && std::isfinite(p.extra);
		ok = ok && p.size.x > 0 && p.size.y > 0 && p.size.z > 0 && p.wear >= 0 && p.wear <= 1 && p.seed >= 0 && p.seed <= 1;
	}
	for (const Solid& s : h.out.solids) { ok = ok && finite(s.at) && finite(s.half) && std::isfinite(s.yaw) && std::isfinite(s.pitch) && s.half.x > 0 && s.half.y > 0 && s.half.z > 0; }
	return ok;
}

using Land = std::function<float(float, float)>;
Built make(Building b, std::vector<float> rects, const Land& land, BuildingDetail detail = BuildingDetail::Full, std::vector<int32_t> signs = {})
{
	Built h{b, std::move(rects), {}, {}};
	h.b.rectCount = static_cast<int>(h.rects.size() / 4);
	h.b.signCount = static_cast<int>(signs.size());
	build(h.b, h.rects, signs, {}, land, detail, h.out, h.info);
	return h;
}

/** Many buildings of every kind, size, roof and height, on the given land. */
void every(const Land& land, const std::function<void(const Built&)>& look, BuildingDetail detail = BuildingDetail::Full)
{
	Rng r(77);
	for (int i = 0; i < 900; ++i)
	{
		Building b;
		b.kind = static_cast<BuildingKind>(i % 9);
		b.roof = static_cast<BuildingRoof>(r.below(6));
		b.floors = 1 + (r.chance(0.5f) ? r.below(4) : 0);
		b.front = r.below(4);
		b.gap = r.range(0.2f, 14);
		b.rank = r.below(6);
		b.seed = r.next() & 0xffff;
		b.angle = r.range(0, 6.2f);
		b.fronts = r.chance(0.3f) ? static_cast<uint32_t>(1 + r.below(15)) : 0;
		b.at = {r.range(60, 190), 0, r.range(60, 190)};
		const float hx = r.range(1.6f, 11), hz = std::min(hx, r.range(1.5f, 9));
		std::vector<float> rects{b.at.x, b.at.z, hx, hz};
		if (i % 3 == 0 && hx > 3)                               // a wing that touches it, as in the map
		{
			const Vec2 x = turned(b.angle), z{-x.y, x.x}, at = b.at.flat() + x * (hx * 0.5f) + z * (hz * 1.7f);
			rects.insert(rects.end(), {at.x, at.y, hx * 0.4f, hz * 0.7f});
		}
		b.at.y = land(b.at.x, b.at.z);
		std::vector<int32_t> signs(static_cast<size_t>(r.below(5)), 7);
		look(make(b, rects, land, detail, signs));
	}
}

float flat(float, float) { return 12; }
float hill(float x, float z) { return 20 + x * 0.09f - z * 0.05f + std::sin(x * 0.2f) * 0.3f; }

bool isWindow(Kit k) { return k >= Kit::WindowTimber1 && k <= Kit::WindowTall; }
bool isDoor(Kit k) { return k == Kit::DoorPanel || k == Kit::DoorDouble || k == Kit::DoorSheet || k == Kit::DoorGlazed; }
bool isFront(Kit k) { return k >= Kit::ShutterClosed && k <= Kit::SuperDoor; }
std::string label(const Built& h)
{
	return "kind " + std::to_string(static_cast<int>(h.b.kind)) + " roof " + std::to_string(static_cast<int>(h.b.roof)) + " floors " + std::to_string(h.b.floors) + " front " + std::to_string(h.b.front) + " seed " + std::to_string(h.b.seed)
		+ " size " + std::to_string(h.rects[2]) + "x" + std::to_string(h.rects[3]) + " gap " + std::to_string(h.b.gap);
}
/** Counts what is wrong and prints the first few, so that one mistake does not fill the screen. */
struct Report
{
	const char* what;
	int wrong = 0;
	void add(const Built& h, const std::string& more) { if (++wrong <= 4) { std::printf("  %s: %s; %s\n", what, label(h).c_str(), more.c_str()); } }
	~Report() { if (wrong) { ++failures; std::printf("  %s: %d times\n", what, wrong); } }
};

struct Rect { float x, z, hx, hz; };
std::vector<Rect> rectsOf(const Built& h, Vec3 corner = {})
{
	std::vector<Rect> all;
	for (size_t i = static_cast<size_t>(h.b.firstRect); i < static_cast<size_t>(h.b.firstRect + h.b.rectCount) && i * 4 + 4 <= h.rects.size(); ++i)
	{
		const Vec2 c = own(h.b, corner, Vec3{h.rects[i * 4], 0, h.rects[i * 4 + 1]} - corner);
		all.push_back({c.x, c.y, h.rects[i * 4 + 2], h.rects[i * 4 + 3]});
	}
	return all;
}
std::string show(const Seen& s)
{
	char text[200];
	std::snprintf(text, sizeof text, "%s x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f", KitNames[static_cast<size_t>(s.id)], s.lo.x, s.hi.x, s.lo.y, s.hi.y, s.lo.z, s.hi.z);
	return text;
}
bool inside(const Solid& s, Vec3 p, float more)
{
	const Vec3 d = p - s.at;
	const Vec2 x = turned(s.yaw);
	const float u = dot(d.flat(), x), w = cross(x, d.flat()), c = std::cos(s.pitch), n = std::sin(s.pitch);
	const float y = d.y * c + w * n, z = w * c - d.y * n;
	return std::abs(u) < s.half.x + more && std::abs(y) < s.half.y && std::abs(z) < s.half.z + more;
}
}

TEST(building_is_the_same_for_the_same_seed)
{
	size_t different = 0, all = 0;
	every(hill, [&](const Built& h)
	{
		const Built again = make(h.b, h.rects, hill, BuildingDetail::Full, std::vector<int32_t>(static_cast<size_t>(h.b.signCount), 7));
		bool same = again.out.parts.size() == h.out.parts.size() && again.out.solids.size() == h.out.solids.size();
		for (size_t i = 0; same && i < h.out.parts.size(); ++i)
		{
			const Part &p = h.out.parts[i], &q = again.out.parts[i];
			same = p.id == q.id && p.at == q.at && p.size == q.size && p.colour == q.colour && p.yaw == q.yaw && p.seed == q.seed && p.extra == q.extra;
		}
		CHECK(same);
		Building other = h.b;
		other.seed += 1;
		const Built next = make(other, h.rects, hill);
		++all;
		different += next.out.parts.size() != h.out.parts.size() || !(next.out.parts.back().colour == h.out.parts.back().colour);
	});
	CHECK(different > all * 9 / 10);                           // the seed is used at all
}

TEST(building_has_the_colour_somebody_gave_it_and_nothing_else_changes)
{
	size_t painted = 0;
	every(hill, [&](const Built& h)
	{
		Building known = h.b;
		known.wall = 0x336699 + 1;
		const Built next = make(known, h.rects, hill, BuildingDetail::Full, std::vector<int32_t>(static_cast<size_t>(h.b.signCount), 7));
		const Color blue = {0.0331f, 0.1329f, 0.3185f};                     // #336699 as light
		for (const Part& p : next.out.parts) { painted += p.id == static_cast<int>(Kit::Wall) && std::abs(p.colour.r - blue.r) + std::abs(p.colour.g - blue.g) + std::abs(p.colour.b - blue.b) < 0.002f; }
		CHECK(next.out.solids.size() == h.out.solids.size());
	});
	CHECK(painted > 100);
	std::vector<float> row(Building::Columns, 0.0f);
	CHECK(Building::read(row).wall == 0);
	row[16] = float(0xffffff + 1);                                          // white, the largest number: a float still holds it
	CHECK(Building::read(row).wall == 0xffffff + 1);
}

TEST(building_parts_have_names_and_sound_numbers)
{
	for (size_t i = 0; i < KitCount; ++i) { CHECK(KitNames[i] && KitNames[i][0] && KitSizes[i].hi.x > KitSizes[i].lo.x); }
	every(hill, [](const Built& h) { CHECK(finite(h)); CHECK(!h.out.parts.empty()); });
}

TEST(building_survives_odd_records)
{
	const float nan = std::numeric_limits<float>::quiet_NaN();
	const auto run = [&](std::vector<float> row, std::vector<float> rects, const Land& land, std::vector<int32_t> signs = {})
	{
		for (const BuildingDetail detail : {BuildingDetail::Full, BuildingDetail::Far})
		{
			Built h{Building::read(row), rects, {}, {}};
			build(h.b, h.rects, signs, {}, land, detail, h.out, h.info);
			CHECK(finite(h));
			for (const BuildingInfo::Board& q : h.info.boards) { CHECK(finite(q.at) && q.width > 0 && q.height > 0); }
		}
	};
	const std::vector<float> good{100, 12, 100, 0.3f, 1, 4, 2, 2, 4, 99, 0, 1, 0, 1, 0, 3, 0, 0, 0}, rect{100, 100, 6, 5};
	run({}, rect, flat);
	run(good, {}, flat);
	for (size_t i = 0; i < good.size(); ++i)
	{
		for (const float v : {0.0f, -1.0f, 99.0f, 1e9f, -1e9f, nan, std::numeric_limits<float>::infinity()})
		{
			std::vector<float> row = good;
			row[i] = v;
			run(row, rect, flat, {3, 4});
		}
	}
	for (float kind = 0; kind < 9; ++kind)
	{
		std::vector<float> row = good;
		row[4] = kind;
		for (const std::vector<float>& r : std::vector<std::vector<float>>{{100, 100, 0, 0}, {100, 100, 0.7f, 0.7f}, {100, 100, 90, 45}, {100, 100, 90, 0.8f}, {100, 100, 0.8f, 30}, {nan, 100, 5, 5}, {100, 100, nan, 5}, {100, 100, 1e9f, 5}, {100, 100, -5, 5}, {100, 100}})
		{
			for (const float floors : {0.0f, 1.0f, 8.0f, 60.0f}) { row[6] = floors; run(row, r, flat); }
		}
		run(row, rect, [&](float, float) { return nan; });
		run(row, rect, [](float x, float) { return x * 3; });       // a cliff
	}
}

TEST(building_stays_inside_its_outline_and_off_the_road)
{
	Report wide{"a part stands far outside the outline"}, road{"a part below 2.3 m stands on the road"};
	every(flat, [&](const Built& h)
	{
		const std::vector<Rect> rects = rectsOf(h);
		for (const Part& p : h.out.parts)
		{
			const Seen s = seen(h.b, {}, p);
			const Vec3 mid = (s.lo + s.hi) * 0.5f;
			// How far its farthest point is from the nearest box, and on which side.
			float best = -1e9f;
			int side = 0;
			for (int i = 0; i < 49; ++i)
			{
				const float x = lerp(s.lo.x, s.hi.x, static_cast<float>(i % 7) / 6), z = lerp(s.lo.z, s.hi.z, static_cast<float>(i / 7) / 6);
				float least = 1e9f;
				int where = 0;
				for (const Rect& r : rects)
				{
					const float out[4] = {r.z - r.hz - z, x - r.x - r.hx, z - r.z - r.hz, r.x - r.hx - x};
					const int k = static_cast<int>(std::max_element(out, out + 4) - out);
					if (out[k] < least) { least = out[k], where = k; }
				}
				if (least > best) { best = least, side = where; }
			}
			const bool faces = side == h.b.front || (h.b.fronts >> side & 1u) != 0;
			if (best > (faces || (s.id == Kit::Floor && h.rects.size() > 4) ? 5.1f : 0.95f)) { wide.add(h, show(s) + " by " + std::to_string(best)); }
			if (side == h.b.front && s.hi.y > 12.1f && s.lo.y < 14.3f && best > std::max(h.b.gap, 0.45f) && mid.y < 14.3f) { road.add(h, show(s) + " by " + std::to_string(best)); }
		}
	});
}

TEST(building_door_is_on_the_front_and_can_be_reached)
{
	Report none{"no door on the front"}, high{"the door hangs above the ground"}, ramp{"no way up to the door"};
	every(hill, [&](const Built& h)
	{
		const bool dagoba = h.b.kind == BuildingKind::Temple && std::any_of(h.out.parts.begin(), h.out.parts.end(), [](const Part& p) { return static_cast<Kit>(p.id) == Kit::Dagoba; });
		if (h.b.kind == BuildingKind::Shop || h.b.kind == BuildingKind::Supermarket || h.b.kind == BuildingKind::Fuel || dagoba || h.rects[2] < 1.8f || h.rects[3] < 1.8f) { return; }
		const std::vector<Rect> rects = rectsOf(h);
		bool found = false;
		for (const BuildingInfo::Door& d : h.info.doors)
		{
			if (!d.main) { continue; }
			const Vec2 o = own(h.b, {}, d.at);
			if (std::none_of(rects.begin(), rects.end(), [&](const Rect& r)
			{
				const float out[4] = {r.z - r.hz - o.y, o.x - r.x - r.hx, o.y - r.z - r.hz, r.x - r.hx - o.x};
				return ((out[h.b.front] > -1.9f && out[h.b.front] < 0.1f) || h.b.kind == BuildingKind::School) && *std::max_element(out, out + 4) < 0.1f;
			})) { continue; }
			found = true;
			const Vec2 way{-std::sin(d.yaw), std::cos(d.yaw)};
			const float drop = d.at.y - hill(d.at.x + way.x * 0.4f, d.at.z + way.y * 0.4f);
			if (drop > 2.7f || drop < -0.2f) { high.add(h, std::to_string(drop)); }
			// Walk from the door to the garden: no step down of more than 0.45 m.
			float foot = d.at.y;
			if (h.b.gap < 2) { break; }                            // no room for a proper stair
			for (float along = 0.05f; along < 6; along += 0.1f)
			{
				const Vec3 p{d.at.x + way.x * along, 0, d.at.z + way.y * along};
				float next = hill(p.x, p.z);
				for (const Solid& s : h.out.solids)
				{
					for (float y = foot + 0.3f; y > next; y -= 0.02f) { if (inside(s, {p.x, y, p.z}, 0)) { next = std::max(next, y); break; } }
				}
				if (foot - next > 0.45f) { ramp.add(h, "falls " + std::to_string(foot - next) + " at " + std::to_string(along)); break; }
				foot = next;
			}
			break;
		}
		if (!found) { none.add(h, std::to_string(h.info.doors.size()) + " doors"); }
	});
}

TEST(building_windows_keep_clear_of_corners_and_each_other)
{
	Report corner{"a window crosses a corner"}, twice{"two openings overlap"}, hidden{"an opening is behind another wall"};
	every(hill, [&](const Built& h)
	{
		const std::vector<Rect> rects = rectsOf(h);
		struct Hole { int side; float plane, u0, u1, y0, y1; Seen s; };
		std::vector<Hole> holes;
		for (const Part& p : h.out.parts)
		{
			const Kit k = static_cast<Kit>(p.id);
			if (!isWindow(k) && !isDoor(k) && !isFront(k)) { continue; }
			const Seen s = seen(h.b, {}, p);
			const Vec2 at = own(h.b, {}, p.at), out{-std::sin(p.yaw - h.b.angle), std::cos(p.yaw - h.b.angle)};
			const int side = std::abs(out.x) > 0.5f ? (out.x > 0 ? 1 : 3) : (out.y > 0 ? 2 : 0);
			const float half = (std::min(KitSizes[p.id].hi.x, isWindow(k) || isDoor(k) ? (KitSizes[p.id].hi.y > 2 ? 0.7f : 1.2f) : 2.0f)) * p.size.x;
			const float along = side % 2 ? at.y : at.x, plane = dot(at, out);
			const Hole o{side, plane, along - half, along + half, s.lo.y, s.hi.y, s};
			bool on = false;
			for (const Rect& r : rects)
			{
				const float mid = side % 2 ? r.z : r.x, reach = side % 2 ? r.hz : r.hx, face = dot({r.x, r.z}, out) + (side % 2 ? r.hx : r.hz);
				on = on || (o.u0 > mid - reach - 0.02f && o.u1 < mid + reach + 0.02f && plane < face + 0.12f && plane > face - 2 * (side % 2 ? r.hx : r.hz));
				// Seen from outside the opening must not lie within another box.
				const Vec2 before = at + out * 0.35f;
				if (std::abs(before.x - r.x) < r.hx - 0.02f && std::abs(before.y - r.z) < r.hz - 0.02f && plane > face - 0.6f - 0.4f && plane < face - 0.36f && h.b.kind == BuildingKind::House) { hidden.add(h, show(s)); }
			}
			if (!on) { corner.add(h, show(s)); }
			for (const Hole& q : holes)
			{
				if (q.side == side && std::abs(q.plane - plane) < 0.3f && q.u0 < o.u1 - 0.02f && q.u1 > o.u0 + 0.02f && q.y0 < o.y1 - 0.02f && q.y1 > o.y0 + 0.02f) { twice.add(h, show(s) + " and " + show(q.s)); }
			}
			holes.push_back(o);
		}
	});
}

TEST(building_has_nothing_that_floats)
{
	Report floats{"a part hangs in the air"};
	size_t all = 0;
	every(hill, [&](const Built& h)
	{
		std::vector<Seen> list;
		for (const Part& p : h.out.parts) { list.push_back(seen(h.b, {}, p)); }
		// From the parts that reach into the ground to all that touch them, and so on.
		std::vector<bool> held(list.size());
		std::vector<size_t> next;
		for (size_t i = 0; i < list.size(); ++i)
		{
			const Seen& s = list[i];
			const Vec2 x = turned(h.b.angle), z{-x.y, x.x};
			float lowest = 1e9f;
			for (const float a : {s.lo.x + 0.02f, s.hi.x - 0.02f}) { for (const float c : {s.lo.z + 0.02f, s.hi.z - 0.02f}) { const Vec2 q = h.b.at.flat() + x * a + z * c; lowest = std::min(lowest, hill(q.x, q.y)); } }
			if (s.lo.y < lowest + 0.02f) { held[i] = true; next.push_back(i); }
		}
		while (!next.empty())
		{
			const Seen s = list[next.back()];
			next.pop_back();
			for (size_t i = 0; i < list.size(); ++i)
			{
				const Seen& q = list[i];
				if (held[i] || q.lo.x > s.hi.x + 0.05f || q.hi.x < s.lo.x - 0.05f || q.lo.y > s.hi.y + 0.06f || q.hi.y < s.lo.y - 0.06f || q.lo.z > s.hi.z + 0.05f || q.hi.z < s.lo.z - 0.05f) { continue; }
				held[i] = true;
				next.push_back(i);
			}
		}
		for (size_t i = 0; i < list.size(); ++i) { ++all; if (!held[i]) { floats.add(h, show(list[i])); } }
	});
	CHECK(all > 10000);
}

TEST(building_roof_covers_the_walls)
{
	Report bare{"the roof leaves a wall open"}, large{"the roof is much too large"};
	every(flat, [&](const Built& h)
	{
		if (h.b.roof >= BuildingRoof::Flat || h.b.kind == BuildingKind::Fuel || h.b.kind == BuildingKind::Temple || h.rects.size() > 4) { return; }
		const Rect r = rectsOf(h)[0];
		Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
		for (const Part& p : h.out.parts)
		{
			const std::string_view name = KitNames[p.id];
			const bool roof = name.starts_with("Tile") || name.starts_with("Old") || name.starts_with("Cement") || name.starts_with("Metal") || name.starts_with("Iron");
			if (!roof || name == "IronWall") { continue; }
			const Seen s = seen(h.b, {}, p);
			lo = {std::min(lo.x, s.lo.x), std::min(lo.y, s.lo.y), std::min(lo.z, s.lo.z)}, hi = {std::max(hi.x, s.hi.x), std::max(hi.y, s.hi.y), std::max(hi.z, s.hi.z)};
		}
		const float over[4] = {hi.x - r.hx, hi.z - r.hz, -r.hx - lo.x, -r.hz - lo.z};
		const auto [least, most] = std::minmax_element(over, over + 4);
		if (*least < 0.15f) { bare.add(h, std::to_string(*least)); }
		if (*most > 0.95f) { large.add(h, std::to_string(*most)); }
	});
}

TEST(building_far_version_is_small_and_as_high)
{
	Report many{"too many parts far away"}, high{"the far version has another height"};
	every(hill, [&](const Built& h)
	{
		CHECK(h.out.solids.empty() && h.info.lights.empty() && h.info.boards.empty() && h.info.shops.empty() && h.info.doors.empty());
		if (h.out.parts.size() > 12 || h.out.parts.empty()) { many.add(h, std::to_string(h.out.parts.size())); }
		const Built near = make(h.b, h.rects, hill, BuildingDetail::Full, std::vector<int32_t>(static_cast<size_t>(h.b.signCount), 7));
		const auto top = [](const Built& q) { float y = -1e9f; for (const Part& p : q.out.parts) { if (p.range == Range::Far) { y = std::max(y, seen(q.b, {}, p).hi.y); } } return y; };
		if (std::abs(top(h) - top(near)) > 4.0f) { high.add(h, std::to_string(top(h)) + " and " + std::to_string(top(near))); }      // a stair head, a light roof or a hoarding may be missing
	}, BuildingDetail::Far);
}

TEST(building_shops_can_be_entered)
{
	Report shut{"a wall in the way into a shop"}, full{"something solid in the middle of a shop"}, earth{"the hill comes through the floor of a shop"}, out{"a room outside the outline"}, wet{"rain falls on the floor of a shop"};
	int shops = 0, rooms = 0;
	for (const Land& land : {Land(flat), Land(hill)})
	{
		every(land, [&](const Built& h)
		{
			if (h.b.kind != BuildingKind::Shop && h.b.kind != BuildingKind::Supermarket) { return; }
			const Rect r = rectsOf(h)[0];
			for (const BuildingInfo::Shop& shop : h.info.shops)
			{
				++shops;
				if (shop.inside < 0) { continue; }
				++rooms;
				const BuildingInfo::Room& room = h.info.rooms.at(static_cast<size_t>(shop.inside));
				const Vec2 along = turned(room.yaw), deep{-std::sin(room.yaw), std::cos(room.yaw)};
				const auto blocked = [&](Vec3 p, float more) { return std::any_of(h.out.solids.begin(), h.out.solids.end(), [&](const Solid& s) { return inside(s, p, more); }); };
				for (const float a : {-0.8f, 0.0f, 0.8f})
				{
					for (const float c : {-0.8f, 0.0f, 0.8f})
					{
						const Vec2 q = room.at.flat() + along * (room.half.x * a) + deep * (room.half.z * c), o = own(h.b, {}, {q.x, 0, q.y});
						if (blocked({q.x, room.at.y + 1, q.y}, 0)) { full.add(h, std::to_string(a) + " " + std::to_string(c)); }
						if (land(q.x, q.y) > room.at.y) { earth.add(h, std::to_string(land(q.x, q.y) - room.at.y)); }
						if (std::abs(o.x - r.x) > r.hx || std::abs(o.y - r.z) > r.hz) { out.add(h, ""); }
					}
				}
				for (const Part& p : h.out.parts)
				{
					const bool floor = p.id == static_cast<uint16_t>(Kit::FloorTile) || p.id == static_cast<uint16_t>(Kit::Floor);
					const Vec2 rel = p.at.flat() - room.at.flat();
					if (floor && std::abs(dot(rel, along)) < room.half.x && std::abs(dot(rel, deep)) < room.half.z && std::abs(p.at.y + p.size.y - room.at.y) < 0.02f && p.extra >= 0) { wet.add(h, ""); }
				}
				bool way = false;
				for (const BuildingInfo::Door& d : h.info.doors)
				{
					const Vec2 rel = d.at.flat() - room.at.flat();
					if (!d.main || std::abs(dot(rel, along)) > room.half.x + 0.3f) { continue; }
					bool free = true;
					for (float w = 0.9f; w > -1.2f; w -= 0.1f)
					{
						for (const float y : {0.4f, 1.0f, 1.8f}) { free = free && !blocked({d.at.x + deep.x * w, d.at.y + y, d.at.z + deep.y * w}, 0.27f); }
					}
					way = way || free;
				}
				if (!way) { shut.add(h, std::to_string(h.info.doors.size()) + " doors"); }
			}
		});
	}
	std::printf("  %d of %d shops can be entered\n", rooms, shops);
	CHECK(rooms * 3 > shops);
}

TEST(building_shops_can_be_shut)
{
	Report twice{"an open front that stays when the gate shuts"}, gap{"a way into a shut shop"}, never{"a shop without a gate, or a gate without a shop"};
	size_t gates = 0;
	every(hill, [&](const Built& h)
	{
		gates += h.info.gates.size();
		for (const BuildingInfo::Shop& shop : h.info.shops)
		{
			const auto mine = std::count_if(h.info.gates.begin(), h.info.gates.end(), [&](const BuildingInfo::Gate& g) { return &h.info.shops.at(static_cast<size_t>(g.shop)) == &shop; });
			if ((shop.inside >= 0) != (mine > 0)) { never.add(h, std::to_string(mine) + " gates"); }
		}
		for (const BuildingInfo::Door& d : h.info.doors)
		{
			if (!d.main) { continue; }
			const bool shuts = std::any_of(h.info.gates.begin(), h.info.gates.end(), [&](const BuildingInfo::Gate& g)
			{
				const Vec3 in = d.at + Vec3{std::sin(d.yaw), 0, -std::cos(d.yaw)} * 0.1f;
				return inside(g.solid, {in.x, in.y + 0.3f, in.z}, 0) && inside(g.solid, {in.x, in.y + 2.0f, in.z}, 0);
			});
			const bool walkIn = std::any_of(h.info.shops.begin(), h.info.shops.end(), [&](const BuildingInfo::Shop& s) { return s.inside >= 0 && length(s.foot - d.at) < s.width / 2; });
			if (walkIn && !shuts) { gap.add(h, ""); }
		}
		for (const BuildingInfo::Gate& g : h.info.gates)
		{
			const auto same = [&](const Part& p) { return p.at.x == g.open.at.x && p.at.y == g.open.at.y && p.at.z == g.open.at.z && isFront(static_cast<Kit>(p.id)); };
			if (std::any_of(h.out.parts.begin(), h.out.parts.end(), same)) { twice.add(h, ""); }
			CHECK(isFront(static_cast<Kit>(g.shut.id)) && g.shut.id != g.open.id);
		}
	});
	CHECK(gates > 100);
}

TEST(building_letters_stick_on_glass_and_not_on_doors)
{
	Report air{"a sheet in front of a way in"}, outside{"a sheet beside its shop"}, none{"a glass front without glass to write on"};
	int glass = 0, shutters = 0;
	every(flat, [&](const Built& h)
	{
		for (const BuildingInfo::Shop& shop : h.info.shops)
		{
			const Vec2 along = turned(shop.yaw);
			for (const BuildingInfo::Sheet& s : shop.sheets)
			{
				++(s.glass ? glass : shutters);
				if (s.from < -shop.width / 2 || s.to > shop.width / 2 || s.from >= s.to) { outside.add(h, std::to_string(s.from) + " " + std::to_string(s.to)); }
				for (const BuildingInfo::Door& d : h.info.doors)
				{
					const Vec2 to = d.at.flat() - shop.foot.flat();
					const float at = dot(to, along);
					if (d.main && std::abs(-to.x * along.y + to.y * along.x) < 0.05f && at > s.from && at < s.to) { air.add(h, std::to_string(at)); }
				}
			}
			const auto open = std::find_if(h.info.gates.begin(), h.info.gates.end(), [&](const BuildingInfo::Gate& g) { return static_cast<Kit>(g.open.id) == Kit::ShopGlassOpen && &h.info.shops.at(static_cast<size_t>(g.shop)) == &shop; });
			if (open != h.info.gates.end() && !glue(shop, 0, 0.6f, true)) { none.add(h, ""); }
		}
	});
	std::printf("  %d panes, %d shutters\n", glass, shutters);
	CHECK(glass > 100 && shutters > 100);

	BuildingInfo::Shop shop;
	CHECK(!glue(shop, 0, 0.3f, false));                        // an open front: nothing sticks on air
	shop.sheets = {{-3.0f, -0.2f, -0.13f, false}, {0.5f, 1.5f, -0.14f, true}};
	const std::optional<Glued> letters = glue(shop, -1, 1.2f, true), paper = glue(shop, -1, 0.4f, false), edge = glue(shop, 1.45f, 0.4f, false);
	CHECK(letters && letters->out == -0.14f && std::abs(letters->scale - 0.94f / 1.2f) < 1e-4f && std::abs(letters->along - 1.0f) < 1e-4f);      // smaller, so that it fits the pane
	CHECK(paper && paper->along == -1 && paper->scale == 1 && paper->out == -0.13f);
	CHECK(edge && std::abs(edge->along - 1.27f) < 1e-4f);
	CHECK(!glue(shop, 1, 1.8f, true));                         // it would be too small to read
}

TEST(building_boards_hang_free_on_the_street_side)
{
	Report inner{"a board is behind the wall"}, sunk{"a board touches the ground"};
	every(flat, [&](const Built& h)
	{
		for (const BuildingInfo::Board& q : h.info.boards)
		{
			CHECK(finite(q.at) && q.width > 0.3f && q.height > 0.2f);
			if (q.at.y < 13.2f) { sunk.add(h, std::to_string(q.at.y - 12)); }
			for (const Part& p : h.out.parts)
			{
				const Kit k = static_cast<Kit>(p.id);
				if (k != Kit::Wall && k != Kit::WallCement && k != Kit::WallBlock && k != Kit::WallBrick && k != Kit::Panel) { continue; }
				const Seen s = seen(h.b, {}, p);
				const Vec2 o = own(h.b, {}, q.at);
				const float y = q.at.y + q.height / 2;
				if (o.x > s.lo.x && o.x < s.hi.x && o.y > s.lo.z && o.y < s.hi.z && y > s.lo.y && y < s.hi.y) { inner.add(h, show(s)); break; }
			}
		}
	});
}

TEST(building_every_real_one)
{
	namespace fs = std::filesystem;
	const fs::path folder = "Content/World/chunks";
	if (!fs::exists(folder)) { std::printf("  no map files: skipped\n"); return; }
	size_t chunks = 0, houses = 0, parts = 0, solids = 0, near = 0, middle = 0, far = 0, most = 0, lights = 0, slowest = 0;
	std::array<size_t, 9> count{}, sum{};
	std::string largest;
	std::map<int, size_t> used;
	Report odd{"unsound numbers"}, lost{"nothing was built"}, big{"too many parts far away"};
	const auto clock = [] { return std::chrono::steady_clock::now(); };
	double worst = 0;
	int k = 0;
	for (const fs::directory_entry& file : fs::directory_iterator(folder))
	{
		// With the sanitizers on this takes long, so every fourth square; all of them with ORBIT_ALL_SQUARES=1.
		if (++k % 4 && !std::getenv("ORBIT_ALL_SQUARES")) { continue; }
		int cx = 0, cz = 0;
		if (std::sscanf(file.path().stem().c_str(), "%d_%d", &cx, &cz) != 2) { continue; }
		Arrays a;
		if (!building_test::load(file.path().string(), a)) { ++failures; continue; }
		++chunks;
		const HeightField field{a.floats("height")};
		const HeightFn ground = [&](float x, float z) { return field.at(x, z); };
		const Vec3 corner{static_cast<float>(cx) * ChunkSize, 0, static_cast<float>(cz) * ChunkSize};
		const std::span<const float> rows = a.floats("bld");
		std::vector<Building> list;
		for (size_t r = 0; r + Building::Columns <= rows.size(); r += Building::Columns) { list.push_back(Building::read(rows.subspan(r, Building::Columns))); }
		Placed out;
		BuildingInfo info;
		const auto start = clock();
		for (const Building& b : list) { build(b, a.floats("rects"), a.ints("signs"), corner, ground, BuildingDetail::Full, out, info); }
		const double took = std::chrono::duration<double, std::milli>(clock() - start).count();
		if (took > worst) { worst = took, slowest = list.size(); }
		solids += out.solids.size();
		lights += info.lights.size();
		for (const Building& b : list)
		{
			Built h{b, {a.floats("rects").begin(), a.floats("rects").end()}, {}, {}};
			build(b, h.rects, a.ints("signs"), corner, ground, BuildingDetail::Full, h.out, h.info);
			++houses;
			parts += h.out.parts.size();
			if (h.out.parts.size() > most) { most = h.out.parts.size(), largest = "kind " + std::to_string(static_cast<int>(b.kind)) + ", " + std::to_string(b.floors) + " floors, " + file.path().filename().string(); }
			++count[static_cast<size_t>(b.kind)];
			sum[static_cast<size_t>(b.kind)] += h.out.parts.size();
			for (const Part& p : h.out.parts) { ++used[p.id]; (p.range == Range::Near ? near : p.range == Range::Middle ? middle : far) += 1; }
			if (!finite(h)) { odd.add(h, file.path().string()); }
			if (h.out.parts.empty()) { lost.add(h, file.path().string()); }
			Built d{b, h.rects, {}, {}};
			build(b, h.rects, a.ints("signs"), corner, ground, BuildingDetail::Far, d.out, d.info);
			if (d.out.parts.size() > 12 || !finite(d)) { big.add(d, std::to_string(d.out.parts.size())); }
		}
	}
	const double n = static_cast<double>(std::max<size_t>(houses, 1));
	std::printf("  %zu squares, %zu buildings: %.1f parts each (%.1f far, %.1f middle, %.1f near), at most %zu (%s); %.1f solids, %.1f lights; slowest square %.1f ms for %zu buildings\n", chunks, houses, static_cast<double>(parts) / n,
		static_cast<double>(far) / n, static_cast<double>(middle) / n, static_cast<double>(near) / n, most, largest.c_str(), static_cast<double>(solids) / n, static_cast<double>(lights) / n, worst, slowest);
	for (size_t i = 0; i < 9; ++i) { std::printf("  kind %zu: %zu, %.1f parts each\n", i, count[i], static_cast<double>(sum[i]) / static_cast<double>(std::max<size_t>(count[i], 1))); }
	std::vector<std::pair<size_t, int>> often;
	for (const auto& [id, times] : used) { often.push_back({times, id}); }
	std::sort(often.rbegin(), often.rend());
	std::printf("  most used:");
	for (size_t i = 0; i < std::min<size_t>(often.size(), 30); ++i) { std::printf(" %s %.1f", KitNames[static_cast<size_t>(often[i].second)], static_cast<double>(often[i].first) / n); }
	std::printf("\n");
	std::string unused;
	for (size_t i = 0; i < KitCount; ++i) { if (!used.count(static_cast<int>(i))) { unused += std::string(" ") + KitNames[i]; } }
	std::printf("  not used:%s\n", unused.c_str());
	CHECK(chunks == 0 || houses > 0);
}
