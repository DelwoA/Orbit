#include "StreetSite.h"

#include <initializer_list>
#include <optional>

namespace orbit
{
namespace
{
using P = StreetPart;
using Site = StreetSite;

constexpr float DrainWidth = 0.62f, KerbWidth = 0.13f, PaverWidth = 1.2f, PavementTop = 0.15f, Module = 3.0f;       // as modelled in street.py
constexpr float GateHalf = 1.8f, PostHalf = 0.17f, GateModelHeight = 1.8f;

constexpr Color rgb(uint32_t hex)
{
	const auto linear = [](uint32_t v) { const float c = static_cast<float>(v & 255) / 255; return c * c * (0.7f * c + 0.3f); };      // close to the sRGB curve
	return {linear(hex >> 16), linear(hex >> 8), linear(hex)};
}
constexpr Color White{1, 1, 1};
constexpr Color WallPaint[] = {rgb(0xf0ece0), rgb(0xe6dfcc), rgb(0xf4f1ea), rgb(0xd9cba4), rgb(0xe8d9a8), rgb(0xc9d3c4), rgb(0xd8b79a), rgb(0xb9c6cf), rgb(0xcfc8bb), rgb(0xa9745a)};
constexpr Color GatePaint[] = {rgb(0x2a2a2c), rgb(0x3a3b3d), rgb(0x5a2f1c), rgb(0x24452f), rgb(0x2c4a6b), rgb(0x8d9092), rgb(0x6d1f1b), rgb(0x1e1e20), rgb(0xb9b6ac)};
constexpr Color StallPaint[] = {rgb(0x1f6f43), rgb(0x1d4f91), rgb(0xb3261e), rgb(0xd8a11c), rgb(0x2f7f8f), rgb(0x8a3b78)};
constexpr Color ClothPaint[] = {rgb(0xc62828), rgb(0x1565c0), rgb(0x2e7d32), rgb(0xf9a825), rgb(0xef6c00), rgb(0x6a1b9a)};
constexpr Color BinPaint[] = {rgb(0x1f7a3a), rgb(0x1a4fa0), rgb(0xd96a12)};
constexpr Color Concrete[] = {rgb(0xf2f0ea), rgb(0xe2dfd6), rgb(0xd2cec2)};

enum WallStyle { None, Plaster, Block, Grille, HedgeRow, Sheet, Wire };       // as in pipeline/street.py

Vec3 up(Vec2 p, float y) { return {p.x, y, p.y}; }
Vec2 left(Vec2 travel) { return {travel.y, -travel.x}; }
/** The yaw of a part whose +z looks in this direction. */
float facing(Vec2 d) { return std::atan2(-d.x, d.y); }
float angle(Vec2 d) { return std::atan2(d.y, d.x); }

/** What stands on the ground: half its width and depth, and the height people bump into. */
struct Size { float x, z, high; };
Size sizeOf(P p)
{
	switch (p)
	{
	case P::LotteryBooth: return {1.05f, 1.35f, 1.2f};
	case P::CoconutPile: return {0.95f, 0.65f, 0.5f};
	case P::CoconutStall: return {1.25f, 0.76f, 2.3f};
	case P::FruitStall: return {1.42f, 1.0f, 1.6f};
	case P::KottuCart: return {1.13f, 0.90f, 2.0f};
	case P::Umbrella: return {0.3f, 0.3f, 2.0f};
	case P::ThreeWheelBoard: return {0.76f, 0.08f, 2.3f};
	case P::Dustbin: return {0.33f, 0.44f, 1.0f};
	case P::RubbishBags: return {0.95f, 0.55f, 0.4f};
	case P::RubbishHeap: return {1.2f, 0.8f, 0.3f};
	case P::SandPile: return {1.55f, 1.15f, 0.6f};
	case P::MetalPile: return {1.35f, 1.05f, 0.5f};
	case P::CementBags: return {0.8f, 0.52f, 0.7f};
	case P::BrickPile: return {0.95f, 0.42f, 0.5f};
	case P::PostBox: return {0.26f, 0.26f, 1.45f};
	case P::PhoneCabinet: return {0.49f, 0.25f, 1.37f};
	case P::Shrine: return {0.96f, 1.06f, 3.0f};
	case P::Chair: return {0.34f, 0.36f, 0.45f};
	case P::Crates: return {0.54f, 0.22f, 0.7f};
	case P::LpgCage: return {0.79f, 0.35f, 1.45f};
	case P::Bench: return {0.81f, 0.33f, 0.47f};
	case P::KmStone: return {0.18f, 0.13f, 0.78f};
	case P::OilLampStand: return {0.82f, 0.34f, 1.4f};
	case P::WaterMeter: return {0.30f, 0.15f, 0.2f};
	default: return {0.3f, 0.3f, 1.0f};
	}
}

class Street
{
public:
	Street(const StreetInput& input, bool distant) : in(input), far(distant), site(input) {}

	StreetPlaced build()
	{
		readPoles();
		walls();
		poles();
		landmarks();
		if (!far)
		{
			wires();
			paint();
			trafficLights();
			busStops();
			water();
			signs();
			roadside();
			shrines();
			busyPlaces();
			buildingSites();
		}
		return std::move(out);
	}

private:
	struct Run { std::vector<Vec2> p; int style; float h; int seed; };
	struct Gate { Vec2 at; float yaw, h; int seed; float half; bool opens; };
	struct Pole { Vec2 at; float y, yaw, h; bool lamp; Vec2 onMap; };
	struct Stood { P face; Vec2 at, travel; };

	const StreetInput& in;
	const bool far;
	Site site;
	StreetPlaced out;
	std::vector<Pole> poles_;
	std::vector<Gate> gates_;
	std::vector<Vec2> pillars, crossings, stops_;
	std::vector<Flat> pavement;
	std::vector<Stood> signs_;                                       // the road signs put up so far

	int put(P id, Vec3 at, float yaw, Range range, Vec3 size = {1, 1, 1}, Color colour = White, float wear = 0.4f, float extra = 0, float pitch = 0)
	{
		Part p;
		p.set = PartSet::Street;
		p.range = range;
		p.id = static_cast<uint16_t>(id);
		p.at = at;
		p.yaw = yaw;
		p.pitch = pitch;
		p.size = size;
		p.colour = colour;
		p.wear = clamp01(wear);
		p.seed = Rng(place(at.flat(), 1)).unit();
		p.extra = extra;
		out.parts.push_back(p);
		return static_cast<int>(out.parts.size()) - 1;
	}

	void block(Vec3 middle, Vec3 half, float yaw) { if (!far) { out.solids.push_back({middle, half, yaw, 0}); } }

	/** A seed for a place in the world, to 10 cm. */
	uint64_t place(Vec2 p, uint64_t what) const
	{
		const auto whole = [](float v) { return static_cast<uint64_t>(static_cast<int64_t>(std::lround(v * 10)) + (1 << 24)); };
		return seedOf(whole(p.x + site.corner.x), whole(p.y + site.corner.y), what);
	}

	// Walls and gates

	void readPoles()
	{
		const std::span<const float> r = in.chunk.floats("poles");
		for (size_t i = 0; i + 7 <= r.size(); i += 7)
		{
			// Arms and lamps are on the side of +z, which looks at the road.
			const Vec2 at = site.local(r[i], r[i + 2]);
			poles_.push_back({site.offRoad(at, 0.25f), r[i + 1], r[i + 6] < 0 ? r[i + 3] : r[i + 3] + Pi, r[i + 4], r[i + 5] > 0.5f, at});
		}
	}

	std::vector<Run> readWalls() const
	{
		std::vector<Run> runs;
		const std::span<const float> w = in.chunk.floats("walls");
		Vec2 last;
		for (size_t i = 0; i + 9 <= w.size(); i += 9)
		{
			const Vec2 a = site.local(w[i], w[i + 2]), b = site.local(w[i + 3], w[i + 5]);
			const int style = static_cast<int>(w[i + 6]), seed = static_cast<int>(w[i + 8]);
			const float h = w[i + 7];
			if (style <= None || style > Wire || length(b - a) < 0.35f) { continue; }                      // the shortest ones only filled up to a gate post
			const Vec2 d = normal(b - a);
			if (runs.empty() || runs.back().style != style || runs.back().seed != seed || runs.back().h != h || length(runs.back().p.back() - a) > 0.05f || dot(d, last) < 0.96f)
			{
				runs.push_back({{a}, style, h, seed});
			}
			runs.back().p.push_back(b);
			last = d;
		}
		return runs;
	}

	/** The end of a wall that belongs to a gate, on the side s of it: which run, and whether it is its last point. */
	static std::optional<std::pair<size_t, bool>> neighbour(const std::vector<Run>& runs, Vec2 at, Vec2 t, float s)
	{
		for (size_t i = 0; i < runs.size(); ++i)
		{
			const std::vector<Vec2>& p = runs[i].p;
			if (p.size() < 2) { continue; }
			for (const bool back : {false, true})
			{
				const Vec2 end = back ? p.back() : p.front(), next = back ? p[p.size() - 2] : p[1];
				const Vec2 d = end - at;
				if (dot(d, t) * s > 0.8f && dot(d, t) * s < 3.4f && std::abs(cross(d, t)) < 0.7f && dot(normal(next - end), t) * s > 0.8f) { return std::pair{i, back}; }
			}
		}
		return {};
	}

	static float lengthOf(const std::vector<Vec2>& p)
	{
		float l = 0;
		for (size_t i = 1; i < p.size(); ++i) { l += length(p[i] - p[i - 1]); }
		return l;
	}

	/** An open leaf may meet a lane behind the wall or a pole in the garden. */
	bool leafHasRoom(Vec2 hinge, float yaw) const
	{
		const Vec2 way = turned(yaw);
		for (const Pole& p : poles_) { if (length(p.at - (hinge + way * 0.9f)) < 1.1f) { return false; } }
		return site.gap(hinge + way * 0.9f) > 0.2f && site.gap(hinge + way * 1.8f) > 0.2f;
	}

