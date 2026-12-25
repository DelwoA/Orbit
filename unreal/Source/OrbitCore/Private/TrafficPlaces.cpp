#include "OrbitCore/TrafficTypes.h"

#include <algorithm>

namespace orbit
{
bool isOpen(const Place& p, float hour, int day)
{
	using K = Place::Kind;
	const float early = static_cast<float>(p.seed % 7) * 0.2f, late = static_cast<float>(p.seed / 7 % 7) * 0.2f;
	switch (p.kind)
	{
	case K::TeaShop: return hour > 5.3f + early && hour < 20.5f + late;
	case K::Market: return hour > 5.5f && hour < 12.5f && (day == 2 || day == 6);                          // Wednesday and Sunday mornings
	case K::Stall: return hour > 8 + early && hour < 19.5f + late;
	case K::Supermarket: return hour > 8 && hour < 22;
	case K::Office: return day < 5 && hour > 8.3f && hour < 16.8f;
	case K::School: return day < 5 && hour > 6.8f && hour < 14.2f;
	case K::Temple: return hour > 5 && hour < 21;
	case K::Fuel: return true;
	case K::Gate: case K::Home: return hour > 5.5f && hour < 21.5f;
	case K::Shop: break;
	}
	return hour > 8 + early && hour < 18.8f + late * 1.5f && (day != 6 || p.seed % 3 != 0);
}

std::vector<Place> placesOf(const Arrays& chunk)
{
	// Kinds and sides as in pipeline/buildings.py; the columns of `bld` and `rects` are described in pipeline/build_world.py.
	enum { House, Shop, Office, Warehouse, Shed, Temple, Supermarket, School, Fuel };
	std::vector<Place> out;
	const std::span<const float> b = chunk.floats("bld"), r = chunk.floats("rects"), g = chunk.floats("gates");
	for (size_t i = 0; i + 19 <= b.size(); i += 19)
	{
		const int kind = static_cast<int>(b[i + 4]), side = static_cast<int>(b[i + 7]) & 3;
		const size_t rect = static_cast<size_t>(std::max(b[i + 10], 0.0f)) * 4;
		if (rect + 4 > r.size() || kind == Warehouse || kind == Shed || b[i + 11] < 1) { continue; }
		constexpr Vec2 Outs[4] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
		const Vec2 own = Outs[side], u = turned(b[i + 3]);
		const float deep = side % 2 ? r[rect + 2] : r[rect + 3], half = side % 2 ? r[rect + 3] : r[rect + 2];
		Place p;
		p.out = {u.x * own.x - u.y * own.y, u.y * own.x + u.x * own.y};
		const Vec2 foot = Vec2{r[rect], r[rect + 1]} + p.out * deep;
		p.at = {foot.x, b[i + 1], foot.y};
		p.width = half * 2;
		p.space = b[i + 8];
		p.seed = static_cast<uint32_t>(std::max(b[i + 9], 0.0f)) * 2654435761u;
		const uint32_t roll = p.seed >> 8 & 255;
		switch (kind)
		{
		case Shop: p.kind = roll < 26 && p.width < 7 ? Place::Kind::TeaShop : roll < 60 && p.width < 6 ? Place::Kind::Stall : Place::Kind::Shop; break;
		case Office: p.kind = Place::Kind::Office; break;
		case Temple: p.kind = Place::Kind::Temple; break;
		case Supermarket: p.kind = Place::Kind::Supermarket; break;
		case School: p.kind = Place::Kind::School; break;
		case Fuel: p.kind = Place::Kind::Fuel; break;
		default: p.kind = Place::Kind::Home; break;
		}
		if (p.kind == Place::Kind::Home && p.space > 12) { continue; }
		out.push_back(p);
	}
	for (size_t i = 0; i + 7 <= g.size(); i += 7)
	{
		// The gate runs along the road. Its house is the nearest one that has the same last three digits in its seed.
		Place p;
		p.kind = Place::Kind::Gate;
		p.at = {g[i], g[i + 1], g[i + 2]};
		p.width = g[i + 4];
		p.space = 0.75f;
		p.seed = static_cast<uint32_t>(std::max(g[i + 5], 0.0f) + static_cast<float>(i)) * 2654435761u;
		Vec2 house;
		float best = 1e9f;
		for (size_t k = 0; k + 19 <= b.size(); k += 19)
		{
			const Vec2 d = Vec2{b[k], b[k + 2]} - p.at.flat();
			const float far = dot(d, d) + (std::abs(std::fmod(b[k + 9], 1000.0f) - g[i + 5]) < 0.5f ? 0.0f : 1000.0f);
			if (far < best) { best = far; house = d; }
		}
		const Vec2 n = leftOf(turned(g[i + 3]));
		p.out = dot(n, house) > 0 ? n * -1.0f : n;
		if (best > 40 * 40) { continue; }
		for (p.depth = 6; p.depth > 1; p.depth -= 0.5f)
		{
			const Vec2 middle = p.at.flat() - p.out * (p.depth / 2 + 0.3f), half{p.depth / 2, 1.05f};
			bool free = true;
			for (size_t k = 0; k + 19 <= b.size() && free; k += 19)
			{
				if (length(Vec2{b[k], b[k + 2]} - middle) > 40) { continue; }
				const size_t from = static_cast<size_t>(std::max(b[k + 10], 0.0f)) * 4, to = from + static_cast<size_t>(std::max(b[k + 11], 0.0f)) * 4;
				for (size_t j = from; j + 4 <= std::min(to, r.size()) && free; j += 4) { free = !boxesMeet(middle, p.out, half, {r[j], r[j + 1]}, turned(b[k + 3]), {r[j + 2], r[j + 3]}, 0.2f); }
			}
			if (free) { break; }
		}
		out.push_back(p);
	}
	return out;
}

bool wouldSee(const Scene& scene, Vec3 at, float near, float far)
{
	const Vec2 d = at.flat() - scene.eye.flat();
	const float l = length(d);
	if (l < near) { return true; }
	if (l > far || dot(d, scene.look) < l * std::cos(scene.sight)) { return false; }
	return !(scene.hidden && scene.hidden(at + Vec3{0, 1, 0}));
}

float boxGap(Vec2 a, Vec2 u, Vec2 ha, Vec2 b, Vec2 v, Vec2 hb)
{
	const Vec2 d = b - a, u2 = leftOf(u), v2 = leftOf(v);
	const float c = std::abs(dot(u, v)), s = std::abs(cross(u, v));
	return std::max({std::abs(dot(d, u)) - ha.x - hb.x * c - hb.y * s, std::abs(dot(d, u2)) - ha.y - hb.x * s - hb.y * c,
		std::abs(dot(d, v)) - hb.x - ha.x * c - ha.y * s, std::abs(dot(d, v2)) - hb.y - ha.x * s - ha.y * c});
}

bool willHit(const RoadUser& a, const RoadUser& b, float seconds)
{
	const Vec2 closing = b.speed - a.speed;
	if (length(closing) < 0.5f || std::abs(a.at.y - b.at.y) > 2.5f) { return false; }
	const auto gap = [&](float t) { return boxGap(a.at.flat(), turned(a.heading), a.half, b.at.flat() + closing * t, turned(b.heading), b.half); };
	const float now = gap(0);
	const int steps = std::max(1, static_cast<int>(std::ceil(length(closing) * seconds)));     // a metre at a time: nothing is thinner than a motorbike with its rider
	for (int i = 1; i <= steps; ++i) { if (const float g = gap(seconds * static_cast<float>(i) / static_cast<float>(steps)); g < 0 && g < now) { return true; } }
	return false;
}
}
