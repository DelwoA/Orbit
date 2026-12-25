#include "TreesSite.h"

namespace orbit
{
void growGrass(const Arrays& chunk, int cx, int cz, int tileX, int tileZ, std::vector<GrassTuft>& out)
{
	using namespace trees;
	constexpr int Most = 5000;
	if (tileX < 0 || tileZ < 0 || tileX >= GrassTiles || tileZ >= GrassTiles) { return; }
	const Site site(chunk, cx, cz);
	if (site.land.height.size() != static_cast<size_t>(HeightField::Side * HeightField::Side)) { return; }
	const Vec2 from{static_cast<float>(tileX) * GrassTile, static_cast<float>(tileZ) * GrassTile};
	Rng r = site.seed(from, 60);
	// Each next point of this row falls into the largest gap that the points before it left (Roberts, R2).
	float u = r.unit(), v = r.unit();
	for (int i = 0; i < Most; ++i)
	{
		u += 0.7548776662f; u -= std::floor(u);
		v += 0.5698402910f; v -= std::floor(v);
		const Vec2 p = from + Vec2{u, v} * GrassTile;
		const float luck = r.unit(), pick = r.unit(), turn = r.unit(), shade = r.unit(), big = r.unit();
		const float road = site.road(p), yard = site.yard(p);
		if (road < 0.06f || yard < 0.05f) { continue; }
		const Vec2 w = site.world(p);
		const float cover = site.cover(p), paddy = site.paddy(p), bare = site.bare(p);
		const float lush = noise(w, 13, 61);

		// How thick it stands, and how high: 0 trodden, 1 left alone.
		float thick, high;
		if (paddy > 0.5f)
		{
			const Plot plot = plotAt(w);
			const bool rice = plot.stage != Plot::Stage::Fallow && plot.stage != Plot::Stage::Marsh;
			if (rice && !plot.onBund() && road > 2.2f && site.house(p) > 2.5f) { continue; }     // paddies() plants no rice nearer than that
			if (site.house(p) < 0.12f) { continue; }
			thick = rice ? 0.95f : 0.6f;
			high = rice ? 0.35f + 0.3f * lush : 0.5f + 0.5f * lush;
		}
		else
		{
			const float home = site.house(p);
			if (home < 0.12f) { continue; }
			const float garden = 1 - smooth(3, 11, home), verge = 1 - smooth(0.3f, 2.0f, road);
			thick = lerp(0.92f, 0.30f, smooth(0.4f, 0.9f, cover)) * (1 - 0.85f * bare) * (1 - 0.55f * verge) * lerp(1, smooth(0.30f, 0.62f, lush), garden * 0.85f);
			high = (0.25f + 0.75f * noise(w, 29, 62)) * (1 - 0.65f * garden) * (1 - 0.6f * verge);
			if (cover > 0.6f && pick < 0.35f) { high = 2; }    // weeds with broad leaves stand the shade
		}
		if (luck > thick || site.depth(p) > 0.02f || site.wall(p) < 0.10f) { continue; }
		const T id = high > 1.5f ? T::WeedBroad : pick > 0.965f ? T::Mimosa : pick > 0.93f ? T::WeedTall : pick > 0.90f ? T::WeedBroad
			: high < 0.22f + 0.1f * shade ? T::GrassShort : high < 0.62f + 0.15f * shade ? T::GrassMid : T::GrassTall;

		const float dry = noise(w, 57, 63) * 0.6f + shade * 0.4f, light = 0.80f + 0.35f * big;
		const auto byte = [](float c) { return static_cast<uint8_t>(std::clamp(c * 128, 0.0f, 255.0f)); };
		GrassTuft t;
		const float size = 0.72f + 0.55f * big, y = site.ground(p);
		t.at = {p.x, y - std::min(length(site.slope(p)) * 0.12f, 0.08f), p.y};
		t.yaw = turn * 2 * Pi;
		t.size = size;
		t.part = static_cast<uint8_t>(id);
		t.r = byte(light * lerp(0.92f, 1.55f, dry * dry));
		t.g = byte(light * lerp(1.0f, 1.12f, dry * dry));
		t.b = byte(light * lerp(1.0f, 0.75f, dry * dry));
		out.push_back(t);
	}
}
}