	bool poleBefore(Vec2 at, Vec2 t, Vec2 road, float half) const
	{
		for (const Pole& p : poles_)
		{
			const Vec2 d = p.at - at;
			if (std::abs(dot(d, t)) < half + 0.55f && dot(d, road) > -1.6f && dot(d, road) < 2.6f) { return true; }
		}
		return false;
	}

	void readGates(std::vector<Run>& runs)
	{
		const std::span<const float> g = in.chunk.floats("gates");
		for (size_t i = 0; i + 7 <= g.size(); i += 7)
		{
			const Vec2 middle = site.local(g[i], g[i + 2]);
			const Vec2 t = turned(g[i + 3]);
			const Vec2 n{-t.y, t.x};
			const Vec2 road = site.gap(middle + n * 0.5f) < site.gap(middle - n * 0.5f) ? n : n * -1;
			const auto before = neighbour(runs, middle, t, -1), after = neighbour(runs, middle, t, 1);

			// A pole of the map may stand where the gate would be. Then the gate moves along its wall, or it becomes a small one.
			Gate gate{middle, facing(road), std::clamp(g[i + 6], 1.2f, 2.3f), static_cast<int>(g[i + 5]), GateHalf, true};
			bool found = false;
			for (const float half : {GateHalf, 0.475f})
			{
				for (int k = 0; k <= 16 && !found; ++k)
				{
					const float move = 0.3f * static_cast<float>((k + 1) / 2) * (k % 2 ? 1.0f : -1.0f);
					const Vec2 at = middle + t * move;
					if (poleBefore(at, t, road, half) || std::min(site.gap(at - t * (half + PostHalf)), site.gap(at + t * (half + PostHalf))) < 0.3f) { continue; }
					const auto& wall = move < 0 ? before : after;
					const bool room = std::abs(move) < 0.01f || (wall ? lengthOf(runs[wall->first].p) > std::abs(move) + half - 0.6f
						: site.gap(at + t * (move < 0 ? -2.3f : 2.3f)) > 0.4f && !site.onHouse({at, {2.3f, 0.2f}, g[i + 3]}));
					if (!room) { continue; }
					gate.at = at;
					gate.half = half;
					found = true;
				}
				if (found) { break; }
			}
			if (!found) { gate.opens = false; }                    // no room at all: the wall closes, and its pillar stands before the pole

			for (const float s : {-1.0f, 1.0f})
			{
				const auto& wall = s < 0 ? before : after;
				if (!wall) { continue; }
				std::vector<Vec2>& p = runs[wall->first].p;
				if (wall->second) { std::reverse(p.begin(), p.end()); }
				const Vec2 end = gate.at + t * (s * (gate.opens ? gate.half + PostHalf : 0));
				while (p.size() > 2 && dot(p[1] - end, t) * s < 0.5f) { p.erase(p.begin()); }
				p[0] = end;
				if (dot(p[1] - end, t) * s < 0.3f) { p.clear(); }
				else if (wall->second) { std::reverse(p.begin(), p.end()); }
			}
			if (gate.opens)
			{
				gates_.push_back(gate);
				site.take({gate.at + road * 1.0f, {gate.half + 0.1f, 2.0f}, gate.yaw});
			}
		}
	}

	void walls()
	{
		std::vector<Run> runs = readWalls();
		readGates(runs);
		for (const Run& r : runs) { if (r.p.size() > 1) { wall(r); } }
		for (const Gate& g : gates_) { gate(g, runs); }
	}

	void pillar(Vec2 at, float yaw, float low, float top, float wide, P cap, P onTop, Color c, float wear)
	{
		if (site.gap(at) < 0.3f) { return; }
		for (const Vec2 p : pillars) { if (length(p - at) < 0.3f) { return; } }
		pillars.push_back(at);
		put(P::WallPillar, up(at, low), yaw, Range::Middle, {wide, top - low, wide}, c, wear);
		if (cap == P::Count) { return; }
		const float k = wide * 0.98f;
		put(cap, up(at, top), yaw, Range::Middle, {k, k, k}, Concrete[1], wear);
		if (onTop != P::Count) { put(onTop, up(at, top + (cap == P::PillarCap ? 0.09f : 0.19f) * k), yaw, Range::Middle, {k, k, k}, Concrete[0], wear); }
	}

	void wall(const Run& run)
	{
		std::vector<float> s{0};
		for (size_t i = 1; i < run.p.size(); ++i) { s.push_back(s.back() + length(run.p[i] - run.p[i - 1])); }
		const float total = s.back();
		if (total < 0.25f) { return; }
		const auto point = [&](float at)
		{
			const size_t k = std::clamp<size_t>(static_cast<size_t>(std::upper_bound(s.begin(), s.end(), at) - s.begin()), 1, s.size() - 1);
			return run.p[k - 1] + (run.p[k] - run.p[k - 1]) * clamp01((at - s[k - 1]) / std::max(s[k] - s[k - 1], 1e-6f));
		};
		const float rise = std::abs(site.ground(run.p.back()) - site.ground(run.p.front())) / total;
		const bool light = run.style == Wire || run.style == HedgeRow || run.style == Sheet;
		const float bay = far ? (rise > 0.03f ? 6.0f : 12.0f) : light ? 2.4f : rise > 0.08f ? 1.8f : 3.0f;
		const int n = std::max(1, static_cast<int>(std::lround(total / bay)));

		Rng plot(seedOf(static_cast<uint64_t>(run.seed), 11));        // all walls of one garden look alike
		const Color paint = plot.pick(WallPaint);
		const float wear = plot.range(0.25f, 1.0f);
		const bool ridge = plot.chance(0.25f), mossy = plot.chance(0.6f);
		const P cap = plot.chance(0.6f) ? P::PillarCap : P::PillarCapPeak;
		const P screen = plot.chance(0.45f) ? P::WallBars : plot.chance(0.5f) ? P::WallGrilleA : P::WallGrilleB;
		const Color steel = plot.pick(GatePaint);
		const Color body = run.style == Block ? mix(White, Concrete[2], plot.unit()) : paint;
		const P main = run.style == Block ? P::WallBlock : P::WallPlaster;
		Rng own(place(run.p.front(), 12));
		const int broken = !far && (run.style == Plaster || run.style == Block) && own.chance(0.05f) ? own.below(n) : -1;

		float topBefore = -1e9f;
		float h = run.h;
		if (run.style == Sheet) { h += 0.25f; }
		if (run.style == Wire) { h = 1.25f; }
		for (int i = 0; i < n; ++i)
		{
			const Vec2 a = point(total * static_cast<float>(i) / static_cast<float>(n)), b = point(total * static_cast<float>(i + 1) / static_cast<float>(n));
			const Vec2 mid = (a + b) * 0.5f, d = normal(b - a);
			const float l = length(b - a), yaw = angle(d), ga = site.ground(a), gb = site.ground(b);
			if (l < 0.05f || std::min({site.gap(a), site.gap(mid), site.gap(b)}) < 0.2f) { topBefore = -1e9f; continue; }
			const float low = std::min({ga, gb, site.ground(mid)}) - 0.25f, top = std::max((ga + gb) / 2 + h, std::max(ga, gb) + h * 0.7f);
			if (!far) { site.take({mid, {l / 2, 0.12f}, yaw}); }

			if (light) { fence(run, a, b, mid, yaw, l, ga, gb, top, h, wear, i == n - 1); continue; }

			const bool pierced = run.style == Grille;
			const float rows = h > 1.75f ? 2.0f : 1.0f;
			const float solidTop = pierced ? top - 0.6f * rows : top;
			const float bite = i == broken && l > 1.5f ? 0.9f : 0.0f;
			const Vec2 bodyMid = a + d * ((l - bite) / 2);
			put(main, up(bodyMid, low), yaw, Range::Far, {l - bite, solidTop - low, 1}, body, wear);
			if (bite > 0) { put(P::WallBroken, up(b - d * 0.45f, low), yaw, Range::Middle, {1, solidTop - low, 1}, body, 1.0f); }
			if (far) { continue; }
			put(ridge && !pierced ? P::WallCopingRidge : P::WallCoping, up(bodyMid, solidTop), yaw, Range::Middle, {l - bite, 1, 1}, Concrete[1], wear);
			if (mossy) { put(P::WallPlinth, up(mid, std::max(ga, gb)), yaw, Range::Near, {l, 1, 1}, mix(paint, Concrete[2], 0.5f), wear); }
			if (pierced)
			{
				const int across = std::max(1, static_cast<int>(std::lround((l - 0.2f) / 1.2f)));
				const float w = l / static_cast<float>(across);
				const bool bars = screen == P::WallBars;
				for (int k = 0; k < across; ++k)
				{
					const Vec2 q = a + d * (w * (static_cast<float>(k) + 0.5f));
					if (bars) { put(screen, up(q, solidTop + 0.07f), yaw, Range::Middle, {w / 1.2f, rows * 0.93f, 1}, steel, wear); continue; }
					for (int r = 0; r < static_cast<int>(rows); ++r) { put(screen, up(q, solidTop + 0.06f + 0.6f * static_cast<float>(r)), yaw, Range::Middle, {w / 1.2f, 1, 1}, mix(paint, White, 0.5f), wear); }
				}
				if (!bars) { put(P::WallCoping, up(mid, top + 0.05f), yaw, Range::Middle, {l, 1, 1}, Concrete[1], wear); }
			}
			const float pier = std::max(top, topBefore) + (pierced ? 0.13f : 0.10f);
			pillar(a, yaw, low, pier, i == 0 ? 0.95f : 0.82f, cap, P::Count, body, wear);
			if (i == n - 1) { pillar(b, yaw, low, top + 0.10f, 0.95f, cap, P::Count, body, wear); }
			topBefore = top;
			block(up(mid, (low + top) / 2 + 0.03f), {l / 2, (top - low) / 2 + 0.03f, 0.08f}, yaw);
		}
	}

