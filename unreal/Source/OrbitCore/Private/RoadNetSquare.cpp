#include "RoadNetMaker.h"

#include <algorithm>

namespace orbit
{
namespace
{
constexpr int Pixels = 512;                                   // of `ctrl`: half a metre each
size_t at_(int i) { return static_cast<size_t>(i); }

/** What stands beside the roads of one square. */
class Beside
{
public:
	Beside(Vec2 corner_, const Arrays& chunk) : corner(corner_), ctrl(chunk.bytes("ctrl"))
	{
		if (ctrl.size() != at_(Pixels * Pixels * 3)) { ctrl = {}; }
		cells.resize(at_(Cells * Cells));
		const std::span<const float> w = chunk.floats("walls"), b = chunk.floats("bld"), r = chunk.floats("rects");
		for (size_t i = 0; i + 9 <= w.size(); i += 9)
		{
			const Vec2 p{w[i], w[i + 2]}, q{w[i + 3], w[i + 5]};
			boxes.push_back({(p + q) * 0.5f, normal(q - p), {length(q - p) / 2, 0.1f}});
		}
		for (size_t i = 0; i + 19 <= b.size(); i += 19)
		{
			const Vec2 u = turned(b[i + 3]);
			const size_t first = static_cast<size_t>(std::max(b[i + 10], 0.0f)), many = static_cast<size_t>(std::max(b[i + 11], 0.0f));
			for (size_t k = first; k < first + many && k * 4 + 4 <= r.size(); ++k) { boxes.push_back({{r[k * 4], r[k * 4 + 1]}, u, {r[k * 4 + 2], r[k * 4 + 3]}}); }
		}
		for (size_t i = 0; i < boxes.size(); ++i)
		{
			const Box& o = boxes[i];
			const float ex = std::abs(o.u.x) * o.half.x + std::abs(o.u.y) * o.half.y + 0.5f, ez = std::abs(o.u.y) * o.half.x + std::abs(o.u.x) * o.half.y + 0.5f;
			for (int z = cell(o.at.y - corner.y - ez); z <= cell(o.at.y - corner.y + ez); ++z)
			{
				for (int x = cell(o.at.x - corner.x - ex); x <= cell(o.at.x - corner.x + ex); ++x) { cells[at_(z * Cells + x)].push_back(static_cast<int>(i)); }
			}
		}
	}
	bool inside(Vec2 p) const { return p.x >= corner.x && p.y >= corner.y && p.x < corner.x + ChunkSize && p.y < corner.y + ChunkSize; }
	/** Whether a person of 0.25 m to each side would touch a wall or a house. */
	bool taken(Vec2 p) const
	{
		for (const int i : cells[at_(cell(p.y - corner.y) * Cells + cell(p.x - corner.x))])
		{
			const Box& o = boxes[at_(i)];
			const Vec2 d = p - o.at;
			if (std::abs(dot(d, o.u)) < o.half.x + 0.25f && std::abs(cross(o.u, d)) < o.half.y + 0.25f) { return true; }
		}
		return false;
	}
	bool paved(Vec2 p) const { const uint8_t* c = pixel(p); return c && c[2] > 128; }
	/** The surface of a road, or -1 beside one. */
	int surface(Vec2 p) const { const uint8_t* c = pixel(p); return c && c[0] > 140 ? c[1] / 100 : -1; }

private:
	struct Box { Vec2 at, u, half; };
	static constexpr int Cells = 32;
	static int cell(float v) { return std::clamp(static_cast<int>(v / (ChunkSize / Cells)), 0, Cells - 1); }
	const uint8_t* pixel(Vec2 p) const
	{
		if (ctrl.empty()) { return nullptr; }
		const int x = std::clamp(static_cast<int>((p.x - corner.x) * 2), 0, Pixels - 1), z = std::clamp(static_cast<int>((p.y - corner.y) * 2), 0, Pixels - 1);
		return &ctrl[at_((z * Pixels + x) * 3)];
	}

