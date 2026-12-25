#include "StreetSite.h"

namespace orbit
{
namespace
{
float toPiece(Vec2 p, Vec2 a, Vec2 b)
{
	const Vec2 d = b - a;
	const float t = clamp01(dot(p - a, d) / std::max(dot(d, d), 1e-9f));
	return length(p - (a + d * t));
}
}

bool meet(const Flat& a, const Flat& b)
{
	const Vec2 d = b.at - a.at;
	if (length(d) > length(a.half) + length(b.half)) { return false; }
	const Vec2 ax = turned(a.yaw), bx = turned(b.yaw);
	const Vec2 axes[4] = {ax, {-ax.y, ax.x}, bx, {-bx.y, bx.x}};
	for (const Vec2 n : axes)
	{
		const float ra = std::abs(dot(n, axes[0])) * a.half.x + std::abs(dot(n, axes[1])) * a.half.y;
		const float rb = std::abs(dot(n, axes[2])) * b.half.x + std::abs(dot(n, axes[3])) * b.half.y;
		if (std::abs(dot(d, n)) > ra + rb) { return false; }
	}
	return true;
}

uint64_t seedOf(uint64_t a, uint64_t b, uint64_t c)
{
	Rng r(a * 0x9E3779B97F4A7C15ull ^ (b + 0x632BE59BD9B4E019ull) * 0xD6E8FEB86659FD93ull ^ (c + 0x1D8E4E27C47D124Full) * 0xA0761D6478BD642Full);
	const uint64_t high = r.next();
	return high << 32 | r.next();
}

StreetSite::StreetSite(const StreetInput& in)
	: corner{static_cast<float>(in.cx) * ChunkSize, static_cast<float>(in.cz) * ChunkSize}, land{in.chunk.floats("height")}
	, ctrl(in.ctrl.size() == 512 * 512 * 3 ? in.ctrl : std::span<const uint8_t>{}), level(in.chunk.floats("water")), grid(Cells * Cells)
{
	for (const int i : in.roads.near(in.cx, in.cz))
	{
		const StreetRoads::Edge& e = in.roads.edges()[static_cast<size_t>(i)];
		Way w{i, {}, {}, e.width / 2, e.rank, e.oneway};
		for (const Vec3& p : in.roads.points(e))
		{
			const Vec2 q = local(p.x, p.z);
			w.s.push_back(w.p.empty() ? 0 : w.s.back() + length(q - w.p.back()));
			w.p.push_back(q);
		}
		for (size_t k = 1; k < w.p.size(); ++k)
		{
			const Piece piece{w.p[k - 1], w.p[k], w.half};
			if (e.elevated) { bridges.push_back(piece); continue; }
			const float reach = w.half + Seen;
			const auto cell = [](float v) { return std::clamp(static_cast<int>((v + Around) / CellSize), 0, Cells - 1); };
			const int x0 = cell(std::min(piece.a.x, piece.b.x) - reach), x1 = cell(std::max(piece.a.x, piece.b.x) + reach);
			const int y0 = cell(std::min(piece.a.y, piece.b.y) - reach), y1 = cell(std::max(piece.a.y, piece.b.y) + reach);
			for (int y = y0; y <= y1; ++y) { for (int x = x0; x <= x1; ++x) { grid[static_cast<size_t>(y * Cells + x)].push_back(static_cast<int>(pieces.size())); } }
			pieces.push_back(piece);
		}
		if (!e.elevated) { ways.push_back(std::move(w)); }
	}
	const std::span<const float> b = in.chunk.floats("bld"), r = in.chunk.floats("rects");
	for (size_t i = 0; i + 19 <= b.size(); i += 19)
	{
		const size_t first = static_cast<size_t>(b[i + 10]), n = static_cast<size_t>(b[i + 11]);
		for (size_t k = first; k < first + n && k * 4 + 4 <= r.size(); ++k)
		{
			houses.push_back({{local(r[k * 4], r[k * 4 + 1]), {r[k * 4 + 2], r[k * 4 + 3]}, b[i + 3]}, static_cast<int>(b[i + 4]), static_cast<int>(i / 19)});
		}
	}
}

float StreetSite::gap(Vec2 p) const
{
	const int x = std::clamp(static_cast<int>((p.x + Around) / CellSize), 0, Cells - 1), y = std::clamp(static_cast<int>((p.y + Around) / CellSize), 0, Cells - 1);
	float best = Seen;
	for (const int i : grid[static_cast<size_t>(y * Cells + x)])
	{
		const Piece& e = pieces[static_cast<size_t>(i)];
		best = std::min(best, toPiece(p, e.a, e.b) - e.half);
	}
	return best;
}

Vec2 StreetSite::offRoad(Vec2 p, float least) const
{
	if (gap(p) >= least) { return p; }
	for (float r = 0.15f; r < 6.0f; r += 0.15f)
	{
		for (int k = 0; k < 16; ++k)
		{
			const Vec2 q = p + turned(static_cast<float>(k) * Pi / 8) * r;
			if (gap(q) >= least) { return q; }
		}
	}
	return p;
}

bool StreetSite::underBridge(Vec2 p) const
{
	for (const Piece& e : bridges) { if (toPiece(p, e.a, e.b) < e.half + 1.0f) { return true; } }
	return false;
}

bool StreetSite::wet(Vec2 p) const
{
	if (level.size() != static_cast<size_t>(HeightField::Side * HeightField::Side)) { return false; }
	const int x = std::clamp(static_cast<int>(p.x / HeightField::Step + 0.5f), 0, HeightField::Side - 1);
	const int y = std::clamp(static_cast<int>(p.y / HeightField::Step + 0.5f), 0, HeightField::Side - 1);
	return level[static_cast<size_t>(y * HeightField::Side + x)] > ground(p) + 0.02f;
}

bool StreetSite::paved(Vec2 p) const
{
	if (ctrl.empty()) { return count(p, 60, true) >= 6; }
	const int x = std::clamp(static_cast<int>(p.x * 2), 0, 511), y = std::clamp(static_cast<int>(p.y * 2), 0, 511);
	return ctrl[static_cast<size_t>((y * 512 + x) * 3 + 2)] > 128;
}

int StreetSite::count(Vec2 p, float reach, bool shopsOnly) const
{
	int n = 0, last = -1;
	for (const House& h : houses)
	{
		if (h.row == last || (shopsOnly && h.kind != Shop && h.kind != Supermarket && h.kind != Office)) { continue; }
		if (length(h.box.at - p) < reach) { ++n; last = h.row; }
	}
	return n;
}

const StreetSite::House* StreetSite::closest(Vec2 p, float reach, int kind) const
{
	const House* best = nullptr;
	for (const House& h : houses)
	{
		const float d = length(h.box.at - p);
		if (h.kind == kind && d < reach) { best = &h; reach = d; }
	}
	return best;
}

StreetSite::OnWay StreetSite::on(const Way& w, float s) const
{
	const auto point = [&](float at)
	{
		at = std::clamp(at, 0.0f, w.total());
		const size_t k = std::clamp<size_t>(static_cast<size_t>(std::upper_bound(w.s.begin(), w.s.end(), at) - w.s.begin()), 1, w.s.size() - 1);
		return w.p[k - 1] + (w.p[k] - w.p[k - 1]) * ((at - w.s[k - 1]) / std::max(w.s[k] - w.s[k - 1], 1e-6f));
	};
	return {point(s), normal(point(std::min(s + 2, w.total())) - point(std::max(s - 2, 0.0f)))};
}

bool StreetSite::onHouse(const Flat& f) const
{
	for (const House& h : houses) { if (meet(f, h.box)) { return true; } }
	return false;
}

bool StreetSite::free(const Flat& f, float fromRoad, float margin) const
{
	const Vec2 x = turned(f.yaw), z{-x.y, x.x};
	const int nx = 1 + static_cast<int>(f.half.x / 0.5f), nz = 1 + static_cast<int>(f.half.y / 0.5f);
	for (int i = -nx; i <= nx; ++i)
	{
		for (int k = -nz; k <= nz; ++k)
		{
			const Vec2 p = f.at + x * (f.half.x * static_cast<float>(i) / static_cast<float>(nx)) + z * (f.half.y * static_cast<float>(k) / static_cast<float>(nz));
			if (!inside(p, margin) || gap(p) < fromRoad || wet(p)) { return false; }
		}
	}
	if (underBridge(f.at) || onHouse(f)) { return false; }
	for (const Flat& t : taken) { if (meet(f, t)) { return false; } }
	return true;
}
}