	void fence(const Run& run, Vec2 a, Vec2 b, Vec2 mid, float yaw, float l, float ga, float gb, float top, float h, float wear, bool last)
	{
		if (far) { return; }
		const Vec2 d = turned(yaw);
		const Color timber = Concrete[2];
		const auto post = [&](Vec2 at, float g)
		{
			if (run.style == Wire) { put(P::FencePost, up(at, g), yaw, Range::Middle, {1, 1, 1}, rgb(0x2f5d43), wear); }
			else { put(P::SheetPost, up(at - Vec2{-d.y, d.x} * 0.05f, g), yaw, Range::Middle, {1, h - 0.06f, 1}, timber, wear); }
		};
		post(a, ga);
		if (last) { post(b, gb); }
		if (run.style == Wire)
		{
			put(P::BarbedPanel, up(mid, (ga + gb) / 2), yaw, Range::Near, {l / 2.4f, 1, 1}, White, wear);
		}
		else if (run.style == HedgeRow)
		{
			out.hedges.push_back({up(a, ga), up(b, gb), run.h});
		}
		else
		{
			const int n = std::max(1, static_cast<int>(std::lround(l / 0.8f)));
			const float w = l / static_cast<float>(n);
			for (int k = 0; k < n; ++k)
			{
				const Vec2 q = a + d * (w * (static_cast<float>(k) + 0.5f));
				Rng r(place(q, 13));
				const float foot = std::min(site.ground(q - d * (w / 2)), site.ground(q + d * (w / 2))) - 0.03f;
				put(P::SheetFence, up(q, foot), yaw, Range::Middle, {w / 0.8f, top - foot - r.range(0, 0.08f), 1}, mix(White, rgb(0xb8a58f), r.unit()), clamp01(wear * 0.7f + r.range(0, 0.4f)));
			}
		}
		block(up(mid, (std::min(ga, gb) + top) / 2 - 0.1f), {l / 2, (top - std::min(ga, gb)) / 2 + 0.1f, run.style == HedgeRow ? 0.25f : 0.05f}, yaw);
	}

	void gate(const Gate& g, const std::vector<Run>& runs)
	{
		if (far) { return; }
		const Vec2 t = turned(g.yaw), road{-t.y, t.x};
		int style = Plaster;
		for (const Run& r : runs) { if (r.seed == g.seed && r.p.size() > 1) { style = r.style; break; } }
		Rng plot(seedOf(static_cast<uint64_t>(g.seed), 11));          // the same draws as in wall(), so that the pillars match
		const Color paint = plot.pick(WallPaint);
		const float wear = plot.range(0.25f, 1.0f);
		plot.next(); plot.next();
		const P cap = plot.chance(0.6f) ? P::PillarCap : P::PillarCapPeak;
		Rng own(place(g.at, 14));
		const float look = own.unit();
		const P onTop = style == Wire || style == Sheet ? P::Count : look < 0.25f ? P::PillarBall : look < 0.45f ? P::PillarLamp : P::Count;

		float high = -1e9f, low = 1e9f;
		for (const float x : {-1.0f, -0.5f, 0.0f, 0.5f, 1.0f})
		{
			const float y = site.ground(g.at + t * (x * g.half));
			high = std::max(high, y);
			low = std::min(low, y);
		}
		const float h = std::max(g.h, 1.45f);
		for (const float s : {-1.0f, 1.0f})
		{
			const Vec2 at = g.at + t * (s * (g.half + PostHalf));
			pillars.erase(std::remove_if(pillars.begin(), pillars.end(), [&](Vec2 p) { return length(p - at) < 0.3f; }), pillars.end());
			pillar(at, g.yaw, low - 0.3f, high + h + 0.12f, 1.06f, cap, onTop, paint, wear);
			block(up(at, (low + high + h) / 2), {0.18f, (high + h - low) / 2 + 0.2f, 0.18f}, g.yaw);
			site.take({at, {0.2f, 0.2f}, g.yaw});
		}
		const Color c = own.pick(GatePaint);
		const float rust = own.range(0.1f, 1.0f);
		const Vec3 pull{1, (h - 0.08f) / GateModelHeight, 1};
		const float y = high + 0.02f;
		if (g.half < 1)
		{
			put(P::GateWicket, up(g.at - t * g.half, y), g.yaw, Range::Middle, pull, c, rust);
			block(up(g.at, y + h / 2), {g.half, h / 2, 0.05f}, g.yaw);
			return;
		}
		const float kind = own.unit();
		const bool open = own.chance(0.14f);
		const bool slides = kind < 0.16f && high - low < 0.25f && !open;
		if (slides)
		{
			const Vec2 at = g.at - road * 0.27f;                   // behind the pillars
			put(P::GateRail, up(at, y - 0.02f), g.yaw, Range::Near, {1, 1, 1}, Concrete[1], wear);
			put(P::GateSliding, up(at, y), g.yaw, Range::Middle, pull, c, rust);
			block(up(at, y + h / 2), {1.87f, h / 2, 0.05f}, g.yaw);
		}
		else
		{
			const P leaf = kind < 0.55f ? P::GateLeafSheet : kind < 0.78f ? P::GateLeafBars : P::GateLeafHalf;
			for (const float s : {-1.0f, 1.0f})
			{
				// The leaf reaches along +x from its hinge. The right one is turned round and shows its back, which is made the same.
				const Vec2 hinge = g.at + t * (s * g.half);
				const float wish = open ? own.range(1.2f, 1.6f) : own.chance(0.3f) ? own.range(0.01f, 0.05f) : 0.0f;
				const auto turnedBy = [&](float a) { return s < 0 ? g.yaw - a : g.yaw + Pi + a; };             // inwards, away from the road
				const float swing = leafHasRoom(hinge, turnedBy(wish)) ? wish : 0.0f;
				const float yaw = turnedBy(swing);
				put(leaf, up(hinge, y), yaw, Range::Middle, pull, c, rust);
				const Vec2 mid = hinge + turned(yaw) * 0.9f;
				block(up(mid, y + h / 2), {0.9f, h / 2, 0.05f}, yaw);
			}
		}
		if (own.chance(0.4f))
		{
			const Vec2 at = g.at + t * (g.half + 0.75f) - road * 0.35f;
			if (site.inside(at) && site.gap(at) > 0.2f) { put(P::WaterMeter, up(at, site.ground(at)), g.yaw, Range::Near, {1, 1, 1}, Concrete[1], wear); }
		}
	}

	// Electricity

	static bool tall(const Pole& p) { return p.h > 8.5f; }
	/** In some districts the twisted black cable has replaced the four bare wires. */
	bool twisted(Vec2 p) const
	{
		const auto cell = [](float v) { return static_cast<uint64_t>(static_cast<int64_t>(std::floor(v / 700)) + 1000); };
		return seedOf(cell(p.x + site.corner.x), cell(p.y + site.corner.y), 21) % 100 < 55;
	}
	static float wireY(const Pole& p) { return p.y + p.h - (tall(p) ? 1.45f : 0.40f); }
	static float phoneY(const Pole& p) { return p.y + p.h - (tall(p) ? 3.0f : 1.75f); }

	void poles()
	{
		for (const Pole& p : poles_)
		{
			Rng r(place(p.at, 22));
			const Color c = r.pick(Concrete);
			const float wear = r.range(0.2f, 0.9f);
			const bool round = tall(p) && r.chance(0.22f);
			put(!tall(p) ? P::PoleLow : round ? P::PoleRound : P::PoleTall, up(p.at, p.y), p.yaw, Range::Far, {1, 1, 1}, c, wear);
			if (far) { continue; }
			site.take({p.at, {0.17f, 0.17f}, p.yaw});
			block(up(p.at, p.y + p.h / 2), {0.13f, p.h / 2, 0.14f}, p.yaw);
			if (tall(p))
			{
				put(P::CrossArm, up(p.at, p.y + p.h - 0.35f), p.yaw, Range::Middle, {1, 1, 1}, White, wear);
				if (!round && r.chance(0.7f)) { put(P::PoleBands, up(p.at, p.y), p.yaw, Range::Middle, {1, 1, 1}, White, wear); }
				if (r.chance(0.10f))
				{
					put(P::Transformer, up(p.at, p.y + 5.3f), p.yaw, Range::Middle, {1, 1, 1}, White, wear);
					put(P::FuseArm, up(p.at, p.y + 8.05f), p.yaw, Range::Middle, {1, 1, 1}, White, wear);
					put(P::SwitchBox, up(p.at, p.y + 1.5f), p.yaw, Range::Near, {1, 1, 1}, White, wear);
				}
			}
			put(twisted(p.at) ? P::AbcClamp : P::LvRack, up(p.at, wireY(p)), p.yaw, Range::Middle, {1, 1, 1}, White, wear);
			if (r.chance(0.22f)) { put(P::PhoneBox, up(p.at, phoneY(p) - 0.75f), p.yaw, Range::Near, {1, 1, 1}, White, wear); }
			if (p.lamp)
			{
				const bool led = r.chance(0.55f);
				const Part arm = out.parts[static_cast<size_t>(put(led ? P::LampLed : P::LampSodium, up(p.at, p.y + p.h - (tall(p) ? 2.45f : 1.25f)), p.yaw, Range::Middle, {1, 1, 1}, White, wear))];
				out.lights.push_back({orbit::place(arm, led ? Vec3{0, 0.30f, 1.32f} : Vec3{0, 0.42f, 1.95f}), led ? StreetLight::Kind::Led : StreetLight::Kind::Sodium});
			}
		}
	}

	/** Lifts a wire that would hang too low by pulling it tighter. False when even a straight wire is too low. */
	bool clear(Curve& c, float least) const
	{
		for (int i = 1; i < 16; ++i)
		{
			const float u = static_cast<float>(i) / 16;
			const Vec3 straight = lerp(c.from, c.to, u);
			const float room = straight.y - site.ground(straight.flat()) - least;
			if (room < 0) { return false; }
			c.sag = std::min(c.sag, room / (4 * u * (1 - u)));
		}
		return true;
	}

	void hang(Vec3 a, Vec3 b, float sag, float radius, Curve::Kind kind, float least)
	{
		Curve c{a, b, sag, radius, kind};
		if (clear(c, least) || clear(c, std::min(least, 2.6f))) { out.curves.push_back(c); }       // a hill between two poles
	}

