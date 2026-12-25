#include "CrowdSim.h"

#include <algorithm>

namespace orbit
{
namespace
{
using Plan = Walker::Plan;
using K = PersonKind;
constexpr float NearestAnimal = 30;
size_t at_(int i) { return static_cast<size_t>(i); }
}

void Crowd::Sim::fillAnimals(const Scene& scene, bool first)
{
	int many = 0, dogs = 0, cows = 0;
	for (const Walker& w : walkers) { many += isAnimal(w.p.kind); dogs += w.p.kind == K::Dog; cows += w.p.kind == K::Cow; }
	const bool day = scene.hour > 5.8f && scene.hour < 18.3f;
	const auto unseen = [&](Vec3 at)
	{
		const float far = length((at - scene.eye).flat());
		return far < settings.radius && (first ? far > 6 : !wouldSee(scene, at, NearestAnimal, settings.radius * 0.8f));
	};
	for (int t = 0; t < (first ? 80 : 1) && many < settings.animals; ++t)
	{
		const float dice = rng.unit();
		if (day && dice < 0.5f)
		{
			// A flock: egrets in a paddy, else crows or mynas where people leave something.
			std::vector<Vec3> sites;
			K kind = K::Egret;
			if (dice < 0.2f) { for (const auto& [where, q] : squares) { for (const Vec3& f : q.fields) { if (unseen(f)) { sites.push_back(f); } } } }
			else
			{
				kind = rng.chance(0.65f) ? K::Crow : K::Myna;
				for (const Door* d : doors) { const Vec2 p = d->place.at.flat() + d->place.out * 1.6f; if (d->place.space > 1.5f && unseen({p.x, d->place.at.y, p.y})) { sites.push_back({p.x, d->place.at.y, p.y}); } }
			}
			if (sites.empty()) { continue; }
			const Vec3 home = sites[at_(rng.below(static_cast<int>(sites.size())))];
			const int birds = 2 + rng.below(kind == K::Egret ? 5 : 4);
			++flocks;
			for (int k = 0; k < birds && many < settings.animals; ++k, ++many)
			{
				Walker w = make(kind);
				w.plan = Plan::Animal;
				w.home = home;
				w.flock = flocks;
				const float spread = kind == K::Egret ? 9.0f : 1.1f;
				w.p.at = home + Vec3{w.rng.range(-spread, spread), 0, w.rng.range(-spread, spread)};
				w.p.heading = w.rng.range(-Pi, Pi);
				act(w, Act::Peck);
				add(w, scene);
			}
			continue;
		}
		const K kind = dice < 0.88f ? K::Dog : K::Cow;
		if (verges.empty() || (kind == K::Dog ? dogs >= 5 : cows >= 2 || !day)) { continue; }
		const float at = rng.unit() * verges.back().sum;
		OnVerge on;
		on.edge = std::lower_bound(verges.begin(), verges.end(), at, [](const Verge& v, float x) { return v.sum < x; })->edge;
		const RoadNet::Edge& e = net.edges()[at_(on.edge)];
		on.s = rng.unit() * e.length;
		on.left = rng.chance(0.5f);
		on.up = rng.chance(0.5f);
		const Vec3 p = point(on);
		if ((kind == K::Cow && e.rank > 2) || !net.verge(on.edge, on.s, on.left).open || !unseen(p) || !free(p.flat(), 1.2f) || net.gap(p.flat(), 3) < 0.1f) { continue; }
		Walker w = make(kind);
		w.plan = Plan::Animal;
		w.on = on;
		w.p.at = p;
		w.pace = kind == K::Cow ? 0.6f : w.rng.range(0.9f, 1.4f);
		w.p.heading = w.rng.range(-Pi, Pi);
		w.left = w.rng.range(5, 60);
		act(w, kind == K::Cow ? Act::Graze : w.rng.chance(0.65f) ? Act::Sleep : Act::Stand);
		add(w, scene);
		++many;
		dogs += kind == K::Dog;
		cows += kind == K::Cow;
	}
}

void Crowd::Sim::animal(Walker& w, float dt, const Scene& scene)
{
	CrowdPerson& p = w.p;
	Rng& r = w.rng;
	w.left -= dt;
	const Vec2 at = p.at.flat();

	if (isBird(p.kind))
	{
		// They fly up together when somebody comes too close, and settle again a little further on.
		if (p.act != Act::Fly)
		{
			const float shy = p.kind == K::Myna ? 2.2f : p.kind == K::Crow ? 2.8f : 9.0f;
			bool scared = w.jump > 0;
			Vec2 from;
			for (const Mover& m : movers) { if ((m.player || m.fast > 1) && length(m.at - at) < shy + m.half.x + m.fast * 0.2f) { scared = true; from = m.at; } }
			for (int k = 0; k < w.nears && !scared; ++k) { const CrowdPerson& o = walkers[at_(w.near[at_(k)])].p; if (!isBird(o.kind) && o.speed > 0.4f && length(o.at.flat() - at) < shy * 0.5f) { scared = true; from = o.at.flat(); } }
			if (scared)
			{
				const Vec2 away = normal(at - from), side = leftOf(away) * r.range(-0.5f, 0.5f);
				for (Walker& o : walkers)
				{
					if (o.flock != w.flock || o.p.act == Act::Fly) { continue; }
					const Vec2 to = away * o.rng.range(14, 22) + side * 14.0f;
					o.home = o.p.at + Vec3{to.x, 0, to.y};
					o.climb = o.rng.range(3.5f, 7);
					o.left = o.rng.range(4, 9);
					o.jump = 0;
					o.p.speed = 2;
					act(o, Act::Fly);
				}
				return;
			}
			p.speed = 0;
			if (w.left <= 0) { w.left = r.range(1, 5); p.heading = wrapped(p.heading + r.range(-1.4f, 1.4f)); act(w, r.chance(0.7f) ? Act::Peck : Act::Stand); }
			else if (p.act == Act::Stand && w.left > 1 && length(at - w.home.flat()) < 6) { p.speed = 0.3f; const Vec2 u = turned(p.heading) * (0.3f * dt); p.at.x += u.x; p.at.z += u.y; }
			return;
		}
		// Round in a curve over the place where it will come down, and then down to it.
		const float floor_ = scene.ground ? scene.ground(at) : w.home.y;
		const Vec2 to = w.home.flat() - at;
		const float far = length(to);
		const bool down = w.left <= 0;
		face(w, down || far > 18 ? to : leftOf(to) * w.circle + to * 0.2f, dt, down ? 3.5f : 1.6f);
		p.speed = ease(p.speed, down ? std::clamp(far * 0.9f, 1.2f, 7.0f) : 7.5f, 1.5f, dt);
		const Vec2 u = turned(p.heading) * (p.speed * dt);
		p.at.x += u.x;
		p.at.z += u.y;
		const float want = floor_ + (down ? std::min(far * 0.5f, w.climb) : w.climb);
		p.at.y += std::clamp(want - p.at.y, -2.5f * dt, 3.0f * dt);
		if (down && p.at.y - floor_ < 0.15f && far < 2.5f) { p.at.y = floor_; p.speed = 0; w.left = r.range(1, 4); act(w, Act::Peck); w.home = p.at; }
		return;
	}

	if (w.jump > 0 || (p.act == Act::Run && w.left > 0))
	{
		// Away from what frightened it, along the verge.
		if (w.jump > 0)
		{
			w.on.up = true;
			w.on.up = dot((point(ahead(w, 1)) - point(w.on)).flat(), w.side) >= 0;
			w.left = w.jump + 2;
			w.jump = 0;
		}
		walkVerge(w, p.kind == K::Cow ? 2.6f : 5, dt);
		act(w, Act::Run);
		return;
	}
	const Mover* me = player();
	const float far = me ? length(me->at - at) : 1e9f;
	if (p.kind == K::Dog && p.act != Act::Bark && p.act != Act::Walk && far < 7 && (me->fast > 3 ? r.chance(dt * 1.2f) : p.act != Act::Sleep && r.chance(dt * 0.04f))) { act(w, Act::Bark); w.left = r.range(2, 5); }
	if (p.act == Act::Bark)
	{
		p.watches = me != nullptr;
		if (me) { p.eyes = {me->at.x, me->y + 1.2f, me->at.y}; face(w, me->at - at, dt); }
		p.shouts = w.left > 0.3f && r.chance(dt * 2.2f);
	}
	if (p.act == Act::Walk)
	{
		if (w.wants && !w.joins) { w.wants = false; }           // stays on this side
		walkVerge(w, w.pace, dt);
		if (w.left > 0) { return; }
	}
	p.speed = p.sideways = 0;
	if (w.left > 0) { return; }
	p.watches = false;
	const float dice = r.unit(), h = scene.hour;
	if (p.kind == K::Cow) { act(w, dice < 0.6f ? Act::Graze : dice < 0.85f ? Act::Walk : Act::Stand); w.left = r.range(8, p.act == Act::Walk ? 20.0f : 60.0f); return; }
	const float sleepy = h > 11 && h < 15.5f ? 0.6f : 0.35f;                                    // the heat of the day
	if (dice < sleepy) { act(w, Act::Sleep); w.left = r.range(60, 240); }
	else if (dice < sleepy + 0.3f) { act(w, Act::Walk); w.left = r.range(10, 40); }
	else { act(w, Act::Stand); w.left = r.range(4, 15); }
}
}
