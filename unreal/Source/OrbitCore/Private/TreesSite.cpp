#include "TreesSite.h"

namespace orbit::trees
{
namespace
{
uint32_t scramble(int32_t x, int32_t z, uint32_t salt)
{
	uint32_t h = static_cast<uint32_t>(x) * 0x8DA6B343u ^ static_cast<uint32_t>(z) * 0xD8163841u ^ salt * 0xCB1AB31Fu;
	h = (h ^ (h >> 15)) * 0x2C1B3C6Du;
	h = (h ^ (h >> 12)) * 0x297A2D39u;
	return h ^ (h >> 15);
}

float thousandth(int32_t x, int32_t z, uint32_t salt) { return static_cast<float>(scramble(x, z, salt) % 1000) * 0.001f; }

constexpr float Area = 512;                                   // paddies in one square of this size lie the same way; it holds whole chunks
constexpr int DeckCells = 64;
constexpr float Far = 1e9f;
}

float noise(Vec2 world, float metres, uint32_t salt)
{
	const float x = world.x / metres, z = world.y / metres;
	const float x0 = std::floor(x), z0 = std::floor(z);
	const int32_t i = static_cast<int32_t>(x0), j = static_cast<int32_t>(z0);
	const auto at = [&](int32_t a, int32_t b) { return static_cast<float>(scramble(i + a, j + b, salt) >> 8) * (1.0f / 16777216.0f); };
	const float u = smooth(0, 1, x - x0), v = smooth(0, 1, z - z0);
	return lerp(lerp(at(0, 0), at(1, 0), u), lerp(at(0, 1), at(1, 1), u), v);
}

float Box::gap(Vec2 p) const
{
	const Vec2 x = turned(yaw), d = p - at;
	const Vec2 q{std::abs(dot(d, x)) - half.x, std::abs(cross(x, d)) - half.y};
	return q.x > 0 && q.y > 0 ? length(q) : std::max(q.x, q.y);
}

void Cells::add(int number, Vec2 low, Vec2 high)
{
	if (high.x < -margin_ || high.y < -margin_ || low.x > ChunkSize + margin_ || low.y > ChunkSize + margin_) { return; }
	const int x0 = cell(low.x - margin_), x1 = cell(high.x + margin_), z0 = cell(low.y - margin_), z1 = cell(high.y + margin_);
	for (int z = z0; z <= z1; ++z) { for (int x = x0; x <= x1; ++x) { all[static_cast<size_t>(z * across + x)].push_back(number); } }
}

std::span<const int> Cells::near(Vec2 p) const { return all[static_cast<size_t>(cell(p.y) * across + cell(p.x))]; }

/** Shaders/Plots.ush has the same rule for the ground, so fields far away fit the rice near by: change both. */
Plot plotAt(Vec2 world)
{
	const int32_t ax = static_cast<int32_t>(std::floor(world.x / Area)), az = static_cast<int32_t>(std::floor(world.y / Area));
	Plot plot;
	plot.yaw = thousandth(ax, az, 71) * Pi / 2 - Pi / 4;
	const Vec2 x = turned(plot.yaw);
	const Vec2 p{dot(world, x), cross(x, world)};
	const float row = std::floor(p.y / (Plot::Wide + Plot::Bund));
	const float shift = thousandth(static_cast<int32_t>(row), az, 72) * Plot::Long;                                        // bunds do not run through
	const float column = std::floor((p.x + shift) / (Plot::Long + Plot::Bund));
	plot.inside = {p.x + shift - column * (Plot::Long + Plot::Bund), p.y - row * (Plot::Wide + Plot::Bund)};
	const int32_t i = static_cast<int32_t>(column), j = static_cast<int32_t>(row);
	plot.seed = static_cast<uint64_t>(scramble(i, j, 73)) << 32 | scramble(ax, az, 74);

	// Neighbours plant in the same weeks. Whole stretches have not been worked for years.
	const float season = noise(world - x * (plot.inside.x - 12) - Vec2{-x.y, x.x} * (plot.inside.y - 8), 340, 75) + (thousandth(i, j, 76) - 0.5f) * 0.14f;
	plot.stage = season < 0.30f ? Plot::Stage::Young : season < 0.62f ? Plot::Stage::Green : season < 0.76f ? Plot::Stage::Ripe : Plot::Stage::Marsh;
	if (thousandth(i, j, 77) < 0.06f) { plot.stage = Plot::Stage::Fallow; }
	return plot;
}

Site::Site(const Arrays& chunk, int cx, int cz)
	: corner{static_cast<float>(cx) * ChunkSize, static_cast<float>(cz) * ChunkSize}, land{chunk.floats("height")}
	, ctrl(chunk.bytes("ctrl")), soil(chunk.bytes("soil")), level(chunk.floats("water"))
{
	if (ctrl.size() != 512 * 512 * 3) { ctrl = {}; }
	if (soil.size() != 64 * 64 * 3) { soil = {}; }
	if (level.size() != static_cast<size_t>(HeightField::Side * HeightField::Side)) { level = {}; }

	const auto way = [&](const Box& b)
	{
		const float r = length(b.half);
		wayCells.add(static_cast<int>(porches.size() + gates.size()), b.at - Vec2{r, r}, b.at + Vec2{r, r});
	};
	const std::span<const float> b = chunk.floats("bld"), q = chunk.floats("rects");
	for (size_t i = 0; i + Building::Columns <= b.size(); i += Building::Columns)
	{
		const Building home = Building::read(b.subspan(i, Building::Columns));
		for (int k = home.firstRect; k < home.firstRect + home.rectCount; ++k)
		{
			if (k < 0 || static_cast<size_t>(k) * 4 + 4 > q.size()) { break; }
			const float* e = &q[static_cast<size_t>(k) * 4];
			Home h{{{e[0] - corner.x, e[1] - corner.y}, {e[2], e[3]}, home.angle}, home.at.y - home.slope, home.at.y + 1.2f + 3.1f * static_cast<float>(home.floors), static_cast<int>(home.kind), static_cast<int>(i / Building::Columns),
				home.front, home.floors, home.gap, home.seed};
			const float r = length(h.box.half);
			homeCells.add(static_cast<int>(homes.size()), h.box.at - Vec2{r, r}, h.box.at + Vec2{r, r});
			homes.push_back(h);
			for (int side = 0; side < 4; ++side)
			{
				const bool first = side == h.front;
				if (!first && !(home.fronts >> side & 1)) { continue; }
				const float deep = h.kind == House ? std::clamp(h.gap - 1.2f, 1.5f, 3.6f) : h.kind == Shed ? 1.6f : std::clamp(h.gap, 1.5f, 4.0f);
				const Vec2 x = turned(h.box.yaw), z{-x.y, x.x};
				const Vec2 n = side == 0 ? z * -1 : side == 1 ? x : side == 2 ? z : x * -1;
				const bool alongX = side % 2 == 0;
				const Box front{h.box.at + n * ((alongX ? h.box.half.y : h.box.half.x) + deep / 2), alongX ? Vec2{h.box.half.x, deep / 2} : Vec2{deep / 2, h.box.half.y}, h.box.yaw};
				way(front);
				porches.push_back(front);
			}
		}
	}
	const std::span<const float> g = chunk.floats("gates");
	for (size_t i = 0; i + 7 <= g.size(); i += 7)
	{
		// The street part may move a gate by up to 2.4 m along its wall, away from a pole; most stay.
		const Vec2 at = Vec2{g[i], g[i + 2]} - corner, t = turned(g[i + 3]), n{-t.y, t.x};
		const Vec2 in = road(at + n * 1.5f) > road(at - n * 1.5f) ? n : n * -1;
		const Box drive{at + in * 1.8f, {g[i + 4] / 2 + 0.35f, 4.3f}, g[i + 3]};
		way(drive);
		gates.push_back(drive);
	}
	const std::span<const float> w = chunk.floats("walls");
	for (size_t i = 0; i + 9 <= w.size(); i += 9)
	{
		const Wall one{Vec2{w[i], w[i + 2]} - corner, Vec2{w[i + 3], w[i + 5]} - corner, static_cast<int>(w[i + 6]), w[i + 7], static_cast<int>(w[i + 8])};
		if (one.style <= 0) { continue; }
		wallCells.add(static_cast<int>(walls.size()), {std::min(one.a.x, one.b.x), std::min(one.a.y, one.b.y)}, {std::max(one.a.x, one.b.x), std::max(one.a.y, one.b.y)});
		walls.push_back(one);
	}
	const std::span<const float> p = chunk.floats("poles");
	for (size_t i = 0; i + 7 <= p.size(); i += 7) { poles.push_back(Vec2{p[i], p[i + 2]} - corner); }
	const std::span<const float> m = chunk.floats("marks");
	for (size_t i = 0; i + 6 <= m.size(); i += 6) { marks.push_back({static_cast<int>(m[i]), Vec2{m[i + 1], m[i + 3]} - corner, m[i + 2], m[i + 4], m[i + 5]}); }

	const std::span<const float> v = chunk.floats("deck_v");
	const std::span<const int32_t> t = chunk.ints("deck_i");
	if (v.empty()) { return; }
	decks.assign(DeckCells * DeckCells, Far);
	for (size_t i = 0; i + 3 <= t.size(); i += 3)
	{
		Vec3 low{Far, Far, Far}, high{-Far, 0, -Far};
		for (size_t k = 0; k < 3; ++k)
		{
			const size_t at = static_cast<size_t>(t[i + k]) * 5;
			if (t[i + k] < 0 || at + 3 > v.size()) { continue; }
			low = {std::min(low.x, v[at] - corner.x), std::min(low.y, v[at + 1]), std::min(low.z, v[at + 2] - corner.y)};
			high = {std::max(high.x, v[at] - corner.x), 0, std::max(high.z, v[at + 2] - corner.y)};
		}
		const auto cell = [](float a) { return static_cast<int>(std::floor(a / 4)); };
		for (int z = std::max(cell(low.z), 0); z <= std::min(cell(high.z), DeckCells - 1); ++z)
		{
			for (int x = std::max(cell(low.x), 0); x <= std::min(cell(high.x), DeckCells - 1); ++x) { float& d = decks[static_cast<size_t>(z * DeckCells + x)]; d = std::min(d, low.y); }
		}
	}
}

Rng Site::seed(Vec2 p, uint64_t what) const
{
	const auto whole = [](float v) { return static_cast<int32_t>(std::lround(v * 10)); };
	const Vec2 w = world(p);
	return Rng(static_cast<uint64_t>(scramble(whole(w.x), whole(w.y), 1)) << 32 ^ scramble(whole(w.x), whole(w.y), 2) ^ what * 0x9E3779B97F4A7C15ull);
}

Vec2 Site::slope(Vec2 p) const { return Vec2{ground(p + Vec2{0.5f, 0}) - ground(p - Vec2{0.5f, 0}), ground(p + Vec2{0, 0.5f}) - ground(p - Vec2{0, 0.5f})}; }

float Site::distance(Vec2 p, int channel) const
{
	if (ctrl.empty()) { return -4; }
	const float fx = std::clamp(p.x * 2 - 0.5f, 0.0f, 510.999f), fz = std::clamp(p.y * 2 - 0.5f, 0.0f, 510.999f);
	const int x = static_cast<int>(fx), z = static_cast<int>(fz);
	const float u = fx - static_cast<float>(x), v = fz - static_cast<float>(z);
	const auto at = [&](int a, int b) { return static_cast<float>(ctrl[static_cast<size_t>((b * 512 + a) * 3 + channel)]); };
	return (lerp(lerp(at(x, z), at(x + 1, z), u), lerp(at(x, z + 1), at(x + 1, z + 1), u), v) - 128) / 31.75f;
}

float Site::soilAt(Vec2 p, int channel) const
{
	if (soil.empty()) { return 0; }
	const float fx = std::clamp(p.x / 4 - 0.5f, 0.0f, 62.999f), fz = std::clamp(p.y / 4 - 0.5f, 0.0f, 62.999f);
	const int x = static_cast<int>(fx), z = static_cast<int>(fz);
	const float u = fx - static_cast<float>(x), v = fz - static_cast<float>(z);
	const auto at = [&](int a, int b) { return static_cast<float>(soil[static_cast<size_t>((b * 64 + a) * 3 + channel)]); };
	return lerp(lerp(at(x, z), at(x + 1, z), u), lerp(at(x, z + 1), at(x + 1, z + 1), u), v) / 255;
}

bool Site::overRoad(Vec2 p, float radius) const
{
	const float edge = road(p);
	if (edge >= radius) { return false; }
	if (edge < 3.9f) { return true; }                         // the picture knows no more than 4 m
	for (const float r : {radius, radius * 0.72f})
	{
		for (int k = 0; k < 16; ++k) { const Vec2 q = p + turned(static_cast<float>(k) * Pi / 8) * r; if (inside(q, 0) && road(q) < 0) { return true; } }
	}
	return false;
}

bool Site::paddyNear(Vec2 p, float reach) const
{
	for (int k = 0; k < 8; ++k) { if (paddy(p + turned(static_cast<float>(k) * Pi / 4) * reach) > 0.5f) { return true; } }
	return paddy(p) > 0.5f;
}

float Site::depth(Vec2 p) const
{
	if (level.empty()) { return -100; }
	const int x = std::clamp(static_cast<int>(p.x / HeightField::Step), 0, HeightField::Side - 2), z = std::clamp(static_cast<int>(p.y / HeightField::Step), 0, HeightField::Side - 2);
	const auto at = [&](int a, int b) { return level[static_cast<size_t>(b * HeightField::Side + a)]; };
	const float high = std::max({at(x, z), at(x + 1, z), at(x, z + 1), at(x + 1, z + 1)});
	return high < -900 ? -100 : high - ground(p);
}

bool Site::waterNear(Vec2 p, float reach) const
{
	if (level.empty()) { return false; }
	for (int k = 0; k < 8; ++k) { const Vec2 q = p + turned(static_cast<float>(k) * Pi / 4) * reach; if (inside(q, 0) && depth(q) > 0) { return true; } }
	return false;
}

float Site::house(Vec2 p, const Home** which) const
{
	float best = 12;
	for (const int i : homeCells.near(p))
	{
		const Home& h = homes[static_cast<size_t>(i)];
		const float d = h.box.gap(p);
		if (d < best) { best = d; if (which) { *which = &h; } }
	}
	return best;
}

const Site::Home* Site::nearest(Vec2 p, float reach, int kind) const
{
	const Home* best = nullptr;
	for (const Home& h : homes)
	{
		if (h.kind != kind) { continue; }
		const float d = h.box.gap(p);
		if (d < reach) { reach = d; best = &h; }
	}
	return best;
}

float Site::wall(Vec2 p, Vec2* on) const
{
	float best = 3;
	for (const int i : wallCells.near(p))
	{
		const Wall& w = walls[static_cast<size_t>(i)];
		const Vec2 d = w.b - w.a;
		const Vec2 q = w.a + d * clamp01(dot(p - w.a, d) / std::max(dot(d, d), 1e-6f));
		const float l = length(p - q);
		if (l < best) { best = l; if (on) { *on = q; } }
	}
	return best;
}

bool Site::inTheWay(Vec2 p, float radius) const
{
	// wayCells counts porches and gates in the order they were found: all porches come first.
	for (const int i : wayCells.near(p))
	{
		const size_t k = static_cast<size_t>(i);
		const Box& b = k < porches.size() ? porches[k] : gates[k - porches.size()];
		if (b.gap(p) < radius) { return true; }
	}
	return false;
}

float Site::deck(Vec2 p, float radius) const
{
	if (decks.empty()) { return Far; }
	const auto cell = [](float a) { return std::clamp(static_cast<int>(std::floor(a / 4)), 0, DeckCells - 1); };
	float low = Far;
	for (int z = cell(p.y - radius); z <= cell(p.y + radius); ++z) { for (int x = cell(p.x - radius); x <= cell(p.x + radius); ++x) { low = std::min(low, decks[static_cast<size_t>(z * DeckCells + x)]); } }
	return low;
}

bool Taken::free(Vec2 p, float radius, float gap) const
{
	for (const int i : cells.near(p)) { const Round& r = all[static_cast<size_t>(i)]; if (length(r.at - p) < r.radius + radius + gap) { return false; } }
	return true;
}

void Taken::add(Vec2 p, float radius)
{
	cells.add(static_cast<int>(all.size()), p, p);
	all.push_back({p, radius});
}
}