	void wires()
	{
		const std::span<const float> w = in.chunk.floats("wires");
		std::vector<std::vector<Vec2>> pulls(poles_.size());           // the directions in which the wires of the street pull at each pole
		const auto find = [&](Vec2 at)
		{
			for (size_t i = 0; i < poles_.size(); ++i) { if (length(poles_[i].onMap - at) < 0.1f) { return static_cast<int>(i); } }
			return -1;
		};
		for (size_t i = 0; i + 9 <= w.size(); i += 9)
		{
			const Vec2 a = site.local(w[i], w[i + 2]), b = site.local(w[i + 3], w[i + 5]);
			const float l = length(b - a);
			const int from = find(a), to = find(b);
			if (from < 0 || l < 0.5f || l > 120) { continue; }
			const Pole p = poles_[static_cast<size_t>(from)];
			Rng r(place(a, 23 + i));
			if (w[i + 8] > 0.5f)                                     // to a house
			{
				const Vec2 out_ = normal(b - a) * 0.12f;
				hang(up(p.at + out_, wireY(p) - 0.15f), up(b, w[i + 4]), 0.2f + l * 0.012f, 0.006f, Curve::Kind::Black, 2.2f);
				continue;
			}
			// The line goes on into the next square, so the far pole follows from the wire alone.
			Pole q = p;
			q.at = site.offRoad(b, 0.25f);
			q.y = w[i + 4] - p.h + 0.5f;
			q.yaw = p.yaw + (w[i + 7] - w[i + 6]);
			const auto span = [&](float z, float dy, float yp, float yq, float x, float sag, float radius, Curve::Kind kind, float least)
			{
				const auto end = [&](const Pole& e, float y) { const Vec2 ex = turned(e.yaw); return up(e.at + ex * x + Vec2{-ex.y, ex.x} * z, y + dy); };
				hang(end(p, yp), end(q, yq), sag * l * l * 1e-4f, radius, kind, least);
			};
			if (tall(p)) { for (const float z : {-0.72f, 0.0f, 0.72f}) { span(z, 0, p.y + p.h - 0.04f, q.y + q.h - 0.04f, 0.115f, 3.2f, 0.005f, Curve::Kind::Bare, 5.5f); } }
			if (twisted(p.at)) { span(0.19f, -0.09f, wireY(p), wireY(q), 0, 4.2f, 0.020f, Curve::Kind::Black, 4.2f); }
			else { for (int k = 0; k < 4; ++k) { span(0.226f, -0.22f * static_cast<float>(k), wireY(p), wireY(q), 0, 3.8f + 0.2f * static_cast<float>(k % 2), 0.0045f, Curve::Kind::Bare, 4.0f); } }
			const int phones = 1 + r.below(3);
			for (int k = 0; k < phones; ++k) { span(0.17f, -0.12f * static_cast<float>(k), phoneY(p), phoneY(q), 0, r.range(5.0f, 8.5f), k ? 0.0055f : 0.010f, Curve::Kind::Black, 3.6f); }
			pulls[static_cast<size_t>(from)].push_back(normal(b - a));
			if (to >= 0) { pulls[static_cast<size_t>(to)].push_back(normal(a - b)); }
			strings(p, q, l);
		}
		for (size_t i = 0; i < poles_.size(); ++i)
		{
			const Pole& p = poles_[i];
			// Near the border the next pole of the line can be in the other square, so nothing is known about its end.
			if (pulls[i].empty() || !site.inside(p.at, 45)) { continue; }
			Vec2 sum;
			for (const Vec2 d : pulls[i]) { sum = sum + d; }
			if (length(sum) < 0.5f) { continue; }
			const Vec2 away = normal(sum) * -1;
			const float high = wireY(p) + 0.2f - p.y;
			for (const float turn : {0.0f, 0.35f, -0.35f, 0.7f, -0.7f})
			{
				const Vec2 d = turned(angle(away) + turn);
				const Vec2 foot = p.at + d * (high / 1.732f);
				if (!site.free({foot, {0.25f, 0.25f}, 0}, 0.3f)) { continue; }
				const float y = site.ground(foot);
				const Part anchor = out.parts[static_cast<size_t>(put(P::StayAnchor, up(foot, y), angle(d), Range::Near, {1, 1, 1}, Concrete[1], 0.6f))];
				out.curves.push_back({orbit::place(anchor, {-1.2f, 2.078f, 0}), up(p.at + d * 0.1f, p.y + high), 0, 0.006f, Curve::Kind::Stay});
				site.take({foot, {0.2f, 0.2f}, 0});
				break;
			}
		}
	}

	/** Buddhist flags along the wires near a temple, small bright ones in a busy street. */
	void strings(const Pole& p, const Pole& q, float l)
	{
		const Vec2 mid = (p.at + q.at) * 0.5f;
		Rng r(place(mid, 24));
		const bool temple = site.closest(mid, 80, Site::Temple) != nullptr;
		if (!(temple ? r.chance(0.7f) : tall(p) && r.chance(0.12f) && site.count(mid, 60, true) >= 6)) { return; }
		const int n = std::max(1, static_cast<int>(std::lround(l / 5)));
		const Vec2 d = normal(q.at - p.at);
		for (int i = 0; i < n; ++i)
		{
			const float u = (static_cast<float>(i) + 0.5f) / static_cast<float>(n);
			const Vec2 at = p.at + (q.at - p.at) * u;
			const float y = lerp(p.y, q.y, u) + 4.75f;
			if (y - site.ground(at) > 3.4f) { put(temple ? P::FlagString : P::FlagBunting, up(at, y), angle(d), Range::Middle, {l / static_cast<float>(n) / 5, 1, 1}, White, r.range(0, 0.7f)); }
		}
	}

	// Roads

	void paint()
	{
		const std::span<const float> v = in.chunk.floats("line_v");
		const std::span<const int32_t> t = in.chunk.ints("line_i");
		const int count = static_cast<int>(v.size() / 5);
		for (const int32_t i : t) { if (i < 0 || i >= count) { return; } }
		const auto at = [&](int i) { const size_t k = static_cast<size_t>(i) * 5; return Vec3{v[k] - site.corner.x, v[k + 1], v[k + 2] - site.corner.y}; };
		std::vector<Vec2> bars;
		out.paint.resize(static_cast<size_t>(count));
		int last = -1;
		for (size_t i = 0; i + 3 <= t.size();)
		{
			// One line is a chain of triangles whose points follow each other. Its width tells a zebra crossing from a thin line.
			size_t end = i;
			int low = t[i], high = t[i];
			while (end + 3 <= t.size() && (end == i || std::min({t[end], t[end + 1], t[end + 2]}) <= high))
			{
				for (size_t k = 0; k < 3; ++k) { low = std::min(low, t[end + k]); high = std::max(high, t[end + k]); }
				end += 3;
			}
			float width = 0;
			for (int k = low; k < high; ++k) { if (v[static_cast<size_t>(k) * 5 + 4] == v[static_cast<size_t>(k) * 5 + 9]) { width = length((at(k + 1) - at(k)).flat()); break; } }
			const auto kind = width > 0.3f ? PaintVertex::Kind::Zebra : PaintVertex::Kind::Line;
			const float wear = Rng(place(at(low).flat(), 31)).range(0.25f, 1.0f);
			Vec2 sum;
			for (int k = std::max(low, last + 1); k <= high; ++k)
			{
				Vec3 p = at(k);
				const float g = site.ground(p.flat()) + 0.012f;
				if (p.y - g < 0.6f) { p.y = g; }                       // the rest is on the expressway, above the land
				out.paint[static_cast<size_t>(k)] = {p, v[static_cast<size_t>(k) * 5 + 3], v[static_cast<size_t>(k) * 5 + 4], wear, kind};
				sum = sum + p.flat();
			}
			if (kind == PaintVertex::Kind::Zebra && high > last) { bars.push_back(sum * (1.0f / static_cast<float>(high - std::max(low, last + 1) + 1))); }
			last = std::max(last, high);
			i = end;
		}
		out.paintIndex.assign(t.begin(), t.end());
		while (!bars.empty())                                          // bars that lie close together are one crossing
		{
			std::vector<Vec2> group{bars.back()}, rest;
			bars.pop_back();
			for (size_t k = 0; k < group.size(); ++k)
			{
				rest.clear();
				for (const Vec2 b : bars) { (length(b - group[k]) < 1.6f ? group : rest).push_back(b); }
				bars = rest;
			}
			Vec2 sum;
			for (const Vec2 b : group) { sum = sum + b; }
			crossings.push_back(sum * (1.0f / static_cast<float>(group.size())));
		}
	}

	const Site::Way* wayAt(Vec2 p, float reach, float* s = nullptr) const
	{
		const Site::Way* best = nullptr;
		for (const Site::Way& w : site.ways)
		{
			for (size_t k = 1; k < w.p.size(); ++k)
			{
				const Vec2 d = w.p[k] - w.p[k - 1];
				const float t = clamp01(dot(p - w.p[k - 1], d) / std::max(dot(d, d), 1e-9f));
				const float far_ = length(p - (w.p[k - 1] + d * t));
				if (far_ < reach) { reach = far_; best = &w; if (s) { *s = w.s[k - 1] + length(d) * t; } }
			}
		}
		return best;
	}

