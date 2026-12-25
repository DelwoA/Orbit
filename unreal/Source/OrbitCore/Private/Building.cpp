#include "BuildingMaker.h"

namespace orbit
{
Building Building::read(std::span<const float> row)
{
	Building b;
	if (row.size() < Columns) { return b; }
	const auto number = [&](size_t i, float low, float high, float otherwise)
	{
		return std::isfinite(row[i]) ? std::clamp(row[i], low, high) : otherwise;
	};
	const auto whole = [&](size_t i, int low, int high, int otherwise)
	{
		return std::isfinite(row[i]) && row[i] >= static_cast<float>(low) && row[i] <= static_cast<float>(high) ? static_cast<int>(row[i]) : otherwise;
	};
	constexpr int Many = 1 << 23;
	b.at = {number(0, -1e6f, 1e6f, 0), number(1, -1e4f, 1e4f, 0), number(2, -1e6f, 1e6f, 0)};
	b.angle = number(3, -100, 100, 0);
	b.kind = static_cast<BuildingKind>(whole(4, 0, 8, 0));
	b.roof = static_cast<BuildingRoof>(whole(5, 0, 5, 0));
	b.floors = static_cast<int>(number(6, 1, 8, 1));
	b.front = whole(7, 0, 3, 0);
	b.gap = number(8, 0, 60, 60);
	b.seed = static_cast<uint32_t>(whole(9, 0, Many, 0));
	b.firstRect = whole(10, 0, Many, 0);
	b.rectCount = whole(11, 0, 8, 0);
	b.firstSign = whole(12, 0, Many, 0);
	b.signCount = whole(13, 0, 64, 0);
	b.slope = number(14, 0, 40, 0);
	b.rank = whole(15, 0, 9, 1);
	b.wall = whole(16, 0, 1 << 24, 0);
	b.fronts = static_cast<uint32_t>(whole(18, 0, 15, 0));
	return b;
}
}

namespace orbit::building
{
namespace
{
float line(float v) { return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); }
Color darker(Color c, float k) { return {c.r * k, c.g * k, c.b * k}; }

// Painted plaster as it looks here after a few monsoons: mostly cream, off-white and pale colours, now and then something strong.
const Color Plasters[] = {
	paint(0.83f, 0.80f, 0.71f), paint(0.86f, 0.85f, 0.82f), paint(0.82f, 0.75f, 0.60f), paint(0.84f, 0.70f, 0.52f), paint(0.71f, 0.76f, 0.66f), paint(0.82f, 0.76f, 0.64f),
	paint(0.68f, 0.74f, 0.77f), paint(0.82f, 0.66f, 0.56f), paint(0.80f, 0.79f, 0.76f), paint(0.85f, 0.77f, 0.54f), paint(0.87f, 0.86f, 0.84f), paint(0.70f, 0.70f, 0.68f),
	paint(0.76f, 0.69f, 0.62f), paint(0.85f, 0.83f, 0.76f), paint(0.88f, 0.83f, 0.68f), paint(0.77f, 0.80f, 0.70f)};
const Color Strong[] = {paint(0.80f, 0.45f, 0.28f), paint(0.36f, 0.52f, 0.64f), paint(0.63f, 0.30f, 0.26f), paint(0.45f, 0.60f, 0.46f), paint(0.84f, 0.66f, 0.30f), paint(0.82f, 0.56f, 0.52f),
	paint(0.55f, 0.46f, 0.60f), paint(0.30f, 0.56f, 0.55f)};
const Color Cladding[] = {paint(0.20f, 0.21f, 0.22f), paint(0.66f, 0.67f, 0.68f), paint(0.86f, 0.86f, 0.85f), paint(0.55f, 0.10f, 0.10f), paint(0.12f, 0.26f, 0.44f), paint(0.46f, 0.33f, 0.22f)};
const Color Woods[] = {paint(0.36f, 0.22f, 0.13f), paint(0.42f, 0.27f, 0.16f), paint(0.28f, 0.17f, 0.10f), paint(0.47f, 0.33f, 0.21f), paint(0.80f, 0.79f, 0.75f), paint(0.30f, 0.36f, 0.32f)};
const Color Metals[] = {paint(0.70f, 0.71f, 0.71f), paint(0.88f, 0.88f, 0.86f), paint(0.27f, 0.20f, 0.15f), paint(0.14f, 0.14f, 0.15f)};
const Color White = paint(0.86f, 0.85f, 0.82f), Cement = paint(0.62f, 0.60f, 0.56f), Blocks = paint(0.63f, 0.61f, 0.57f), Bricks = paint(0.62f, 0.37f, 0.27f);
const Color Feet[] = {paint(0.45f, 0.43f, 0.40f), paint(0.40f, 0.22f, 0.17f), paint(0.32f, 0.33f, 0.34f), paint(0.55f, 0.53f, 0.49f)};
}

