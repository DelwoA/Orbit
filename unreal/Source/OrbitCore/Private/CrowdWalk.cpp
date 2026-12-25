#include "CrowdSim.h"

#include <algorithm>

namespace orbit
{
namespace
{
using Plan = Walker::Plan;
size_t at_(int i) { return static_cast<size_t>(i); }
}

/** Where one walks on the verge. On a pavement there is room to choose; beside a wall one walks on the edge of the road. */
Vec3 Crowd::Sim::point(const OnVerge& on, float lane) const
{
	const RoadNet::Verge v = net.verge(on.edge, on.s, on.left);
	return net.beside(on.edge, on.s, on.left, v.paved ? lane * 0.3f : v.open ? -0.08f - std::abs(lane) * 0.1f : -0.25f);
}

OnVerge Crowd::Sim::ahead(const Walker& w, float metres) const
{
	OnVerge on = w.on;
	on.s = std::clamp(on.s + (on.up ? metres : -metres), 0.0f, net.edges()[at_(on.edge)].length);
	return on;
}

void Crowd::Sim::act(Walker& w, Act a)
{
	if (w.p.act == a) { return; }
	w.p.act = a;
	w.p.actTime = 0;
}

void Crowd::Sim::face(Walker& w, Vec2 along, float dt, float rate)
{
	if (dot(along, along) < 1e-6f) { return; }
	const float to = wrapped(angleOf(along) - w.p.heading);
	w.p.heading = wrapped(w.p.heading + std::clamp(to, -rate * dt, rate * dt));
}

void Crowd::Sim::ground(Walker& w, const Scene& scene) const
{
	if (scene.ground) { w.p.at.y = scene.ground(w.p.at.flat()); }
	else if (w.on.edge >= 0) { w.p.at.y = net.beside(w.on.edge, w.on.s, w.on.left).y; }
}

/** What somebody notices a few times a second: who is close, and whether something is about to run into them. */
void Crowd::Sim::look(int i, const Scene& scene)
{
	Walker& w = walkers[at_(i)];
	const Vec2 at = w.p.at.flat();
	w.nextLook = length(at - scene.eye.flat()) < 50 ? 0.15f : 0.35f;
	w.nears = w.carsNear = 0;
	for (int k = 0; k < static_cast<int>(walkers.size()) && w.nears < static_cast<int>(w.near.size()); ++k)
	{
		const Vec2 d = walkers[at_(k)].p.at.flat() - at;
		if (k != i && dot(d, d) < 2.2f * 2.2f && walkers[at_(k)].p.act != Act::Fly) { w.near[at_(w.nears++)] = k; }
	}
	// Where two roads run side by side, the verge of one can lie on the other: then go to the verge of that one.
	if (w.plan == Plan::Stroll && !w.joins && !w.out && net.gap(at, 2) < -0.8f && verge(at).edge != w.on.edge) { toVerge(w); }
	const bool still = w.plan == Plan::Down || w.plan == Plan::Up || isBird(w.p.kind);
	for (int k = 0; k < static_cast<int>(movers.size()); ++k)
	{
		const Mover& m = movers[at_(k)];
		const Vec2 d = at - m.at;
		const float far = dot(d, d), reach = m.half.x + 2.5f + m.fast * 1.3f;
		if (far > reach * reach || std::abs(m.y - w.p.at.y) > 3) { continue; }
		if (far < (m.half.x + 2.5f) * (m.half.x + 2.5f) && w.carsNear < static_cast<int>(w.cars.size())) { w.cars[at_(w.carsNear++)] = k; }
		if (m.fast < 2 || still || w.jump > 0) { continue; }
		// Out of the way of what comes: across its path, to the side one is on already.
		const Vec2 u = m.speed * (1 / m.fast);
		const float on = dot(d, u) - m.half.x, aside = dot(d, leftOf(u)), wide = m.player ? 0.55f : m.half.y + 0.32f;
		if (on > -m.half.x && on < m.fast * 1.1f && std::abs(aside) < wide)
		{
			w.side = leftOf(u) * (aside < 0 ? -1.0f : 1.0f);
			w.jump = (wide - std::abs(aside)) / 2.6f + 0.15f;
			w.glance = 1.5f;
			w.p.eyes = {m.at.x, m.y + 1.2f, m.at.y};
			w.p.watches = true;
			++figures.jumped;
		}
	}
}

/** One stretch of the way to a place, round people and vehicles. Returns how many metres are left. */
float Crowd::Sim::go(Walker& w, Vec2 to, float speed, float dt)
{
	const Vec2 at = w.p.at.flat(), gap = to - at;
	const float far = length(gap);
	if (far < 0.02f || speed <= 0) { w.p.speed = w.p.sideways = 0; return far; }
	const Vec2 dir = gap * (1 / far);
	Vec2 way = dir;
	for (int k = 0; k < w.nears; ++k)
	{
		const Walker& o = walkers[at_(w.near[at_(k)])];
		const Vec2 d = o.p.at.flat() - at;
		const float l = length(d);
		if (l < 0.01f) { way = way + turned(w.circle * 1.5f + w.p.heading); continue; }
		if (l < 0.55f) { way = way - d * ((0.55f - l) * 4 / l); }
		// Whoever comes towards us or is slower is passed on one side.
		const float on = dot(d, dir), aside = dot(d, leftOf(dir));
		if (on > 0 && on < 1.8f && std::abs(aside) < 0.55f && dot(turned(o.p.heading), dir) * o.p.speed < speed * 0.8f && far > on) { way = way + leftOf(dir) * ((aside > 0.05f ? -1.0f : 1.0f) * 0.6f * (1.2f - on * 0.5f)); }
	}
	Vec2 step = normal(way) * std::min(speed * dt, far);
	w.round -= dt;
	/** How deep a place lies inside the vehicles, all but one of them. */
	const auto inside = [&](Vec2 place, int but)
	{
		float sum = 0;
		for (int k = 0; k < w.carsNear; ++k)
		{
			if (k == but || w.cars[at_(k)] >= static_cast<int>(movers.size())) { continue; }
			const Mover& m = movers[at_(w.cars[at_(k)])];
			const Vec2 d = place - m.at;
			sum += std::max(std::min(m.half.x + 0.3f - std::abs(dot(d, m.along)), m.half.y + 0.3f - std::abs(dot(d, leftOf(m.along)))), 0.0f);
		}
		return sum;
	};
	const Vec2 straight = step;
	float least = 1e9f;
	for (int k = 0; k < w.carsNear; ++k)
	{
		if (w.cars[at_(k)] >= static_cast<int>(movers.size())) { continue; }
		const Mover& m = movers[at_(w.cars[at_(k)])];
		const Vec2 half = m.half + Vec2{0.3f, 0.3f}, next = at + straight - m.at, l = leftOf(m.along);
		const float x = dot(next, m.along), y = dot(next, l), inX = half.x - std::abs(x), inY = half.y - std::abs(y);
		if (inX <= 0 || inY <= 0) { continue; }
		// Round it, always the same way as long as one touches it, else one would go to and fro at a corner. The other way after a while.
		const Vec2 n = inY < inX ? l * (y > 0 ? 1.0f : -1.0f) : m.along * (x > 0 ? 1.0f : -1.0f);
		if (w.round <= 0) { w.rounds = 0; if (std::abs(dot(leftOf(n), dir)) > 0.1f) { w.circle = dot(leftOf(n), dir) > 0 ? 1.0f : -1.0f; } }
		w.round = 1.2f;
		if ((w.rounds += dt) > 9) { w.rounds = 0; w.circle = -w.circle; }
		// Between two vehicles only one of the two ways leads out: the one that does not go into the other.
		// Beside one that creeps along in a queue one waits till it is past: who walked round it would go out into the road with it.
		const float pace = m.fast > 0.3f ? 0 : speed;
		const Vec2 along = leftOf(n) * (w.circle * pace * dt) + n * std::min(std::min(inX, inY), speed * dt);
		const float deep = inside(at + along, k);
		if (deep < least) { least = deep; step = along; }
	}
	w.p.at.x += step.x;
	w.p.at.z += step.y;
	const float v = dt > 0 ? length(step) / dt : 0;
	w.p.speed = v;
	w.p.sideways = 0;
	face(w, step, dt);
	return far - speed * dt;
}

/** From where to where the verge of an edge can be walked: between the junctions at its ends. */
Vec2 Crowd::Sim::reach(int edge) const
{
	const float l = net.edges()[at_(edge)].length;
	Vec2 out{0, l};
	for (const RoadNet::Leg& leg : net.legs(net.ways()[at_(edge * 2 + 1)].to)) { if (leg.edge == edge && !leg.back) { out.x = std::min(leg.trim, l); } }
	for (const RoadNet::Leg& leg : net.legs(net.ways()[at_(edge * 2)].to)) { if (leg.edge == edge && leg.back) { out.y = std::max(l - leg.trim, 0.0f); } }
	return out;
}

/** Along the verge, and round the corner at its end. */
void Crowd::Sim::walkVerge(Walker& w, float speed, float dt)
{
	const RoadNet::Edge& e = net.edges()[at_(w.on.edge)];
	act(w, speed > 2.2f ? Act::Run : Act::Walk);
	// No way through, for example where several people meet at the corner of a bus that waits: turn back.
	const Vec2 at = w.p.at.flat();
	if (length(at - w.since) > 2.5f) { w.since = at; w.tried = 0; }
	else if ((w.tried += dt) > 8 && w.plan == Plan::Stroll) { w.tried = 0; w.joins = false; w.on.up = !w.on.up; }
	if (w.joins)
	{
		if (go(w, point(w.on, w.lane).flat(), speed, dt) < 0.3f) { w.joins = false; }
		return;
	}
	// The end of the verge: where the roads part, or the end of the road.
	const Vec2 ends = reach(w.on.edge);
	const float rest = w.on.up ? ends.y - w.on.s : w.on.s - ends.x;
	if (rest < 0.3f)
	{
		if (w.plan != Plan::Flee) { w.plan = Plan::Stroll; }     // what they wanted lies behind the corner
		w.p.speed = 0;
		corner(w, net.ways()[at_(w.on.edge * 2 + (w.on.up ? 0 : 1))].to);
		return;
	}
	go(w, point(ahead(w, 1.3f), w.lane).flat(), speed, dt);
	OnVerge a = w.on, b = w.on;
	a.s = std::max(w.on.s - 0.5f, 0.0f);
	b.s = std::min(w.on.s + 0.5f, e.length);
	const Vec2 t = (point(b, w.lane) - point(a, w.lane)).flat() * (1 / std::max(b.s - a.s, 0.01f)), off = w.p.at.flat() - point(w.on, w.lane).flat();
	w.on.s = std::clamp(w.on.s + std::clamp(dot(off, t) / std::max(dot(t, t), 0.05f), -0.5f, 0.5f), 0.0f, e.length);
}

/** Round the corner to the next road, without crossing one. There somebody who wants to go straight on crosses it. */
void Crowd::Sim::corner(Walker& w, int junction)
{
	const std::span<const RoadNet::Leg> legs = net.legs(junction);
	const int many = static_cast<int>(legs.size());
	int at = -1;
	for (int k = 0; k < many; ++k) { if (legs[at_(k)].edge == w.on.edge && legs[at_(k)].back == w.on.up) { at = k; } }
	if (at < 0) { w.on.up = !w.on.up; return; }
	const int rank = net.edges()[at_(w.on.edge)].rank;
	// Left and right as seen from the junction. The left side of a leg belongs to the same corner as the right side of the one before it.
	const bool outLeft = legs[at_(at)].back ? !w.on.left : w.on.left;
	const RoadNet::Leg& to = legs[at_((at + (outLeft ? many - 1 : 1)) % many)];
	const RoadNet::Edge& e = net.edges()[at_(to.edge)];
	OnVerge next;
	next.edge = to.edge;
	next.left = to.back ? outLeft : !outLeft;
	next.up = !to.back;
	next.s = std::clamp(to.back ? e.length - to.trim - 0.4f : to.trim + 0.4f, 0.0f, e.length);
	const bool room = !e.elevated && e.rank < 6 && (e.rank < 3 || net.verge(next.edge, next.s, next.left).open);
	if (!room || net.gap(point(next).flat(), 2) < -0.5f || length((point(next) - w.p.at).flat()) > 13) { w.on.up = !w.on.up; return; }
	w.on = next;
	w.joins = true;
	w.wants = many > 1 && w.plan != Plan::Flee && w.rng.chance(e.rank <= 2 && rank > e.rank ? 0.85f : e.rank >= 4 ? 0.14f : 0.35f);
	w.again = w.wants;
}

/** To the other side of the road, at the crossing when one is near. */
void Crowd::Sim::startCross(Walker& w, Plan then)
{
	const RoadNet::Edge& e = net.edges()[at_(w.on.edge)];
	w.then = then;
	w.plan = Plan::Cross;
	w.out = w.zebra = w.wants = false;
	w.waited = 0;
	w.crossAt = w.on.s;
	float best = e.rank >= 4 ? 45.0f : e.rank == 3 ? 25.0f : 0.0f;
	for (const int c : net.crossingsOf(w.on.edge))
	{
		const RoadNet::Crossing& o = net.crossings()[at_(c)];
		const float far = std::abs(o.s - w.on.s);
		if (far < best) { best = far; w.crossAt = std::clamp(o.s + w.lane * 0.9f, 0.0f, e.length); w.zebra = o.zebra; }
	}
}

/** Where one arrives on the other side. A divided road is two edges with no room between them: one goes on over the second. Edge -1: no way over. */
OnVerge Crowd::Sim::landing(const Walker& w) const
{
	OnVerge on = w.on;
	on.left = !on.left;
	const Vec2 dir = normal((point(on) - point(w.on)).flat());
	for (int k = 0; k < 3; ++k)
	{
		const Vec2 p = point(on).flat();
		if (net.gap(p, 2) > -0.5f) { return on; }
		const RoadNet::Near n = net.nearest(p + dir * (1.0f + static_cast<float>(k)), 10);
		if (n.edge < 0 || n.edge == on.edge) { break; }
		OnVerge a{n.edge, n.s, true, on.up}, b{n.edge, n.s, false, on.up};
		on = dot((point(a) - point(b)).flat(), dir) > 0 ? a : b;
	}
	on.edge = -1;
	return on;
}

/** Whether nobody would drive into somebody who walks from here to there now. */
bool Crowd::Sim::roadFree(const Walker& w, Vec2 from, Vec2 to, float speed) const
{
	const float far = length(to - from), time = far / speed;
	const Vec2 dir = normal(to - from);
	for (const Mover& m : movers)
	{
		if (m.fast < 0.5f || m.player || std::abs(m.y - w.p.at.y) > 3) { continue; }
		const float away = length(m.at - from) - m.half.x;
		if (away > (m.fast + speed) * (time + 1) + 3) { continue; }
		// At a zebra, and after a long wait anywhere, one trusts them to brake when they can.
		if ((w.zebra || w.waited > 12) && away > m.fast * m.fast / 5 + 5) { continue; }
		for (float t = 0; t < time + 0.4f; t += 0.3f)
		{
			const Vec2 d = from + dir * std::min(speed * t, far) - (m.at + m.speed * t);
			if (std::abs(dot(d, m.along)) < m.half.x + 0.8f + m.fast * 0.25f && std::abs(dot(d, leftOf(m.along))) < m.half.y + 0.55f) { return false; }
		}
	}
	return true;
}

void Crowd::Sim::cross_(Walker& w, float dt)
{
	const RoadNet::Edge& e = net.edges()[at_(w.on.edge)];
	if (!w.out && std::abs(w.on.s - w.crossAt) > 0.5f)
	{
		w.on.up = w.crossAt > w.on.s;
		act(w, Act::Walk);
		const float before = w.on.s;
		go(w, point(ahead(w, 0.9f), w.lane).flat(), w.pace, dt);
		w.on.s += std::clamp(w.p.speed * dt, 0.0f, std::abs(w.crossAt - before)) * (w.on.up ? 1.0f : -1.0f);
		return;
	}
	if (!w.out && w.waited <= 0)
	{
		w.other = landing(w);
		// Another road on the other side: only those who just walk along can go there.
		if (w.other.edge < 0 || (w.other.edge != w.on.edge && w.then != Plan::Stroll)) { w.plan = Plan::Stroll; w.again = false; w.left = std::max(w.left, 10.0f); return; }
	}
	const Vec2 to = point(w.other, w.lane).flat(), at = w.p.at.flat();
	const float speed = std::max(w.pace * 1.15f, 1.2f), rest = length(to - at);
	w.p.crosses = true;
	w.waited += dt;
	if (!w.out)
	{
		w.p.speed = w.p.sideways = 0;
		act(w, Act::Stand);
		face(w, to - at, dt);
		// First to the right, where the nearest ones come from, then to the left.
		const Vec2 right = leftOf(normal(to - at)) * (std::fmod(w.waited, 2.4f) < 1.4f ? -1.0f : 1.0f);
		w.p.watches = true;
		w.p.eyes = {at.x + right.x * 15 + (to.x - at.x) * 0.3f, w.p.at.y + 1.3f, at.y + right.y * 15 + (to.y - at.y) * 0.3f};
		if (w.waited > 45) { w.plan = w.then == Plan::ToDoor || w.then == Plan::ToStop ? Plan::Stroll : w.then; w.p.crosses = w.p.watches = false; w.again = false; return; }
		if (w.waited < 0.6f + (e.rank >= 3 ? 0.8f : 0.0f) || !roadFree(w, at, to, speed)) { return; }
		w.out = true;
		w.p.watches = false;
		++figures.crossed;
	}
	// On the road: let somebody pass who does not stop, but never stand in front of them.
	const Vec2 dir = normal(to - at);
	const bool safe = rest < 0.9f || roadFree(w, at, at + dir * std::min(rest, 1.7f), speed);
	if (!safe && roadFree(w, at, at + dir * 0.05f, speed) && net.gap(at, 3) < -0.5f) { act(w, Act::Stand); w.p.speed = 0; return; }
	act(w, safe ? Act::Walk : Act::Run);
	if (go(w, to, safe ? speed : 3.2f, dt) > 0.25f) { return; }
	w.on.up = w.other.edge == w.on.edge && w.again ? !w.on.up : w.rng.chance(0.5f);
	w.other.up = w.on.up;
	w.on = w.other;
	w.again = w.out = w.p.crosses = false;
	w.plan = w.then;
	if (w.plan == Plan::ToDoor) { w.on.up = w.door.from.s > w.on.s; }
}
}