	void trafficLights()
	{
		const std::span<const float> l = in.chunk.floats("lights");
		for (size_t i = 0; i + 7 <= l.size(); i += 7)
		{
			const Vec2 line = site.local(l[i], l[i + 2]), travel = turned(l[i + 3]), side = left(travel);
			const float half = l[i + 4] / 2, ahead = l[i + 6];
			const int turn = static_cast<int>(l[i + 5]);
			const Site::Way* way = wayAt(line, 6);
			stopLine(line, travel, side, half, way && way->oneway);

			Vec2 foot = line + side * (half + 0.7f);
			for (int k = 0; k < 60 && (site.gap(foot) < 0.35f || site.onHouse({foot, {0.15f, 0.15f}, 0})); ++k)       // another road comes in here: go back along this one
			{
				foot = line - travel * (0.75f * static_cast<float>(k / 3 + 1)) + side * (half + 0.45f + 0.35f * static_cast<float>(k % 3));
			}
			foot = site.offRoad(foot, 0.35f);
			const float yaw = facing(travel * -1), y = site.ground(foot);
			const Vec2 right = side * -1;
			put(P::TrafficPost, up(foot, y), yaw, Range::Far);
			block(up(foot, y + 3), {0.1f, 3, 0.1f}, yaw);
			site.take({foot, {0.25f, 0.25f}, yaw});
			const float reach = std::min(length(foot - (line + side * half)) + half - 0.2f, 5.5f);
			put(P::TrafficArm, up(foot, y + 5.5f), yaw, Range::Far, {reach, 1, 1});
			const Vec2 front = travel * -1;
			for (const Vec3 h : {Vec3{0, 3.0f, 0.24f}, Vec3{reach - 0.3f, 5.45f, 0.17f}})
			{
				const Vec2 at = foot + right * h.x + front * h.z;
				put(P::TrafficHead, up(at, y + h.y), yaw, Range::Middle);
				const Color colours[3] = {rgb(0xff2010), rgb(0xffa000), rgb(0x10ff80)};
				for (int k = 0; k < 3; ++k)
				{
					const float drop = 0.33f - 0.33f * static_cast<float>(k);
					const int part = put(P::TrafficLens, up(at + front * 0.09f, y + h.y + drop), yaw, Range::Far, {1, 1, 1}, colours[k], 0, static_cast<float>(k));
					out.signals.push_back({part, static_cast<Signal::Lens>(k), turn, ahead});
				}
			}
			const Vec2 box = foot + right * (reach - 0.90f) + front * 0.17f;
			const int part = put(P::TrafficCountdown, up(box, y + 5.45f), yaw, Range::Middle, {1, 1, 1}, White, 0, 3);
			out.signals.push_back({part, Signal::Lens::Countdown, turn, ahead});
		}
	}

	void stopLine(Vec2 line, Vec2 travel, Vec2 side, float half, bool oneway)
	{
		const float from = oneway ? -half + 0.3f : 0.12f, to = half - 0.3f;
		const int n = 4, first = static_cast<int>(out.paint.size());
		for (int k = 0; k <= n; ++k)
		{
			const float o = lerp(from, to, static_cast<float>(k) / static_cast<float>(n));
			for (const float back : {0.0f, 0.35f})
			{
				const Vec2 p = line + side * o - travel * back;
				out.paint.push_back({up(p, site.ground(p) + 0.012f), back > 0 ? 1.0f : 0.0f, o - from, 0.6f, PaintVertex::Kind::StopLine});
			}
			if (k)
			{
				const int a = first + k * 2 - 2;
				for (const int i : {a, a + 1, a + 2, a + 1, a + 3, a + 2}) { out.paintIndex.push_back(i); }
			}
		}
	}

	/** Puts something that stands on the ground where there is room for it. */
	bool stand(P id, Vec2 at, Vec2 look, Range range, Color c = White, float fromRoad = 0.12f, float wear = 0.5f)
	{
		const Size s = sizeOf(id);
		const Flat f{at, {s.x, s.z}, facing(look)};
		if (!site.free(f, fromRoad)) { return false; }
		float low = 1e9f, high = -1e9f;
		for (const float x : {-1.0f, 1.0f})
		{
			for (const float z : {-1.0f, 1.0f})
			{
				const Vec2 ax = turned(f.yaw), p = at + ax * (x * s.x) + Vec2{-ax.y, ax.x} * (z * s.z);
				low = std::min(low, floor(p));
				high = std::max(high, floor(p));
			}
		}
		if (high - low > 0.35f) { return false; }                      // too steep to stand
		const float y = lerp(low, high, 0.35f);
		put(id, up(at, y), f.yaw, range, {1, 1, 1}, c, wear);
		block(up(at, y + s.high / 2), {s.x * 0.92f, s.high / 2, s.z * 0.92f}, f.yaw);
		site.take(f);
		return true;
	}

	/** The land, or the pavement that lies on it. */
	float floor(Vec2 p) const
	{
		for (const Flat& f : pavement) { if (meet({p, {0.01f, 0.01f}, 0}, f)) { return site.ground(p) + PavementTop; } }
		return site.ground(p);
	}

	void busStops()
	{
		const std::span<const float> r = in.chunk.floats("stops");
		for (size_t i = 0; i + 4 <= r.size(); i += 4)
		{
			const Vec2 at = site.local(r[i], r[i + 2]), road = turned(r[i + 3]);
			const Vec2 travel{road.y, -road.x};                          // of those who stop here: the shelter is on their left
			const float yaw = facing(road);
			const Flat f{at, {2.15f, 1.0f}, yaw};
			stops_.push_back(at);
			float y = -1e9f;
			for (const float x : {-2.0f, 0.0f, 2.0f}) { y = std::max(y, site.ground(at + travel * x + road * 0.9f)); }
			if (site.free(f, 0.3f, 0))
			{
				put(P::BusShelter, up(at, y), yaw, Range::Far, {1, 1, 1}, WallPaint[place(at, 41) % std::size(WallPaint)], 0.6f);
				block(up(at - road * 0.82f, y + 1.2f), {1.95f, 1.2f, 0.08f}, yaw);
				block(up(at - road * 0.5f, y + 0.3f), {1.75f, 0.3f, 0.2f}, yaw);
				block(up(at, y - 0.1f), {2.1f, 0.24f, 0.97f}, yaw);
				site.take(f);
			}
			for (const float x : {2.6f, -2.6f, 3.6f, -3.6f, 5.0f})
			{
				const Vec2 q = at + travel * x + road * 1.25f;
				if (!site.free({q, {0.1f, 0.1f}, 0}, 0.3f, 0)) { continue; }
				put(P::BusStopSign, up(q, site.ground(q)), facing(travel * -1), Range::Middle);
				block(up(q, site.ground(q) + 1.3f), {0.04f, 1.3f, 0.04f}, 0);
				site.take({q, {0.15f, 0.15f}, 0});
				break;
			}
		}
	}

	/** Railings where a road crosses water, guard rails where the land falls away beside it. */
	void water()
	{
		for (const Site::Way& w : site.ways)
		{
			if (w.rank < 1) { continue; }
			for (const float side : {-1.0f, 1.0f})
			{
				const int n = static_cast<int>(w.total() / 2);
				std::vector<int> what(static_cast<size_t>(n), 0);        // 1 water at both sides, 2 a drop
				for (int k = 0; k < n; ++k)
				{
					const Site::OnWay o = site.on(w, 2.0f * static_cast<float>(k) + 1);
					if (!site.inside(o.at)) { continue; }
					const Vec2 out_ = Vec2{-o.along.y, o.along.x} * side;
					const auto wet = [&](float s) { return site.wet(o.at + out_ * (s * (w.half + 2.5f))) || site.wet(o.at + out_ * (s * (w.half + 4.5f))); };
					const float here = site.ground(o.at), there = site.ground(o.at + out_ * (w.half + 4.0f));
					if (wet(1) && wet(-1)) { what[static_cast<size_t>(k)] = 1; }
					else if (w.rank >= 3 && ((wet(1) && here - there > 0.7f) || here - there > 1.7f)) { what[static_cast<size_t>(k)] = 2; }
				}
				for (int k = 0; k < n;)
				{
					int end = k;
					while (end < n && what[static_cast<size_t>(end)] == what[static_cast<size_t>(k)]) { ++end; }
					const int kind = what[static_cast<size_t>(k)], count = end - k;
					if (kind == 1)
					{
						const P part = count > 3 ? P::BridgeRailing : P::CulvertParapet;
						for (int i = k; i < end; ++i) { rail(part, w, 2.0f * static_cast<float>(i) + 1, side, 2.0f, 0.32f); }
					}
					else if (kind == 2 && count >= 4)
					{
						for (int i = k; i + 1 < end; i += 2) { rail(P::GuardRail, w, 2.0f * static_cast<float>(i) + 2, side, 4.0f, 0.45f); }
					}
					k = end;
				}
			}
		}
	}

	/** A part that lies along a road, `off` metres from its edge, on the slope of the land. side: 1 to the right of the points of the road. */
	Part along(P id, const Site::Way& w, float s, float side, float l, float off, Range range, Color c, float wear)
	{
		const Site::OnWay a = site.on(w, s - l / 2), b = site.on(w, s + l / 2);
		const Vec2 pa = a.at + Vec2{-a.along.y, a.along.x} * (side * (w.half + off)), pb = b.at + Vec2{-b.along.y, b.along.x} * (side * (w.half + off));
		const Vec2 d = normal(pb - pa);
		const float ga = site.ground(pa), gb = site.ground(pb);
		Part p;
		p.set = PartSet::Street;
		p.range = range;
		p.id = static_cast<uint16_t>(id);
		p.at = up((pa + pb) * 0.5f, (ga + gb) / 2);
		// +x looks at the road, so +z runs with the points of the road on its right side and against them on its left.
		p.yaw = angle(Vec2{d.y, -d.x} * side);
		p.pitch = -std::atan((gb - ga) * side / l);
		p.colour = c;
		p.wear = wear;
		p.seed = Rng(place(p.at.flat(), 1)).unit();
		return p;
	}

	void rail(P id, const Site::Way& w, float s, float side, float l, float off)
	{
		const Part p = along(id, w, s, side, l, off, Range::Middle, Concrete[1], 0.6f);
		const Flat f{p.at.flat(), {0.14f, l / 2 - 0.05f}, p.yaw};
		if (!site.inside(p.at.flat()) || site.gap(p.at.flat()) < off - 0.12f || site.onHouse(f)) { return; }
		for (const Gate& g : gates_) { if (length(g.at - p.at.flat()) < 3.5f) { return; } }
		if (!site.free({f.at, {0.1f, l / 2 - 0.3f}, f.yaw}, 0.05f, 0) && !site.wet(f.at)) { return; }
		out.parts.push_back(p);
		if (!far) { out.solids.push_back({p.at + Vec3{0, 0.4f, 0}, {0.12f, 0.55f, l / 2}, p.yaw, p.pitch}); }
		site.take(f);
	}

	// Signs