Color paint(float r, float g, float b) { return {line(r), line(g), line(b)}; }

Maker::Maker(const Building& building, const HeightFn& ground_, Placed& out_, BuildingInfo& info_)
	: b(building), ground(ground_), out(out_), info(info_),
	  looks((building.seed + 1ull) * 0x2545F4914F6CDD1Dull), walls((building.seed + 1ull) * 0x9E6C63D0876A9A47ull),
	  roofs((building.seed + 1ull) * 0xD1342543DE82EF95ull), things((building.seed + 1ull) * 0xA0761D6478BD642Full)
{
}

Part& Maker::put(Kit id, const Frame& f, Vec3 at, Vec3 size, Color colour, Range range, float extra, float turn)
{
	Part p;
	p.id = static_cast<uint16_t>(id);
	p.range = range;
	p.at = f.point(at.x, at.y, at.z);
	p.yaw = f.yaw + turn;
	p.size = size;
	p.colour = colour;
	p.wear = s.wear;
	p.seed = things.unit();
	p.extra = extra;
	return out.parts.emplace_back(p);
}

Part& Maker::box(Kit id, const Frame& f, Vec3 lo, Vec3 hi, Color colour, Range range, float extra)
{
	return put(id, f, {(lo.x + hi.x) / 2, lo.y, (lo.z + hi.z) / 2}, {std::max(hi.x - lo.x, 0.004f), std::max(hi.y - lo.y, 0.004f), std::max(hi.z - lo.z, 0.004f)}, colour, range, extra);
}