	Vec2 corner;
	std::span<const uint8_t> ctrl;
	std::vector<Box> boxes;
	std::vector<std::vector<int>> cells;
};
}

void RoadNet::readSquare(int cx, int cz, const Arrays& chunk)
{
	if (edges_.empty()) { return; }
	const Vec2 corner{static_cast<float>(cx) * ChunkSize, static_cast<float>(cz) * ChunkSize};
	const Beside site(corner, chunk);
	std::vector<int> near;
	edgesNear(corner + Vec2{ChunkSize / 2, ChunkSize / 2}, ChunkSize * 0.75f, near);
	for (const int i : near)
	{
		Edge& e = edges_[at_(i)];
		if (e.elevated) { continue; }
		std::array<int, 3> seen{};
		for (int k = 0; k < e.count; ++k)
		{
			const Vec3* c = &centre[at_(e.first)];
			const Vec2 p = c[k].flat();
			if (!site.inside(p)) { continue; }
			const int surface = site.surface(p);
			if (surface >= 0 && surface < 3) { ++seen[at_(surface)]; }
			const Vec2 l = leftOf(normal((c[std::min(k + 1, e.count - 1)] - c[std::max(k - 1, 0)]).flat()));
			for (int side = 0; side < 2; ++side)
			{
				Side& s = sides[at_(e.first + k)][at_(side)];
				if (!s.state) { continue; }
				const auto out = [&](float off) { return p + l * ((e.width / 2 + off) * (side ? -1.0f : 1.0f)); };
				float room = 0;
				while (room < 2.1f && site.inside(out(room + 0.15f)) && !site.taken(out(room + 0.15f))) { room += 0.15f; }
				if (!site.inside(out(room + 0.15f))) { continue; }
				const bool pavement = e.rank >= 3 && room > 1.6f && site.paved(out(1.2f));                   // see Street.cpp: a kerb, a covered drain and 1.2 m of blocks
				const float off = pavement ? 1.30f : std::min(e.rank >= 3 ? 0.70f : 0.40f, room);
				s = {static_cast<uint8_t>(off * 20 + 0.5f), static_cast<uint8_t>(pavement ? 2 : 1)};
			}
		}
		const int most = static_cast<int>(std::max_element(seen.begin(), seen.end()) - seen.begin());
		if (seen[at_(most)] * 2 > e.count || (seen[at_(most)] && e.surface == RoadSurface::Asphalt))
		{
			const auto pace = [](RoadSurface s) { return s == RoadSurface::Gravel ? 0.65f : s == RoadSurface::Concrete ? 0.9f : 1.0f; };
			const float change = pace(static_cast<RoadSurface>(most)) / pace(e.surface);
			e.surface = static_cast<RoadSurface>(most);
			for (const int w : {i * 2, i * 2 + 1}) { ways_[at_(w)].limit *= change; }
		}
	}

	// Bus stops from the map: x, y, z and the direction in which it looks at the road.
	const std::span<const float> st = chunk.floats("stops");
	for (size_t i = 0; i + 4 <= st.size(); i += 4)
	{
		const Vec2 out = turned(st[i + 3]), drive = leftOf(out);     // whoever drives on the left has the road on the right of the stop
		int way = 0;
		float s = 0, off = 0;
		if (!nearestWay(Vec2{st[i], st[i + 2]} + out * 4.0f, angleOf(drive), way, s, off)) { continue; }
		s = std::clamp(s, std::min(8.0f, pieces[at_(way)].length / 2), std::max(pieces[at_(way)].length - 8, pieces[at_(way)].length / 2));
		const Stop here{way, s, {st[i], st[i + 1], st[i + 2]}, st[i + 3], true};
		const Vec2 along = spot(way, s).along;
		Stop* old = nullptr;
		for (Stop& o : stops_) { if (length((o.at - here.at).flat()) < (o.mapped ? 1.0f : 150.0f) && dot(spot(o.way, o.s).along, along) > 0.3f) { old = &o; } }
		if (old) { *old = here; } else { stops_.push_back(here); }
	}
	if (!st.empty()) { sortStops(); }

	// Zebra crossings are painted strips more than 0.3 m wide; strips that lie close together are one crossing.
	const std::span<const float> v = chunk.floats("line_v");
	std::vector<Vec2> bars;
	const size_t many = v.size() / 5;
	for (size_t i = 0; i + 1 < many; ++i)
	{
		const Vec2 p{v[i * 5], v[i * 5 + 2]}, q{v[i * 5 + 5], v[i * 5 + 7]};
		if (v[i * 5 + 4] == v[i * 5 + 9] && length(q - p) > 0.3f && length(q - p) < 0.8f) { bars.push_back((p + q) * 0.5f); }
	}
	bool added = false;
	while (!bars.empty())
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
		const Near n = nearest(sum * (1 / static_cast<float>(group.size())), 6, false, 3);
		if (n.edge < 0) { continue; }
		bool known = false;
		for (const Crossing& c : crossings_) { known |= c.zebra && length((c.at - n.at).flat()) < 3; }
		if (!known) { crossings_.push_back({n.edge, n.s, n.at, n.along, true}); added = true; }
	}
	if (added) { sortCrossings(); }
}
}