	static bool aboutJunction(P face) { return face >= P::SignCrossroads && face <= P::SignSideRoadRight; }

	bool sign(P face, Vec2 roadEdge, Vec2 travel, Vec2 outwards)
	{
		// Junctions close to each other: a driver gets one warning for all of them, not a row of signs.
		for (const Stood& o : signs_)
		{
			const bool same = o.face == face || (aboutJunction(o.face) && aboutJunction(face));
			if (same && length(o.at - roadEdge) < 60 && dot(o.travel, travel) > 0.5f) { return false; }
		}
		for (const float off : {0.42f, 0.55f, 1.2f, 1.6f})
		{
			const Vec2 at = roadEdge + outwards * off;
			if (!site.free({at, {0.08f, 0.08f}, 0}, 0.3f, 1.0f)) { continue; }
			const float yaw = facing(travel * -1), y = floor(at), wear = Rng(place(at, 51)).range(0, 0.8f);
			put(P::SignPost, up(at, y), yaw, Range::Middle, {1, 1, 1}, White, wear);
			put(face, up(at + travel * -0.04f, y + 2.25f), yaw, Range::Middle, {1, 1, 1}, White, wear);
			block(up(at, y + 1.3f), {0.04f, 1.3f, 0.04f}, yaw);
			site.take({at, {0.3f, 0.3f}, yaw});
			signs_.push_back({face, roadEdge, travel});
			return true;
		}
		return false;
	}

	/** A sign on the left of those who travel along a road: at s metres from its first point, `back` when they go against its points. */
	bool signAt(P face, const Site::Way& w, float s, bool back)
	{
		if (s < 0 || s > w.total() || (back && w.oneway)) { return false; }
		const Site::OnWay o = site.on(w, s);
		const Vec2 travel = back ? o.along * -1 : o.along;
		return site.inside(o.at) && sign(face, o.at + left(travel) * w.half, travel, left(travel));
	}

	/** The same, `before` metres before a place on a road, for both directions. The signs may be on the roads that lead to this one. */
	void announce(P face, Vec2 to, float before)
	{
		float s = 0;
		const Site::Way* w = wayAt(to, 8, &s);
		if (!w) { return; }
		for (const bool back : {false, true}) { if (!back || !w->oneway) { upstream(face, w->edge, s, back, before); } }
	}

	void upstream(P face, int edge, float s, bool back, float before)
	{
		const std::span<const StreetRoads::Edge> edges = in.roads.edges();
		for (int step = 0; step < 12; ++step)
		{
			const StreetRoads::Edge& e = edges[static_cast<size_t>(edge)];
			const float behind = back ? e.length - s : s;
			if (behind >= before)
			{
				for (const Site::Way& w : site.ways) { if (w.edge == edge) { signAt(face, w, back ? s + before : s - before, back); } }
				return;
			}
			before -= behind;
			// Go on along the straightest road of the same kind.
			const std::span<const Vec3> p = in.roads.points(e);
			const Vec2 here = normal(back ? (p[p.size() - 2] - p[p.size() - 1]).flat() : (p[1] - p[0]).flat());
			const int node = back ? e.b : e.a;
			float best = 0.7f;
			std::optional<StreetRoads::Leg> next;
			for (const StreetRoads::Leg leg : in.roads.legs(node))
			{
				const StreetRoads::Edge& o = edges[static_cast<size_t>(leg.edge)];
				if (leg.edge == edge || o.elevated || o.rank < e.rank || (o.oneway && !leg.back)) { continue; }
				const std::span<const Vec3> q = in.roads.points(o);
				const Vec2 d = normal(leg.back ? (q[q.size() - 2] - q[q.size() - 1]).flat() : (q[1] - q[0]).flat());
				if (dot(d, here) < -best) { best = -dot(d, here); next = leg; }
			}
			if (!next) { return; }
			edge = next->edge;
			back = !next->back;                                          // this leg leads away from the junction; the drivers come along it
			s = back ? 0 : edges[static_cast<size_t>(edge)].length;
		}
	}

	void signs()
	{
		const std::span<const StreetRoads::Edge> edges = in.roads.edges();
		for (const Vec2 c : crossings)
		{
			announce(P::SignCrossingAhead, c, 50);
			float s = 0;
			if (const Site::Way* w = wayAt(c, 8, &s)) { signAt(P::SignCrossing, *w, s - 2.4f, false); signAt(P::SignCrossing, *w, s + 2.4f, true); }
		}
		int lastSchool = -1;
		for (const Site::House& h : site.houses)
		{
			if (h.kind != Site::School || h.row == lastSchool) { continue; }
			lastSchool = h.row;
			float s = 0;
			const Site::Way* w = wayAt(h.box.at, 60, &s);
			if (!w || w->rank < 1) { continue; }
			const Vec2 at = site.on(*w, s).at;
			announce(P::SignChildren, at, 45);
			if (w->rank <= 3) { hump(*w, s - 18); }
		}
		for (const Site::Way& w : site.ways)
		{
			const StreetRoads::Edge& e = edges[static_cast<size_t>(w.edge)];
			Rng r(seedOf(static_cast<uint64_t>(w.edge), 52));
			if (w.rank >= 3) { bends(w); }
			if (w.rank >= 1 && w.rank <= 2 && w.total() > 130 && r.chance(0.16f)) { hump(w, w.total() * r.range(0.35f, 0.65f)); }
			for (const bool end : {false, true})                         // the junction at either end
			{
				const int node = end ? e.b : e.a;
				const std::span<const StreetRoads::Leg> legs = in.roads.legs(node);
				int main = 0, big = 0;
				for (const StreetRoads::Leg l : legs)
				{
					const StreetRoads::Edge& o = edges[static_cast<size_t>(l.edge)];
					main = std::max(main, o.elevated ? 0 : o.rank);
					big += !o.elevated && o.rank >= 3;
				}
				const bool lights = !in.chunk.floats("lights").empty();
				const bool to = end || !w.oneway;                          // somebody drives towards this end
				if (to && legs.size() >= 3 && w.rank >= 2 && w.rank <= 3 && main >= 4 && w.rank < main && !lights)
				{
					signAt(main >= 5 ? P::SignStop : P::SignGiveWay, w, end ? w.total() - 7.5f : 7.5f, !end);
				}
				if (w.oneway && end && w.rank >= 4 && legs.size() >= 3)    // seen by those who would turn in against the traffic
				{
					const Site::OnWay o = site.on(w, w.total() - 6);
					if (site.inside(o.at)) { sign(P::SignNoEntry, o.at + left(o.along * -1) * w.half, o.along * -1, left(o.along * -1)); }
				}
				if (to && w.rank >= 4 && big >= 3 && legs.size() >= 3) { junction(w, end, legs); }
			}
			if (w.rank >= 4 && r.chance(0.10f) && w.total() > 30) { signAt(P::SignSpeed, w, w.total() * 0.5f, r.chance(0.5f)); }
			if (w.rank >= 4 && w.total() > 24 && r.chance(0.35f) && site.count(site.on(w, w.total() / 2).at, 50, true) >= 6) { signAt(P::SignNoParking, w, w.total() * 0.4f, r.chance(0.5f)); }
			if (w.rank >= 4 && w.total() > 40 && r.chance(0.12f)) { kmStone(w, w.total() * 0.6f, r.chance(0.5f) ? 1.0f : -1.0f); }
		}
		const std::span<const float> l = in.chunk.floats("lights");
		for (size_t i = 0; i + 7 <= l.size(); i += 7)
		{
			const Vec2 at = site.local(l[i], l[i + 2]), travel = turned(l[i + 3]);
			float s = 0;
			const Site::Way* w = wayAt(at, 4, &s);
			if (w && w->rank >= 4) { upstream(P::SignLights, w->edge, s, dot(site.on(*w, s).along, travel) < 0, 60); }
		}
	}

	void kmStone(const Site::Way& w, float s, float side)
	{
		const Site::OnWay o = site.on(w, s);
		const Vec2 out_ = Vec2{-o.along.y, o.along.x} * side;
		for (const float off : {0.4f, 1.0f, 1.8f}) { if (stand(P::KmStone, o.at + out_ * (w.half + off), out_ * -1, Range::Near, White, 0.15f)) { return; } }
	}

	void junction(const Site::Way& w, bool end, std::span<const StreetRoads::Leg> legs)
	{
		const std::span<const StreetRoads::Edge> edges = in.roads.edges();
		const std::vector<Vec2>& p = w.p;
		const Vec2 travel = normal(end ? p.back() - p[p.size() - 2] : p[0] - p[1]);
		bool on = false, toLeft = false, toRight = false;
		for (const StreetRoads::Leg l : legs)
		{
			const StreetRoads::Edge& o = edges[static_cast<size_t>(l.edge)];
			if (l.edge == w.edge || o.elevated || o.rank < 3) { continue; }
			const std::span<const Vec3> q = in.roads.points(o);
			const Vec2 d = normal(l.back ? (q[q.size() - 2] - q[q.size() - 1]).flat() : (q[1] - q[0]).flat());
			if (dot(d, travel) > 0.7f) { on = true; }
			else if (dot(d, left(travel)) > 0) { toLeft = true; }
			else { toRight = true; }
		}
		const P face = on && toLeft && toRight ? P::SignCrossroads : on && toLeft ? P::SignSideRoadLeft : on && toRight ? P::SignSideRoadRight : P::SignTJunction;
		upstream(face, w.edge, end ? w.total() : 0, !end, 55);
	}

	void bends(const Site::Way& w)
	{
		float next = 0;
		for (float s = 6; s + 26 < w.total(); s += 4)
		{
			const Vec2 a = site.on(w, s).along, b = site.on(w, s + 22).along;
			const float turn = std::atan2(cross(a, b), dot(a, b));        // positive to the right, because y points south
			if (std::abs(turn) < 0.75f || s < next) { continue; }
			upstream(turn > 0 ? P::SignBendRight : P::SignBendLeft, w.edge, s, false, 35);
			if (!w.oneway) { upstream(turn > 0 ? P::SignBendLeft : P::SignBendRight, w.edge, s + 22, true, 35); }
			next = s + 70;
		}
	}

