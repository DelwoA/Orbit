#include "OrbitCore/Street.h"

namespace orbit
{
namespace { constexpr float Margin = 48.0f; }                  // roads this close to a square matter to it

bool StreetRoads::read(const Arrays& graph)
{
	all.clear(); points_.clear(); legStart.clear(); legs_.clear(); cells.clear();
	across = down = 0;
	const std::span<const float> nodes = graph.floats("nodes"), pts = graph.floats("pts"), shape = graph.floats("shape");
	const std::span<const int32_t> rows = graph.ints("edges");
	const size_t count = rows.size() / 8;
	const int nodeCount = static_cast<int>(nodes.size() / 3), pointCount = static_cast<int>(pts.size() / 3);
	if (!count || rows.size() % 8 || shape.size() != count * 2) { return false; }

	std::vector<Edge> found;
	for (size_t i = 0; i < count; ++i)
	{
		const int32_t* r = &rows[i * 8];
		const Edge e{r[0], r[1], r[2], r[3], r[4], r[5] != 0, r[7] != 0, shape[i * 2], 0};
		if (e.a < 0 || e.b < 0 || e.a >= nodeCount || e.b >= nodeCount || e.first < 0 || e.count < 2 || e.first > pointCount - e.count) { return false; }
		found.push_back(e);
	}
	points_.resize(static_cast<size_t>(pointCount));
	for (size_t i = 0; i < points_.size(); ++i) { points_[i] = {pts[i * 3], pts[i * 3 + 1], pts[i * 3 + 2]}; }
	all = std::move(found);

	int cx1 = 0, cz1 = 0;
	const auto cell = [](float v) { return static_cast<int>(std::floor(v / ChunkSize)); };
	cx0 = cell(points_[0].x); cz0 = cell(points_[0].z); cx1 = cx0; cz1 = cz0;
	for (const Vec3& p : points_)
	{
		cx0 = std::min(cx0, cell(p.x - Margin)); cx1 = std::max(cx1, cell(p.x + Margin));
		cz0 = std::min(cz0, cell(p.z - Margin)); cz1 = std::max(cz1, cell(p.z + Margin));
	}
	across = cx1 - cx0 + 1; down = cz1 - cz0 + 1;
	cells.resize(static_cast<size_t>(across) * static_cast<size_t>(down));

	legStart.assign(static_cast<size_t>(nodeCount) + 1, 0);
	for (size_t i = 0; i < all.size(); ++i)
	{
		Edge& e = all[i];
		const std::span<const Vec3> p = points(e);
		for (size_t k = 0; k < p.size(); ++k)
		{
			if (k) { e.length += length((p[k] - p[k - 1]).flat()); }
			for (int z = cell(p[k].z - Margin); z <= cell(p[k].z + Margin); ++z)
			{
				for (int x = cell(p[k].x - Margin); x <= cell(p[k].x + Margin); ++x)
				{
					std::vector<int>& c = cells[static_cast<size_t>((z - cz0) * across + x - cx0)];
					if (c.empty() || c.back() != static_cast<int>(i)) { c.push_back(static_cast<int>(i)); }
				}
			}
		}
		++legStart[static_cast<size_t>(e.a) + 1];
		++legStart[static_cast<size_t>(e.b) + 1];
	}
	for (size_t i = 1; i < legStart.size(); ++i) { legStart[i] += legStart[i - 1]; }
	legs_.resize(all.size() * 2);
	std::vector<int> next(legStart.begin(), legStart.end() - 1);
	for (size_t i = 0; i < all.size(); ++i)
	{
		legs_[static_cast<size_t>(next[static_cast<size_t>(all[i].a)]++)] = {static_cast<int>(i), false};
		legs_[static_cast<size_t>(next[static_cast<size_t>(all[i].b)]++)] = {static_cast<int>(i), true};
	}
	return true;
}

std::span<const StreetRoads::Leg> StreetRoads::legs(int node) const
{
	const size_t n = static_cast<size_t>(node);
	if (node < 0 || n + 1 >= legStart.size()) { return {}; }
	return {legs_.data() + legStart[n], static_cast<size_t>(legStart[n + 1] - legStart[n])};
}

std::vector<int> StreetRoads::near(int cx, int cz) const
{
	if (cx < cx0 || cz < cz0 || cx >= cx0 + across || cz >= cz0 + down) { return {}; }
	return cells[static_cast<size_t>((cz - cz0) * across + cx - cx0)];
}
}