void Maker::solid(const Frame& f, Vec3 lo, Vec3 hi)
{
	if (far || hi.x - lo.x < 0.01f || hi.y - lo.y < 0.01f || hi.z - lo.z < 0.01f) { return; }
	out.solids.push_back({f.point((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2), (hi - lo) * 0.5f, f.yaw, 0});
}

void Maker::run(Kit id, const Frame& f, float u0, float u1, float y, float z, float long_, Color colour, Range range, float extra, float sizeY, float sizeZ)
{
	if (u1 - u0 < 0.05f) { return; }
	const int n = std::max(1, static_cast<int>(std::lround((u1 - u0) / long_)));
	const float each = (u1 - u0) / static_cast<float>(n);
	for (int k = 0; k < n; ++k) { put(id, f, {u0 + each * (static_cast<float>(k) + 0.5f), y, z}, {each / long_, sizeY, sizeZ}, colour, range, extra); }
}

Face Maker::face(int index, int side) const
{
	const Box& x = boxes[static_cast<size_t>(index)];
	constexpr float Turns[4] = {Pi, -Pi / 2, 0, Pi / 2};
	const bool wideX = side % 2 == 0;
	const float half = wideX ? x.hx : x.hz, reach = wideX ? x.hz : x.hx;
	Face f;
	static_cast<Frame&>(f) = Frame(home.point(x.x, 0, x.z), home.yaw + Turns[side]);
	f.at = f.point(-half, 0, reach);
	f.box = index;
	f.side = side;
	f.wide = half * 2;
	f.deep = reach * 2;
	return f;
}

float Maker::land(const Frame& f, float u, float z) const
{
	const Vec3 p = f.point(u, 0, z);
	const float h = ground(p.x, p.z);
	return std::isfinite(h) ? h - home.at.y : 0;
}

std::vector<Range1> Maker::freeOf(const Face& f, float y) const
{
	std::vector<Range1> open{{0, f.wide}};
	const float c = std::cos(home.yaw), sn = std::sin(home.yaw);
	for (int i = 0; i < count; ++i)
	{
		const Box& x = boxes[static_cast<size_t>(i)];
		if (i == f.box || y > x.top + 0.05f) { continue; }
		// The other box as seen from this face: u along it, z out of it.
		const Vec3 mid = home.point(x.x, 0, x.z) - f.at;
		const Vec2 d = mid.flat();
		const float u = dot(d, f.along), z = dot(d, f.out);
		const bool same = std::abs(f.along.x * c + f.along.y * sn) > 0.5f;
		const float hu = same ? x.hx : x.hz, hz = same ? x.hz : x.hx;
		if (z - hz > 0.45f || z + hz < 0.25f) { continue; }     // it does not reach across the plane of this wall
		std::vector<Range1> rest;
		for (const Range1& r : open)
		{
			if (u - hu > r.from) { rest.push_back({r.from, std::min(r.to, u - hu)}); }
			if (u + hu < r.to) { rest.push_back({std::max(r.from, u + hu), r.to}); }
		}
		open = std::move(rest);
	}
	std::erase_if(open, [](const Range1& r) { return r.to - r.from < 0.3f; });
	return open;
}

bool Maker::isFree(const std::vector<Range1>& list, float u0, float u1) const
{
	return std::any_of(list.begin(), list.end(), [&](const Range1& r) { return u0 >= r.from - 0.001f && u1 <= r.to + 0.001f; });
}

bool Maker::isClear(const Face& f, float u0, float u1, float y0, float y1) const
{
	return std::none_of(taken.begin(), taken.end(), [&](const Taken& t)
	{
		return t.box == f.box && t.side == f.side && u0 < t.o.u1 && u1 > t.o.u0 && y0 < t.o.y1 && y1 > t.o.y0;
	});
}

bool Maker::isRoad(const Face& f) const { return f.side == b.front || (f.box == 0 && (b.fronts >> f.side & 1u) != 0); }

float Maker::overhang() const
{
	switch (b.roof)
	{
	case BuildingRoof::ClayHip: case BuildingRoof::ClayGable: return 0.62f;
	case BuildingRoof::Asbestos: case BuildingRoof::Metal: return 0.5f;
	default: return 0;
	}
}

/** The solid inside of one box between two heights, set back from its faces. */
float Maker::body(int index, float y0, float y1, const std::array<float, 4>& inset)
{
	const Box& x = boxes[static_cast<size_t>(index)];
	const Frame f(home.point(x.x, 0, x.z), home.yaw);
	const float dry = overhang() > 0.1f ? 1.0f : 0.0f;
	box(s.side, f, {-x.hx + inset[3], y0, -x.hz + inset[0]}, {x.hx - inset[1], y1, x.hz - inset[2]}, s.sidePaint, Range::Far, dry);
	return y1;
}

/** Down to the lowest ground, so that nothing hangs in the air on a slope. */
void Maker::plinth()
{
	for (int i = 0; i < count; ++i)
	{
		const Box& x = boxes[static_cast<size_t>(i)];
		const Frame f(home.point(x.x, 0, x.z), home.yaw);
		const float e = b.kind == BuildingKind::House || b.kind == BuildingKind::School || b.kind == BuildingKind::Temple ? 0.05f : 0.012f;
		box(Kit::WallCement, f, {-x.hx - e, low - 0.35f, -x.hz - e}, {x.hx + e, -0.004f * static_cast<float>(i), x.hz + e}, s.base, Range::Far, 0.6f).wear = std::min(1.0f, s.wear + 0.3f);
	}
}

namespace
{
/** Colours and habits of one building. */
void dress(Maker& m)
{
	const Building& b = m.b;
	Rng& r = m.looks;
	Style& s = m.s;
	const bool house = b.kind == BuildingKind::House, trade = b.kind == BuildingKind::Shop || b.kind == BuildingKind::Office || b.kind == BuildingKind::Supermarket;
	const bool busy = b.rank >= 4;
	// Flat roofs and upper floors are mostly younger than 1990, tiles and asbestos on one floor older.
	const bool concrete = b.roof == BuildingRoof::Flat || b.roof == BuildingRoof::Unfinished;
	const float age = clamp01(r.range(0.1f, 0.95f) + (concrete ? -0.18f : 0.08f) + (b.floors == 1 ? 0.1f : -0.1f) + (busy ? -0.08f : 0.05f));
	s.wear = 0.12f + 0.8f * age * r.range(0.7f, 1.0f);
	s.paint = r.pick(Plasters);
	if (r.chance(house ? 0.12f : 0.2f)) { s.paint = mix(r.pick(Strong), White, house ? 0.28f : 0.12f); }
	s.trim = r.chance(0.68f) ? White : (r.chance(0.5f) ? darker(s.paint, 0.55f) : mix(s.paint, White, 0.5f));
	s.base = r.chance(0.6f) ? Cement : r.pick(Feet);
	s.sidePaint = s.paint;
	const float bare = b.kind == BuildingKind::Shed ? 0.4f : b.roof == BuildingRoof::Unfinished ? 0.55f : house ? 0.07f : 0.03f;
	if (r.chance(bare))
	{
		s.wall = s.side = r.chance(0.72f) ? Kit::WallBlock : Kit::WallBrick;
		s.paint = s.sidePaint = darker(s.wall == Kit::WallBlock ? Blocks : Bricks, r.range(0.85f, 1.1f));
		s.trim = Cement;
		if (r.chance(0.5f)) { s.wall = Kit::WallCement; s.paint = darker(Cement, r.range(0.85f, 1.05f)); }
	}
	else if (r.chance(house ? 0.14f : 0.45f))                  // the owner painted what one sees from the road
	{
		const float pick = r.unit();
		s.side = pick < 0.7f ? Kit::WallCement : pick < 0.9f ? Kit::WallBlock : Kit::WallBrick;
		s.sidePaint = darker(s.side == Kit::WallCement ? Cement : s.side == Kit::WallBlock ? Blocks : Bricks, r.range(0.85f, 1.05f));
	}
	if (b.kind == BuildingKind::Temple) { s.wall = s.side = Kit::Wall; s.paint = s.sidePaint = s.trim = White; s.wear *= 0.6f; }
	if (b.kind == BuildingKind::School && r.chance(0.6f)) { s.paint = s.sidePaint = mix(paint(0.86f, 0.80f, 0.55f), White, r.unit() * 0.6f); }
	if (b.wall)                                                // after all the choices above, so that the rest of the house stays as it was
	{
		const auto part = [&](int shift) { return static_cast<float>((b.wall - 1) >> shift & 255) / 255; };
		s.wall = s.side = Kit::Wall;
		s.paint = s.sidePaint = paint(part(16), part(8), part(0));
	}

	s.timber = r.chance(house ? (age > 0.45f ? 0.85f : 0.4f) : (age > 0.6f ? 0.5f : 0.08f));
	s.frame = s.timber ? r.pick(Woods) : r.pick(Metals);
	s.door = s.timber && r.chance(0.8f) ? s.frame : Woods[r.below(4)];
	s.iron = r.chance(0.6f) ? White : (r.chance(0.5f) ? paint(0.16f, 0.16f, 0.17f) : s.timber ? paint(0.35f, 0.24f, 0.18f) : s.trim);
	s.grill = r.chance(house ? 0.72f : 0.3f) ? r.below(5) : -1;
	s.bands = r.chance(house ? 0.55f : 0.35f) && s.wall == Kit::Wall;
	const float roll = r.unit();
	s.shade = roll < 0.42f ? Shade::Ledge : roll < 0.58f ? Shade::Long : roll < 0.70f && age < 0.55f ? Shade::Hood : roll < 0.80f && house && b.roof < BuildingRoof::Asbestos ? Shade::Tile : Shade::None;
	s.column = age < 0.4f ? (r.chance(0.6f) ? Kit::ColumnPlain : Kit::ColumnSquare) : r.chance(0.4f) ? Kit::ColumnTurned : r.chance(0.5f) ? Kit::ColumnRound : Kit::ColumnSquare;
	constexpr Kit Old[] = {Kit::RailCurls, Kit::RailBaluster, Kit::RailBlock, Kit::RailBaluster, Kit::RailSteel}, New[] = {Kit::RailSteel, Kit::RailGlass, Kit::RailPipe, Kit::RailSteel, Kit::RailPipe};
	s.rail = age < 0.4f ? r.pick(New) : r.pick(Old);
	s.oldTiles = age > 0.72f && b.floors == 1 && r.chance(0.7f);
	const Color clay = mix(paint(0.60f, 0.36f, 0.25f), paint(0.45f, 0.29f, 0.22f), r.unit());
	const Color sheets[] = {paint(0.50f, 0.24f, 0.18f), paint(0.32f, 0.44f, 0.57f), paint(0.64f, 0.66f, 0.66f), paint(0.30f, 0.44f, 0.35f), paint(0.46f, 0.20f, 0.17f)};
	s.tiles = b.roof < BuildingRoof::Asbestos ? clay : b.roof == BuildingRoof::Asbestos ? mix(paint(0.66f, 0.66f, 0.63f), paint(0.42f, 0.41f, 0.38f), age)
		: b.kind == BuildingKind::Shed ? paint(0.55f, 0.52f, 0.48f) : r.pick(sheets);

	s.gutters = house && age < 0.6f && r.chance(0.35f);

	s.first = trade ? r.range(3.45f, 3.9f) : r.range(2.95f, 3.2f);
	s.storey = trade ? r.range(3.05f, 3.35f) : r.range(2.95f, 3.15f);
	if (b.kind == BuildingKind::Supermarket) { s.first = 4.7f; }
	if (b.kind == BuildingKind::Warehouse) { s.first = r.range(5.6f, 7.0f); s.storey = 3.2f; }
	if (b.kind == BuildingKind::Shed) { s.first = r.range(2.1f, 2.6f); }
	if (b.kind == BuildingKind::School) { s.first = s.storey = 3.2f; }
	if (b.kind == BuildingKind::Temple) { s.first = 3.6f; }

	const float look = r.unit();
	if (b.roof == BuildingRoof::Unfinished && look < 0.45f) { s.upper = Upper::Rough; }
	else if (busy && look < 0.62f) { s.upper = look < 0.12f ? Upper::Panels : look < 0.26f ? Upper::Strip : look < 0.44f ? Upper::Board : Upper::Gallery; }
	else { s.upper = look < 0.74f ? Upper::Windows : look < 0.80f ? Upper::Arches : look < 0.90f ? Upper::Balcony : Upper::Gallery; }
	if (s.upper == Upper::Panels) { s.wall = Kit::Panel; s.paint = r.pick(Cladding); s.wear *= 0.5f; s.timber = false; s.frame = Metals[r.below(4)]; }
}

/** Boxes in the building's own axes and the level of the ground floor. The map puts the largest box first; the front is one of its sides. */
bool settle(Maker& m, std::span<const float> rects, Vec3 corner)
{
	const Building& b = m.b;
	const Frame place({b.at.x - corner.x, 0, b.at.z - corner.z}, b.angle);
	for (int i = 0; i < b.rectCount && m.count < static_cast<int>(m.boxes.size()); ++i)
	{
		const size_t k = static_cast<size_t>(b.firstRect + i) * 4;
		if (k + 4 > rects.size()) { break; }
		const float hx = rects[k + 2], hz = rects[k + 3];
		if (!std::isfinite(rects[k]) || !std::isfinite(rects[k + 1]) || !std::isfinite(hx) || !std::isfinite(hz) || hx < 0.6f || hz < 0.6f) { continue; }
		const Vec2 d{rects[k] - b.at.x, rects[k + 1] - b.at.z};
		Box& x = m.boxes[static_cast<size_t>(m.count++)];
		x = {dot(d, place.along), dot(d, place.out), std::min(hx, 150.0f), std::min(hz, 150.0f), b.floors, 0};
	}
	if (!m.count) { return false; }

	m.home = place;
	m.home.at.y = 0;
	float least = 1e9f, most = -1e9f, before = -1e9f, beforeLow = 1e9f;
	for (int i = 0; i < m.count; ++i)
	{
		const Box& x = m.boxes[static_cast<size_t>(i)];
		const Frame f(m.home.point(x.x, 0, x.z), m.home.yaw);
		const int nx = std::clamp(static_cast<int>(x.hx / 2), 2, 12), nz = std::clamp(static_cast<int>(x.hz / 2), 2, 12);
		for (int a = 0; a <= nx; ++a)
		{
			for (int c = 0; c <= nz; ++c)
			{
				const float h = m.land(f, lerp(-x.hx, x.hx, static_cast<float>(a) / static_cast<float>(nx)), lerp(-x.hz, x.hz, static_cast<float>(c) / static_cast<float>(nz)));
				least = std::min(least, h);
				most = std::max(most, h);
			}
		}
	}
	const Face front = m.face(0, b.front);
	for (int k = 0; k <= 8; ++k)
	{
		const float h = m.land(front, front.wide * static_cast<float>(k) / 8, 0.4f);
		before = std::max(before, h);
		beforeLow = std::min(beforeLow, h);
	}
	const bool trade = b.kind == BuildingKind::Shop || b.kind == BuildingKind::Supermarket || b.kind == BuildingKind::Office || b.kind == BuildingKind::Fuel;
	const bool store = b.kind == BuildingKind::Shed || b.kind == BuildingKind::Warehouse;
	// A shop begins at the level of the street and digs into the hill behind it; a house sits on top, but never more than a few steps up.
	float floor = trade ? before + 0.12f : store ? most + 0.05f : std::max(most, b.at.y) + 0.24f;
	floor = std::min(floor, std::max(before + 0.12f, beforeLow + (trade ? 0.75f : 1.35f)));
	m.home.at.y = floor;
	m.low = std::min(least, beforeLow) - floor;
	return true;
}
}

void Maker::house()
{
	const float dry = overhang() > 0.1f ? 1.0f : 0.0f;
	plinth();
	const Face front = face(0, b.front);
	const int bays = std::max(1, static_cast<int>((front.wide - 0.6f) / 2.9f));
	// The door goes to the first bay that no wing covers, or else to the front of the wing.
	const int wish = walls.below(bays);
	float doorAt = front.wide / 2;
	int doorBox = 0;
	bool found = false;
	for (int k = 0; k < bays && !found; ++k)
	{
		doorAt = front.wide * (static_cast<float>((wish + k) % bays) + 0.5f) / static_cast<float>(bays);
		found = isFree(freeOf(front, 0.5f), doorAt - 0.75f, doorAt + 0.75f);
	}
	for (int i = 1; i < count && !found; ++i)
	{
		const Face f = face(i, b.front);
		if (f.wide > 1.7f && isFree(freeOf(f, 0.5f), 0, f.wide)) { doorBox = i, doorAt = f.wide / 2, found = true; }
	}
	for (int i = 0; i < count; ++i)
	{
		const Box& x = boxes[static_cast<size_t>(i)];
		std::array<float, 4> inset{};
		// Walls that look at the road get real openings, the others windows on a solid wall.
		std::array<bool, 4> set{};
		for (int side = 0; side < 4; ++side)
		{
			const Face f = face(i, side);
			set[static_cast<size_t>(side)] = isRoad(f) && b.gap < 45 && f.wide > 2 && f.deep > 1.5f && isFree(freeOf(f, 0.5f), 0, f.wide);
			inset[static_cast<size_t>(side)] = set[static_cast<size_t>(side)] ? Skin : 0;
		}
		body(i, 0, x.top, inset);
		solid(Frame(home.point(x.x, 0, x.z), home.yaw), {-x.hx, low - 0.3f, -x.hz}, {x.hx, x.top, x.hz});
		for (int level = 0; level < x.levels; ++level)
		{
			const float y0 = level ? s.first + s.storey * static_cast<float>(level - 1) : 0, y1 = level ? y0 + s.storey : s.first;
			for (int side = 0; side < 4; ++side)
			{
				const Face f = face(i, side);
				wallWithWindows(f, level, y0, y1, set[static_cast<size_t>(side)], i == doorBox && side == b.front && level == 0, doorAt);
				if (level && (side == b.front || (dry < 0.5f && looks.chance(0.5f))) && s.wall == Kit::Wall)
				{
					for (const Range1& r : freeOf(f, y0)) { put(Kit::Band, f, {(r.from + r.to) / 2, y0, 0}, {r.to - r.from, 1, 1}, s.trim, Range::Middle); }
				}
			}
		}
		roofOver(i);
		for (int side = 0; side < 4; ++side) { fittings(face(i, side), x.top); }
	}
	porch(face(doorBox, b.front), doorAt);
}

/** What one still sees from a few hundred metres. */
void Maker::distant()
{
	const bool trade = b.kind == BuildingKind::Shop || b.kind == BuildingKind::Supermarket;
	if (b.kind == BuildingKind::Fuel) { fuel(); return; }
	if (isDagoba()) { temple(); return; }
	for (int i = 0; i < count && !full(); ++i)
	{
		const Box& x = boxes[static_cast<size_t>(i)];
		const Frame f(home.point(x.x, 0, x.z), home.yaw);
		box(s.wall, f, {-x.hx, low - 0.35f, -x.hz}, {x.hx, x.top, x.hz}, i ? s.sidePaint : s.paint, Range::Far, overhang() > 0.1f ? 1.0f : 0.0f);
	}
	for (int i = 0; i < count && !full(); ++i) { roofOver(i); }
	for (int level = 0; level < boxes[0].levels; ++level)
	{
		for (const int side : {b.front, (b.front + 2) % 4})
		{
			const Face f = face(0, side);
			if (full() || b.kind == BuildingKind::Shed || b.kind == BuildingKind::Warehouse) { return; }
			if (side != b.front && level) { continue; }
			const float y0 = level ? s.first + s.storey * static_cast<float>(level - 1) : 0, high = level ? s.storey : s.first;
			const Kit k = trade && !level && side == b.front ? Kit::FarShops : f.wide > 11 ? Kit::FarWindows4 : Kit::FarWindows2;
			put(k, f, {f.wide / 2, y0, 0}, {f.wide, high, 1}, s.trim, Range::Far);
		}
	}
}
}