	void hump(const Site::Way& w, float s)
	{
		if (s < 8 || s > w.total() - 8) { return; }
		const Site::OnWay o = site.on(w, s);
		if (!site.inside(o.at, 1)) { return; }
		for (const Gate& g : gates_) { if (length(g.at - o.at) < w.half + 3) { return; } }
		const Vec2 across{-o.along.y, o.along.x};
		const int n = std::max(2, static_cast<int>(std::lround(w.half * 2)));
		const float wide = (w.half * 2 - 0.3f) / static_cast<float>(n);
		const float pitch = -std::atan((site.ground(o.at + o.along) - site.ground(o.at - o.along)) / 2);
		for (int k = 0; k < n; ++k)
		{
			// The part's x runs across the road, against `across`, so that its z runs with the points of the road.
			const Vec2 at = o.at + across * (-w.half + 0.15f + wide * (static_cast<float>(k) + 0.5f));
			put(P::SpeedHump, up(at, site.ground(at)), facing(o.along), Range::Middle, {wide, 1, 1}, White, 0.6f, 0, pitch);
		}
		signAt(P::SignHump, w, s - 22, false);
		signAt(P::SignHump, w, s + 22, true);
	}

	// Kerbs, drains and pavements

	bool nearJunction(const Site::Way& w, float s) const
	{
		const StreetRoads::Edge& e = in.roads.edges()[static_cast<size_t>(w.edge)];
		for (const bool end : {false, true})
		{
			if ((end ? w.total() - s : s) > 13) { continue; }
			for (const StreetRoads::Leg l : in.roads.legs(end ? e.b : e.a))
			{
				if (l.edge != w.edge && in.roads.edges()[static_cast<size_t>(l.edge)].rank >= 2 && in.roads.legs(end ? e.b : e.a).size() >= 3) { return true; }
			}
		}
		return false;
	}

	void roadside()
	{
		for (const Site::Way& w : site.ways)
		{
			if (w.rank < 3) { continue; }
			for (const float side : {-1.0f, 1.0f})
			{
				Rng road(seedOf(static_cast<uint64_t>(w.edge), side > 0 ? 61 : 62));
				const bool drained = road.chance(0.8f), open = road.chance(0.4f);
				const int n = static_cast<int>(w.total() / Module);
				for (int k = 0; k < n; ++k)
				{
					const float s = (static_cast<float>(k) + 0.5f) * Module + (w.total() - static_cast<float>(n) * Module) / 2;
					module(w, s, side, drained, open);
				}
			}
			if (w.rank >= 3) { manholes(w); }
		}
	}

	/** Whether a strip beside a road, from `off` over `wide` metres outwards, is clear of other roads and houses. */
	bool strip(const Site::Way& w, float s, float side, float off, float wide) const
	{
		for (const float ds : {-1.5f, -0.75f, 0.0f, 0.75f, 1.5f})
		{
			const Site::OnWay o = site.on(w, s + ds);
			const Vec2 out_ = Vec2{-o.along.y, o.along.x} * side;
			if (site.gap(o.at + out_ * (w.half + off + wide)) < off + wide - 0.12f || site.gap(o.at + out_ * (w.half + off)) < off - 0.05f) { return false; }
		}
		const Site::OnWay o = site.on(w, s);
		return !site.onHouse({o.at + Vec2{-o.along.y, o.along.x} * (side * (w.half + off + wide / 2)), {Module / 2, wide / 2}, angle(o.along)});
	}

	void module(const Site::Way& w, float s, float side, bool drained, bool open)
	{
		const Site::OnWay o = site.on(w, s);
		const Vec2 out_ = Vec2{-o.along.y, o.along.x} * side, edge = o.at + out_ * w.half;
		if (!site.inside(edge) || site.wet(edge + out_ * 0.4f)) { return; }
		const bool town = site.paved(edge + out_ * 1.2f) && site.count(edge, 70, true) >= 3;
		if (!town && (!drained || site.count(edge, 38, false) < 3)) { return; }
		Rng r(place(edge, 63));
		const auto lay = [&](P id, float off, Range range, Color c, float wear)
		{
			const Part p = along(id, w, s, side, Module, off, range, c, wear);
			for (const float z : {-1.5f, 0.0f, 1.5f}) { if (site.gap(orbit::place(p, {0, 0, z}).flat()) < -0.06f) { return; } }
			out.parts.push_back(p);
		};
		const Color c = Concrete[r.below(3)];

		if (!town)
		{
			if (!strip(w, s, side, 0.03f, DrainWidth)) { return; }
			bool entrance = false;
			for (const Gate& g : gates_) { entrance |= length(g.at - edge) < 3.6f; }
			const float roll = r.unit();
			const P id = entrance ? P::DrainSlabs : open ? (roll < 0.85f ? P::DrainOpen : P::DrainSlabsBroken)
				: roll < 0.72f ? P::DrainSlabs : roll < 0.86f ? P::DrainSlabsGap : P::DrainSlabsBroken;
			lay(id, 0.03f, Range::Middle, c, r.range(0.4f, 1.0f));
			return;
		}
		if (!strip(w, s, side, 0.02f, KerbWidth)) { return; }
		bool dropped = false, painted = nearJunction(w, s);
		for (const Gate& g : gates_) { dropped |= length(g.at - edge) < 3.2f; }
		for (const Vec2 q : crossings) { painted |= length(q - edge) < 14; dropped |= length(q - edge) < w.half + 2.0f; }
		for (const Vec2 q : stops_) { painted |= length(q - edge) < 9; }
		lay(dropped ? P::KerbDropped : painted ? P::KerbPainted : P::Kerb, 0.02f, Range::Middle, c, r.range(0.3f, 1.0f));
		const float inner = 0.02f + KerbWidth;
		if (!strip(w, s, side, inner, DrainWidth)) { return; }
		const float roll = r.unit();
		lay(roll < 0.82f || dropped ? P::DrainSlabs : roll < 0.90f ? P::DrainSlabsGap : P::DrainSlabsBroken, inner, Range::Middle, c, r.range(0.3f, 0.9f));
		const auto covered = [&](float off, float wide) { pavement.push_back({edge + out_ * (off + wide / 2), {Module / 2 + 0.02f, wide / 2}, angle(o.along)}); };
		covered(0.02f, KerbWidth + DrainWidth);
		const float outer = inner + DrainWidth;
		if (!strip(w, s, side, outer, PaverWidth) || walled(edge + out_ * (outer + PaverWidth / 2), angle(o.along))) { return; }
		lay(r.chance(0.72f) ? P::Pavers : P::PaversWorn, outer, Range::Middle, r.chance(0.35f) ? rgb(0xc98a76) : rgb(0xd8d4ca), r.range(0.3f, 1.0f));
		covered(outer, PaverWidth);
		if (r.chance(0.05f)) { stand(P::PhoneCabinet, edge + out_ * (outer + 0.9f), out_ * -1, Range::Middle); }
	}

	bool walled(Vec2 at, float yaw) const
	{
		const Flat f{at, {Module / 2, PaverWidth / 2}, yaw};
		for (const Solid& s : out.solids) { if (s.half.z < 0.1f && meet(f, {s.at.flat(), {s.half.x, s.half.z}, s.yaw})) { return true; } }
		return false;
	}

	void manholes(const Site::Way& w)
	{
		for (float s = 20; s < w.total() - 5; s += 45)
		{
			const Site::OnWay o = site.on(w, s);
			Rng r(place(o.at, 64));
			if (!site.inside(o.at) || !r.chance(0.6f) || site.count(o.at, 60, false) < 5) { continue; }
			const Vec2 at = o.at + Vec2{-o.along.y, o.along.x} * r.range(-w.half * 0.6f, w.half * 0.6f);
			const float pitch = -std::atan((site.ground(at + o.along) - site.ground(at - o.along)) / 2);
			put(P::ManholeCover, up(at, site.ground(at) + 0.004f), facing(o.along), Range::Near, {1, 1, 1}, Concrete[2], 0.7f, 0, pitch);
		}
	}

	// Things people put beside the road

	void shrines()
	{
		const std::span<const StreetRoads::Edge> edges = in.roads.edges();
		for (const Site::Way& w : site.ways)
		{
			const StreetRoads::Edge& e = edges[static_cast<size_t>(w.edge)];
			for (const bool end : {false, true})
			{
				const int node = end ? e.b : e.a;
				const std::span<const StreetRoads::Leg> legs = in.roads.legs(node);
				if (w.rank < 3 || legs.size() < 3 || legs[0].edge > w.edge) { continue; }
				Rng r(seedOf(static_cast<uint64_t>(node), 71));
				if (!r.chance(w.rank >= 4 ? 0.10f : 0.07f)) { continue; }
				const Vec2 middle = end ? w.p.back() : w.p.front();
				const float start = r.range(0, 2 * Pi);
				bool done = false;
				for (int k = 0; k < 48 && !done; ++k)
				{
					const Vec2 d = turned(start + static_cast<float>(k % 16) * Pi / 8);
					const Vec2 at = middle + d * (6.5f + 2.5f * static_cast<float>(k / 16));
					bool already = false;
					for (const Part& p : out.parts) { already |= p.id == static_cast<uint16_t>(P::Shrine) && length(p.at.flat() - at) < 60; }
					if (already) { break; }
					if (!stand(P::Shrine, at, d * -1, Range::Far, White, 0.5f)) { continue; }
					done = true;
					out.lights.push_back({out.parts.back().at + Vec3{0, 2.05f, 0}, StreetLight::Kind::Shrine});
				}
			}
		}
	}

	/** Whether the land beside a one-way road here is only the strip to the carriageway for the other way: nobody sells or posts anything there. */
	bool median(const Site::Way& w, Vec2 edge, Vec2 out_) const
	{
		if (!w.oneway) { return false; }
		for (float off = 1.5f; off <= 9; off += 0.75f) { if (site.gap(edge + out_ * off) < 0) { return true; } }
		return false;
	}

