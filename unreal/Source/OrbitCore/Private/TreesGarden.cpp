// What people plant and what comes up beside their walls: pots, flower beds, hedges, weeds, and what falls from the trees.
#include "TreesSite.h"

namespace orbit::trees
{
namespace
{
enum WallStyle { None, Plaster, Block, Grille, HedgeRow, Sheet, Wire };       // as in pipeline/street.py

struct Choice { T id; float weight; };
T choose(std::span<const Choice> from, Rng& r)
{
	float sum = 0;
	for (const Choice& c : from) { sum += c.weight; }
	float at = r.unit() * sum;
	for (const Choice& c : from) { if (at < c.weight) { return c.id; } at -= c.weight; }
	return from.back().id;
}

constexpr Choice GardenShrubs[] = {{T::Hibiscus, 6}, {T::Croton, 5}, {T::CrotonRed, 4}, {T::Ixora, 4}, {T::CurryLeaf, 3}, {T::Cassava, 2}, {T::FernClump, 1.5f}, {T::Habarala, 1}};
constexpr Choice WildShrubs[] = {{T::WildBush, 8}, {T::GuineaGrass, 3}, {T::Habarala, 2}, {T::FernClump, 2}};
constexpr Choice Beds[] = {{T::Croton, 5}, {T::CrotonRed, 4}, {T::Ixora, 5}, {T::Hibiscus, 3}, {T::FernClump, 2}};
constexpr Choice Pots[] = {{T::PotAnthurium, 4}, {T::PotFern, 3}, {T::PotCroton, 3}, {T::PotPalm, 1.4f}, {T::PotSnake, 1.2f}};
constexpr Choice FootWeeds[] = {{T::WeedBroad, 6}, {T::GrassMid, 4}, {T::WeedTall, 2.5f}, {T::GrassTall, 2}, {T::FernClump, 0.8f}, {T::Mimosa, 1}};
constexpr Choice OnWalls[] = {{T::WallFern, 6}, {T::WallFig, 2}};
}

void Planter::readSolids()
{
	for (const BuildingInfo::Door& d : in.doors)
	{
		const Vec2 n = turned(d.yaw + Pi / 2);
		const Box b{d.at.flat() + n * 0.9f, {0.72f, 1.0f}, d.yaw};
		doorCells.add(static_cast<int>(doorways.size()), b.at - Vec2{1.3f, 1.3f}, b.at + Vec2{1.3f, 1.3f});
		doorways.push_back(b);
	}
	for (const Solid& s : in.solids)
	{
		const Box b{s.at.flat(), {s.half.x, s.half.z}, s.yaw};
		const float r = length(b.half);
		blockCells.add(static_cast<int>(blocks.size()), b.at - Vec2{r, r}, b.at + Vec2{r, r});
		blocks.push_back(b);
		blockTop.push_back(s.at.y + s.half.y);
		blockLow.push_back(s.at.y - s.half.y);
	}
}

float Planter::standing(Vec2 p, float radius) const
{
	const float floor = site.ground(p);
	float y = floor;
	for (const int i : blockCells.near(p))
	{
		const size_t k = static_cast<size_t>(i);
		if (blockTop[k] < floor + 0.03f || blockLow[k] > floor + 2.2f) { continue; }
		const float gap = blocks[k].gap(p);
		if (gap >= radius) { continue; }
		if (blockTop[k] > floor + 0.8f || gap > -radius * 0.7f) { return 1e9f; }      // too high, or only half on it
		y = std::max(y, blockTop[k]);
	}
	return y;
}

bool Planter::room(T id, Vec2 p, float size, float fromRoad) const
{
	const TreeShape& s = shapeOf(id);
	const float r = s.reach[11] * size, foot = s.reach[2] * size, high = s.height * size;
	if (!site.inside(p, 0.15f) || site.road(p) < fromRoad + foot * 0.8f || site.house(p) < std::min(r * 0.6f, 0.5f) || site.wall(p) < std::min(r * 0.45f, 0.4f) || site.depth(p) > -0.02f) { return false; }
	for (const int i : doorCells.near(p)) { if (doorways[static_cast<size_t>(i)].gap(p) < r * 0.7f) { return false; } }
	// Without the list of doors nobody knows where on a front the door is. A drive stays open in any case.
	for (const int i : site.wayCells.near(p))
	{
		const size_t k = static_cast<size_t>(i);
		if (k < site.porches.size() ? in.doors.empty() && site.porches[k].gap(p) < r * 0.5f : high > 0.35f && site.gates[k - site.porches.size()].gap(p) < r * 0.5f - 0.3f) { return false; }
	}
	return standing(p, std::max(foot, 0.08f)) <= site.ground(p) + 0.01f && trunks.free(p, foot * 0.5f, 0.05f) && taken.free(p, r * 0.62f, 0);
}

void Planter::small(T id, Vec2 p, float size, Rng& r, Range range, float wear)
{
	const TreeShape& s = shapeOf(id);
	const Vec2 rise = site.slope(p);
	const float steep = length(rise);
	const float wide = size * r.range(0.93f, 1.08f), high = size * r.range(0.90f, 1.12f);
	const Color colour = tint(id, r);
	if (kindOf(id) == TreeKind::Litter || id == T::Mimosa || id == T::GrassShort)     // these lie on the ground, so they tilt with it
	{
		const bool flat = steep < 0.02f, back = r.chance(0.5f);
		const float yaw = flat ? r.range(0, 2 * Pi) : facing(rise) + (back ? Pi : 0), pitch = flat ? 0 : std::atan(steep) * (back ? 1.0f : -1.0f);
		put(id, up(p, site.ground(p)), yaw, range, {wide, high, wide}, colour, wear, pitch);
		return;
	}
	const float sink = std::min(steep * s.reach[1] * size * 0.7f, 0.25f * s.height * size);
	put(id, up(p, site.ground(p) - sink), r.range(0, 2 * Pi), range, {wide, high, wide}, colour, wear);
}

bool Planter::grow(T id, Vec2 p, float size, Rng& r, Range range, float fromRoad, float wear)
{
	if (!room(id, p, size, fromRoad)) { return false; }
	taken.add(p, shapeOf(id).reach[11] * size * 0.62f);
	small(id, p, size, r, range, wear);
	return true;
}

/** The low plants of the table. */
void Planter::shrubs()
{
	const std::span<const float> t = in.chunk.floats("trees");
	for (size_t i = 0; i + 6 <= t.size(); i += 6)
	{
		const int species = static_cast<int>(t[i + 5]);
		if (species != 6 && species != 7) { continue; }
		const Vec2 at = Vec2{t[i], t[i + 2]} - site.corner;
		Rng r = site.seed(at, 20);
		const bool garden = site.house(at) < 8;
		const T id = choose(garden ? std::span<const Choice>(GardenShrubs) : std::span<const Choice>(WildShrubs), r);
		const float size = std::clamp(t[i + 3] / shapeOf(id).height, 0.75f, 1.35f);
		for (int k = 0; k < 6; ++k)
		{
			const Vec2 p = k ? at + turned(r.range(0, 2 * Pi)) * (0.35f * static_cast<float>(k)) : at;
			if (grow(id, p, size, r, Range::Middle, 0.8f, r.unit() * 0.4f)) { break; }
		}
	}
}

void Planter::hedges()
{
	const TreeShape& s = shapeOf(T::HibiscusHedge);
	for (const Hedge& h : in.hedges)
	{
		const Vec2 a = h.from.flat(), d = h.to.flat() - a;
		const float l = length(d);
		if (l < 0.2f) { continue; }
		const int n = std::max(1, static_cast<int>(std::lround(l)));
		for (int k = 0; k < n; ++k)
		{
			const Vec2 p = a + d * ((static_cast<float>(k) + 0.5f) / static_cast<float>(n)), e = normal(d) * 0.4f;
			bool before = false;
			for (const int i : doorCells.near(p)) { before |= doorways[static_cast<size_t>(i)].gap(p) < 0.5f; }
			if (before || !site.inside(p, 0)) { continue; }
			Rng r = site.seed(p, 21);
			const float y = std::min({site.ground(p), site.ground(p + e), site.ground(p - e)}), high = h.height * r.range(0.95f, 1.06f) / (s.height * 0.92f);
			const bool back = r.chance(0.5f);
			put(T::HibiscusHedge, up(p, y), angleOf(d) + (back ? Pi : 0), Range::Middle, {l / static_cast<float>(n), high, r.range(0.9f, 1.15f)}, tint(T::HibiscusHedge, r), r.unit() * 0.35f);
			taken.add(p, 0.45f);
		}
	}
}

/** A row of plants of one or two kinds, `back` metres to the left of a line that is seen from its start. */
void Planter::flowerBed(Vec2 from, Vec2 to, float back, uint64_t key)
{
	Rng plan(key);
	const T one = choose(Beds, plan), two = plan.chance(0.4f) ? choose(Beds, plan) : one;
	const float gap = plan.range(0.75f, 1.25f), size = plan.range(0.8f, 1.1f);
	const Vec2 d = normal(to - from), n{d.y, -d.x};
	const float l = length(to - from);
	int k = 0;
	for (float s = gap / 2; s < l; s += gap, ++k)
	{
		const Vec2 p = from + d * s + n * back;
		Rng r = site.seed(p, 22);
		if (r.chance(0.12f)) { continue; }                    // one that died
		grow(k % 2 ? two : one, p + turned(r.range(0, 2 * Pi)) * 0.07f, size * r.range(0.85f, 1.12f), r, Range::Middle, 0.8f, r.unit() * 0.3f);
	}
}

void Planter::homes()
{
	// Pots beside the main doors, on the porch where there is one.
	for (size_t i = 0; i < in.doors.size(); ++i)
	{
		const BuildingInfo::Door& door = in.doors[i];
		const Site::Home* home = nullptr;
		if (!door.main || site.house(door.at.flat(), &home) > 1.5f || !home || (home->kind != Site::House && home->kind != Site::Temple && home->kind != Site::Shop)) { continue; }
		Rng r = site.seed(door.at.flat(), 23);
		const bool shop = home->kind == Site::Shop;           // a tea stall keeps one or two in old tins
		if (!r.chance(shop ? 0.10f : 0.62f)) { continue; }
		const Vec2 t = turned(door.yaw), n{-t.y, t.x};
		const int count = shop ? 1 + r.below(2) : 2 + r.below(6);
		const T fond = choose(Pots, r);
		for (int k = 0; k < count; ++k)
		{
			const T id = shop ? T::PotSnake : r.chance(0.45f) ? fond : choose(Pots, r);
			const float size = r.range(0.85f, 1.2f), foot = 0.17f * size;
			const Vec2 p = door.at.flat() + t * ((k % 2 ? 1.0f : -1.0f) * (0.95f + 0.52f * static_cast<float>(k / 2) + r.range(-0.05f, 0.05f))) + n * (foot + r.range(0.10f, 0.20f));
			if (!site.inside(p, 0.2f) || site.house(p) < foot || site.road(p) < 0.3f || !taken.free(p, foot, 0.02f) || !trunks.free(p, foot, 0.02f)) { continue; }
			bool before = false;
			for (const int j : doorCells.near(p)) { before |= doorways[static_cast<size_t>(j)].gap(p) < foot * 0.8f; }
			const float y = standing(p, foot);
			if (before || y > 1e8f) { continue; }
			taken.add(p, foot);
			put(id, up(p, y), r.range(0, 2 * Pi), Range::Near, {size, size, size}, tint(id, r), r.unit() * 0.4f);
		}
	}

	for (const Site::Home& h : site.homes)
	{
		if (h.kind == Site::Shop || h.kind == Site::Supermarket || h.kind == Site::Fuel) { continue; }
		const Vec2 x = turned(h.box.yaw), z{-x.y, x.x};
		// The four corners, so that the outside is on the left of each side when one walks from the first to the next.
		const Vec2 c[4] = {h.box.at - x * h.box.half.x - z * h.box.half.y, h.box.at + x * h.box.half.x - z * h.box.half.y, h.box.at + x * h.box.half.x + z * h.box.half.y, h.box.at - x * h.box.half.x + z * h.box.half.y};
		Rng r = site.seed(h.box.at, 24);
		const float care = r.unit();                          // how much its people like flowers
		for (int side = 0; side < 4; ++side)
		{
			const Vec2 a = c[side], b = c[(side + 1) % 4], d = normal(b - a), n{d.y, -d.x};
			const float l = length(b - a);
			const uint64_t key = static_cast<uint64_t>(r.next());
			const bool front = side == h.front, rear = side == (h.front + 2) % 4;
			if (h.kind == Site::House && r.chance(front ? 0.25f + 0.4f * care : rear ? 0.05f : 0.10f + 0.25f * care)) { flowerBed(a + d * 0.3f, b - d * 0.3f, r.range(0.55f, 0.75f), key); }
			if (rear && h.kind == Site::House)                // behind the kitchen, where the water runs out
			{
				const Vec2 wet = a + d * (l * r.range(0.15f, 0.85f)) + n * r.range(0.8f, 1.6f);
				if (r.chance(0.40f)) { for (int k = 0; k < 3; ++k) { grow(T::Habarala, wet + turned(r.range(0, 2 * Pi)) * (0.8f * static_cast<float>(k)), r.range(0.7f, 1.15f), r, Range::Middle); } }
				if (r.chance(0.45f)) { grow(T::CurryLeaf, a + d * (l * r.range(0.1f, 0.9f)) + n * r.range(1.2f, 3.0f), r.range(0.7f, 1.2f), r, Range::Middle); }
				if (r.chance(0.10f)) { grow(T::Husks, a + d * (l * r.range(0.1f, 0.9f)) + n * r.range(1.0f, 3.0f), r.range(0.9f, 1.6f), r, Range::Near); }
				if (r.chance(0.10f))                          // a bed of manioc
				{
					const Vec2 from = a + d * (l * 0.2f) + n * 3.0f;
					for (int k = 0; k < 9; ++k) { grow(T::Cassava, from + d * (1.1f * static_cast<float>(k % 3)) + n * (1.1f * static_cast<float>(k / 3)), r.range(0.8f, 1.15f), r, Range::Middle); }
				}
			}
			const float weeds = front ? 0.08f : 0.30f - 0.15f * care;
			for (float s = 0.4f; s < l - 0.2f; s += 0.8f)
			{
				if (!r.chance(weeds)) { continue; }
				grow(choose(FootWeeds, r), a + d * (s + r.range(-0.3f, 0.3f)) + n * r.range(0.12f, 0.3f), r.range(0.6f, 1.1f), r, Range::Near, 0.05f, r.unit() * 0.6f);
			}
		}
	}
}

void Planter::alongWalls()
{
	for (const Site::Wall& w : site.walls)
	{
		const Vec2 d = normal(w.b - w.a);
		const float l = length(w.b - w.a);
		if (l < 0.6f) { continue; }
		Vec2 mid = (w.a + w.b) * 0.5f, n{-d.y, d.x};
		if (site.road(mid + n * 0.7f) < site.road(mid - n * 0.7f)) { n = n * -1; }          // n looks into the garden
		const Vec2 a = cross(d, n) < 0 ? w.a : w.b, b = cross(d, n) < 0 ? w.b : w.a;        // so that the garden is on the left
		Rng plot(static_cast<uint64_t>(w.seed) * 0x9E3779B97F4A7C15ull + 5);                 // the same for all walls of one garden
		const float care = plot.unit();
		const uint64_t bed = static_cast<uint64_t>(plot.next());
		Rng r = site.seed(mid, 25);
		const bool byRoad = site.road(mid) < 3.5f, firm = w.style == Plaster || w.style == Block;

		// Over the wall, towards the street.
		const float out_ = site.road(mid);
		if (firm && byRoad && out_ > 0.75f && l > 1.6f && l < 6 && r.chance(care > 0.7f ? 0.10f : 0.015f) && site.inside(mid, 1.6f) && standing(mid + n * 0.42f, 0.1f) < 1e8f && taken.free(mid + n * 0.35f, 0.3f, 0))
		{
			const bool clear = !site.inTheWay(mid, 1.0f) && trunks.free(mid, 0.3f, 0.2f) && site.house(mid) > 1.2f;
			if (clear)
			{
				const float size = r.range(0.85f, 1.15f), y = std::min(site.ground(mid), site.ground(mid + n * 0.35f));
				put(T::Bougainvillea, up(mid, y), facing(n * -1), Range::Middle, {size, w.high / 1.7f, std::min(1.0f, out_ / 0.8f)}, tint(T::Bougainvillea, r), r.unit() * 0.2f);
				taken.add(mid + n * 0.4f, 0.5f);
			}
		}
		if (care > 0.62f && w.style != HedgeRow) { flowerBed(a, b, 0.62f, bed); }
		else if (r.chance(0.10f) && w.style != HedgeRow) { grow(choose(GardenShrubs, r), mid + n * r.range(0.6f, 1.0f), r.range(0.7f, 1.1f), r, Range::Middle, 0.8f, r.unit() * 0.4f); }

		// Weeds at its foot, more on the side that nobody sweeps.
		for (const float s : {1.0f, -1.0f})
		{
			for (float u = 0.25f; u < l; u += 0.55f)
			{
				if (!r.chance(s < 0 ? 0.32f : 0.20f)) { continue; }
				const Vec2 p = w.a + d * (u + r.range(-0.2f, 0.2f)) + n * (s * r.range(0.16f, 0.34f));
				grow(choose(FootWeeds, r), p, r.range(0.55f, 1.1f), r, Range::Near, 0.05f, r.unit() * 0.7f);
			}
		}
	}
}

/** Ferns and young figs on wall tops and in gutters, weeds beside drains: on the parts that others have put there. */
void Planter::onParts()
{
	for (const Part& p : in.parts)
	{
		Rng r = site.seed(p.at.flat(), 26);
		const auto top = [&](Vec3 own, float most)
		{
			const T id = choose(OnWalls, r);
			const Vec3 at = place(p, own);
			const float size = std::min(r.range(0.6f, 1.2f), most);
			put(id, at, p.yaw + (r.chance(0.5f) ? Pi : 0), Range::Near, {size, size, size}, tint(id, r), r.unit() * 0.4f);
		};
		if (p.set == PartSet::Street)
		{
			const StreetPart id = static_cast<StreetPart>(p.id);
			if (id == StreetPart::WallCoping || id == StreetPart::WallCopingRidge)
			{
				if (r.chance(0.02f + 0.06f * p.wear)) { top({r.range(-0.42f, 0.42f), id == StreetPart::WallCoping ? 0.066f : 0.092f, 0}, 1.2f); }
			}
			else if (id == StreetPart::DrainOpen || id == StreetPart::DrainSlabsBroken || id == StreetPart::DrainSlabsGap)
			{
				const int n = r.below(4);
				for (int k = 0; k < n; ++k)
				{
					const Vec2 at = place(p, {-0.62f - r.range(0.10f, 0.35f), 0, r.range(-1.4f, 1.4f)}).flat();
					if (site.inside(at, 0.2f)) { grow(r.chance(0.08f) ? T::Habarala : choose(FootWeeds, r), at, r.range(0.55f, 1.0f), r, Range::Near, 0.6f, r.unit() * 0.5f); }
				}
			}
		}
		else if (p.set == PartSet::Kit && static_cast<Kit>(p.id) == Kit::Gutter && p.wear > 0.45f && r.chance(0.10f)) { top({r.range(-0.9f, 0.9f), 0.0f, 0.06f}, 0.75f); }
	}
}

/** What lies under the trees. */
void Planter::litter()
{
	for (const Tree& t : planted)
	{
		Rng r = site.seed(t.at, 27);
		const float reach = shapeOf(t.id).reach[11] * t.size;
		const auto drop = [&](T id, float from, float to, float size)
		{
			const Vec2 p = t.at + turned(r.range(0, 2 * Pi)) * (reach * r.range(from, to));
			const float wide = shapeOf(id).reach[11] * size;
			if (!site.inside(p, 0.3f) || site.road(p) < wide * 0.8f || site.house(p) < wide || site.depth(p) > -0.05f || standing(p, wide * 0.8f) > site.ground(p) + 0.01f) { return; }
			for (const int i : doorCells.near(p)) { if (doorways[static_cast<size_t>(i)].gap(p) < wide * 0.5f) { return; } }
			if (site.paddy(p) > 0.5f || (site.yard(p) < 0 && r.chance(0.7f))) { return; }       // yards are swept
			small(id, p, size, r, Range::Near, r.unit() * 0.6f);
		};
		if (t.id <= T::KingCoconut)
		{
			if (t.id == T::CoconutYoung) { continue; }
			if (r.chance(0.20f)) { drop(T::FrondFallen, 0.25f, 0.7f, r.range(0.85f, 1.05f)); }
			if (r.chance(0.16f)) { drop(T::CoconutFallen, 0.15f, 0.6f, r.range(0.9f, 1.1f)); }
			if (r.chance(0.06f)) { drop(T::Husks, 0.12f, 0.3f, r.range(0.9f, 1.3f)); }
			continue;
		}
		if (t.id <= T::Bamboo && t.id != T::Bamboo) { continue; }
		const bool large = t.id == T::Jak || t.id == T::JakYoung || t.id == T::Breadfruit || t.id == T::Teak;
		const int n = 1 + r.below(reach > 2.5f ? 5 : 3);
		for (int k = 0; k < n; ++k) { drop(large ? T::LeavesJak : T::LeavesFallen, 0.1f, 0.95f, r.range(0.8f, 1.3f)); }
	}
}
}
