#include "BuildingMaker.h"

namespace orbit::building
{
namespace
{
constexpr float Sill = 0.85f, Head = 2.2f;                    // of an ordinary window, above the floor of its storey

/** Size of the opening a window or door was modelled for. Its bounds may be wider: leaves stand open. */
Vec2 madeFor(Kit k)
{
	switch (k)
	{
	case Kit::WindowTimber1: case Kit::WindowAlu1: return {0.6f, 1.35f};
	case Kit::WindowTimber2: case Kit::WindowAlu2: case Kit::WindowTimber2Open: return {1.2f, 1.35f};
	case Kit::WindowTimber3: case Kit::WindowAlu3: case Kit::WindowTimber3Open: return {1.8f, 1.35f};
	case Kit::WindowTimber4: case Kit::WindowAlu4: return {2.4f, 1.35f};
	case Kit::WindowArch: return {1.2f, 1.75f};
	case Kit::WindowLouvre: return {0.6f, 0.6f};
	case Kit::WindowTopHung: return {0.9f, 0.5f};
	case Kit::WindowStrip: return {1.2f, 1.8f};
	case Kit::WindowTall: return {0.6f, 2.4f};
	case Kit::VentBlocks: return {0.9f, 0.3f};
	case Kit::DoorDouble: return {1.4f, 2.2f};
	case Kit::DoorSheet: return {0.92f, 1.95f};
	case Kit::DoorPanel: case Kit::DoorGlazed: case Kit::DoorSteel: return {1.0f, 2.2f};
	case Kit::SuperGlass: case Kit::SuperDoor: return {4.0f, 3.2f};
	case Kit::WarehouseDoor: return {4.0f, 4.2f};
	default: return {3.0f, 2.6f};                             // shop fronts
	}
}
bool isShop(Kit k) { return k >= Kit::ShutterClosed && k <= Kit::SuperDoor; }
bool isGlass(Kit k) { return (k >= Kit::WindowTimber1 && k <= Kit::WindowTall) || k == Kit::ShopGlass || k == Kit::ShopGlassOpen || k == Kit::SuperGlass || k == Kit::DoorGlazed; }
}

void Maker::sheets(BuildingInfo::Shop& shop, const Opening& o, float foot)
{
	// As the parts are made in pipeline/unreal/kit.py: panes 14 cm behind the wall with a door between them, or slats and boards from side to side.
	const auto add = [&](float from, float to, float out, bool glass)
	{
		const float mid = (o.u0 + o.u1) / 2 - foot, scale = (o.u1 - o.u0) / madeFor(o.part).x;
		shop.sheets.push_back({mid + from * scale, mid + to * scale, out, glass});
	};
	switch (o.part)
	{
	case Kit::ShopGlass: case Kit::ShopGlassOpen: add(-1.45f, -0.53f, -0.137f, true); add(0.53f, 1.45f, -0.137f, true); break;
	case Kit::SuperGlass: for (const float a : {-1.94f, -0.63f, 0.68f}) { add(a, a + 1.26f, -0.137f, true); } break;
	case Kit::ShutterClosed: add(-1.42f, 1.42f, -0.132f, false); break;
	case Kit::FoldingClosed: add(-1.40f, 1.40f, -0.109f, false); break;
	default: break;                                            // one walks through it, or it is no shop front
	}
}

void Maker::skin(const Face& f, float y0, float y1, const std::vector<Opening>& holes, Kit wall, Color colour, float dry, float from, float to)
{
	if (to < 0) { to = f.wide; }
	const auto piece = [&](float u0, float a, float u1, float b_, float extra)
	{
		if (u1 - u0 > 0.004f && b_ - a > 0.004f) { box(wall, f, {u0, a, -Skin}, {u1, b_, 0}, colour, Range::Far, extra); }
	};
	float head = y0;
	for (const Opening& o : holes) { head = std::max(head, o.y1); }
	piece(from, head, to, y1, dry);                            // the strip above all openings
	float at = from;
	for (const Opening& o : holes)
	{
		piece(at, y0, o.u0, head, 1);
		piece(o.u0, y0, o.u1, o.y0, 0.25f);                    // below a sill the rain leaves its marks
		piece(o.u0, o.y1, o.u1, head, 1);
		at = o.u1;
	}
	if (head > y0) { piece(at, y0, to, head, 1); }
}

void Maker::window(const Face& f, const Opening& o, bool set, BuildingInfo::Light::Kind room)
{
	const Vec2 made = madeFor(o.part);
	const float w = o.u1 - o.u0, h = o.y1 - o.y0, mid = (o.u0 + o.u1) / 2;
	const float z = isShop(o.part) || !set ? 0.0f : -0.10f;
	const float extra = room == BuildingInfo::Light::Kind::Shop ? 1.0f : room == BuildingInfo::Light::Kind::Office ? 2.0f : room == BuildingInfo::Light::Kind::School ? 3.0f : 0.0f;
	const Color colour = o.colour ? *o.colour : o.door && !isGlass(o.part) && !isShop(o.part) ? s.door : s.frame;
	const Part& p = put(o.part, f, {mid, o.y0, z}, {w / made.x, h / made.y, 1}, colour, isShop(o.part) ? Range::Far : Range::Middle, o.part == Kit::WindowTall ? 4.0f : extra);
	if (isGlass(o.part)) { info.lights.push_back({f.point(mid, (o.y0 + o.y1) / 2, z + 0.03f), f.yaw, w, h, room, p.seed}); }
	taken.push_back({f.box, f.side, o});
	if (isShop(o.part)) { return; }
	if (o.door)
	{
		if (!set) { put(w > 1.2f ? Kit::SurroundDouble : Kit::SurroundDoor, f, {mid, o.y0, 0}, {w / (w > 1.2f ? 1.4f : 1.0f), h / 2.2f, 1}, s.bands ? s.trim : s.sidePaint, Range::Near); }
		return;
	}
	if (o.part == Kit::WindowArch || o.part == Kit::WindowStrip || o.part == Kit::VentBlocks || o.part == Kit::WindowTall) { return; }
	const int leaves = std::clamp(static_cast<int>(std::lround(w / 0.6f)), 1, 4);
	if (h < 1)
	{
		if (!set) { put(Kit::SurroundSmall, f, {mid, o.y0, 0}, {w / 0.6f, h / 0.6f, 1}, s.bands ? s.trim : s.sidePaint, Range::Near); }
	}
	else if (!set || s.bands) { put(next(Kit::Surround1, leaves - 1), f, {mid, o.y0, 0}, {w / (0.6f * static_cast<float>(leaves)), h / 1.35f, 1}, s.bands ? s.trim : set ? s.paint : s.sidePaint, Range::Middle); }
	if (set && !s.bands) { put(Kit::Sill, f, {mid, o.y0, 0}, {w + 0.14f, 1, 1}, s.trim, Range::Near); }
	const bool opened = o.part == Kit::WindowTimber2Open || o.part == Kit::WindowTimber3Open;
	if (s.grill >= 0 && h > 1 && leaves > 1 && !opened)
	{
		const float gw = leaves == 2 ? 1.2f : 1.8f;
		put(next(Kit::GrillBars2, s.grill * 2 + (leaves > 2)), f, {mid, o.y0, z}, {w / gw, h / 1.35f, 1}, s.iron, Range::Near);
	}
}

void Maker::shade(const Face& f, const Opening& o)
{
	const float mid = (o.u0 + o.u1) / 2, w = o.u1 - o.u0;
	const float left = std::max(o.u0 - 0.18f, 0.0f), right = std::min(o.u1 + 0.18f, f.wide);
	switch (s.shade)
	{
	case Shade::Ledge: put(Kit::Ledge, f, {(left + right) / 2, o.y1 + 0.13f, 0}, {right - left, 1, 1}, s.trim, Range::Middle); break;
	case Shade::Hood: put(Kit::Hood, f, {(left + right) / 2, o.y1 + 0.10f, 0}, {right - left, 1, 1}, s.trim, Range::Middle); break;
	case Shade::Tile:
		if (w > 1 && o.u0 > 0.3f && o.u1 < f.wide - 0.3f) { put(w < 1.5f ? Kit::HoodTile2 : Kit::HoodTile3, f, {mid, o.y1 + 0.13f, 0}, {std::max(1.0f, (w + 0.5f) / (w < 1.5f ? 1.7f : 2.3f)), 1, 1}, s.tiles, Range::Middle); }
		break;
	default: break;
	}
}

/** Where the windows and the door of one storey of one wall go. */
std::vector<Opening> Maker::layout(const Face& f, int level, float y0, bool set, bool door, float doorNear)
{
	std::vector<Opening> all;
	if (f.wide < 1.7f) { return all; }
	const bool house = b.kind == BuildingKind::House, office = b.kind == BuildingKind::Office || b.kind == BuildingKind::School;
	const bool front = f.side == b.front;
	const float spacing = office ? 2.6f : front ? 2.9f : 3.5f;
	const int bays = std::max(1, static_cast<int>((f.wide - 0.6f) / spacing));
	const float step = f.wide / static_cast<float>(bays);
	const int doorBay = door ? std::clamp(static_cast<int>(doorNear / step), 0, bays - 1) : -1;
	const std::vector<Range1> open = freeOf(f, y0 + 0.5f);
	const float missing = office ? 0.05f : front ? 0.12f : house ? 0.38f : 0.6f;
	const bool wide = walls.chance(0.5f);                      // the size most windows of this wall have
	for (int i = 0; i < bays; ++i)
	{
		const float mid = step * (static_cast<float>(i) + 0.5f);
		const float roll = walls.unit(), size = walls.unit(), shift = walls.range(-0.5f, 0.5f);
		Opening o;
		o.door = i == doorBay;
		if (o.door)
		{
			const bool two = f.wide > 6 && step > 2.2f && b.floors + (f.wide > 9) > 1 && size < 0.6f;
			o.part = two ? Kit::DoorDouble : Kit::DoorPanel;
			const float w = two ? 1.4f : 1.0f;
			o.u0 = mid - w / 2, o.u1 = mid + w / 2, o.y0 = y0, o.y1 = y0 + Head;
		}
		else
		{
			if (roll < missing) { continue; }
			if (house && !front && size < 0.36f)               // a bathroom or a kitchen
			{
				const bool louvre = size < 0.2f;
				const float w = louvre ? 0.6f : 0.9f, at = mid + shift * std::max(0.0f, step - w - 0.8f);
				o.part = louvre ? Kit::WindowLouvre : Kit::WindowTopHung;
				o.u0 = at - w / 2, o.u1 = at + w / 2, o.y0 = y0 + (louvre ? 1.6f : 1.7f), o.y1 = y0 + Head;
			}
			else
			{
				float w = office ? std::min(step * 0.72f, 2.4f) : size < 0.18f ? 0.75f : (wide ? size < 0.8f : size > 0.9f) ? 1.8f : 1.2f;
				if (front && house && level == 0 && f.wide > 8 && size > 0.86f) { w = 2.4f; }
				w = std::min(w, step - 0.75f);
				if (w < 0.5f) { continue; }
				const int leaves = std::clamp(static_cast<int>(std::lround(w / 0.6f)), 1, 4);
				o.part = next(s.timber ? Kit::WindowTimber1 : Kit::WindowAlu1, leaves - 1);
				if (s.timber && (leaves == 2 || leaves == 3) && shift > 0.2f && !(set && s.shade == Shade::Tile)) { o.part = leaves == 2 ? Kit::WindowTimber2Open : Kit::WindowTimber3Open; }
				o.u0 = mid - w / 2, o.u1 = mid + w / 2, o.y0 = y0 + Sill, o.y1 = y0 + Head;
			}
		}
		if (!isFree(open, o.u0 - 0.2f, o.u1 + 0.2f)) { continue; }
		if (!o.door && land(f, (o.u0 + o.u1) / 2, 0.4f) > o.y0 - 0.12f) { continue; }     // the hill stands before it
		all.push_back(o);
	}
	return all;
}

void Maker::wallWithWindows(const Face& f, int level, float y0, float y1, bool set, bool door, float doorNear)
{
	const float dry = overhang() > 0.1f || y1 < boxes[static_cast<size_t>(f.box)].top - 0.1f ? 0.85f : 0.0f;
	const std::vector<Opening> all = layout(f, level, y0, set, door, doorNear);
	if (set) { skin(f, y0, std::min(y1, boxes[static_cast<size_t>(f.box)].top), all, s.wall, s.paint, dry); }
	const BuildingInfo::Light::Kind room = b.kind == BuildingKind::Office ? BuildingInfo::Light::Kind::Office : b.kind == BuildingKind::School ? BuildingInfo::Light::Kind::School : BuildingInfo::Light::Kind::Home;
	const bool top = y1 > boxes[static_cast<size_t>(f.box)].top - 0.2f;
	const bool shaded = !(top && overhang() > 0.1f) || walls.chance(0.35f);      // below wide eaves few people pay for a sunshade
	bool any = false;
	for (const Opening& o : all)
	{
		window(f, o, set, room);
		if (o.door)
		{
			info.doors.push_back({f.point((o.u0 + o.u1) / 2, o.y0, 0), f.yaw, true});
			if (b.kind != BuildingKind::House) { stepsDown(f, (o.u0 + o.u1) / 2, 1.6f, 0); }      // a house has its porch
			continue;
		}
		any = any || o.y1 - o.y0 > 1;
		if (shaded && o.y1 - o.y0 > 1) { shade(f, o); }
	}
	if (any && shaded && s.shade == Shade::Long)
	{
		for (const Range1& r : freeOf(f, y0 + Head)) { put(Kit::Ledge, f, {(r.from + r.to) / 2, y0 + Head + 0.13f, 0}, {r.to - r.from, 1, 1}, s.trim, Range::Middle); }
	}
	if (b.kind == BuildingKind::House && !set && b.floors > 1 && level == 0 && f.side == (b.front + 1) % 4 && walls.chance(0.35f))      // the staircase
	{
		const float u = f.wide * walls.range(0.3f, 0.7f), low_ = y0 + 1.6f;
		if (isClear(f, u - 0.6f, u + 0.6f, low_ - 0.2f, low_ + 2.6f) && isFree(freeOf(f, low_), u - 0.4f, u + 0.4f))
		{
			if (!s.timber) { window(f, {u - 0.3f, u + 0.3f, low_, low_ + 2.4f, Kit::WindowTall}, false, BuildingInfo::Light::Kind::Home); }
			else
			{
				put(Kit::VentWall, f, {u, low_, 0}, {0.8f, 1, 1}, s.trim, Range::Middle);
				taken.push_back({f.box, f.side, {u - 0.6f, u + 0.6f, low_, low_ + 2.4f}});
			}
		}
	}
}

/** From the floor to the ground before a door. z is where the floor ends. */
void Maker::stepsDown(const Face& f, float u, float wide, float z)
{
	const float drop = -land(f, u, z + 0.4f);
	if (drop < 0.04f) { return; }
	const Color colour = s.base;
	if (drop < 0.3f) { put(Kit::Step, f, {u, -drop * 0.5f, z}, {wide, 1, 1}, colour, Range::Middle); }
	else
	{
		const int risers = drop < 0.85f ? 4 : 7;
		put(risers == 4 ? Kit::Steps3 : Kit::Steps6, f, {u, 0, z}, {wide, drop / static_cast<float>(risers) / 0.16f, 1}, colour, Range::Middle);
	}
	const float along = drop < 0.3f ? 0.31f : drop < 0.85f ? 0.9f : 1.8f, pitch = std::atan2(drop, along);
	if (drop > 0.3f)                                           // a ramp that one walks up without noticing
	{
		const Vec3 mid = f.point(u, -drop / 2 - 0.1f, z + along / 2);
		out.solids.push_back({mid, {wide / 2, 0.1f, std::hypot(drop, along) / 2}, f.yaw, pitch});
	}
}

void Maker::rails(const Frame& f, float u0, float u1, float y, float z)
{
	const Color colour = s.rail == Kit::RailBaluster || s.rail == Kit::RailBlock ? s.trim : s.iron;
	if (u1 - u0 < 1.45f) { run(next(s.rail, 1), f, u0, u1, y, z, 1.0f, colour, Range::Middle); }
	else { run(s.rail, f, u0, u1, y, z, 2.0f, colour, Range::Middle); }
	solid(f, {u0, y, z - 0.05f}, {u1, y + 1.0f, z + 0.05f});
}

/** A slab that stands out from the wall, with a railing on its three sides. */
void Maker::balcony(const Face& f, float u0, float u1, float y, float deep, int open)
{
	box(Kit::Trim, f, {u0, y - 0.15f, 0}, {u1, y, deep}, s.trim, Range::Far, 0);
	solid(f, {u0, y - 0.15f, 0}, {u1, y, deep});
	rails(f, u0 + 0.08f, u1 - 0.08f, y, deep - 0.08f);
	for (const bool right : {false, true})
	{
		if (open == (right ? 1 : -1)) { continue; }
		const Frame end(f.point(right ? u1 - 0.08f : u0 + 0.08f, 0, right ? deep : 0), f.yaw + (right ? -Pi / 2 : Pi / 2));
		rails(end, 0.05f, deep - 0.1f, y, 0);
	}
}

/** Up to the balcony from outside, beside it: straight along the wall where that is long enough, or a spiral. u0 to u1 is free. */
void Maker::outsideStairs(const Face& f, float u0, float u1, float deep, bool left)
{
	const Color iron = s.iron;
	const float rise = s.first, z = deep - 0.55f, side = left ? 1.0f : -1.0f;      // it climbs to the right when it stands on the left
	const float foot = left ? u0 : u1, wide = u1 - u0;
	box(Kit::Concrete, f, {u0, std::min(low, land(f, foot, z)) - 0.3f, z - 0.55f}, {u1, 0, z + 0.55f}, s.base, Range::Middle);
	solid(f, {u0, low - 0.3f, z - 0.55f}, {u1, 0, z + 0.55f});
	if (wide > 4.3f)
	{
		const float k = wide / 5.32f, steep = std::atan2(rise, 4.32f * k), along = std::hypot(rise, 4.32f * k);
		put(Kit::StairStraight, f, {foot, 0, z}, {k, rise / 3.1f, 1}, iron, Range::Middle, 0, left ? 0 : Pi);
		const Vec3 mid = f.point(foot + side * (2.16f * k + 0.1f * std::sin(steep)), rise / 2 - 0.1f * std::cos(steep), z);
		out.solids.push_back({mid, {0.5f, 0.1f, along / 2}, f.yaw + side * Pi / 2, steep});
		const float a = foot + side * 4.32f * k, c = foot + side * wide;
		solid(f, {std::min(a, c), rise - 0.12f, z - 0.5f}, {std::max(a, c), rise, z + 0.5f});
		return;
	}
	const float mid = left ? u1 - 0.82f : u0 + 0.82f, turn = side * Pi / 2;
	put(Kit::StairSpiral, f, {mid, 0, z}, {1, rise / 3.1f, 1}, iron, Range::Middle, 0, turn);
	for (int k = 0; k < 15; ++k)
	{
		const float a = turn + 1.5f * Pi * static_cast<float>(k) / 15, y = rise * static_cast<float>(k + 1) / 15;
		const Vec2 to = turned(a) * 0.45f;
		out.solids.push_back({f.point(mid + to.x, y - 0.05f, z + to.y), {0.35f, 0.05f, 0.17f}, f.yaw + a, 0});
	}
}

/** A concrete ramp from a wide door to the yard. */
void Maker::ramp(const Face& f, float u, float wide)
{
	const float room = std::max(0.8f, std::min(b.gap - 0.2f, 5.0f));
	float along = 0.8f, drop = -land(f, u, along);
	if (drop < 0.04f) { return; }
	along = std::clamp(drop * 5, 0.8f, room);
	drop = std::max(0.04f, -land(f, u, along));
	const float p = std::atan2(drop, along), long_ = std::hypot(drop, along);
	Part& q = put(Kit::Concrete, f, {u, -drop / 2 - 0.4f * std::cos(p), along / 2 - 0.4f * std::sin(p)}, {wide, 0.4f, long_}, paint(0.55f, 0.53f, 0.50f), Range::Middle);
	q.pitch = p;
	out.solids.push_back({f.point(u, -drop / 2 - 0.2f * std::cos(p), along / 2 - 0.2f * std::sin(p)), {wide / 2, 0.2f, long_ / 2}, f.yaw, p});
}

void Maker::lamp(const Face& f, float u, float y)
{
	const Part& p = put(Kit::WallLamp, f, {u, y, 0}, {1, 1, 1}, s.trim, Range::Near, 1);
	info.lights.push_back({f.point(u, y - 0.09f, 0.14f), f.yaw, 0.1f, 0.1f, BuildingInfo::Light::Kind::Lamp, p.seed});
}

/** Pipes, boxes and cables that collect on a wall. */
void Maker::fittings(const Face& f, float top)
{
	const std::vector<Range1> open = freeOf(f, 1);
	if (f.wide < 2.5f) { return; }
	const bool front = f.side == b.front && f.box == 0, trade = b.kind == BuildingKind::Shop || b.kind == BuildingKind::Office || b.kind == BuildingKind::Supermarket;
	const auto fits = [&](float u0, float u1, float y0, float y1) { return isFree(open, u0, u1) && isClear(f, u0, u1, y0, y1) && land(f, (u0 + u1) / 2, 0.3f) < y0 + 0.3f; };

	if (things.chance(front ? 0.6f : 0.35f))                   // rain pipe
	{
		const float u = things.chance(0.5f) ? 0.14f : f.wide - 0.14f;
		if (fits(u - 0.06f, u + 0.06f, 0, top))
		{
			const float from = std::min(land(f, u, 0.1f), 0.0f), high = top - from - (overhang() > 0.1f ? 0.55f : 0.05f);
			const int n = std::max(1, static_cast<int>(std::lround(high / 2.7f)));
			for (int k = 0; k < n; ++k) { put(Kit::Downpipe, f, {u, from + high / static_cast<float>(n) * static_cast<float>(k), 0}, {1, high / static_cast<float>(n) / 2.7f, 1}, s.trim, Range::Middle); }
			if (overhang() > 0.1f) { put(Kit::DownpipeHead, f, {u, from + high, 0}, {1, 1, overhang() / 0.62f}, s.trim, Range::Near); }
		}
	}
	if (front)                                                 // electricity
	{
		const float u = things.chance(0.5f) ? 0.45f : f.wide - 0.45f;
		const float reach = std::min(top - (overhang() > 0.1f ? 0.45f : 0.1f), 3.6f) - 1.15f;
		if (fits(u - 0.18f, u + 0.2f, 0.8f, 3) && reach > 1.2f && !(trade && b.floors < 2))
		{
			put(Kit::Meter, f, {u, 1.15f, 0}, {1, reach / 2.26f, 1}, s.trim, Range::Near);
			info.service.push_back(f.point(u + 0.16f, 1.15f + reach, 0.26f));
		}
		else { info.service.push_back(f.point(u, std::max(top - 0.3f, 2.2f), 0.1f)); }
	}
	else
	{
		if (!trade && things.chance(0.3f))
		{
			const float u = f.wide * things.range(0.15f, 0.8f);
			if (fits(u - 0.1f, u + 0.7f, 0, top)) { run(Kit::WastePipe, Frame(f.point(u, 0, 0), f.yaw), -0.5f, 0.5f, -0.2f, 0, 1.0f, s.trim, Range::Middle, 0, (top - 0.3f) / 3.1f); }
		}
		if (things.chance(0.12f))
		{
			const float u = f.wide * things.range(0.2f, 0.8f);
			if (fits(u - 0.2f, u + 0.2f, 1.7f, 2.3f)) { put(Kit::ExhaustFan, f, {u, 1.85f, 0}, {1, 1, 1}, s.trim, Range::Near); }
		}
	}
	const float cool = b.kind == BuildingKind::Office ? 0.8f : trade ? 0.5f : b.floors > 1 ? 0.3f : 0.1f;
	for (int level = 0; level < boxes[static_cast<size_t>(f.box)].levels; ++level)
	{
		if (!things.chance(cool)) { continue; }
		const float y = level ? s.first + s.storey * static_cast<float>(level - 1) + 0.45f : 2.3f, u = f.wide * things.range(0.12f, 0.88f);
		if (level || !(front && trade))
		{
			if (y + 0.7f < top - (overhang() > 0.1f ? 0.35f : 0) && fits(u - 0.5f, u + 0.6f, y - 0.35f, y + 0.7f))
			{
				put(Kit::AcUnit, f, {u, y, 0}, {1, 1, 1}, s.trim, Range::Middle);
				taken.push_back({f.box, f.side, {u - 0.5f, u + 0.6f, y - 0.35f, y + 0.7f}});
			}
		}
	}
}

/** What stands before the front door of a house: a tiled verandah, a slab with a balcony on it, a plain hood, or only steps. */
void Maker::porch(const Face& f, float doorAt)
{
	const float drop = -land(f, doorAt, 0.6f);
	if (walls.chance(0.6f)) { const float at = doorAt + (doorAt > f.wide / 2 ? -0.95f : 0.95f); if (isClear(f, at - 0.1f, at + 0.1f, 1.8f, 2.2f) && at > 0.2f && at < f.wide - 0.2f) { lamp(f, at, 2.15f); } }
	const float space = b.gap - 1.2f;
	const bool slabRoof = b.floors > 1 ? walls.chance(0.72f) : b.roof >= BuildingRoof::Flat;
	if (space < 1.5f || f.wide < 3.6f || walls.chance(0.16f) || !isFree(freeOf(f, 0.5f), 0, f.wide))
	{
		stepsDown(f, doorAt, 1.6f, 0);
		if (walls.chance(0.7f) && isFree({{0, f.wide}}, doorAt - 0.85f, doorAt + 0.85f)) { put(Kit::Ledge, f, {doorAt, 2.38f, 0}, {1.7f, 1, 1.4f}, s.trim, Range::Middle); }
		return;
	}
	const float deep = std::min(walls.range(1.6f, slabRoof ? 3.4f : 2.6f), space);
	const bool stairs = slabRoof && b.floors > 1 && deep > 1.9f && drop < 0.7f && f.wide > 5.2f && walls.chance(0.4f);      // two families, or rooms to let
	const float w = std::clamp(f.wide * walls.range(0.4f, 1.15f), 2.9f, stairs ? f.wide - 2.0f : f.wide);
	const float u0 = std::clamp(doorAt - w * walls.range(0.3f, 0.7f), 0.0f, f.wide - w), u1 = u0 + w;
	const Color floors[] = {paint(0.50f, 0.22f, 0.17f), paint(0.50f, 0.48f, 0.44f), paint(0.36f, 0.42f, 0.36f), paint(0.60f, 0.55f, 0.46f)};
	const Color floor = walls.pick(floors);
	box(walls.chance(0.3f) ? Kit::FloorTile : Kit::Floor, f, {u0, std::min(low, -drop) - 0.35f, 0}, {u1, -0.012f, deep}, floor, Range::Far, 0);
	solid(f, {u0, std::min(low, -drop) - 0.35f, 0}, {u1, -0.012f, deep});
	stepsDown(f, doorAt, std::min(1.8f, w), deep);

	const float rise = 2.2f * std::tan(19 * Pi / 180) * deep / 2.2f;
	// A verandah roof carries on from the eaves of the house, or leans on the wall below the first floor.
	float beam = b.floors > 1 ? s.first - rise - 0.25f : s.first - overhang() * 0.47f + 0.12f - rise * (1 - overhang() / deep);
	const float squash = beam < 2.25f ? std::max(0.35f, (rise - (2.25f - beam)) / rise) : 1.0f;
	beam = slabRoof ? s.first - 0.15f : std::max(beam, 2.25f);
	const int posts = std::max(2, static_cast<int>(std::lround(w / 2.7f)) + 1);
	const float thick = 0.18f, high = beam - thick;
	const bool steel = !slabRoof && b.roof >= BuildingRoof::Asbestos && walls.chance(0.45f);
	for (int k = 0; k < posts; ++k)
	{
		float u = lerp(u0 + 0.16f, u1 - 0.16f, static_cast<float>(k) / static_cast<float>(posts - 1));
		if (k && k < posts - 1 && std::abs(u - doorAt) < 0.85f) { u = doorAt + (u > doorAt ? 0.85f : -0.85f); }      // not in the way of the door
		if (steel) { put(Kit::SteelPost, f, {u, 0, deep - 0.2f}, {1, high / 2.4f, 1}, s.iron, Range::Middle); }
		else { put(s.column, f, {u, 0, deep - 0.2f}, {1, high / 2.7f, 1}, s.trim, Range::Middle); }
		solid(f, {u - 0.12f, 0, deep - 0.32f}, {u + 0.12f, high, deep - 0.08f});
	}
	box(Kit::Trim, f, {u0, high, deep - 0.31f}, {u1, beam, deep - 0.09f}, s.trim, Range::Middle, 1);
	for (const float u : {u0 + 0.05f, u1 - 0.25f}) { box(Kit::Trim, f, {u, high, 0}, {u + 0.2f, beam, deep - 0.31f}, s.trim, Range::Middle, 1); }
	if (slabRoof)
	{
		if (b.floors > 1)
		{
			const float a = std::max(u0 - 0.12f, -0.05f), c = std::min(u1 + 0.12f, f.wide + 0.05f), before = a, after = f.wide - c;
			const int open = !stairs || std::max(before, after) < 1.7f ? 0 : before > after ? -1 : 1;
			balcony(f, a, c, s.first, deep + 0.12f, open);
			if (open)
			{
				const float room = open < 0 ? before : after, long_ = room > 4.3f ? std::min(room, 5.32f) : 1.66f;
				outsideStairs(f, open < 0 ? a - long_ : c, open < 0 ? a : c + long_, deep + 0.12f, open < 0);
			}
			// The windows of that floor are there already; the door goes where there is room between them.
			for (float u = u0 + 0.8f; u < u1 - 0.8f; u += 0.2f)
			{
				if (!isClear(f, u - 0.65f, u + 0.65f, s.first, s.first + 2.3f)) { continue; }
				window(f, {u - 0.45f, u + 0.45f, s.first, s.first + 2.2f, s.timber ? Kit::DoorPanel : Kit::DoorGlazed, true}, false, BuildingInfo::Light::Kind::Home);
				break;
			}
		}
		else { box(Kit::RoofDeck, f, {u0 - 0.15f, beam, 0}, {u1 + 0.15f, beam + 0.15f, deep + 0.15f}, s.trim, Range::Far, 0); }
		return;
	}
	const Kit lean = b.roof == BuildingRoof::Asbestos || (b.roof >= BuildingRoof::Flat && walls.chance(0.4f)) ? Kit::LeanCement : b.roof == BuildingRoof::Metal ? Kit::LeanMetal : Kit::LeanTile;
	const Color cover = lean == Kit::LeanTile && b.roof >= BuildingRoof::Asbestos ? paint(0.55f, 0.33f, 0.24f) : lean == Kit::LeanCement && b.roof != BuildingRoof::Asbestos ? paint(0.55f, 0.55f, 0.52f) : s.tiles;
	run(lean, f, u0 - 0.25f, u1 + 0.25f, beam, 0, 2.15f, cover, Range::Far, 0, deep / 2.2f * squash, deep / 2.2f);
}
}
