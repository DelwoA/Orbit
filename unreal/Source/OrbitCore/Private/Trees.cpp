#include "TreesSite.h"

namespace orbit
{
namespace trees
{
namespace
{
// The species numbers of the table, as in pipeline/vegetation.py.
enum Species { Coconut_, Areca_, BroadA, BroadB, BroadC, Banana_, ShrubA, ShrubB, Banyan };
constexpr int BoTreeMark = 2;                                 // as in pipeline/landmarks.py
constexpr float UnderBranches = 4.6f;                         // a bus passes below

struct Choice { T id; float weight; };

// What people plant round their houses, and what comes up by itself.
constexpr Choice Garden[] = {{T::Jak, 10}, {T::JakYoung, 8}, {T::Mango, 9}, {T::MangoYoung, 8}, {T::Breadfruit, 7}, {T::Rambutan, 8}, {T::Jambu, 7}, {T::Papaya, 7}, {T::KingCoconut, 5}, {T::Araliya, 2.5f}, {T::Kenda, 1.5f},
	{T::Kitul, 1.5f}, {T::Areca, 2}, {T::Teak, 1.5f}, {T::Mahogany, 1.5f}, {T::Flamboyant, 0.6f}};
constexpr Choice Wild[] = {{T::WildTall, 10}, {T::Kenda, 8}, {T::Jak, 4}, {T::JakYoung, 2}, {T::Mango, 3}, {T::MangoYoung, 1}, {T::Mahogany, 4}, {T::Kitul, 3}, {T::Teak, 2}, {T::Rubber, 2}, {T::Breadfruit, 0.6f}, {T::Ficus, 0.6f},
	{T::Bamboo, 0.6f}, {T::BoTree, 0.5f}, {T::RainTree, 0.4f}};
constexpr Choice ByPaddy[] = {{T::Kenda, 8}, {T::WildTall, 6}, {T::Mango, 2}, {T::Jak, 2}, {T::Kitul, 2}, {T::Bamboo, 1.2f}, {T::KingCoconut, 1}, {T::Mahogany, 1}, {T::Ficus, 0.5f}};
constexpr Choice ByWater[] = {{T::WildTall, 6}, {T::Kenda, 6}, {T::Bamboo, 3}, {T::Ficus, 1.5f}, {T::Mango, 1.5f}, {T::Kitul, 1}};
constexpr Choice ByTemple[] = {{T::Araliya, 9}, {T::BoTree, 2.5f}, {T::Mango, 3}, {T::Jak, 3}, {T::Mahogany, 2}, {T::WildTall, 2}, {T::Kitul, 1}};
constexpr Choice BySchool[] = {{T::Flamboyant, 5}, {T::Mahogany, 4}, {T::RainTree, 2}, {T::Mango, 4}, {T::Araliya, 1.5f}, {T::Jak, 1}, {T::Kenda, 1}};
constexpr Choice ByRoad[] = {{T::Mahogany, 4}, {T::RainTree, 2}, {T::Flamboyant, 2.5f}, {T::Mango, 4}, {T::WildTall, 4}, {T::Kenda, 4}, {T::Jak, 3}, {T::Teak, 1}};
constexpr Choice RubberEstate[] = {{T::Rubber, 1}};
constexpr Choice TeakWood[] = {{T::Teak, 1}};
constexpr Choice MahoganyWood[] = {{T::Mahogany, 5}, {T::WildTall, 1}};
constexpr Choice Palms[] = {{T::CoconutStraight, 10}, {T::CoconutLean, 6}, {T::CoconutTall, 8}};
constexpr Choice GardenPalms[] = {{T::CoconutStraight, 10}, {T::CoconutLean, 3}, {T::CoconutTall, 6}, {T::KingCoconut, 7}};
// What still fits where the others are too wide.
constexpr Choice Slender[] = {{T::Areca, 3}, {T::ArecaShort, 3}, {T::Papaya, 2}, {T::KingCoconut, 1}, {T::CoconutTall, 1}, {T::Rubber, 0.3f}, {T::JakYoung, 1}};

/** How far a plant of this size reaches below a height. */
float reachBelow(T id, float height, float size, float wide)
{
	const TreeShape& s = shapeOf(id);
	const int k = std::clamp(static_cast<int>(std::ceil(height / (s.height * size) * 12)) - 1, 0, 11);
	return s.reach[k] * size * wide;
}

/** Takes one that suits the height, and leaves it out next time. */
T take(std::vector<Choice>& from, float height, Rng& r)
{
	float sum = 0;
	std::vector<float> w(from.size());
	for (size_t i = 0; i < from.size(); ++i)
	{
		const float off = std::log(height / shapeOf(from[i].id).height);
		w[i] = off < -0.60f || off > 0.75f ? from[i].weight * 1e-4f : from[i].weight * std::exp(-off * off * 5);
		sum += w[i];
	}
	float at = r.unit() * sum;
	size_t k = 0;
	while (k + 1 < from.size() && at >= w[k]) { at -= w[k++]; }
	const T id = from[k].id;
	from.erase(from.begin() + static_cast<std::ptrdiff_t>(k));
	return id;
}
}

Placed Planter::build()
{
	if (site.land.height.size() != static_cast<size_t>(HeightField::Side * HeightField::Side)) { return {}; }
	readSolids();
	boTrees();
	trees();
	palmsAtFronts();
	canopy();
	if (!far)
	{
		homes();
		hedges();
		alongWalls();
		shrubs();
		onParts();
		undergrowth();
		paddies();
		water();
		litter();
	}
	return std::move(out);
}

void Planter::put(T id, Vec3 at, float yaw, Range range, Vec3 size, Color colour, float wear, float pitch)
{
	Part p;
	p.set = PartSet::Trees;
	p.range = range;
	p.id = static_cast<uint16_t>(id);
	p.at = at;
	p.yaw = yaw;
	p.pitch = pitch;
	p.size = size;
	p.colour = colour;
	p.wear = clamp01(wear);
	p.seed = site.seed(at.flat(), 1).unit();
	out.parts.push_back(p);
}

Color Planter::tint(T id, Rng& r) const
{
	const TreeKind kind = kindOf(id);
	if (kind == TreeKind::Pot)                                // clay, cement and plastic of different ages; the plant takes the same tint
	{
		const float k = r.range(0.75f, 1.2f);
		return {k * r.range(0.95f, 1.05f), k, k * r.range(0.95f, 1.05f)};
	}
	const float light = r.range(0.84f, 1.16f), old = r.range(-0.10f, 0.14f);
	return {light * (1 + old), light, light * (1 - 0.8f * old)};
}

bool Planter::trunkFree(Vec2 at, float radius) const
{
	if (!site.inside(at, radius + 0.3f) || site.road(at) < radius + 0.35f || site.house(at) < radius + 0.45f || site.wall(at) < radius + 0.14f || site.depth(at) > -0.05f) { return false; }
	if (site.inTheWay(at, radius) || !trunks.free(at, radius, 0.35f)) { return false; }
	for (const Vec2 p : site.poles) { if (length(p - at) < radius + 0.7f) { return false; } }
	return true;
}

bool Planter::fits(T id, Vec2 at, float size, float wide) const
{
	const TreeShape& s = shapeOf(id);
	const float most = s.reach[11] * size * wide, y = site.ground(at);
	if (y + s.height * size > site.deck(at, most) - 0.6f) { return false; }
	for (const int i : site.homeCells.near(at))
	{
		const Site::Home& h = site.homes[static_cast<size_t>(i)];
		const float gap = h.box.gap(at);
		if (gap < most && reachBelow(id, h.top - y, size, wide) > gap + 0.1f) { return false; }
	}
	for (const int i : site.wayCells.near(at))
	{
		if (static_cast<size_t>(i) >= site.porches.size()) { continue; }
		if (reachBelow(id, 2.9f, size, wide) > site.porches[static_cast<size_t>(i)].gap(at) + 0.5f) { return false; }
	}
	const float rise = std::min(length(site.slope(at)) * 5, 2.5f);      // the road may lie higher than the tree
	return !site.overRoad(at, reachBelow(id, UnderBranches + rise, size, wide));
}

bool Planter::plant(T id, Vec2 at, float height, float turn, Rng& r, bool fit)
{
	const TreeShape& s = shapeOf(id);
	const bool palm = id <= T::KingPalm;
	const float size = std::clamp(height / s.height, palm ? 0.76f : 0.68f, palm ? 1.28f : 1.48f);
	const float radius = s.trunk * size, spread = r.range(0.94f, 1.10f);
	if (fit && !trunkFree(at, radius)) { return false; }
	float wide = 0;
	for (const float w : {1.0f, 0.86f, 0.74f}) { if (!fit || fits(id, at, size, w * spread)) { wide = w * spread; break; } }
	if (wide <= 0) { return false; }

	trunks.add(at, radius);
	crowns.add(at, s.reach[11] * size * wide);
	const Rng own = r;                                        // so that what follows does not depend on the near or the far version
	const float standingAt = far ? 0 : standing(at, radius);
	if (standingAt > 1e8f && fit) { return true; }                // a bus shelter or a shed took the place; only the near version knows

	float low = site.ground(at);
	for (int k = 0; k < 8; ++k) { low = std::min(low, site.ground(at + turned(static_cast<float>(k) * Pi / 4) * (radius * 1.5f + 0.05f))); }
	const float y = std::min(site.ground(at), low + s.below * size - 0.06f);
	Rng look = own;
	const Color colour = tint(id, look);
	const float wear = look.unit() * look.range(0.1f, 0.65f), lean = id == T::CoconutLean ? 0 : look.range(-0.045f, 0.045f);
	const Vec3 scale{size * wide, size, size * wide};
	if (!far) { put(id, up(at, y), turn, Range::Middle, scale, colour, wear, lean); }
	put(lightOf(id), up(at, y), turn, Range::Far, scale, colour, wear, lean);
	if (far) { return true; }
	planted.push_back({id, at, size * wide});
	if (radius > 0)
	{
		const float high = std::min(2.6f, s.height * size * 0.5f), half = std::max(radius * 0.86f, 0.05f);
		out.solids.push_back({up(at, y + high / 2 - 0.2f), {half, high / 2 + 0.2f, half}, turn, 0});
	}
	return true;
}

void Planter::bigTree(Vec2 at, float height, float turn, int species)
{
	Rng r = site.seed(at, 2);
	const Site::Home* home = nullptr;
	const float gap = site.house(at, &home);
	const bool garden = home && gap < 11 && (home->kind == Site::House || home->kind == Site::Shed);
	const Vec2 w = site.world(at);

	std::vector<Choice> from;
	const auto use = [&from](std::span<const Choice> list) { from.assign(list.begin(), list.end()); };
	const auto rare = [&](int kind, float reach) { return site.nearest(at, reach, kind) != nullptr; };
	switch (species)
	{
	case Coconut_: use(garden ? std::span<const Choice>(GardenPalms) : std::span<const Choice>(Palms)); break;
	case Areca_: from = {{T::Areca, 6}, {T::ArecaShort, 6}}; if (!garden) { from.push_back({T::Kitul, 2}); } break;
	case Banana_: from = {{T::Banana, 6}, {T::BananaFruit, 5}}; break;
	case Banyan: from = {{T::Ficus, 1}}; break;
	default:
	{
		const float estate = noise(w, 190, 31);
		if (rare(Site::Temple, 32)) { use(ByTemple); }
		else if (rare(Site::School, 30)) { use(BySchool); }
		else if (garden) { use(Garden); }
		else if (site.waterNear(at, 7)) { use(ByWater); }
		else if (site.paddyNear(at, 11)) { use(ByPaddy); }
		else if (estate > 0.76f && gap >= 12 && height > 8) { use(RubberEstate); }
		else if (estate < 0.17f && gap >= 12 && height > 8) { use(TeakWood); }
		else if (estate < 0.25f && gap >= 12 && height > 9) { use(MahoganyWood); }
		else if (site.road(at) < 3.9f) { use(ByRoad); }
		else { use(Wild); }
	}
	}

	// The map knows a crown, not its trunk: when the place is taken, the trunk stands a little to the side.
	Vec2 foot = at;
	bool found = trunkFree(at, 0.2f);
	for (float away = 0.6f; away < 3.1f && !found; away += 0.6f)
	{
		const float first = r.range(0, 2 * Pi);
		for (int k = 0; k < 8 && !found; ++k) { foot = at + turned(first + static_cast<float>(k) * Pi / 4) * away; found = trunkFree(foot, 0.2f); }
	}
	if (!found) { return; }
	T id = T::Count;
	bool stands = false;
	for (int k = 0; k < 6 && !from.empty() && !stands; ++k)
	{
		id = take(from, height, r);
		if (id == T::CoconutLean)                             // it leans to the side where it finds light
		{
			Vec2 open;
			for (int n = 0; n < 8; ++n) { const Vec2 d = turned(static_cast<float>(n) * Pi / 4); open = open + d * (site.house(foot + d * 5) + 3 * std::min(site.road(foot + d * 4), 2.0f) + r.unit()); }
			turn = angleOf(open);
		}
		stands = plant(id, foot, height, turn, r);
	}
	if (!stands && height > 3.2f)
	{
		from.assign(std::begin(Slender), std::end(Slender));
		for (int k = 0; k < 3 && !stands; ++k) { id = take(from, height, r); stands = plant(id, foot, height, turn, r); }
	}
	if (stands && (id == T::Areca || id == T::ArecaShort) && r.chance(0.55f)) { row(id, foot, height, r); }
}

/** Areca palms stand along the border of a garden. */
void Planter::row(T id, Vec2 at, float height, Rng& r)
{
	Vec2 on = at;
	const float d = site.wall(at, &on);
	const Vec2 away = d < 3 && d > 0.05f ? normal(at - on) : turned(r.range(0, 2 * Pi));
	const Vec2 along{-away.y, away.x};
	for (const float side : {-1.0f, 1.0f})
	{
		const int n = 1 + r.below(3);
		for (int k = 1; k <= n; ++k)
		{
			const Vec2 p = at + along * (side * (1.35f * static_cast<float>(k) + r.range(-0.2f, 0.2f))) + away * r.range(-0.12f, 0.12f);
			const float h = height * r.range(0.82f, 1.12f), turn = r.range(0, 2 * Pi);
			if (!plant(id, p, h, turn, r)) { break; }
		}
	}
}

void Planter::trees()
{
	const std::span<const float> t = in.chunk.floats("trees");
	for (size_t i = 0; i + 6 <= t.size(); i += 6)
	{
		const int species = static_cast<int>(t[i + 5]);
		if (species == ShrubA || species == ShrubB) { continue; }
		bigTree(Vec2{t[i], t[i + 2]} - site.corner, t[i + 3], t[i + 4], species);
	}
}

/** Where the satellite sees a roof of leaves (class B) and no tree of the table covers the place, there stands one more; which and how high is made up. */
void Planter::canopy()
{
	constexpr float Cell = 7;
	constexpr int Side = static_cast<int>(ChunkSize / Cell);
	for (int j = 0; j < Side; ++j)
	{
		for (int i = 0; i < Side; ++i)
		{
			const Vec2 cell{(static_cast<float>(i) + 0.5f) * Cell, (static_cast<float>(j) + 0.5f) * Cell};
			Rng r = site.seed(cell, 5);
			const Vec2 at = cell + Vec2{r.range(-2.4f, 2.4f), r.range(-2.4f, 2.4f)};
			const float cover = site.cover(at), luck = r.unit(), pick = r.unit(), turn = r.range(0, 2 * Pi);
			if (luck > cover * 1.5f - 0.25f || site.paddy(at) > 0.4f || !crowns.free(at, 0, 0)) { continue; }
			const float height = (5 + 8 * cover) * r.range(0.75f, 1.35f);
			bigTree(at, height, turn, pick < 0.30f ? Coconut_ : pick < 0.36f ? Areca_ : pick < 0.42f ? Banana_ : BroadA);
		}
	}
}

/** The sacred figs stand on their terraces, 1.1 m above the ground. */
void Planter::boTrees()
{
	for (const Site::Mark& m : site.marks)
	{
		if (m.what != BoTreeMark) { continue; }
		Rng r = site.seed(m.at, 3);
		const TreeShape& s = shapeOf(T::BoTree);
		const float size = (7.5f + m.size) / s.height, turn = r.range(0, 2 * Pi), radius = s.trunk * size;
		const Color colour = tint(T::BoTree, r);
		trunks.add(m.at, radius + m.size * 0.78f);
		if (!far) { put(T::BoTree, up(m.at, m.y + 1.1f), turn, Range::Middle, {size, size, size}, colour, 0.1f); }
		put(T::BoTreeFar, up(m.at, m.y + 1.1f), turn, Range::Far, {size, size, size}, colour, 0.1f);
		if (!far) { out.solids.push_back({up(m.at, m.y + 2.4f), {radius * 0.86f, 1.4f, radius * 0.86f}, turn, 0}); }
	}
}

/** King palms at both sides of the front of a bigger house. */
void Planter::palmsAtFronts()
{
	int last = -1;
	for (const Site::Home& h : site.homes)
	{
		if (h.row == last || h.kind != Site::House) { continue; }
		last = h.row;
		Rng r = site.seed(h.box.at, 4);
		if (!r.chance(h.floors > 1 ? 0.20f : 0.05f) || h.gap < 5.5f) { continue; }
		const bool alongX = h.front % 2 == 0;
		const Vec2 x = turned(h.box.yaw), z{-x.y, x.x};
		const Vec2 n = h.front == 0 ? z * -1 : h.front == 1 ? x : h.front == 2 ? z : x * -1, t{-n.y, n.x};
		const float deep = (alongX ? h.box.half.y : h.box.half.x) + 4.2f, side = (alongX ? h.box.half.x : h.box.half.y) * 0.75f, height = r.range(5.5f, 9.0f);
		for (const float s : {-1.0f, 1.0f}) { const float turn = r.range(0, 2 * Pi); plant(T::KingPalm, h.box.at + n * deep + t * (side * s), height, turn, r); }
	}
}
}

Placed buildTrees(const TreesInput& in) { return trees::Planter(in, false).build(); }
Placed buildTreesFar(const TreesInput& in) { return trees::Planter(in, true).build(); }
}