	void busyPlaces()
	{
		bool postBox = false;
		int stands = 0;
		for (const Site::Way& w : site.ways)
		{
			for (const float side : {-1.0f, 1.0f})
			{
				for (float s = 5; s < w.total() - 4; s += w.rank >= 3 ? 7.0f : 26.0f)
				{
					const Site::OnWay o = site.on(w, s);
					if (!site.inside(o.at, 1)) { continue; }
					const Vec2 out_ = Vec2{-o.along.y, o.along.x} * side, look = out_ * -1, edge = o.at + out_ * w.half;
					Rng r(place(edge, 72));
					if (w.rank < 3)                                          // a lane: rubbish at a corner now and then
					{
						if (r.chance(0.04f) && site.count(o.at, 45, false) >= 4)
						{
							const P what = r.chance(0.5f) ? P::RubbishHeap : P::RubbishBags;
							for (const float off : {1.0f, 1.5f, 2.2f}) { if (stand(what, edge + out_ * off, look, Range::Middle)) { break; } }
						}
						continue;
					}
					const int shops = site.count(edge, 45, true);
					if (shops < 3 || median(w, edge, out_)) { continue; }
					const float busy = std::min(static_cast<float>(shops) / 14, 1.0f);
					if (!r.chance(0.20f + 0.45f * busy)) { continue; }
					struct Choice { P id; float weight; };
					static constexpr Choice choices[] = {{P::LotteryBooth, 14}, {P::FruitStall, 11}, {P::CoconutStall, 8}, {P::CoconutPile, 7}, {P::KottuCart, 4}, {P::Umbrella, 5}, {P::ThreeWheelBoard, 7},
						{P::Dustbin, 13}, {P::RubbishBags, 7}, {P::Chair, 9}, {P::Crates, 10}, {P::LpgCage, 6}, {P::Bench, 5}, {P::PostBox, 4}};
					float total = 0;
					for (const Choice& c : choices) { total += c.weight; }
					float roll = r.range(0, total);
					P id = P::Crates;
					for (const Choice& c : choices) { roll -= c.weight; if (roll < 0) { id = c.id; break; } }
					if (id == P::PostBox && postBox) { id = P::Dustbin; }
					if (id == P::ThreeWheelBoard && ++stands > 2) { id = P::Bench; }
					const Color c = id == P::Dustbin ? r.pick(BinPaint) : id == P::LpgCage ? r.pick(GatePaint) : id == P::Umbrella ? r.pick(ClothPaint)
						: id == P::Bench ? White : r.pick(StallPaint);                     // the bench is bare concrete
					const float deep = sizeOf(id).z;
					bool done = false;
					for (const float off : {0.35f, 0.8f, 1.3f, 2.0f}) { if (stand(id, edge + out_ * (off + deep), look, Range::Middle, c, 0.25f)) { done = true; break; } }
					if (!done) { continue; }
					postBox |= id == P::PostBox;
					if (id == P::Chair || id == P::CoconutStall) { stand(P::Chair, edge + out_ * (0.8f + deep) + o.along * (id == P::Chair ? 0.75f : 1.75f), look, Range::Near, White, 0.25f); }
					if (id == P::Dustbin && r.chance(0.6f)) { stand(id, out.parts.back().at.flat() + o.along * 0.72f, look, Range::Middle, r.pick(BinPaint), 0.25f); }
				}
			}
		}
		banners();
	}

	/** Cloth banners from a pole to a stick beside it, above people's heads. */
	void banners()
	{
		for (const Pole& p : poles_)
		{
			Rng r(place(p.at, 73));
			if (!tall(p) || !r.chance(0.22f) || site.count(p.at, 60, true) < 5) { continue; }
			const Vec2 d = turned(p.yaw) * (r.chance(0.5f) ? 1.0f : -1.0f);
			const Vec2 stick = p.at + d * 5.2f, middle = p.at + d * 2.6f;
			if (!site.free({stick, {0.08f, 0.08f}, p.yaw}, 0.3f) || site.onHouse({middle, {2.6f, 0.15f}, p.yaw})) { continue; }
			bool crossed = false;
			for (const float x : {1.0f, 2.0f, 3.0f, 4.0f}) { crossed |= site.gap(p.at + d * x) < 0.2f; }
			const float foot = site.ground(stick), y = std::max(p.y, foot) + 3.05f;
			if (crossed || std::abs(foot - p.y) > 0.5f) { continue; }
			put(P::SheetPost, up(stick, foot), p.yaw, Range::Middle, {1, y + 0.6f - foot, 1}, Concrete[2]);
			put(P::Banner, up(middle, y), p.yaw, Range::Middle, {1, 1, 1}, r.pick(ClothPaint), r.range(0.1f, 0.9f));
			block(up(stick, foot + 1.7f), {0.05f, 1.7f, 0.05f}, p.yaw);
			site.take({stick, {0.1f, 0.1f}, p.yaw});
		}
	}

	/** Heaps of sand and stone, bricks and cement beside a house that is being changed. */
	void buildingSites()
	{
		int last = -1;
		for (const Site::House& h : site.houses)
		{
			if (h.row == last || (h.kind != Site::House_ && h.kind != Site::Shop)) { continue; }
			last = h.row;
			Rng r(place(h.box.at, 74));
			if (!r.chance(0.03f)) { continue; }
			const float start = r.range(0, 2 * Pi);
			int k = 0;
			for (const P id : {P::SandPile, P::MetalPile, P::BrickPile, P::CementBags})
			{
				if (r.chance(0.25f)) { continue; }
				for (int tries = 0; tries < 14; ++tries, ++k)
				{
					const Vec2 d = turned(start + static_cast<float>(k) * 0.45f);
					const Vec2 at = h.box.at + d * (length(h.box.half) + 1.2f + 0.4f * static_cast<float>(tries % 4));
					if (stand(id, at, d, Range::Middle, White, 0.15f)) { break; }
				}
			}
		}
	}

	// Landmarks

	void landmarks()
	{
		enum Mark { Tower, StupaMark, BoTreeMark, Canopy };             // as in pipeline/landmarks.py
		const std::span<const float> m = in.chunk.floats("marks");
		for (size_t i = 0; i + 6 <= m.size(); i += 6)
		{
			const Vec2 at = site.local(m[i + 1], m[i + 3]);
			const float y = m[i + 2], yaw = m[i + 4], size = m[i + 5];
			const Vec2 x = turned(yaw), z{-x.y, x.x};
			const auto cover = [&](float half) { site.take({at, {half, half}, yaw}); };
			switch (static_cast<int>(m[i]))
			{
			case Tower:
				put(P::ClockTower, up(at, y), yaw, Range::Far, {1, 1, 1}, White, 0.5f);
				block(up(at, y - 0.3f), {2.98f, 0.6f, 2.98f}, yaw);
				block(up(at, y + 11.9f), {2.45f, 11.9f, 2.45f}, yaw);
				for (int k = 0; k < 4; ++k)
				{
					const float turn = yaw + static_cast<float>(k) * Pi / 2;
					const Vec2 out_{-std::sin(turn), std::cos(turn)};
					block(up(at + out_ * 2.88f, y + 0.7f), {2.98f, 0.5f, 0.05f}, turn);
					const Vec3 dial = up(at + out_ * 2.09f, y + 16.0f);
					out.dials.push_back({dial, turn});
				}
				cover(3.4f);
				break;
			case StupaMark:
				put(P::Stupa, up(at, y), yaw, Range::Far, {size, size, size}, White, 0.3f);
				block(up(at, y + size * 0.09f), {size * 0.72f, size * 0.10f, size * 0.72f}, yaw);
				block(up(at, y + size * 0.55f), {size * 0.50f, size * 0.55f, size * 0.50f}, yaw);
				cover(size);
				break;
			case BoTreeMark:
			{
				const float h = size * 0.78f;
				put(P::BoTerrace, up(at, y), yaw, Range::Far, {h, 1, h}, White, 0.5f);
				block(up(at, y + 0.1f), {h, 1.05f, h}, yaw);
				if (far) { break; }
				out.boTrees.push_back({up(at, y + 1.1f), size});
				const int n = std::max(1, static_cast<int>(std::lround(h * 2 / 1.2f)));
				const float w = (h * 2 - 0.02f) / static_cast<float>(n);
				for (int k = 0; k < 4; ++k)
				{
					const float turn = yaw + static_cast<float>(k) * Pi / 2;
					const Vec2 along_ = turned(turn), out_{-along_.y, along_.x};
					for (int j = 0; j < n; ++j) { put(P::BoRailing, up(at + out_ * (h - 0.06f) + along_ * (-h + w * (static_cast<float>(j) + 0.5f)), y + 1.15f), turn, Range::Middle, {w / 1.2f, 1, 1}); }
					block(up(at + out_ * (h - 0.06f), y + 1.6f), {h, 0.45f, 0.04f}, turn);
				}
				cover(h + 0.1f);
				stand(P::OilLampStand, at + z * (h + 1.3f), z, Range::Middle);
				break;
			}
			case Canopy:
			{
				const float k = size / 7.5f;
				put(P::FuelCanopy, up(at, y), yaw, Range::Far, {k, 1, k}, White, 0.2f);
				for (const float s : {-1.0f, 1.0f})
				{
					const Vec2 island = at + x * (s * 3.3f * k);
					put(P::FuelIsland, up(island, site.ground(island)), yaw, Range::Middle, {1, 1, std::min(k, 1.0f)}, Concrete[1]);
					block(up(island, y + 0.6f), {0.62f, 0.95f, 3 * std::min(k, 1.0f)}, yaw);
					for (const float t : {-1.0f, 1.0f})
					{
						block(up(island + z * (t * 2.42f * k), y + 2.4f), {0.18f * k, 2.4f, 0.18f * k}, yaw);
						if (!far) { out.lights.push_back({up(island + z * (t * 1.2f * k), y + 4.65f), StreetLight::Kind::Canopy}); }
					}
				}
				site.take({at, {6 * k, 3.9f * k}, yaw});
				break;
			}
			default: break;
			}
		}
	}
};
}

StreetPlaced buildStreet(const StreetInput& in) { return Street(in, false).build(); }
StreetPlaced buildStreetFar(const StreetInput& in) { return Street(in, true).build(); }
}
