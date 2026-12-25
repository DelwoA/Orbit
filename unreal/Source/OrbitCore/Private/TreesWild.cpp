// What grows by itself between the gardens, and what grows in water: undergrowth, rice, reeds, lotus.
#include "TreesSite.h"

namespace orbit::trees
{
void Planter::undergrowth()
{
	constexpr float Step = 3.6f;
	const int across = static_cast<int>(ChunkSize / Step);
	for (int j = 0; j < across; ++j)
	{
		for (int i = 0; i < across; ++i)
		{
			const Vec2 cell{(static_cast<float>(i) + 0.5f) * Step, (static_cast<float>(j) + 0.5f) * Step};
			if (site.road(cell) < 0.6f || site.yard(cell) < 0.3f || site.paddy(cell) > 0.4f) { continue; }
			Rng r = site.seed(cell, 40);
			const Vec2 p = cell + Vec2{r.range(-1.6f, 1.6f), r.range(-1.6f, 1.6f)}, w = site.world(p);
			const float home = site.house(p), roll = r.unit(), wild = noise(w, 38, 41);
			if (home < 5) { continue; }                       // gardens are swept
			const bool verge = site.road(p) < 3.2f;
			T id = T::Count;
			if (site.cover(p) > 0.55f)
			{
				if (r.unit() > 0.28f + 0.35f * wild) { continue; }
				id = roll < 0.34f ? T::FernClump : roll < 0.72f ? T::WildBush : roll < 0.86f ? T::Habarala : T::GuineaGrass;
			}
			else
			{
				if (home < 10 || r.unit() > (wild - 0.42f) * 1.7f * (1 - 0.7f * site.bare(p))) { continue; }
				id = roll < 0.55f ? T::GuineaGrass : roll < 0.85f ? T::WildBush : T::Habarala;
			}
			grow(id, p, r.range(0.7f, 1.3f), r, id == T::FernClump ? Range::Near : Range::Middle, verge ? 0.9f : 0.6f, r.unit() * 0.6f);
		}
	}
}

/** Rice in squares of 4 m, plot by plot, where the ground is flat. Grass on the bunds comes from growGrass. */
void Planter::paddies()
{
	constexpr float Patch = 4;
	std::vector<uint64_t> done;
	// Walk over the square finely enough to meet every plot, and plant each plot once.
	for (float z = 2; z < ChunkSize; z += 5)
	{
		for (float x = 2; x < ChunkSize; x += 5)
		{
			const Vec2 at{x, z};
			if (site.paddy(at) < 0.5f) { continue; }
			const Plot plot = plotAt(site.world(at));
			if (std::find(done.begin(), done.end(), plot.seed) != done.end()) { continue; }
			done.push_back(plot.seed);
			const Vec2 ax = turned(plot.yaw), az{-ax.y, ax.x}, corner = at - ax * plot.inside.x - az * plot.inside.y;
			for (int j = 0; j < static_cast<int>(Plot::Wide / Patch); ++j)
			{
				for (int i = 0; i < static_cast<int>(Plot::Long / Patch); ++i)
				{
					const Vec2 p = corner + ax * ((static_cast<float>(i) + 0.5f) * Patch) + az * ((static_cast<float>(j) + 0.5f) * Patch);
					if (!site.inside(p, 0) || p.x >= ChunkSize || p.y >= ChunkSize) { continue; }
					Rng r = site.seed(p, 42);
					if (plot.stage == Plot::Stage::Marsh || plot.stage == Plot::Stage::Fallow)
					{
						const bool marsh = plot.stage == Plot::Stage::Marsh;
						for (int k = 0; k < (marsh ? 5 : 2); ++k)
						{
							const Vec2 q = p + Vec2{r.range(-2, 2), r.range(-2, 2)};
							const float roll = r.unit(), clump = noise(site.world(q), 11, 43);
							if (!site.inside(q, 0.2f) || site.paddy(q) < 0.5f || clump < 0.35f) { continue; }
							const T id = !marsh ? T::GuineaGrass : roll < 0.42f ? T::Reeds : roll < 0.80f ? T::GuineaGrass : T::Habarala;
							grow(id, q, r.range(0.75f, 1.15f), r, Range::Middle, 0.8f, r.unit() * 0.5f);
						}
						continue;
					}
					float low = 1e9f, high = -1e9f;
					bool good = site.house(p) > 3.0f && site.road(p) > 2.4f && standing(p, 0.3f) < 1e8f && trunks.free(p, 1.2f, 0) && !site.inTheWay(p, 2.0f);
					for (const Vec2 c : {Vec2{-1, -1}, Vec2{1, -1}, Vec2{0, 0}, Vec2{-1, 1}, Vec2{1, 1}})
					{
						const Vec2 q = p + ax * (c.x * 2) + az * (c.y * 2);
						low = std::min(low, site.ground(q));
						high = std::max(high, site.ground(q));
						good = good && site.paddy(q) > 0.45f && site.road(q) > 0.5f && site.depth(q) < 0 && site.wall(q) > 0.3f;
					}
					if (!good || high - low > 0.16f) { continue; }
					const T id = plot.stage == Plot::Stage::Young ? T::RiceYoung : plot.stage == Plot::Stage::Green ? T::RiceGreen : T::RiceRipe;
					Rng whole(plot.seed);
					const float size = whole.range(0.85f, 1.15f), shade = whole.range(0.9f, 1.1f), yellow = whole.range(-0.06f, 0.12f), k = shade * r.range(0.96f, 1.04f);
					put(id, up(p, (low + high) / 2), plot.yaw + (r.chance(0.5f) ? Pi : 0), Range::Middle, {1, size * r.range(0.94f, 1.06f), 1}, {k * (1 + yellow), k, k * (1 - yellow)}, whole.unit() * 0.3f);
				}
			}
		}
	}
}

/** The edges of canals, tanks and the lake. */
void Planter::water()
{
	constexpr float Step = 1.5f;
	const int across = static_cast<int>(ChunkSize / Step);
	for (int j = 0; j < across; ++j)
	{
		for (int i = 0; i < across; ++i)
		{
			const Vec2 cell{(static_cast<float>(i) + 0.5f) * Step, (static_cast<float>(j) + 0.5f) * Step};
			const float around = site.depth(cell);
			if (around < -2) { continue; }
			Rng r = site.seed(cell, 44);
			const Vec2 p = cell + Vec2{r.range(-0.7f, 0.7f), r.range(-0.7f, 0.7f)}, w = site.world(p);
			const float deep = site.depth(p), y = site.ground(p);
			if (!site.inside(p, 0.2f) || deep < -0.4f || site.road(p) < 1.0f || site.house(p) < 1.0f || site.deck(p, 1.5f) < y + deep + 2.5f) { continue; }
			const float shore = noise(w, 47, 45), mat = noise(w, 23, 46), size = r.range(0.75f, 1.2f);
			const auto float_ = [&](T id, float s) { put(id, up(p, y + deep), r.range(0, 2 * Pi), Range::Middle, {s, s, s}, tint(id, r), r.unit() * 0.4f); };
			if (deep < 0.55f)                                 // wet feet
			{
				if (shore < 0.52f && r.chance(0.55f)) { put(T::Reeds, up(p, y - 0.05f), r.range(0, 2 * Pi), Range::Middle, {size, size, size}, tint(T::Reeds, r), r.unit() * 0.6f); }
				else if (deep < -0.03f && r.chance(0.30f)) { grow(T::GuineaGrass, p, size, r, Range::Middle, 1.0f, r.unit() * 0.5f); }
			}
			else if (shore > 0.44f && shore < 0.60f && deep < 3.0f && mat > 0.45f && r.chance(0.35f)) { float_(T::Lotus, size); }
			else if (shore >= 0.60f && shore < 0.68f && deep < 3.0f && r.chance(0.35f)) { float_(T::LilyPads, size); }
			else if (mat > 0.70f && shore >= 0.30f && r.chance(0.75f)) { float_(T::WaterHyacinth, size); }
		}
	}
}
}
