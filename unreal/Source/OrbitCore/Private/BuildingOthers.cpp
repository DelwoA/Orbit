#include "BuildingMaker.h"

namespace orbit::building
{
/** Class rooms behind an open corridor with columns and a half wall, floor above floor. */
void Maker::school()
{
	constexpr float Corridor = 1.8f;
	plinth();
	for (int i = 0; i < count; ++i)
	{
		const Box& x = boxes[static_cast<size_t>(i)];
		// The corridor runs along a long side, the one that looks at the road if it can.
		const bool wideX = x.hx >= x.hz;
		const int front = (b.front % 2 == 0) == wideX ? b.front : wideX ? 2 : 1;
		const Face f = face(i, front);
		const bool hall = f.deep > 5 && f.wide > 6 && isFree(freeOf(f, 0.5f), 0, f.wide);
		std::array<float, 4> inset{};
		if (hall) { inset[static_cast<size_t>(front)] = Corridor; }
		body(i, 0, x.top, inset);
		solid(Frame(home.point(x.x, 0, x.z), home.yaw), {-x.hx + inset[3], low - 0.3f, -x.hz + inset[0]}, {x.hx - inset[1], x.top, x.hz - inset[2]});
		if (hall) { solid(f, {0, low - 0.3f, -Corridor}, {f.wide, 0, 0}); }
		for (int level = 0; level < x.levels; ++level)
		{
			const float y0 = level ? s.first + s.storey * static_cast<float>(level - 1) : 0, y1 = std::min(level ? y0 + s.storey : s.first, x.top);
			for (int side = 0; side < 4; ++side)
			{
				if (side != front || !hall) { wallWithWindows(face(i, side), level, y0, y1, false, side == front && level == 0, face(i, side).wide / 2); }
			}
			if (!hall) { continue; }
			if (level)
			{
				box(Kit::Trim, f, {0, y0 - 0.15f, -Corridor}, {f.wide, y0, 0.05f}, s.trim, Range::Far, 0.3f);
				solid(f, {0, y0 - 0.15f, -Corridor}, {f.wide, y0, 0});
			}
			box(Kit::Trim, f, {0, y1 - 0.4f, -0.2f}, {f.wide, y1 - 0.15f, 0}, s.paint, Range::Far, 1);
			if (level + 1 == x.levels) { box(Kit::Trim, f, {0, y1 - 0.15f, -Corridor}, {f.wide, y1 - 0.02f, 0}, s.trim, Range::Far, 1); }
			const int bays = std::max(2, static_cast<int>(std::lround(f.wide / 3.0f)));
			const float each = f.wide / static_cast<float>(bays);
			Face inner = f;
			inner.at = f.point(0, 0, -Corridor);
			for (int k = 0; k <= bays; ++k)
			{
				const float u = std::clamp(each * static_cast<float>(k), 0.13f, f.wide - 0.13f);
				put(Kit::ColumnPlain, f, {u, y0, -0.13f}, {1, (y1 - y0 - 0.4f) / 2.7f, 1}, s.paint, Range::Far);
				solid(f, {u - 0.12f, y0, -0.25f}, {u + 0.12f, y1 - 0.4f, 0});
				if (k == bays) { break; }
				const float a = each * static_cast<float>(k) + 0.13f, z = a + each - 0.26f;
				const bool way = level == 0 && k % 3 == 0;
				if (!way)
				{
					box(s.wall, f, {a, y0, -0.18f}, {z, y0 + 0.95f, -0.05f}, s.paint, Range::Far, 0);
					solid(f, {a, y0, -0.18f}, {z, y0 + 0.95f, -0.05f});
				}
				else { stepsDown(f, (a + z) / 2, z - a, 0); }
				// Each room has a door and a stretch of wire mesh above a low wall.
				const float mid = (a + z) / 2;
				if (k % 3 == 0) { window(inner, {mid - 0.5f, mid + 0.5f, y0, y0 + 2.2f, Kit::DoorPanel, true}, false, BuildingInfo::Light::Kind::School); info.doors.push_back({inner.point(mid, y0, 0), inner.yaw, i == 0 && k == 0 && level == 0}); }
				else
				{
					box(Kit::Dark, inner, {a, y0 + 1.0f, 0}, {z, y0 + 2.5f, 0.004f}, {0.02f, 0.02f, 0.02f}, Range::Middle);
					put(Kit::SchoolMesh, inner, {mid, y0 + 1.0f, 0.005f}, {(z - a) / 3, 1, 1}, s.iron, Range::Middle);
					info.lights.push_back({inner.point(mid, y0 + 1.75f, 0.01f), inner.yaw, z - a, 1.5f, BuildingInfo::Light::Kind::School, things.unit()});
				}
			}
		}
		if (i == 0 && !signs.empty() && f.wide > 5) { board(f, f.wide / 2 - 2.4f, f.wide / 2 + 2.4f, x.top - 1.05f, x.top - 0.15f, 0.02f, signs[0], BuildingInfo::Board::Kind::Front, false); }
		roofOver(i);
		for (int side = 0; side < 4; ++side) { if (side != front) { fittings(face(i, side), x.top); } }
	}
}

/** Ribbed cladding on a block wall, big doors, a light roof. */
void Maker::warehouse()
{
	const Color colours[] = {paint(0.72f, 0.76f, 0.78f), paint(0.44f, 0.58f, 0.70f), paint(0.80f, 0.78f, 0.70f), paint(0.47f, 0.62f, 0.52f), paint(0.62f, 0.64f, 0.65f)};
	const Color sheet = walls.pick(colours), door = walls.pick(colours);
	plinth();
	for (int i = 0; i < count; ++i)
	{
		const Box& x = boxes[static_cast<size_t>(i)];
		const Frame f(home.point(x.x, 0, x.z), home.yaw);
		box(Kit::WallBlock, f, {-x.hx, 0, -x.hz}, {x.hx, x.top, x.hz}, paint(0.60f, 0.58f, 0.54f), Range::Far, 1);
		solid(f, {-x.hx, low - 0.3f, -x.hz}, {x.hx, x.top, x.hz});
		const float foot = 1.2f;
		for (int side = 0; side < 4; ++side)
		{
			const Face w = face(i, side);
			for (const Range1& r : freeOf(w, foot)) { run(Kit::SheetWall, w, r.from, r.to, foot, 0.01f, 6, sheet, Range::Far, 1, x.top - foot); }
			if (side == b.front && i == 0)
			{
				const int doors = std::max(1, static_cast<int>(w.wide / 11));
				for (int k = 0; k < doors; ++k)
				{
					const float size = std::min(1.0f, (w.wide - 0.4f) / 6.7f), mid = w.wide * (static_cast<float>(k) + 0.5f) / static_cast<float>(doors) - 1.0f * size, high = std::min(1.0f, (x.top - 0.6f) / 4.3f);      // it slides to the right
					put(Kit::WarehouseDoor, w, {mid, 0, 0.03f}, {size, high, 1}, door, Range::Far);
					taken.push_back({0, side, {mid - 2.4f * size, mid + 4.4f * size, 0, 4.4f}});
					ramp(w, mid, 4.2f * size);
					info.doors.push_back({w.point(mid, 0, 0), w.yaw, true});
				}
				const float u = 0.9f;
				if (isClear(w, u - 0.6f, u + 0.6f, 0, 2.3f) && w.wide > 5) { put(Kit::DoorSteel, w, {u, 0, 0.03f}, {1, 1, 1}, door, Range::Middle); stepsDown(w, u, 1.2f, 0); }
				if (!signs.empty()) { board(w, w.wide / 2 - std::min(3.0f, w.wide / 2 - 0.2f), w.wide / 2 + std::min(3.0f, w.wide / 2 - 0.2f), std::min(4.6f, x.top - 1.3f), x.top - 0.35f, 0.05f, signs[0], BuildingInfo::Board::Kind::Front, false); }
			}
			else
			{
				for (float u = 3; u < w.wide - 2; u += 6)
				{
					const Opening o{u - 0.9f, u + 0.9f, x.top - 1.7f, x.top - 0.8f, Kit::WindowAlu3};
					if (isFree(freeOf(w, o.y0), o.u0 - 0.1f, o.u1 + 0.1f)) { put(o.part, w, {u, o.y0, 0.03f}, {1, 0.9f / 1.35f, 1}, s.frame, Range::Middle, 2); taken.push_back({i, side, o}); }
				}
			}
		}
		roofOver(i);
		for (int side = 0; side < 4; ++side) { fittings(face(i, side), x.top); }
	}
}

/** A garden shed, a kitchen, a garage: iron sheets, boards or bare blocks. */
void Maker::shed()
{
	const float roll = walls.unit();
	const bool iron = roll < 0.42f, planks = !iron && roll < 0.52f;
	const Color old[] = {paint(0.60f, 0.58f, 0.55f), paint(0.50f, 0.46f, 0.42f), paint(0.45f, 0.52f, 0.55f), paint(0.42f, 0.48f, 0.40f)};
	const Color colour = iron ? walls.pick(old) : planks ? paint(0.36f, 0.27f, 0.19f) : s.sidePaint;
	plinth();
	for (int i = 0; i < count; ++i)
	{
		const Box& x = boxes[static_cast<size_t>(i)];
		const Frame f(home.point(x.x, 0, x.z), home.yaw);
		const float set = iron || planks ? 0.03f : 0;
		box(iron || planks ? Kit::Dark : s.side, f, {-x.hx + set, 0, -x.hz + set}, {x.hx - set, x.top, x.hz - set}, iron || planks ? Color{0.03f, 0.028f, 0.025f} : s.sidePaint, Range::Far, 1);
		solid(f, {-x.hx, low - 0.3f, -x.hz}, {x.hx, x.top, x.hz});
		for (int side = 0; side < 4; ++side)
		{
			const Face w = face(i, side);
			if (iron) { run(Kit::IronWall, w, 0, w.wide, 0, -0.02f, 3, colour, Range::Far, 1, x.top); }
			else if (planks) { run(Kit::PlankWall, w, 0, w.wide, 0, -0.022f, 2.4f, colour, Range::Far, 1, x.top); }
			if (side == b.front && i == 0)
			{
				const float u = w.wide * walls.range(0.35f, 0.65f), size = std::min(1.0f, (w.wide - 0.4f) / 0.92f), high = std::min(1.95f, x.top - 0.12f);
				put(iron || planks || walls.chance(0.5f) ? Kit::DoorSheet : Kit::DoorPanel, w, {u, 0, 0}, {size, high / 1.95f * (0.95f), 1}, iron ? walls.pick(old) : s.door, Range::Middle);
				taken.push_back({0, side, {u - 0.5f, u + 0.5f, 0, high}});
				info.doors.push_back({w.point(u, 0, 0), w.yaw, true});
				stepsDown(w, u, 1.0f, 0);
			}
			else if (!iron && !planks && w.wide > 2.4f && walls.chance(0.4f) && isFree(freeOf(w, 1), w.wide / 2 - 0.5f, w.wide / 2 + 0.5f) && land(w, w.wide / 2, 0.3f) < x.top - 1.1f)
			{
				put(Kit::VentBlocks, w, {w.wide / 2, x.top - 0.75f, 0}, {1, 1, 1}, paint(0.62f, 0.60f, 0.56f), Range::Near);
			}
		}
		roofOver(i);
	}
}

/** A nearly square footprint is a dagoba, any other an image house. */
void Maker::temple()
{
	const Box& x = boxes[0];
	const Frame f(home.point(x.x, 0, x.z), home.yaw);
	if (isDagoba())
	{
		const float r = std::min(x.hx, x.hz);
		box(Kit::Trim, f, {-r, low - 0.35f, -r}, {r, 0.02f, r}, s.paint, Range::Far);
		put(Kit::Dagoba, f, {0, 0.02f, 0}, {r / 4, r / 4, r / 4}, s.paint, Range::Far);
		solid(f, {-r, low - 0.35f, -r}, {r, r * 0.12f, r});
		solid(f, {-r * 0.7f, 0, -r * 0.7f}, {r * 0.7f, r * 1.2f, r * 0.7f});
		if (far) { return; }
		for (int i = 1; i < count; ++i)
		{
			const Box& o = boxes[static_cast<size_t>(i)];
			const Frame g(home.point(o.x, 0, o.z), home.yaw);
			box(Kit::Trim, g, {-o.hx, low - 0.35f, -o.hz}, {o.hx, 0.02f, o.hz}, s.paint, Range::Far);
			for (int side = 0; side < 4; ++side)
			{
				const Face w = face(i, side);
				for (const Range1& q : freeOf(w, 0.5f)) { if (q.to - q.from > 1.6f && side != b.front) { run(Kit::BoWall, w, q.from, q.to, 0.02f, -0.3f, 3, s.paint, Range::Far); solid(w, {q.from, 0, -0.5f}, {q.to, 2, -0.1f}); } }
			}
		}
		return;
	}
	if (far) { return; }
	plinth();
	constexpr float Walk = 1.5f;                               // the covered walk before the door
	for (int i = 0; i < count; ++i)
	{
		const Box& o = boxes[static_cast<size_t>(i)];
		const Face w = face(i, b.front);
		const bool walk = i == 0 && w.deep > 5 && w.wide > 5;
		std::array<float, 4> inset{};
		if (walk) { inset[static_cast<size_t>(b.front)] = Walk; }
		body(i, 0, o.top, inset);
		solid(Frame(home.point(o.x, 0, o.z), home.yaw), {-o.hx + inset[3], low - 0.3f, -o.hz + inset[0]}, {o.hx - inset[1], o.top, o.hz - inset[2]});
		for (int side = 0; side < 4; ++side) { if (side != b.front || !walk) { wallWithWindows(face(i, side), 0, 0, o.top, false, side == b.front && i == 0, w.wide / 2); } }

		if (walk)
		{
			Face inner = w;
			inner.at = w.point(0, 0, -Walk);
			const float mid = w.wide / 2;
			solid(w, {0, low - 0.3f, -Walk}, {w.wide, 0, 0});
			window(inner, {mid - 0.7f, mid + 0.7f, 0, 2.2f, Kit::DoorDouble, true}, false, BuildingInfo::Light::Kind::Home);
			put(Kit::TempleArch, inner, {mid, 0, 0.02f}, {1, std::min(1.0f, (o.top - 0.1f) / 3.6f), 1}, s.paint, Range::Far);
			info.doors.push_back({inner.point(mid, 0, 0), inner.yaw, true});
			const int posts = std::max(2, 2 * static_cast<int>(std::lround(w.wide / 5.0f)));      // an even number, so that none stands before the door
			for (int k = 0; k < posts; ++k)
			{
				const float u = lerp(0.3f, w.wide - 0.3f, static_cast<float>(k) / static_cast<float>(posts - 1));
				put(Kit::TempleColumn, w, {u, 0, -0.3f}, {1, (o.top - 0.3f) / 3.2f, 1}, s.paint, Range::Far);
				solid(w, {u - 0.2f, 0, -0.5f}, {u + 0.2f, o.top - 0.3f, -0.1f});
			}
			box(Kit::Trim, w, {0, o.top - 0.3f, -Walk}, {w.wide, o.top, 0}, s.paint, Range::Far, 1);
			stepsDown(w, mid, 2.4f, 0);
		}
		roofOver(i);
		if (i == 0) { put(Kit::TempleFinial, Frame(home.point(o.x, 0, o.z), home.yaw), {0, o.top + std::min(o.hx, o.hz) * 0.47f, 0}, {1, 1, 1}, s.paint, Range::Far); }
	}
}

/** A canopy on columns with pumps below it, and the office behind it when the plot is deep enough. */
void Maker::fuel()
{
	const Color brands[] = {paint(0.75f, 0.12f, 0.10f), paint(0.12f, 0.28f, 0.60f), paint(0.88f, 0.55f, 0.08f)};
	const Color brand = looks.pick(brands);
	const Face f = face(0, b.front);
	const float office = f.deep > 11 ? std::min(f.deep * 0.35f, 6.0f) : 0, deep = f.deep - office, mid = f.wide / 2, high = 4.6f;
	box(Kit::Concrete, f, {0, low - 0.35f, -f.deep}, {f.wide, 0.0f, 0}, paint(0.55f, 0.53f, 0.50f), Range::Far);
	put(Kit::FuelCanopy, f, {mid, high, -deep / 2}, {f.wide / 12, 1, deep / 8}, brand, Range::Far);
	const int across = std::max(1, static_cast<int>(std::lround(f.wide / 7))), rows = deep > 9 ? 2 : 1;
	if (office > 0)
	{
		Box& x = boxes[0];
		const Box all = x;
		box(Kit::Wall, f, {0, 0, -f.deep}, {f.wide, 3.4f, -deep - Skin}, s.paint, Range::Far, 0);
		if (far) { return; }
		Face w = f;
		w.at = f.point(0, 0, -deep);
		const int bays = std::max(1, static_cast<int>(std::lround(f.wide / 4.2f)));
		std::vector<Opening> holes;
		for (int k = 0; k < bays; ++k)
		{
			Opening o{f.wide * static_cast<float>(k) / static_cast<float>(bays) + 0.3f, f.wide * static_cast<float>(k + 1) / static_cast<float>(bays) - 0.3f, 0, 2.5f, k == bays - 1 && bays > 1 ? Kit::ShutterClosed : Kit::ShopGlass};
			o.colour = paint(0.6f, 0.6f, 0.6f);
			holes.push_back(o);
		}
		skin(w, 0, 3.4f, holes, Kit::Wall, s.paint, 1);
		for (const Opening& o : holes) { window(w, o, true, BuildingInfo::Light::Kind::Shop); }
		box(Kit::RoofDeck, f, {-0.1f, 3.4f, -f.deep - 0.1f}, {f.wide + 0.1f, 3.6f, -deep + 0.4f}, s.trim, Range::Far);
		solid(f, {0, 0, -f.deep}, {f.wide, 3.6f, -deep});
		BuildingInfo::Shop shop{w.point(mid, 0, 0), w.yaw, f.wide, b.gap, signs.empty() ? -1 : signs[0], -1, {}};
		for (const Opening& o : holes) { sheets(shop, o, mid); }
		info.shops.push_back(shop);
		boxes[0] = all;
	}
	if (far) { return; }
	solid(f, {0, low - 0.35f, -f.deep}, {f.wide, 0, 0});
	solid(f, {0, high, -deep}, {f.wide, high + 0.9f, 0});
	for (int i = 0; i < across; ++i)
	{
		for (int j = 0; j < rows; ++j)
		{
			const float u = f.wide * (static_cast<float>(i) + 0.5f) / static_cast<float>(across), z = -deep * (static_cast<float>(j) + 0.5f) / static_cast<float>(rows);
			const float side = std::min(2.0f, f.wide / static_cast<float>(across) * 0.3f);
			put(Kit::FuelColumn, f, {u + side, 0, z}, {1, 1, 1}, brand, Range::Far);
			solid(f, {u + side - 0.25f, 0, z - 0.25f}, {u + side + 0.25f, high, z + 0.25f});
			put(Kit::FuelPump, f, {u, 0, z}, {std::min(1.0f, side / 1.7f), 1, 1}, brand, Range::Middle);
			solid(f, {u - 0.6f, 0, z - 0.35f}, {u + 0.6f, 1.9f, z + 0.35f});
			info.lights.push_back({f.point(u, high, z), f.yaw, 0.4f, 0.4f, BuildingInfo::Light::Kind::Lamp, things.unit()});
		}
	}
	if (!signs.empty())
	{
		board(f, mid - std::min(3.0f, mid - 0.2f), mid + std::min(3.0f, mid - 0.2f), high + 0.1f, high + 0.8f, 0.0f, signs[0], BuildingInfo::Board::Kind::Front, true);
	}
	put(Kit::FuelPrices, f, {0.96f, 0, -0.2f}, {1, 1, 1}, brand, Range::Far, 1);
	info.boards.push_back({f.point(0.96f, 1.6f, -0.03f), f.yaw, 1.64f, 1.8f, -1, BuildingInfo::Board::Kind::Prices, true});
	solid(f, {0.1f, 0, -0.35f}, {1.8f, 5.2f, -0.05f});
}
}
