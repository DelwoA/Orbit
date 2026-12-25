#include "InsideMaker.h"

namespace orbit
{
const char* const ShopKindNames[ShopKindCount] = {"grocery", "supermarket", "pharmacy", "textiles", "phone_shop", "hardware", "bakery", "eating_house", "salon", "vegetables", "books_shop", "electronics",
	"tyre_shop", "office", "shoes", "jeweller"};

InsideGround insideGround(const BuildingInfo& info, const BuildingInfo::Room& room)
{
	InsideGround g;
	g.doors.clear();
	const float c = std::cos(room.yaw), s = std::sin(room.yaw);
	for (const BuildingInfo::Door& d : info.doors)
	{
		const Vec3 v = d.at - room.at;
		const float x = v.x * c + v.z * s, z = v.z * c - v.x * s;
		if (std::abs(x) > room.half.x || std::abs(v.y) > 0.5f) { continue; }
		if (d.main && std::abs(z - room.half.z) < 0.5f) { g.doors.push_back(x); }
		if (!d.main && std::abs(z + room.half.z) < 0.5f) { g.backDoors.push_back(x); }
	}
	if (g.doors.empty()) { g.doors.push_back(0); }
	return g;
}

void furnish(const BuildingInfo::Room& room, ShopKind kind, uint32_t seed, const InsideGround& ground, Placed& out, InsideInfo& info)
{
	inside::Maker m(room, seed, ground, out, info);
	inside::plan(m, kind);
}

namespace inside
{
namespace
{
constexpr float Touch = 0.004f;                               // neighbours share an edge
constexpr float Head = 2.0f;                                  // people pass below what hangs higher

bool meet(const Space& a, const Space& b)
{
	return a.x0 < b.x1 - Touch && b.x0 < a.x1 - Touch && a.y0 < b.y1 - Touch && b.y0 < a.y1 - Touch && a.z0 < b.z1 - Touch && b.z0 < a.z1 - Touch;
}

/** The box round a part that stands at x, y, z. */
Space around(Inside id, float x, float y, float z, float yaw, float stretch, float width)
{
	const InsideBounds& b = sizeOf(id);
	const float c = std::cos(yaw), s = std::sin(yaw), mx = (b.lo.x + b.hi.x) / 2 * stretch, mz = (b.lo.z + b.hi.z) / 2;
	const float hx = std::min((b.hi.x - b.lo.x) * stretch, width) / 2, hz = (b.hi.z - b.lo.z) / 2;
	const float ex = std::abs(c) * hx + std::abs(s) * hz, ez = std::abs(s) * hx + std::abs(c) * hz, px = x + mx * c - mz * s, pz = z + mx * s + mz * c;
	return {px - ex, y + b.lo.y, pz - ez, px + ex, y + b.hi.y, pz + ez};
}
}

Maker::Maker(const BuildingInfo::Room& room_, uint32_t seed, const InsideGround& ground_, Placed& out_, InsideInfo& info_)
	: r(seed * 2654435761ull + 17), ground(ground_), room(room_), out(out_), info(info_), first(out_.parts.size())
{
	x0 = -room.half.x + ground.side, x1 = room.half.x - ground.side, z0 = -room.half.z + ground.back, z1 = room.half.z - ground.front, high = room.half.y * 2 - 0.01f;
	const float area = room.half.x * room.half.z * 4;
	limit = static_cast<size_t>(std::clamp(45 + (area - 35) * 0.85f, 45.0f, 90.0f));
	constexpr Color Paints[] = {{0.62f, 0.62f, 0.58f}, {0.62f, 0.58f, 0.46f}, {0.42f, 0.55f, 0.58f}, {0.46f, 0.58f, 0.48f}, {0.40f, 0.42f, 0.43f}, {0.60f, 0.52f, 0.34f}, {0.55f, 0.56f, 0.57f}};
	colour = r.pick(Paints);
	door = ground.doors.empty() ? 0.0f : ground.doors.front();
	for (const float d : ground.doors) { if (std::abs(d) < std::abs(door)) { door = d; } }
	door = std::clamp(door, std::min(x0 + Aisle / 2, 0.0f), std::max(x1 - Aisle / 2, 0.0f));
	// Just inside every way in there is nothing: the leaf of a glass door swings here.
	const float half = std::clamp((x1 - x0) * 0.2f, 0.5f, 0.85f);
	for (const float d : ground.doors) { way(d - half, z1 - 1.0f, d + half, room.half.z); }
	for (const float d : ground.backDoors)
	{
		ways.push_back({d - 0.5f, 0, -room.half.z, d + 0.5f, 2.15f, z0 + 0.65f});
		taken.push_back({d - 0.5f, 0, -room.half.z, d + 0.5f, 2.15f, z0 + 0.04f});          // nothing hangs on the leaf
	}
}

Vec3 Maker::world(Vec3 own) const
{
	const float c = std::cos(room.yaw), s = std::sin(room.yaw);
	return room.at + Vec3{own.x * c - own.z * s, own.y, own.x * s + own.z * c};
}

Vec3 Maker::local(Vec3 w) const
{
	const Vec3 v = w - room.at;
	const float c = std::cos(room.yaw), s = std::sin(room.yaw);
	return {v.x * c + v.z * s, v.y, v.z * c - v.x * s};
}

bool Maker::free(const Space& s) const
{
	for (const Space& t : taken) { if (meet(s, t)) { return false; } }
	for (const Space& w : ways) { if (meet(s, w)) { return false; } }
	return true;
}

bool Maker::put(Inside id, float x, float z, float yaw, float y, float stretch) { return set(id, x, z, yaw, y, stretch, 1e9f, false); }

bool Maker::set(Inside id, float x, float z, float yaw, float y, float stretch, float width, bool hung)
{
	const Space s = around(id, x, y, z, yaw, stretch, width);
	Space needs = s;                                          // a poster behind a shelf is wasted; one beside a way is not in it
	if (hung)
	{
		constexpr float Before = 0.35f;
		const float ax = -std::sin(yaw) * Before, az = std::cos(yaw) * Before;
		needs = {s.x0 + std::min(ax, 0.0f), s.y0, s.z0 + std::min(az, 0.0f), s.x1 + std::max(ax, 0.0f), s.y1, s.z1 + std::max(az, 0.0f)};
	}
	constexpr float Slack = 0.055f;                            // goods lean out a little; the linings are thinner than the margin
	if (out.parts.size() - first >= limit || s.x0 < x0 - Slack || s.x1 > x1 + Slack || s.z0 < z0 - 0.018f || s.z1 > z1 || s.y1 > high + 0.012f || s.y0 < -0.1f) { return false; }
	for (const Space& t : taken) { if (meet(needs, t)) { return false; } }
	for (const Space& w : ways) { if (!hung && meet(s, w)) { return false; } }
	taken.push_back(s);
	Part p;
	p.set = PartSet::Inside, p.range = Range::Near, p.id = static_cast<uint16_t>(id);
	p.at = world({x, y, z}), p.yaw = room.yaw + yaw, p.size = {stretch, 1, 1};
	const float light = r.range(0.94f, 1.04f);
	p.colour = {colour.r * light, colour.g * light, colour.b * light};
	p.wear = r.range(0.1f, 0.5f), p.seed = r.unit(), p.extra = 1;
	out.parts.push_back(p);
	const InsideBounds& b = sizeOf(id);
	if (y == 0 && b.lo.y < 0.35f && b.hi.y > 0.2f)
	{
		const Vec3 half{(b.hi.x - b.lo.x) / 2 * stretch, b.hi.y / 2, (b.hi.z - b.lo.z) / 2};
		out.solids.push_back({place(p, {(b.lo.x + b.hi.x) / 2, b.hi.y / 2, (b.lo.z + b.hi.z) / 2}), half, p.yaw, 0});
	}
	return true;
}

bool Maker::hang(Inside id, const Line& wall, float s, float y)
{
	// The sides start at the back and run to the street, whatever way their parts look.
	const bool side = std::abs(std::sin(wall.yaw)) > 0.5f;
	return set(id, side ? wall.x : wall.x + s, side ? wall.z + s : wall.z, wall.yaw, y, 1, 1e9f, true);
}

std::vector<size_t> Maker::row(const Line& line, const Bays& bays, size_t most)
{
	constexpr float Narrow = 0.9f, Wide = 1.2f, Give = 0.05f;
	int bestA = 0, bestB = 0;
	float best = 1e9f, stretch = 1;
	for (int b = 0; b <= (bays.wide.empty() ? 0 : static_cast<int>(line.length / Wide) + 1); ++b)
	{
		for (int a = 0; a <= (bays.narrow.empty() ? 0 : static_cast<int>(line.length / Narrow) + 1); ++a)
		{
			const float sum = static_cast<float>(a) * Narrow + static_cast<float>(b) * Wide;
			if (a + b == 0 || a + b > static_cast<int>(most) || sum * (1 - Give) > line.length) { continue; }
			const float fits = line.length / sum, score = std::abs(fits - 1) <= Give ? std::abs(fits - 1) + r.unit() * 0.03f : 0.1f + line.length - sum;
			if (score < best) { best = score, bestA = a, bestB = b, stretch = std::clamp(fits, 1 - Give, 1.0f + Give); }
		}
	}
	std::vector<size_t> made;
	const bool lone = bestA + bestB == 1;                      // a bay that stands alone is the first of its list: what the shop is known by
	float s = 0;
	std::vector<Inside> bags[2];                               // every kind once before one comes again
	while (bestA + bestB > 0)
	{
		const bool wide = r.below(bestA + bestB) < bestB;
		--(wide ? bestB : bestA);
		std::vector<Inside>& bag = bags[wide];
		if (bag.empty()) { bag = wide ? bays.wide : bays.narrow; }
		const size_t k = lone ? 0 : static_cast<size_t>(r.below(static_cast<int>(bag.size())));
		const Inside id = bag[k];
		bag.erase(bag.begin() + static_cast<std::ptrdiff_t>(k));
		const float w = (wide ? Wide : Narrow) * stretch;
		const bool side = std::abs(std::sin(line.yaw)) > 0.5f;
		if (set(id, side ? line.x : line.x + s + w / 2, side ? line.z + s + w / 2 : line.z, line.yaw, 0, stretch, w, false)) { made.push_back(last()); }
		s += w;
	}
	return made;
}

bool Maker::onTop(size_t on, Inside id, float across)
{
	const Part& p = out.parts[on];
	const Vec3 at = local(place(p, {across, sizeOf(static_cast<Inside>(p.id)).hi.y + 0.005f, 0}));
	return put(id, at.x, at.z, p.yaw - room.yaw, at.y);
}

void Maker::decorate(Few parts, float y, int count)
{
	for (const Inside id : parts)
	{
		if (count <= 0) { return; }
		for (int k = 0; k < 14; ++k)
		{
			const int which = r.below(3);
			const Line wall = which == 0 ? left(z0, z1) : which == 1 ? right(z0, z1) : back(x0, x1);
			const float up = y + (k > 7 ? 0.55f : 0.0f);               // over the shelves when the walls are full
			if (hang(id, wall, r.unit() * wall.length, up)) { --count; break; }
		}
	}
}

void Maker::along(Few parts, int count, float from, float to)
{
	for (const Inside id : parts)
	{
		if (count <= 0) { return; }
		const InsideBounds& b = sizeOf(id);
		const float wide = (b.hi.x - b.lo.x) / 2;
		const bool leftFirst = r.chance(0.5f);
		bool done = false;
		for (int k = 0; k < 2 && !done; ++k)
		{
			const bool onLeft = (k == 0) == leftFirst;
			for (float z = to - wide; z >= from + wide && !done; z -= 0.12f)
			{
				const float off = 0.02f - b.lo.z;
				done = put(id, onLeft ? x0 + off : x1 - off, z, onLeft ? -Pi / 2 : Pi / 2);
			}
		}
		count -= done;
	}
}

void Maker::way(float ax, float az, float bx, float bz) { ways.push_back({std::min(ax, bx), 0, std::min(az, bz), std::max(ax, bx), Head, std::max(az, bz)}); }

void Maker::customer(float x, float z, float yaw, bool sits) { info.customers.push_back({world({x, sits ? 0.43f : 0.0f, z}), room.yaw + yaw, sits}); }

void Maker::keeper(float x, float z, float yaw, bool sits)
{
	if (!sits) { way(x - 0.2f, z - 0.2f, x + 0.2f, z + 0.2f); }
	info.keepers.push_back({world({x, sits ? 0.45f : 0.0f, z}), room.yaw + yaw, sits});
}

void Maker::light()
{
	const int nx = std::max(1, static_cast<int>(std::lround((x1 - x0) / 3.6f))), nz = std::max(1, static_cast<int>(std::lround((z1 - z0) / 3.2f)));
	const Inside kind = r.chance(0.75f) ? Inside::LampTube : Inside::LampLed;
	for (int i = 0; i < nx; ++i)
	{
		for (int k = 0; k < nz; ++k)
		{
			const float x = lerp(x0, x1, (static_cast<float>(i) + 0.5f) / static_cast<float>(nx)), z = lerp(z0, z1, (static_cast<float>(k) + 0.5f) / static_cast<float>(nz));
			if (ground.lamps && !put(kind, x, z, 0, high)) { continue; }
			info.lamps.push_back(world({x, high - 0.10f, z}));
		}
	}
	if (ground.fans && high > 2.6f) { put(Inside::CeilingFan, (x0 + x1) / 2, nz % 2 == 0 ? (z0 + z1) / 2 : (z0 + z1) / 2 + 0.75f, r.range(0, 1.0f), high); }
}
}
}