std::optional<orbit::Glued> orbit::glue(const BuildingInfo::Shop& shop, float along, float width, bool needsGlass)
{
	constexpr float Edge = 0.03f, Smallest = 0.6f;
	std::optional<Glued> best;
	float nearest = 0;
	for (const BuildingInfo::Sheet& s : shop.sheets)
	{
		const float scale = std::min(1.0f, (s.to - s.from - 2 * Edge) / width);
		if ((needsGlass && !s.glass) || scale < Smallest) { continue; }
		const float half = width * scale / 2 + Edge;
		const float at = std::clamp(along, s.from + half, std::max(s.from + half, s.to - half)), away = std::abs(at - along);
		if (!best || away < nearest) { best = Glued{at, scale, s.out}, nearest = away; }
	}
	return best;
}

void orbit::build(const Building& b, std::span<const float> rects, std::span<const int32_t> signs, Vec3 corner, const HeightFn& ground, BuildingDetail detail, Placed& out, BuildingInfo& info)
{
	building::Maker m(b, ground, out, info);
	if (b.firstSign >= 0 && static_cast<size_t>(b.firstSign) < signs.size())
	{
		m.signs = signs.subspan(static_cast<size_t>(b.firstSign), std::min(static_cast<size_t>(std::max(b.signCount, 0)), signs.size() - static_cast<size_t>(b.firstSign)));
	}
	m.far = detail == BuildingDetail::Far;
	m.firstPart = out.parts.size();
	if (!building::settle(m, rects, corner)) { return; }
	if (b.kind == BuildingKind::Temple && b.roof > BuildingRoof::ClayGable) { m.b.roof = BuildingRoof::ClayHip; }
	building::dress(m);
	for (int i = 0; i < m.count; ++i)
	{
		building::Box& x = m.boxes[static_cast<size_t>(i)];
		// The wings of a house are often a floor lower than its middle.
		x.levels = i && b.floors > 1 && b.kind == BuildingKind::House && m.looks.chance(0.55f) ? b.floors - 1 : b.floors;
		x.top = m.s.first + m.s.storey * static_cast<float>(x.levels - 1) - 0.012f * static_cast<float>(i);
	}
	if (m.far) { m.distant(); return; }
	switch (b.kind)
	{
	case BuildingKind::House: m.house(); break;
	case BuildingKind::Shop: case BuildingKind::Supermarket: m.shops(); break;
	case BuildingKind::Office: m.office(); break;
	case BuildingKind::School: m.school(); break;
	case BuildingKind::Warehouse: m.warehouse(); break;
	case BuildingKind::Shed: m.shed(); break;
	case BuildingKind::Temple: m.temple(); break;
	case BuildingKind::Fuel: m.fuel(); break;
	}
}
