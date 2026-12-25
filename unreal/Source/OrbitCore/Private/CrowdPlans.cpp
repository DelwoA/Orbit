#include "CrowdSim.h"

#include <algorithm>

namespace orbit
{
namespace
{
using Plan = Walker::Plan;
using PK = Place::Kind;
size_t at_(int i) { return static_cast<size_t>(i); }

constexpr float BlowLands = 0.35f, BlowTakes = 0.8f, ArmsLength = 1.35f;

Vec2 doorOf(const TrafficCar& c)                              // of a bus: the front door, on the left
{
	const Vec2 u = turned(c.heading);
	const Vec3 size = vehicle::shape(c.kind).size;
	return c.at.flat() + u * (size.z * 0.33f) + leftOf(u) * (size.x / 2 + 0.65f);
}
bool child(const Walker& w) { return w.p.kind == PersonKind::Boy || w.p.kind == PersonKind::Girl; }
bool old(const Walker& w) { return w.p.kind == PersonKind::OldMan || w.p.kind == PersonKind::OldWoman; }
}

void Crowd::Sim::toVerge(Walker& w)
{
	const OnVerge on = verge(w.p.at.flat());
	const bool up = w.on.up;
	if (on.edge >= 0) { w.on = on; w.on.up = up; }
	w.p.with = 0;
	w.p.watches = w.p.crosses = w.out = w.again = w.joins = w.wants = false;
	w.plan = w.on.edge >= 0 ? Plan::ToVerge : Plan::Stay;
	w.left = 25;
}

/** Fights, argues, cowers or runs, as the game says or as they are. */
void Crowd::Sim::take(Walker& w, Temper temper, Vec2 from)
{
	if (temper == Temper::Own)
	{
		const bool calm = w.p.kind == PersonKind::Monk || child(w) || old(w);
		const float dice = w.rng.unit(), fights = calm ? 0.0f : w.p.kind == PersonKind::Woman ? 0.12f : 0.45f;
		const auto fighters = std::count_if(walkers.begin(), walkers.end(), [](const Walker& o) { return o.plan == Plan::Fight; });
		temper = dice < fights && fighters < 3 ? Temper::Fights : dice < fights + 0.22f && !child(w) ? Temper::Argues : dice < fights + 0.4f ? Temper::Cowers : Temper::Flees;
	}
	w.p.with = 0;
	w.p.crosses = w.out = w.again = w.joins = w.wants = false;
	w.p.speed = w.p.sideways = 0;
	w.p.watches = temper != Temper::Flees;
	w.p.eyes = {from.x, w.p.at.y + 1.5f, from.y};
	switch (temper)
	{
	case Temper::Fights:
		w.plan = Plan::Fight; w.left = 40; w.blow = w.rng.range(0.6f, 1.3f); w.p.shouts = w.rng.chance(0.7f);
		act(w, Act::Guard);
		return;
	case Temper::Argues: w.plan = Plan::Argue; w.left = w.rng.range(6, 11); w.p.shouts = w.rng.chance(0.6f); act(w, Act::Argue); return;
	case Temper::Cowers: w.plan = Plan::Cower; w.left = w.rng.range(4, 7); act(w, Act::Cower); return;
	default: break;
	}
	const OnVerge on = verge(w.p.at.flat());
	if (on.edge >= 0) { w.on = on; }
	if (w.on.edge < 0) { w.plan = Plan::Cower; w.left = 6; act(w, Act::Cower); return; }
	w.on.up = true;
	const Vec2 t = (point(ahead(w, 1)) - point(w.on)).flat();
	w.on.up = dot(t, w.p.at.flat() - from) >= 0;
	w.joins = length((point(w.on) - w.p.at).flat()) > 0.8f;
	w.plan = Plan::Flee;
	w.left = w.rng.range(5, 10);
	w.p.shouts = w.rng.chance(0.4f);
}

void Crowd::Sim::think(int i, float dt, const Scene& scene)
{
	Walker& w = walkers[at_(i)];
	CrowdPerson& p = w.p;
	w.left -= dt;
	if (w.glance > 0 && (w.glance -= dt) <= 0) { p.watches = false; }
	if (w.jump > 0 && w.plan != Plan::Down && w.plan != Plan::Up)
	{
		// Aside, still facing the same way.
		w.jump -= dt;
		constexpr float Speed = 2.6f;
		p.at.x += w.side.x * Speed * dt;
		p.at.z += w.side.y * Speed * dt;
		p.speed = dot(w.side, turned(p.heading)) * Speed;
		p.sideways = dot(w.side, leftOf(turned(p.heading))) * Speed;
		act(w, Act::Walk);
		if (w.jump <= 0 && net.gap(p.at.flat(), 2) < -0.2f && (w.plan == Plan::Stay || w.plan == Plan::AtStop || w.plan == Plan::Listen || w.plan == Plan::AtDoor)) { toVerge(w); }        // not to stay there
		else if (w.jump <= 0) { p.speed = p.sideways = 0; act(w, w.plan == Plan::Fight ? Act::Guard : w.plan == Plan::Argue ? Act::Argue : Act::Stand); }
		return;
	}
	// The player walks by: a look, sometimes.
	if (const Mover* me = player(); me && !p.watches && w.glance <= 0 && length(me->at - p.at.flat()) < 3.5f && w.rng.chance(dt * 0.5f)) { p.watches = true; p.eyes = {me->at.x, me->y + 1.6f, me->at.y}; w.glance = w.rng.range(1, 2.5f); }

	switch (w.plan)
	{
	case Plan::Stroll: stroll(w, dt, scene); break;
	case Plan::Cross: cross_(w, dt); break;
	case Plan::ToDoor:
	{
		if (w.on.edge != w.door.from.edge) { w.plan = Plan::Stroll; break; }
		if (!w.again && w.on.left != w.door.from.left) { startCross(w, Plan::ToDoor); break; }
		if (!w.again && std::abs(w.on.s - w.door.from.s) > 0.6f) { w.on.up = w.door.from.s > w.on.s; walkVerge(w, w.pace, dt); break; }
		if (!w.again) { w.again = true; w.aim = w.door.place.at.flat() + w.door.place.out * 0.6f + leftOf(w.door.place.out) * (w.rng.range(-0.25f, 0.25f) * std::min(w.door.place.width, 6.0f)); w.left = 25; }
		act(w, Act::Walk);
		if (go(w, w.aim, w.pace, dt) < 0.3f || w.left < 0) { atDoor(w, -1); }
		break;
	}
	case Plan::AtDoor: atDoor(w, dt); break;
	case Plan::ToStop: case Plan::AtStop: atStop(w, dt); break;
	case Plan::ToBus:
	{
		const auto bus = std::find_if(cars.begin(), cars.end(), [&](const TrafficCar& c) { return c.id == w.bus; });
		if (bus == cars.end() || !bus->doors) { w.plan = Plan::AtStop; w.left = std::max(w.left, 60.0f); w.aim = point(w.on, w.lane).flat(); break; }
		act(w, Act::Walk);
		if (go(w, doorOf(*bus), 1.7f, dt) < 0.45f) { w.plan = Plan::Gone; ++figures.boarded; }
		break;
	}
	case Plan::ToVerge:
		act(w, Act::Walk);
		if (go(w, point(w.on, w.lane).flat(), w.pace, dt) < 0.35f || w.left < 0) { w.plan = Plan::Stroll; w.left = w.rng.range(8, 40); w.again = false; }
		break;
	case Plan::Stay:
	{
		p.speed = p.sideways = 0;
		if (Walker* o = p.with ? find(p.with) : nullptr; o && length((o->p.at - p.at).flat()) < 2.6f)
		{
			face(w, (o->p.at - p.at).flat(), dt, 3);
			p.watches = true;
			p.eyes = o->p.at + Vec3{0, 1.5f * o->p.size, 0};
			if (p.act == Act::Talk && p.actTime > 2 + static_cast<float>(p.look % 5) && w.rng.chance(dt * 0.6f)) { act(w, Act::Listen); if (o->plan == Plan::Stay) { act(*o, Act::Talk); } }
			else if (p.act != Act::Talk && o->p.act != Act::Talk && p.actTime > 1.5f) { act(w, Act::Talk); }
		}
		else if (p.act == Act::Talk || p.act == Act::Listen) { p.watches = false; act(w, Act::Phone); w.left = std::min(w.left, 8.0f); }
		if (w.left <= 0) { toVerge(w); }
		break;
	}
	case Plan::Listen:
		face(w, w.p.eyes.flat() - p.at.flat(), dt, 4);
		if (w.left <= 0) { w.plan = w.then; p.watches = false; }
		break;
	case Plan::Flee:
		if (w.left > 0) { walkVerge(w, old(w) ? 2.6f : child(w) ? 3.8f : 4.7f, dt); break; }
		p.speed = 0;
		w.plan = Plan::Cower;
		w.left = 5;
		act(w, Act::Nervous);
		break;
	case Plan::Cower: case Plan::Argue:
	{
		const Mover* me = player();
		if (w.plan == Plan::Argue && me) { p.eyes = {me->at.x, me->y + 1.6f, me->at.y}; }
		face(w, p.eyes.flat() - p.at.flat(), dt, 5);
		if (w.plan == Plan::Argue && p.act == Act::Reel && p.actTime > 0.5f) { act(w, Act::Argue); }
		if (w.left > 0) { break; }
		if (p.act == Act::Cower || p.act == Act::HandsUp) { take(w, Temper::Flees, p.eyes.flat()); } else { toVerge(w); }
		break;
	}
	case Plan::Fight: fight(w, dt); break;
	case Plan::Down:
		if (w.left <= 0) { w.plan = Plan::Up; w.left = RiseSeconds; act(w, Act::Rise); }
		break;
	case Plan::Up:
		if (w.left <= 0) { const Mover* me = player(); take(w, w.after, me ? me->at : p.at.flat() - w.side); }
		break;
	case Plan::Animal: case Plan::Gone: break;
	}
}

// ---- What they are on their way to ---------------------------------------------------------------------------------------------------------

void Crowd::Sim::newAim(Walker& w, const Scene& scene)
{
	w.left = w.rng.range(20, 60);
	const RoadNet::Edge& e = net.edges()[at_(w.on.edge)];
	if (e.rank >= 3 && scene.hour > 5 && scene.hour < 21.5f && w.rng.chance(child(w) ? 0.5f : 0.3f))
	{
		for (int way = w.on.edge * 2; way < w.on.edge * 2 + 2; ++way)
		{
			for (const int id : net.stopsOf(way))
			{
				const RoadNet::Way& o = net.ways()[at_(way)];
				const float s = net.stops()[at_(id)].s + o.enter, on = way & 1 ? e.length - s : s;
				if (std::abs(on - w.on.s) > 160) { continue; }
				w.stop = id;
				const Vec2 ends = reach(w.on.edge);
				if (ends.y - ends.x < 8) { continue; }
				w.door.from = {w.on.edge, std::clamp(on, ends.x + 3, ends.y - 3), (way & 1) == 0, true};
				if (w.on.left == w.door.from.left) { w.plan = Plan::ToStop; } else { startCross(w, Plan::ToStop); }
				w.left = 200;
				return;
			}
		}
	}
	if (doors.empty() || !w.rng.chance(0.7f)) { return; }
	for (int t = 0; t < 12; ++t)
	{
		const Door& d = *doors[at_(w.rng.below(static_cast<int>(doors.size())))];
		if (d.from.edge != w.on.edge || std::abs(d.from.s - w.on.s) > 130 || std::abs(d.from.s - w.on.s) < 4 || (child(w) && d.place.kind == PK::Office)) { continue; }
		w.door = d;
		w.again = false;
		if (d.from.left == w.on.left) { w.plan = Plan::ToDoor; } else { startCross(w, Plan::ToDoor); }
		return;
	}
}

void Crowd::Sim::stroll(Walker& w, float dt, const Scene& scene)
{
	if (w.on.edge < 0) { toVerge(w); return; }
	float speed = w.pace * (scene.rain > 0.2f && !w.p.open ? 1.35f : 1.0f);
	if (const Walker* o = w.p.with ? find(w.p.with) : nullptr)
	{
		// Behind the one they walk with, across the road too.
		const float far = length((o->p.at - w.p.at).flat());
		if (far > 9 || (o->plan != Plan::Stroll && o->plan != Plan::Cross && o->plan != Plan::ToDoor && o->plan != Plan::ToStop)) { w.p.with = 0; }
		else if (o->plan == Plan::Cross && o->on.edge == w.on.edge && o->on.left == w.on.left) { const bool again = o->again; startCross(w, Plan::Stroll); w.crossAt = std::clamp(o->crossAt + 0.7f, 0.0f, net.edges()[at_(w.on.edge)].length); w.again = again; return; }
		else if (o->plan != Plan::Cross && (o->on.edge != w.on.edge || o->on.left != w.on.left)) { w.on = o->on; w.joins = true; w.wants = false; }
		else { w.on.up = o->on.up; w.wants = false; speed = std::clamp(o->p.speed + (far - 0.95f) * 0.8f, 0.0f, 2.1f); }
	}
	if (w.wants && !w.joins) { startCross(w, Plan::Stroll); return; }
	if (w.left <= 0 && !w.p.with && !w.joins)
	{
		if (w.rng.chance(0.15f) && scene.rain < 0.2f && net.verge(w.on.edge, w.on.s, w.on.left).open)
		{
			w.plan = Plan::Stay;                              // a message, or waiting for a three-wheeler
			w.left = w.rng.range(8, 35);
			act(w, w.rng.chance(0.65f) ? Act::Phone : Act::Wait);
			return;
		}
		newAim(w, scene);
		if (w.plan != Plan::Stroll) { return; }
	}
	walkVerge(w, speed, dt);
}

/** At the counter, on the bench or through the door. A negative dt: has just come. */
void Crowd::Sim::atDoor(Walker& w, float dt)
{
	const Place& d = w.door.place;
	if (dt < 0)
	{
		w.plan = Plan::AtDoor;
		w.p.speed = w.p.sideways = 0;
		const float dice = w.rng.unit();
		if (d.kind == PK::Stall || d.kind == PK::Market || (d.kind == PK::Shop && dice < 0.4f) || (d.kind == PK::TeaShop && dice < 0.45f))
		{
			act(w, Act::Buy);
			w.left = w.rng.range(12, 45);
			++figures.served;
			return;
		}
		if (d.kind == PK::TeaShop)
		{
			w.left = w.rng.range(60, 240);
			act(w, Act::Sit);
			++figures.served;
			return;
		}
		w.aim = d.at.flat() + d.out * 0.12f;
		w.left = 4;
		act(w, Act::Walk);
		return;
	}
	if (w.p.act == Act::Walk || w.p.act == Act::Stand)
	{
		act(w, Act::Walk);
		if (go(w, w.aim, w.pace, dt) < 0.15f || w.left < 0) { w.plan = Plan::Gone; ++figures.served; }
		return;
	}
	face(w, w.p.act == Act::Sit ? d.out : d.out * -1.0f, dt, 4);
	if (w.left <= 0) { w.on = w.door.from; w.on.up = w.rng.chance(0.5f); w.plan = Plan::ToVerge; w.left = 25; w.p.watches = false; }
}

void Crowd::Sim::atStop(Walker& w, float dt)
{
	if (w.on.edge != w.door.from.edge || w.stop < 0) { w.plan = Plan::Stroll; return; }
	if (w.plan == Plan::ToStop)
	{
		if (w.on.left != w.door.from.left) { startCross(w, Plan::ToStop); return; }
		const float spread = static_cast<float>(w.p.look % 7) * 0.7f - 2.1f;
		const float gap = (w.door.from.s + spread) - w.on.s;
		if (std::abs(gap) > 0.5f && w.left > 0) { w.on.up = gap > 0; walkVerge(w, w.pace, dt); return; }
		w.plan = Plan::AtStop;
		w.left = w.rng.range(120, 420);
		w.aim = w.p.at.flat();
	}
	if (go(w, w.aim, w.pace, dt) > 0.3f) { act(w, Act::Walk); return; }
	w.p.speed = w.p.sideways = 0;
	if (w.p.act == Act::Walk || w.p.act == Act::Stand) { act(w, w.rng.chance(0.3f) ? Act::Phone : Act::Wait); }
	// They face the road and look where the bus will come from.
	const RoadNet::Stop& stop = net.stops()[at_(w.stop)];
	const Vec2 drive = net.spot(stop.way, stop.s).along, out = leftOf(drive) * -1.0f;
	face(w, w.p.act == Act::Phone ? out : normal(out - drive * 0.6f), dt, 3);
	for (const TrafficCar& c : cars)
	{
		if (!c.doors || c.id == w.bus || length(c.at.flat() - w.p.at.flat()) > 16 || (c.stop != w.stop && c.stop >= 0)) { continue; }
		w.bus = c.id;                                         // asked once for each bus: not everybody wants this one
		if (w.rng.chance(0.75f)) { w.plan = Plan::ToBus; return; }
	}
	if (w.left <= 0) { w.plan = Plan::Stroll; w.stop = -1; w.left = 30; }
}

/** People get out of a bus one after the other. */
void Crowd::Sim::buses(float dt, const Scene& scene)
{
	for (auto& [id, h] : halts) { h.open = false; }
	for (const TrafficCar& c : cars)
	{
		if (!c.doors || c.stop < 0 || length((c.at - scene.eye).flat()) > settings.radius) { continue; }
		auto [it, fresh] = halts.try_emplace(c.id);
		Halt& h = it->second;
		h.open = true;
		if (fresh) { h.left = static_cast<int>(rng.range(0, 5) * std::min(1.0f, 0.3f + peopleAt(scene.hour, scene.day))); h.next = 0.8f; }
		h.next -= dt;
		if (h.left <= 0 || h.next > 0 || static_cast<float>(walkers.size()) > static_cast<float>(settings.most) * 1.3f) { continue; }
		const Vec2 at = doorOf(c);
		if (!free(at, 0.45f)) { continue; }
		h.next = rng.range(0.9f, 1.8f);
		--h.left;
		Walker w = make(pick(scene));
		clothe(w, scene);
		const RoadNet::Stop& stop = net.stops()[at_(c.stop)];
		const RoadNet::Edge& e = net.edgeOf(stop.way);
		const RoadNet::Near n = net.nearest(at, 20);
		w.on = {stop.way >> 1, std::clamp(n.edge == stop.way >> 1 ? n.s : e.length / 2, 0.0f, e.length), (stop.way & 1) == 0, rng.chance(0.5f)};
		w.p.at = {at.x, c.at.y, at.y};
		w.p.heading = wrapped(c.heading - Pi / 2);
		w.p.door = true;
		w.plan = Plan::ToVerge;
		w.left = 25;
		w.bus = c.id;
		add(w, scene);
		++figures.alighted;
	}
	std::erase_if(halts, [](const auto& h) { return !h.second.open; });
}

// ---- Fights --------------------------------------------------------------------------------------------------------------------------------

/** Comes close, keeps the fists up, circles, and strikes now and then. */
void Crowd::Sim::fight(Walker& w, float dt)
{
	const Mover* foe = player();
	CrowdPerson& p = w.p;
	if (!foe || w.left <= 0) { toVerge(w); return; }
	const Vec2 to = foe->at - p.at.flat();
	const float far = length(to);
	if (far > 22 || std::abs(foe->y - p.at.y) > 2.5f) { toVerge(w); return; }
	p.watches = true;
	p.eyes = {foe->at.x, foe->y + 1.6f, foe->at.y};
	face(w, to, dt, 8);
	if (p.act == Act::Reel) { p.speed = p.sideways = 0; if (p.actTime > 0.5f) { act(w, Act::Guard); } return; }
	if (p.act == Act::Strike)
	{
		p.speed = p.sideways = 0;
		p.lands = p.actTime >= BlowLands && p.actTime - dt < BlowLands && far < ArmsLength;
		if (p.actTime > BlowTakes) { act(w, Act::Guard); w.blow = w.rng.range(0.8f, 2.2f); }
		return;
	}
	w.blow -= dt;
	if (far > ArmsLength)
	{
		const float speed = far > 4 ? 4.2f : 1.6f;
		if (wallBetween(p.at.flat(), p.at.flat() + normal(to) * 0.7f, p.at.y)) { p.speed = 0; w.left -= dt * 6; return; }
		act(w, far > 4 ? Act::Run : Act::Guard);
		go(w, foe->at - normal(to) * 1.0f, speed, dt);
		return;
	}
	act(w, Act::Guard);
	if (w.blow <= 0) { act(w, Act::Strike); return; }
	const Vec2 round = leftOf(normal(to)) * w.circle;
	if (w.rng.chance(dt * 0.4f) || wallBetween(p.at.flat(), p.at.flat() + round * 0.5f, p.at.y)) { w.circle = -w.circle; }
	const float back = far < 0.8f ? -0.8f : 0.0f;
	p.at.x += (round.x * 0.55f + normal(to).x * back) * dt;
	p.at.z += (round.y * 0.55f + normal(to).y * back) * dt;
	p.speed = back;
	p.sideways = 0.55f * w.circle;
}
}
