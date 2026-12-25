#include "BuildingMaker.h"

namespace orbit::building
{
namespace
{
constexpr float Recess = 1.35f;                               // how far the rooms stand back behind a gallery
const Color Shutters[] = {paint(0.66f, 0.68f, 0.70f), paint(0.62f, 0.64f, 0.66f), paint(0.38f, 0.51f, 0.65f), paint(0.76f, 0.74f, 0.68f), paint(0.36f, 0.50f, 0.42f), paint(0.56f, 0.28f, 0.24f), paint(0.75f, 0.76f, 0.76f)};
const Color Awnings[] = {paint(0.48f, 0.62f, 0.74f), paint(0.68f, 0.70f, 0.70f), paint(0.57f, 0.30f, 0.24f), paint(0.36f, 0.54f, 0.42f)};
const Color Stripes[] = {paint(0.70f, 0.15f, 0.13f), paint(0.13f, 0.42f, 0.28f), paint(0.15f, 0.32f, 0.58f), paint(0.78f, 0.55f, 0.15f)};
const Color Inside[] = {paint(0.90f, 0.89f, 0.85f), paint(0.78f, 0.86f, 0.80f), paint(0.78f, 0.84f, 0.89f), paint(0.90f, 0.85f, 0.72f), paint(0.90f, 0.80f, 0.76f)};
const Color Tiles[] = {paint(0.80f, 0.77f, 0.70f), paint(0.86f, 0.85f, 0.82f), paint(0.60f, 0.58f, 0.55f), paint(0.70f, 0.60f, 0.48f)};

enum class Front : uint8_t { Open, GlassOpen, FoldingOpen, Glass, Shut, Folding };
bool opens(Front f) { return f <= Front::FoldingOpen; }
Kit partOf(Front f)
{
	constexpr Kit Parts[] = {Kit::ShutterOpen, Kit::ShopGlassOpen, Kit::FoldingOpen, Kit::ShopGlass, Kit::ShutterClosed, Kit::FoldingClosed};
	return Parts[static_cast<size_t>(f)];
}
}

void Maker::board(const Face& f, float u0, float u1, float y0, float y1, float z, int32_t sign, BuildingInfo::Board::Kind kind, bool lit)
{
	const float w = u1 - u0, h = y1 - y0;
	if (w < 0.7f || h < 0.3f) { return; }
	put(lit ? Kit::SignLit : Kit::SignBox, f, {(u0 + u1) / 2, y0, z}, {w / 3, h / 0.9f, 1}, paint(0.75f, 0.75f, 0.73f), Range::Far, lit ? 1.0f : 0.0f).wear *= 0.5f;
	info.boards.push_back({f.point((u0 + u1) / 2, y0 + 0.03f * h, z + (lit ? 0.206f : 0.084f)), f.yaw, w * 0.975f, h * 0.94f, sign, kind, lit});
}

void Maker::blade(const Face& f, float u, float y)
{
	put(Kit::SignBlade, f, {u, y, 0}, {1, 1, 1}, paint(0.78f, 0.78f, 0.76f), Range::Far, 1);
	for (const float side : {-1.0f, 1.0f})
	{
		info.boards.push_back({f.point(u + side * 0.086f, y + 0.03f, 0.48f), f.yaw - side * Pi / 2, 0.54f, 2.14f, -1, BuildingInfo::Board::Kind::Blade, true});
	}
}

/** The cement strip between a shop and the road, with steps where the road lies lower. Gives its depth. */
float Maker::apron(const Face& f)
{
	// Up to the pavement, which is 1.95 m wide beside a road that has one, but not so far that a tall edge stands before the shop.
	float drop = 0, deep = b.gap < 0.9f ? 0.0f : std::clamp(b.gap - 1.95f, std::min(b.gap - 0.15f, 1.3f), 5.0f);
	for (;; deep -= 0.6f)
	{
		drop = 0;
		for (int k = 0; k <= 6; ++k) { drop = std::max(drop, -land(f, f.wide * static_cast<float>(k) / 6, deep + 0.2f)); }
		if (drop < 0.4f || deep < 1.9f) { break; }
	}
	const Color colour = mix(s.base, paint(0.55f, 0.53f, 0.49f), 0.6f);
	if (deep > 0)
	{
		box(Kit::Floor, f, {0, std::min(low, -drop) - 0.35f, 0}, {f.wide, -0.09f, deep}, colour, Range::Far, 0);
		solid(f, {0, std::min(low, -drop) - 0.35f, 0}, {f.wide, -0.09f, deep});
	}
	const float rest = drop - (deep > 0 ? 0.09f : 0);
	const int steps = std::min(static_cast<int>(rest / 0.19f), std::min(4, static_cast<int>((b.gap - deep) / 0.31f)));
	for (int k = 0; k < steps; ++k)
	{
		const float y = -(drop - rest) - rest * static_cast<float>(k + 1) / static_cast<float>(steps + 1);
		put(Kit::Step, f, {f.wide / 2, y, deep + 0.31f * static_cast<float>(k)}, {f.wide, 1, 1}, colour, Range::Middle);
		solid(f, {0, y - 0.9f, deep + 0.31f * static_cast<float>(k)}, {f.wide, y, deep + 0.31f * static_cast<float>(k + 1)});
	}
	return deep;
}

/** The ground floor behind and in one front: units side by side, each with its opening, its board and perhaps its room. */
void Maker::groundOfShops(const Face& f, int units, bool market, bool enter)
{
	const float high = s.first, door = market ? 3.3f : std::clamp(high - walls.range(0.85f, 1.05f), 2.4f, 2.9f), ceiling = high - 0.18f;
	const float unit = f.wide / static_cast<float>(units);
	const bool busy = b.rank >= 4;
	const auto insetOf = [&](int side) { return side != f.side && isRoad(face(0, side)) ? BodyGap : 0.0f; };
	const float left = insetOf((f.side + 1) % 4), right = f.wide - insetOf((f.side + 3) % 4), back = insetOf((f.side + 2) % 4);

	// How deep the rooms are, and whether the hill lets anybody in.
	float deep = std::min(f.deep - 0.5f - back, market ? 22.0f : walls.range(4.5f, 9.0f));
	enter = enter && deep > 2.4f;
	for (int a = 0; enter && a <= 6; ++a)
	{
		for (int c = 0; c <= 4; ++c)
		{
			if (land(f, f.wide * static_cast<float>(a) / 6, -deep * static_cast<float>(c) / 4) > -0.03f) { enter = false; }
		}
	}
	std::vector<Front> kinds;
	for (int i = 0; i < units; ++i)
	{
		const float p = walls.unit();
		Front k = busy ? (p < 0.48f ? Front::Open : p < 0.70f ? Front::GlassOpen : p < 0.82f ? Front::Glass : Front::Shut)
			: (p < 0.38f ? Front::Open : p < 0.50f ? Front::FoldingOpen : p < 0.58f ? Front::GlassOpen : p < 0.64f ? Front::Glass : p < 0.90f ? Front::Shut : Front::Folding);
		if (!enter && opens(k)) { k = k == Front::GlassOpen ? Front::Glass : k == Front::FoldingOpen ? Front::Folding : Front::Shut; }
		kinds.push_back(k);
	}
	const bool any = enter && (market || std::any_of(kinds.begin(), kinds.end(), opens));

	if (any)
	{
		// Behind the rooms the house is solid; its sides are walls.
		if (f.deep - back - deep > 0.35f) { box(s.side, f, {left, 0, -f.deep + back}, {right, high, -deep - 0.06f}, s.sidePaint, Range::Far, 1); }
		solid(f, {0, 0, -f.deep}, {f.wide, high, -deep});
		solid(f, {0, low - 0.3f, -f.deep}, {f.wide, 0.012f, 0});
		solid(f, {0, door, -deep}, {f.wide, high, 0});
		for (const bool end : {false, true})
		{
			const float u = end ? right - 0.18f : left;
			box(s.side, f, {u, 0, -deep - 0.06f}, {u + 0.18f, high, -Skin}, s.sidePaint, Range::Far, 1);
			solid(f, {u, 0, -deep}, {u + 0.18f, high, 0});
		}
	}
	std::vector<Opening> holes;
	const size_t before = info.shops.size();
	float shut = 0;                                            // where the closed stretch of the front began
	for (int i = 0; i < units; ++i)
	{
		const float a = unit * static_cast<float>(i), z = a + unit;
		const float in0 = std::max(a, left + 0.18f), in1 = std::min(z, right - 0.18f);      // of the room
		const Front kind = kinds[static_cast<size_t>(i)];
		const bool open = any && (market || opens(kind));
		const int32_t sign = i < static_cast<int>(signs.size()) ? signs[static_cast<size_t>(i)] : -1;
		const float pier = market ? 0.25f : 0.17f;
		const int bays = std::max(1, static_cast<int>(std::lround((unit - pier) / (market ? 4.2f : 3.3f))));
		const float each = (unit - pier) / static_cast<float>(bays);
		const Color shutter = walls.pick(Shutters);
		BuildingInfo::Shop shop{f.point((a + z) / 2, 0, 0), f.yaw, unit, b.gap, sign, -1, {}};
		for (int k = 0; k < bays; ++k)
		{
			Opening o;
			o.u0 = a + pier + each * static_cast<float>(k);
			o.u1 = o.u0 + each - pier;
			if (o.u1 - o.u0 < 0.8f) { continue; }
			o.y0 = 0, o.y1 = door;
			if (market)
			{
				o.open = any && k == bays / 2;
				o.part = o.open ? Kit::SuperDoor : any ? Kit::SuperGlass : Kit::ShopGlass;
				o.colour = paint(0.16f, 0.17f, 0.18f);
			}
			else
			{
				// One bay is always open where one can enter; the others may be shut for the day.
				const bool first = k == bays / 2, asleep = open && !first && kind != Front::GlassOpen && walls.chance(0.3f);
				o.part = asleep ? Kit::ShutterClosed : partOf(kind);
				o.open = open && !asleep;
				const bool wood = kind == Front::Folding || kind == Front::FoldingOpen;
				o.colour = wood ? s.door : kind == Front::Glass || kind == Front::GlassOpen ? paint(0.55f, 0.56f, 0.56f) : shutter;
			}
			holes.push_back(o);
			sheets(shop, o, (a + z) / 2);
			if (o.open)
			{
				// A glass front lets one through its door only, and the narrowest one still lets a person through.
				const float mid = (o.u0 + o.u1) / 2, half = o.part == Kit::ShopGlassOpen ? std::max(0.45f * (o.u1 - o.u0) / 3, 0.35f) : o.part == Kit::SuperDoor ? 1.0f * (o.u1 - o.u0) / 4 : (o.u1 - o.u0) / 2 - 0.05f;
				solid(f, {shut, 0, -Skin}, {mid - half, door, 0});
				shut = mid + half;
				info.doors.push_back({f.point(mid, 0, 0), f.yaw, true});
			}
		}
		if (any && !open) { box(Kit::Dark, f, {in0, 0, -deep}, {in1, high, -BodyGap}, {0.02f, 0.02f, 0.02f}, Range::Far); solid(f, {a, 0, -deep}, {z, high, -0.1f}); }
		if (open)
		{
			const Color colour = walls.pick(Inside);
			box(walls.chance(0.7f) ? Kit::FloorTile : Kit::Floor, f, {in0, -0.1f, -deep}, {in1, 0.012f, -0.0f}, walls.pick(Tiles), Range::Middle, UnderRoof);
			box(Kit::InnerWall, f, {in0, 0, -deep - 0.06f}, {in1, ceiling, -deep}, colour, Range::Middle);
			box(Kit::InnerWall, f, {in0, ceiling, -deep}, {in1, high, -Skin}, paint(0.88f, 0.87f, 0.84f), Range::Middle);
			if (i == 0) { box(Kit::InnerWall, f, {in0, 0, -deep}, {in0 + 0.012f, ceiling, -Skin}, colour, Range::Middle); }
			if (i == units - 1) { box(Kit::InnerWall, f, {in1 - 0.012f, 0, -deep}, {in1, ceiling, -Skin}, colour, Range::Middle); }
			const float at = in1 - std::min(0.8f, (in1 - in0) / 2);
			if (in1 - in0 > 1.6f)
			{
				put(Kit::DoorSteel, f, {at, 0.012f, -deep}, {0.9f, 0.95f, 1}, s.door, Range::Near);
				info.doors.push_back({f.point(at, 0.012f, -deep), f.yaw, false});
			}
			const int rows = std::clamp(static_cast<int>(deep / 3.6f), 1, 5), lines = market ? std::clamp(static_cast<int>((in1 - in0) / 3.4f), 1, 5) : 1;
			for (int r = 0; r < rows; ++r)
			{
				for (int c = 0; c < lines; ++c)
				{
					const Vec3 p{lerp(in0, in1, (static_cast<float>(c) + 0.5f) / static_cast<float>(lines)), ceiling, -deep * (static_cast<float>(r) + 0.5f) / static_cast<float>(rows)};
					const Part& lamp = put(Kit::TubeLight, f, p, {1, 1, 1}, {1, 1, 1}, Range::Near, 2);     // on by day too
					info.lights.push_back({f.point(p.x, p.y - 0.06f, p.z), f.yaw, 1.2f, 0.05f, BuildingInfo::Light::Kind::Lamp, lamp.seed});
				}
			}
			if (!market && walls.chance(0.4f)) { put(Kit::CeilingFan, f, {(in0 + in1) / 2, ceiling, -deep * 0.5f}, {1, 1, 1}, {1, 1, 1}, Range::Near); }
			shop.inside = static_cast<int>(info.rooms.size());
			info.rooms.push_back({f.point((in0 + in1) / 2, 0.012f, -(deep + Skin) / 2), {(in1 - in0) / 2, ceiling / 2, (deep - Skin) / 2}, f.yaw, sign});
		}
		if (any && i + 1 < units) { box(Kit::InnerWall, f, {z - 0.05f, 0, -deep}, {z + 0.05f, high, -Skin}, walls.pick(Inside), Range::Middle); solid(f, {z - 0.05f, 0, -deep}, {z + 0.05f, high, 0}); }
		info.shops.push_back(shop);
		const float top = std::min(high + (b.floors > 1 ? 0.12f : -0.05f), door + (market ? 1.45f : 1.15f));
		board(f, a + 0.05f, z - 0.05f, door + 0.10f, top, 0.0f, sign, BuildingInfo::Board::Kind::Front, busy ? walls.chance(0.55f) : walls.chance(0.15f));
	}
	if (any) { solid(f, {shut, 0, -Skin}, {f.wide, door, 0}); }
	skin(f, 0, high, holes, s.wall, s.paint, b.floors > 1 || overhang() > 0.1f ? 0.7f : 0.0f);
	for (const Opening& o : holes)
	{
		const size_t first = out.parts.size();
		window(f, o, true, BuildingInfo::Light::Kind::Shop);
		if (!o.open) { continue; }
		// The front that window() put there becomes one of the two states of a gate.
		BuildingInfo::Gate gate;
		gate.open = gate.shut = out.parts[first];
		out.parts.erase(out.parts.begin() + static_cast<std::ptrdiff_t>(first));
		gate.glass = o.part == Kit::ShopGlassOpen || o.part == Kit::SuperDoor;
		const float mid = (o.u0 + o.u1) / 2, w = o.u1 - o.u0;
		if (gate.glass)
		{
			gate.shut.id = static_cast<uint16_t>(Kit::ShutterClosed);
			gate.shut.at = f.point(mid, 0, o.part == Kit::SuperDoor ? 0.14f : 0.10f);
			gate.shut.size = {w / 3.0f, door / 2.6f, 1};
			gate.shut.colour = Shutters[0];
		}
		else { gate.shut.id = static_cast<uint16_t>(o.part == Kit::FoldingOpen ? Kit::FoldingClosed : Kit::ShutterClosed); }
		gate.solid = {f.point(mid, door / 2, -Skin / 2), {w / 2, door / 2, Skin / 2}, f.yaw, 0};
		gate.shop = static_cast<int>(before) + std::clamp(static_cast<int>(mid / unit), 0, units - 1);
		info.gates.push_back(gate);
	}
	if (!any)
	{
		std::array<float, 4> inset{};
		for (int side = 0; side < 4; ++side) { inset[static_cast<size_t>(side)] = isRoad(face(0, side)) ? BodyGap : 0; }
		body(0, 0, high, inset);
		const Box& x = boxes[0];
		solid(Frame(home.point(x.x, 0, x.z), home.yaw), {-x.hx, low - 0.3f, -x.hz}, {x.hx, high, x.hz});
	}
	if (!market && b.gap > 1.1f && walls.chance(0.42f))
	{
		const bool canvas = walls.chance(0.28f);
		run(canvas ? Kit::AwningCanvas : walls.chance(0.14f) ? Kit::AwningGlass : Kit::AwningSheet, f, 0.04f, f.wide - 0.04f, door + (canvas ? 0.18f : 0.07f), 0, 3, canvas ? walls.pick(Stripes) : walls.pick(Awnings), Range::Far);
	}
	if (!market) { run(Kit::Cables, f, 0, f.wide, high - 0.06f, 0, 3, {0.02f, 0.02f, 0.02f}, Range::Near); }
}

/** One floor above the shops, on the side of a road. */
void Maker::upperFloor(const Face& f, int level, float y0, float y1, Upper look)
{
	const BuildingInfo::Light::Kind room = b.kind == BuildingKind::Office ? BuildingInfo::Light::Kind::Office : BuildingInfo::Light::Kind::Home;
	const bool top = y1 > boxes[0].top - 0.1f;
	const float dry = top && overhang() < 0.1f ? 0.0f : 0.75f;
	if (f.wide < 3.2f && look != Upper::Rough) { look = Upper::Windows; }
	switch (look)
	{
	case Upper::Strip: case Upper::Panels:
	{
		const float side = look == Upper::Strip ? 0.4f : std::max(0.4f, f.wide * 0.12f), a = side, z = f.wide - side, sill = y0 + 0.72f, head = std::min(sill + 1.85f, y1 - 0.4f);
		skin(f, y0, y1, {{a, z, sill, head}}, s.wall, s.paint, dry);
		const int n = std::max(1, static_cast<int>(std::lround((z - a) / 1.2f)));
		const float each = (z - a) / static_cast<float>(n);
		for (int k = 0; k < n; ++k) { window(f, {a + each * static_cast<float>(k), a + each * static_cast<float>(k + 1), sill, head, Kit::WindowStrip}, true, room); }
		if (look == Upper::Strip) { put(Kit::Ledge, f, {f.wide / 2, head + 0.08f, 0}, {f.wide, 1, 1}, s.trim, Range::Middle); }
		break;
	}
	case Upper::Arches:
	{
		skin(f, y0, y1, {}, s.wall, s.paint, dry);
		const int n = std::max(1, static_cast<int>(f.wide / 2.3f));
		const float each = f.wide / static_cast<float>(n);
		for (int k = 0; k < n; ++k)
		{
			const float mid = each * (static_cast<float>(k) + 0.5f);
			window(f, {mid - 0.6f, mid + 0.6f, y0 + 0.75f, y0 + 2.5f, Kit::WindowArch}, false, room);
		}
		break;
	}
	case Upper::Gallery:
	{
		Face inner = f;
		inner.at = f.point(0, 0, -Recess);
		box(Kit::Floor, f, {0, y0 - 0.02f, -Recess}, {f.wide, y0 + 0.02f, -0.02f}, paint(0.50f, 0.27f, 0.21f), Range::Far);
		box(s.wall, f, {0, y0 - 0.14f, -Recess}, {f.wide, y0 - 0.02f, 0}, s.trim, Range::Far, 0.6f);
		box(Kit::Trim, f, {0, y1 - 0.42f, -0.24f}, {f.wide, y1 - (top ? 0 : 0.14f), 0}, s.paint, Range::Far, dry);
		if (top) { box(Kit::Trim, f, {0, y1 - 0.1f, -Recess}, {f.wide, y1, -0.24f}, s.trim, Range::Far, 1); }
		solid(f, {0, y0 - 0.14f, -Recess}, {f.wide, y0 + 0.02f, 0});
		const int posts = std::max(2, static_cast<int>(std::lround(f.wide / 3.2f)) + 1);
		for (int k = 0; k < posts; ++k)
		{
			const float u = lerp(0.12f, f.wide - 0.12f, static_cast<float>(k) / static_cast<float>(posts - 1));
			put(s.column, f, {u, y0 + 0.02f, -0.125f}, {0.95f, (y1 - y0 - 0.44f) / 2.7f, 0.95f}, s.column == Kit::ColumnPlain ? s.paint : s.trim, Range::Far);
			solid(f, {u - 0.12f, y0, -0.24f}, {u + 0.12f, y1 - 0.4f, 0});
			if (k + 1 < posts) { rails(f, u + 0.13f, lerp(0.12f, f.wide - 0.12f, static_cast<float>(k + 1) / static_cast<float>(posts - 1)) - 0.13f, y0 + 0.02f, -0.12f); }
		}
		const float at = inner.wide * walls.range(0.2f, 0.8f);
		wallWithWindows(inner, level, y0 + 0.02f, y1, false, true, at);
		for (const float u : {0.0f, f.wide - 0.16f}) { box(s.side, f, {u, y0, -Recess}, {u + 0.16f, y1, -0.24f}, s.sidePaint, Range::Far, 1); }
		break;
	}
	case Upper::Board:
	{
		wallWithWindows(f, level, y0, y1, true, false, 0);
		const float w = std::min(f.wide * walls.range(0.62f, 0.96f), 9.0f), h = std::min(std::max(w * 0.27f, 1.25f), y1 - y0 - 0.65f), u = lerp(0.05f, f.wide - w - 0.05f, walls.chance(0.6f) ? 0.5f : walls.unit());
		const int32_t sign = signs.empty() || walls.chance(0.45f) ? -1 : signs[static_cast<size_t>(walls.below(static_cast<int>(signs.size())))];
		board(f, u, u + w, y0 + 0.45f, y0 + 0.45f + h, s.shade == Shade::None ? 0.16f : 0.6f, sign, BuildingInfo::Board::Kind::Upper, walls.chance(0.3f));
		for (const float x : {u + 0.3f, u + w - 0.3f})
		{
			for (const float y : {y0 + 0.6f, y0 + 0.3f + h}) { box(Kit::Steel, f, {x - 0.02f, y, 0}, {x + 0.02f, y + 0.04f, s.shade == Shade::None ? 0.18f : 0.62f}, paint(0.35f, 0.35f, 0.36f), Range::Near); }
		}
		break;
	}
	case Upper::Rough:
	{
		std::vector<Opening> holes = layout(f, level, y0, true, false, 0);
		skin(f, y0, y1, holes, s.wall, s.paint, dry);
		for (const Opening& o : holes)
		{
			box(Kit::Dark, f, {o.u0, o.y0, -Skin + 0.002f}, {o.u1, o.y1, -Skin + 0.02f}, {0.02f, 0.02f, 0.02f}, Range::Far);
			if (walls.chance(0.3f)) { box(Kit::Timber, f, {o.u0, o.y0, -0.12f}, {o.u1, lerp(o.y0, o.y1, walls.range(0.4f, 1.0f)), -0.09f}, paint(0.55f, 0.42f, 0.28f), Range::Middle); }
			taken.push_back({f.box, f.side, o});
		}
		break;
	}
	default:
		wallWithWindows(f, level, y0, y1, true, false, 0);
		if (look == Upper::Balcony && b.gap > 0.6f && level > 0)
		{
			const float deep = std::min(1.1f, b.gap - 0.1f);
			balcony(f, 0.05f, f.wide - 0.05f, y0, deep);
			for (float u = 0.9f; u < f.wide - 0.9f; u += 0.2f)
			{
				if (!isClear(f, u - 0.6f, u + 0.6f, y0, y0 + 2.3f)) { continue; }
				window(f, {u - 0.45f, u + 0.45f, y0, y0 + 2.2f, Kit::DoorGlazed, true}, false, room);
				break;
			}
		}
		break;
	}
	if (s.wall != Kit::Panel) { put(Kit::Band, f, {f.wide / 2, y0, 0}, {f.wide, 1, 1}, s.trim, Range::Middle); }
}

void Maker::upperFloors()
{
	const Box& x = boxes[0];
	if (x.levels < 2) { return; }
	std::array<float, 4> inset{}, hollow{};
	for (int side = 0; side < 4; ++side)
	{
		const bool road = isRoad(face(0, side)), gallery = side == b.front && s.upper == Upper::Gallery && face(0, side).wide >= 3.2f && face(0, side).deep > 3.5f;
		inset[static_cast<size_t>(side)] = gallery ? Recess : road ? Skin : 0;
		hollow[static_cast<size_t>(side)] = gallery ? Recess : 0;
	}
	body(0, s.first, x.top, inset);
	solid(Frame(home.point(x.x, 0, x.z), home.yaw), {-x.hx + hollow[3], s.first, -x.hz + hollow[0]}, {x.hx - hollow[1], x.top, x.hz - hollow[2]});
	for (int level = 1; level < x.levels; ++level)
	{
		const float y0 = s.first + s.storey * static_cast<float>(level - 1), y1 = std::min(y0 + s.storey, x.top);
		for (int side = 0; side < 4; ++side)
		{
			const Face f = face(0, side);
			if (!isRoad(f)) { wallWithWindows(f, level, y0, y1, false, false, 0); continue; }
			const bool gallery = hollow[static_cast<size_t>(side)] > 0;
			Upper look = s.upper == Upper::Gallery && !gallery ? Upper::Windows : s.upper;
			if (look == Upper::Board && (level > 1 || side != b.front)) { look = Upper::Windows; }
			upperFloor(f, level, y0, y1, look);
		}
	}
	const Face front = face(0, b.front);
	if (b.rank >= 3 && b.gap > 0.9f && x.top - s.first > 2.7f && s.upper != Upper::Gallery && s.upper != Upper::Balcony && walls.chance(b.rank >= 4 ? 0.5f : 0.2f))
	{
		blade(front, walls.chance(0.5f) ? 0.22f : front.wide - 0.22f, s.first + 0.35f);
	}
}

void Maker::wings()
{
	for (int i = 1; i < count; ++i)
	{
		const Box& x = boxes[static_cast<size_t>(i)];
		body(i, 0, x.top, {});
		solid(Frame(home.point(x.x, 0, x.z), home.yaw), {-x.hx, low - 0.3f, -x.hz}, {x.hx, x.top, x.hz});
		for (int level = 0; level < x.levels; ++level)
		{
			const float y0 = level ? s.first + s.storey * static_cast<float>(level - 1) : 0, y1 = level ? y0 + s.storey : s.first;
			for (int side = 0; side < 4; ++side) { wallWithWindows(face(i, side), level, y0, y1, false, false, 0); }
		}
	}
	for (int i = 0; i < count; ++i)
	{
		roofOver(i);
		for (int side = 0; side < 4; ++side) { fittings(face(i, side), boxes[static_cast<size_t>(i)].top); }
	}
}

void Maker::shops()
{
	plinth();
	// Where a wing stands before the front only the rest of it has shops, and nobody can enter.
	Face front = face(0, b.front);
	bool covered = false;
	const std::vector<Range1> open = freeOf(front, 0.5f);
	if (!isFree(open, 0, front.wide))
	{
		covered = true;
		Range1 best{0, 0};
		for (const Range1& r : open) { if (r.to - r.from > best.to - best.from) { best = r; } }
		for (const Range1& r : open) { if (r.from != best.from) { box(s.wall, front, {r.from, 0, -BodyGap}, {r.to, s.first, 0}, s.paint, Range::Far, 0.7f); } }
		front.at = front.point(best.from, 0, 0);
		front.wide = best.to - best.from;
	}
	const bool market = b.kind == BuildingKind::Supermarket;
	const int most = std::max(1, static_cast<int>(front.wide / 2.3f));
	const int units = market ? 1 : std::clamp(signs.empty() ? static_cast<int>(std::lround(front.wide / 4.2f)) : static_cast<int>(signs.size()), 1, most);
	if (front.wide > 1.2f)
	{
		apron(front);
		groundOfShops(front, units, market, !covered);
	}
	else { body(0, 0, s.first, {}); }
	for (int side = 0; side < 4; ++side)
	{
		const Face f = face(0, side);
		if (side == b.front) { continue; }
		if (!isRoad(f)) { wallWithWindows(f, 0, 0, s.first, false, false, 0); continue; }
		// The side of a corner shop: shutters and glass, nobody enters here.
		const int bays = std::max(1, static_cast<int>(std::lround(f.wide / 3.6f)));
		const float each = f.wide / static_cast<float>(bays), high = std::clamp(s.first - 0.95f, 2.4f, 2.9f);
		std::vector<Opening> holes;
		for (int k = 0; k < bays; ++k)
		{
			if (each < 1.4f || walls.chance(0.25f)) { continue; }
			Opening o{each * static_cast<float>(k) + 0.2f, each * static_cast<float>(k + 1) - 0.2f, 0, high, walls.chance(0.4f) ? Kit::ShopGlass : Kit::ShutterClosed};
			o.colour = o.part == Kit::ShopGlass ? paint(0.55f, 0.56f, 0.56f) : walls.pick(Shutters);
			holes.push_back(o);
		}
		skin(f, 0, s.first, holes, s.wall, s.paint, 0.7f);
		for (const Opening& o : holes) { window(f, o, true, BuildingInfo::Light::Kind::Shop); }
		board(f, 0.1f, f.wide - 0.1f, high + 0.10f, std::min(s.first - 0.05f, high + 1), 0, signs.empty() ? -1 : signs[0], BuildingInfo::Board::Kind::Front, false);
	}
	upperFloors();
	wings();
}

void Maker::office()
{
	plinth();
	const Face front = face(0, b.front);
	std::array<float, 4> inset{};
	for (int side = 0; side < 4; ++side) { inset[static_cast<size_t>(side)] = isRoad(face(0, side)) ? BodyGap : 0; }
	body(0, 0, s.first, inset);
	const Box& x = boxes[0];
	solid(Frame(home.point(x.x, 0, x.z), home.yaw), {-x.hx, low - 0.3f, -x.hz}, {x.hx, s.first, x.hz});
	apron(front);
	for (int side = 0; side < 4; ++side)
	{
		const Face f = face(0, side);
		if (side != b.front) { wallWithWindows(f, 0, 0, s.first, isRoad(f), false, 0); continue; }
		std::vector<Opening> holes;
		const float w = std::min(3.0f, f.wide - 0.6f), mid = f.wide / 2;
		const int n = std::max(0, static_cast<int>((mid - w / 2 - 0.3f) / 2.3f));
		const float each = (mid - w / 2) / static_cast<float>(std::max(n, 1));
		const Kit pane = next(s.timber ? Kit::WindowTimber1 : Kit::WindowAlu1, 2);
		for (int k = 0; k < n; ++k) { const float u = each * (static_cast<float>(k) + 0.5f); holes.push_back({u - 0.8f, u + 0.8f, 0.85f, 2.5f, pane}); }
		holes.push_back({mid - w / 2, mid + w / 2, 0, 2.5f, Kit::ShopGlass, true});
		for (int k = 0; k < n; ++k) { const float u = mid + w / 2 + each * (static_cast<float>(k) + 0.5f); holes.push_back({u - 0.8f, u + 0.8f, 0.85f, 2.5f, pane}); }
		skin(f, 0, s.first, holes, s.wall, s.paint, 0.7f);
		for (const Opening& o : holes) { window(f, o, true, BuildingInfo::Light::Kind::Office); }
		info.doors.push_back({f.point(mid, 0, 0), f.yaw, true});
		if (b.gap > 1.2f)
		{
			box(Kit::Trim, f, {mid - w / 2 - 0.3f, 2.62f, 0}, {mid + w / 2 + 0.3f, 2.80f, 1.1f}, s.trim, Range::Far);
			solid(f, {mid - w / 2 - 0.3f, 2.62f, 0}, {mid + w / 2 + 0.3f, 2.80f, 1.1f});
		}
		if (!signs.empty())
		{
			const float wide = std::min(f.wide * 0.8f, 8.0f);
			board(f, mid - wide / 2, mid + wide / 2, 2.84f, std::min(s.first + 0.1f, 3.9f), 0.05f, signs[0], BuildingInfo::Board::Kind::Front, true);
			BuildingInfo::Shop shop{f.point(mid, 0, 0), f.yaw, f.wide, b.gap, signs[0], -1, {}};
			for (const Opening& o : holes) { sheets(shop, o, mid); }
			info.shops.push_back(shop);
		}
	}
	upperFloors();
	wings();
}
}
