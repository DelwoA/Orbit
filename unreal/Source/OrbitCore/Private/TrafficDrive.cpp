#include "TrafficSim.h"

#include <algorithm>

namespace orbit
{
namespace
{
using K = vehicle::Kind;
using B = Body::Kind;
constexpr float Step = 2.5f;                                  // metres between the places a driver looks at
constexpr float Never = 1e9f;
size_t at_(int i) { return static_cast<size_t>(i); }

bool moves(B k) { return k == B::Driver; }
bool stands(B k) { return k == B::Parked || k == B::Thing || k == B::Vehicle; }
bool walks(B k) { return k == B::Person || k == B::Player; }
bool isLong(const Driver& d) { return d.half.x > 2.6f; }
float steepest(const Driver& d) { return isLong(d) ? 0.17f : d.half.y < 0.5f ? 0.42f : d.car.kind == K::Tuktuk ? 0.34f : 0.27f; }        // metres aside for each metre ahead
}

// ---- The way ahead ------------------------------------------------------------------------------------------------------------------------

RoadNet::Spot Traffic::Sim::along(const Driver& d, float s, int* at) const
{
	int k = 0;
	while (k + 1 < d.pieces && s > net.piece(d.path[at_(k)]).length) { s -= net.piece(d.path[at_(k)]).length; ++k; }
	if (at) { *at = k; }
	return net.spot(d.path[at_(k)], s);
}

int Traffic::Sim::choose(Driver& d, int way)
{
	const std::span<const RoadNet::Turn> turns = net.turnsOf(way);
	const bool big = d.car.kind == K::Bus || d.car.kind == K::Lorry;
	std::array<float, 24> weight{};
	float all = 0;
	const size_t many = std::min(turns.size(), weight.size());
	for (size_t i = 0; i < many; ++i)
	{
		const RoadNet::Turn& t = turns[i];
		const RoadNet::Edge& e = net.edgeOf(t.to);
		float w = (1 + 2 * static_cast<float>(e.rank)) * (t.bend == RoadNet::Bend::Straight ? 2.5f : 1.0f);
		if (d.car.role == TrafficRole::Bread) { w = e.rank <= 2 ? 6.0f : 1.0f; }
		if (big && e.rank < 3) { w *= e.rank == 2 ? 0.05f : 0.002f; }
		if (e.width < 4 && d.half.y > 0.8f) { w *= 0.3f; }
		if (net.junctions()[at_(net.ways()[at_(t.to)].to)].legs == 1) { w *= big ? 0.001f : e.length < 40 ? 0.01f : 0.06f; }
		weight[i] = w;
		all += w;
	}
	float at = d.rng.unit() * all;
	for (size_t i = 0; i < many; ++i) { at -= weight[i]; if (at <= 0) { return net.ways()[at_(way)].firstTurn + static_cast<int>(i); } }
	return net.ways()[at_(way)].firstTurn;
}

void Traffic::Sim::extend(Driver& d, float need)
{
	float have = -d.s;
	for (int k = 0; k < d.pieces; ++k) { have += net.piece(d.path[at_(k)]).length; }
	while (have < need && d.pieces + 2 <= MostPieces)
	{
		const int last = d.path[at_(d.pieces - 1)];
		int turn = -1;
		if (net.isTurn(last))
		{
			const int to = net.turns()[at_(net.turnOf(last))].to;
			d.path[at_(d.pieces)] = to;
			d.granted[at_(d.pieces++)] = false;
			have += net.piece(to).length;
			continue;
		}
		if (!net.ways()[at_(last)].turns) { return; }
		turn = choose(d, last);
		d.path[at_(d.pieces)] = net.pieceOfTurn(turn);
		d.granted[at_(d.pieces++)] = false;
		have += net.piece(net.pieceOfTurn(turn)).length;
		d.path[at_(d.pieces)] = net.turns()[at_(turn)].to;
		d.granted[at_(d.pieces++)] = false;
		have += net.piece(d.path[at_(d.pieces - 1)]).length;
		if (net.turns()[at_(turn)].bend == RoadNet::Bend::Back) { return; }
	}
}

/** What the driver notices, several times a second: the road, everybody near it, and what to do about them. */
void Traffic::Sim::look(int i, const Scene& scene)
{
	Driver& d = drivers[at_(i)];
	const float v = d.speed, far = length(d.axle - scene.eye.flat());
	d.age = d.gone = 0;
	d.nextLook = far < 100 ? 0.10f : far < 180 ? 0.15f : 0.24f;
	const float reach = std::clamp(v * v / 3 + v * 1.5f + 18, 25.0f, 78.0f);
	extend(d, reach + 10);

	std::array<Vec2, 34> place, way;
	int many = std::min(static_cast<int>(reach / Step) + 1, 34);
	float s = d.s;
	int k = 0;
	d.roadSpeed = d.top;
	for (int j = 0; j < many; ++j, s += Step)
	{
		while (s > net.piece(d.path[at_(k)]).length && k + 1 < d.pieces) { s -= net.piece(d.path[at_(k)]).length; ++k; }
		if (s > net.piece(d.path[at_(k)]).length + Step) { many = j; break; }
		const RoadNet::Spot q = net.spot(d.path[at_(k)], s);
		place[at_(j)] = q.at.flat();
		way[at_(j)] = q.along;
		const int on = net.isTurn(d.path[at_(k)]) ? net.turns()[at_(net.turnOf(d.path[at_(k)]))].to : d.path[at_(k)];
		const float cap = std::min(q.speed * d.bends, net.ways()[at_(on)].limit * d.pace);
		d.roadSpeed = std::min(d.roadSpeed, std::sqrt(cap * cap + 3.2f * static_cast<float>(j) * Step));
	}
	d.roadSpeed *= 1 - 0.16f * wet;

	d.seens = d.closes = 0;
	const auto note = [&](const Seen& o)
	{
		int at = d.seens;
		if (at == static_cast<int>(d.seen.size())) { if (o.s0 >= d.seen.back().s0) { return; } --at; } else { ++d.seens; }
		while (at > 0 && d.seen[at_(at - 1)].s0 > o.s0) { d.seen[at_(at)] = d.seen[at_(at - 1)]; --at; }
		d.seen[at_(at)] = o;
	};
	for (int b = 0; b < static_cast<int>(bodies.size()); ++b)
	{
		const Body& o = bodies[at_(b)];
		const Vec2 to = o.at - d.axle;
		const float r2 = dot(to, to), most = reach + 6 + o.reach;
		if (r2 > most * most || b == i || std::abs(o.y - d.height) > 3.5f) { continue; }
		const float close = d.back + o.reach + 1.5f + (v + length(o.speed)) * 0.35f;
		if (r2 < close * close && !walks(o.kind) && d.closes < static_cast<int>(d.close.size())) { d.close[at_(d.closes++)] = b; }
		const auto project = [&](Vec2 at, float halfLong)
		{
			int best = 0;
			float least = Never;
			for (int j = 0; j < many; ++j)
			{
				const Vec2 g = at - place[at_(j)];
				const float l = dot(g, g);
				if (l < least) { least = l; best = j; }
			}
			const Vec2 u = way[at_(best)], l = leftOf(u), g = at - place[at_(best)];
			const float on = dot(g, u), aside = dot(g, l);
			if (on < (best == 0 ? -28.0f : -Step) || on > Step * 2 || (best == many - 1 && on > Step)) { return; }
			const float c = std::abs(dot(o.along, u)), n = std::abs(cross(o.along, u));
			const float ex = c * halfLong + n * o.half.y, ey = n * halfLong + c * o.half.y, at_s = static_cast<float>(best) * Step + on;
			if (std::abs(aside) - ey > 7) { return; }
			note({at_s - ex, at_s + ex, aside - ey, aside + ey, dot(o.speed, u), dot(o.speed, l), b});
		};
		// A long vehicle that stands across is three short ones, or it would take up far more road than it does.
		if (o.half.x > 1.6f && std::abs(cross(o.along, d.nose)) > 0.2f) { for (const float t : {-0.667f, 0.0f, 0.667f}) { project(o.at + o.along * (o.half.x * t), o.half.x / 3); } }
		else { project(o.at, o.half.x); }
	}

	d.stopAt = Never;
	d.yields = -1;
	d.why = Driver::Why::Free;
	d.margin = d.squeeze ? 0.05f : (d.half.y < 0.5f ? 0.18f : 0.24f) + std::min(v, 12.0f) * 0.018f;
	claimTurns(i, scene);
	yieldToWalkers(i);
	callStops(i, scene);
	if (d.held > 0) { const float x = v * v / 6; if (x < d.stopAt) { d.stopAt = x; d.why = Driver::Why::Call; } }
	choosePlace(i, scene);
}

// ---- Junctions ----------------------------------------------------------------------------------------------------------------------------

/** Lets this driver into the junctions ahead one after the other, as far as the others there allow it. */
void Traffic::Sim::claimTurns(int i, const Scene& scene)
{
	Driver& d = drivers[at_(i)];
	const bool before = d.refused;
	d.refused = false;
	float start = -d.s;                                       // of the piece, from the front axle
	for (int k = 0; k < d.pieces; ++k)
	{
		const int p = d.path[at_(k)];
		const float l = net.piece(p).length;
		if (!net.isTurn(p))
		{
			if (!net.ways()[at_(p)].turns && !leaves(p)) { d.stopAt = std::min(d.stopAt, start + l - d.front - 0.5f); }       // no way on
			start += l;
			continue;
		}
		if (k == 0) { letPass(i, net.turnOf(p), start); start += l; continue; }
		const RoadNet::Turn& t = net.turns()[at_(net.turnOf(p))];
		const int from = d.path[at_(k - 1)];
		const RoadNet::Way& w = net.ways()[at_(from)];
		const float x = start - (net.piece(from).length - w.stop) - d.front;                            // front bumper to the stop line
		if (t.bend == RoadNet::Bend::Back && t.to == (from ^ 1))
		{
			float here = start - d.front - (d.half.y < 0.5f ? 1.0f : 3.0f);
			for (int n = 0; n < d.seens; ++n) { const Body& b = bodies[at_(d.seen[at_(n)].body)]; if (moves(b.kind) && d.seen[at_(n)].s0 > d.front && drivers[at_(d.seen[at_(n)].body)].move != Driver::Move::None) { here = std::min(here, d.seen[at_(n)].s0 - d.front - 5); } }
			here = std::max(here, 0.0f);
			if (here < d.stopAt) { d.stopAt = here; d.why = Driver::Why::Turning; }
			break;
		}
		if (d.granted[at_(k)])
		{
			const bool red = w.turn >= 0 && x > 0 && RoadNet::light(w.turn, w.ahead, scene.clock) != 2 && x > d.speed * d.speed / 6.5f + 0.4f;
			const bool stuck = x > 1 && d.still > 2.5f;
			if (!red && !stuck) { letPass(i, net.turnOf(p), start); start += l; continue; }
			d.granted[at_(k)] = false;
			std::erase_if(claims, [&](const Claim& c) { return c.driver == i && c.turn == net.turnOf(p); });
		}
		// Junctions so close together that one would stand on the first while waiting for the second are passed as one.
		int last = k;
		float next = start;
		std::array<float, MostPieces> starts{};
		starts[at_(k)] = start;
		Answer answer = mayGo(i, k, start, x, false, scene);
		while (answer == Answer::Yes && last + 2 < d.pieces && net.piece(d.path[at_(last + 1)]).length < d.front + d.back + 1.5f)
		{
			next += net.piece(d.path[at_(last)]).length + net.piece(d.path[at_(last + 1)]).length;
			const RoadNet::Turn& n = net.turns()[at_(net.turnOf(d.path[at_(last + 2)]))];
			if (net.ways()[at_(n.from)].turn >= 0 || n.bend == RoadNet::Bend::Back) { break; }
			last += 2;
			starts[at_(last)] = next;
			if (!d.granted[at_(last)]) { answer = mayGo(i, last, next, x, true, scene); }
		}
		if (answer == Answer::Yes && !roomBeyond(i, net.turnOf(d.path[at_(last)]))) { answer = Answer::No; }
		if (answer == Answer::No && x < d.stopAt) { d.stopAt = x; if (d.why != Driver::Why::Light) { d.why = Driver::Why::Line; } }
		if (answer != Answer::Yes) { break; }
		for (int n = k; n <= last; n += 2)
		{
			if (d.granted[at_(n)]) { continue; }
			d.granted[at_(n)] = true;
			const int granted = net.turnOf(d.path[at_(n)]);
			claims.push_back({granted, net.turns()[at_(granted)].junction, i, d.front - starts[at_(n)], -starts[at_(n)] - d.back, d.speed});
		}
		start += l;
	}
	if (!d.refused)
	{
		if (d.speed > 1) { d.waited = 0; }
		if (before) { std::erase_if(waiters, [&](const Waiter& w) { return w.driver == i; }); }
	}
}

/** Whether the junctions let this driver take a turn that begins `start` metres ahead; x is what is left to the line where one would wait. */
Traffic::Sim::Answer Traffic::Sim::mayGo(int i, int at, float start, float x, bool chained, const Scene& scene)
{
	Driver& d = drivers[at_(i)];
	const int turn = net.turnOf(d.path[at_(at)]);
	const RoadNet::Turn& t = net.turns()[at_(turn)];
	const RoadNet::Way& w = net.ways()[at_(t.from)];
	const std::span<const RoadNet::Clash> clashes = net.clashes(t);
	const float v = d.speed;
	const bool lit = w.turn >= 0;
	bool minor = false;
	for (const RoadNet::Clash& c : clashes) { minor |= c.first == RoadNet::First::Theirs; }
	if (!chained)
	{
		if (x < -1.5f) { return Answer::Yes; }                 // over the line already: clear the junction
		if (x > (minor && !lit ? v * v / 4.6f + 3 : v * v / 3.4f + 7)) { return Answer::Later; }
	}
	if (lit)
	{
		// At amber, and in the moment when everybody has red, the ones who turn right and waited through the whole green go at last.
		int colour = RoadNet::light(w.turn, w.ahead, scene.clock);
		if (colour == 0 && d.waited > 5 && x < 2.5f && RoadNet::light(w.turn, w.ahead, scene.clock - 1.6f) != 0) { colour = 1; }
		if (colour == 0 || (colour == 1 && x > v * v / 7 + 0.3f && !(d.waited > 5 && x < 2.5f))) { d.why = Driver::Why::Light; return Answer::No; }
	}
	const auto refuse = [&]
	{
		if (x < 5)
		{
			d.refused = true;
			const auto it = std::find_if(waiters.begin(), waiters.end(), [&](const Waiter& o) { return o.driver == i; });
			const Waiter me{turn, t.junction, i, d.waited};
			if (it == waiters.end()) { waiters.push_back(me); } else { *it = me; }
		}
		return Answer::No;
	};
	if (const int by = besideMe(i, turn, start)) { d.yields = by - 1; return refuse(); }
	// Somebody at the same line has waited long because others kept passing beside it: it goes first.
	for (const Waiter& o : waiters)
	{
		if (o.driver == i || o.junction != t.junction || net.turns()[at_(o.turn)].from != t.from || o.waited < 12 || o.waited <= d.waited || x < v * v / 5 + 1) { continue; }
		d.yields = o.driver;
		return Answer::No;
	}
	if (clashes.empty() && !lit) { return Answer::Yes; }

	// Whoever stands before me at the line goes first.
	for (int k = 0; k < d.seens && !chained; ++k)
	{
		const Seen& o = d.seen[at_(k)];
		if (o.s0 < d.front - 0.5f || o.s0 > x + d.front || o.v > 2.5f || !moves(bodies[at_(o.body)].kind)) { continue; }
		if (o.lo > d.off + d.half.y + 0.1f || o.hi < d.off - d.half.y - 0.1f) { continue; }
		if (std::none_of(claims.begin(), claims.end(), [&](const Claim& c) { return c.driver == o.body && c.junction == t.junction; })) { return Answer::No; }
	}

	const float rearOut = start + d.back, gain = d.accel * 0.8f;
	const auto clashWith = [&](int other) -> const RoadNet::Clash* { for (const RoadNet::Clash& c : clashes) { if (c.turn == other) { return &c; } } return nullptr; };
	bool refused = false;
	for (const Claim& c : claims)
	{
		if (c.junction != t.junction || c.driver == i || c.turn == turn) { continue; }
		const RoadNet::Clash* clash = clashWith(c.turn);
		if (!clash || c.rear > clash->theirTo + 0.4f) { continue; }
		const bool joins = net.turns()[at_(c.turn)].to == t.to;
		if (joins && c.front > clash->theirFrom && c.speed > 1.5f && (start + clash->from - d.front) / std::max(v, 2.0f) > (clash->theirTo - c.rear) / c.speed * 0.5f) { continue; }       // I come in behind them
		const float distance = rearOut + clash->to, mine = (std::sqrt(v * v + 2 * gain * distance) - v) / gain;
		const float theirs = (clash->theirFrom - c.front) / std::max(c.speed, 2.0f);
		const float spare = d.waited > 8 ? 0.4f : 1.4f - d.nerve * 0.6f;
		if (theirs > mine + spare || (d.squeeze && c.speed < 0.3f)) { continue; }
		refused = true;
		d.yields = c.driver;
		break;
	}
	if (!refused)
	{
		// Somebody has waited for a long time to get through here: let them.
		for (const Waiter& o : waiters)
		{
			if (o.junction != t.junction || o.driver == i || o.waited < 6 || o.waited <= d.waited) { continue; }
			const RoadNet::Clash* clash = clashWith(o.turn);
			if (!clash || clash->first == RoadNet::First::Theirs || x < v * v / 5 + 1) { continue; }
			if (o.waited > 14 || d.courtesy > 1.15f - o.waited / 16) { refused = true; break; }
		}
	}
	return refused ? refuse() : Answer::Yes;
}

/** Two do not enter a junction side by side when they would get in each other's way on it: one goes first. Who that is, plus one, or 0. */
int Traffic::Sim::besideMe(int i, int turn, float start) const
{
	const Driver& d = drivers[at_(i)];
	const RoadNet::Turn& t = net.turns()[at_(turn)];
	const auto side = [](RoadNet::Bend b) { return b == RoadNet::Bend::Left ? 1 : b == RoadNet::Bend::Straight ? 0 : -1; };
	for (const Claim& c : claims)
	{
		const RoadNet::Turn& o = net.turns()[at_(c.turn)];
		const Driver& other = drivers[at_(c.driver)];
		if (c.driver == i || o.from != t.from || (d.half.y < 0.5f && other.half.y < 0.5f)) { continue; }
		if (c.rear > d.front - start + 0.3f || c.front < -start - d.back) { continue; }        // ahead or behind
		const bool leftOfIt = d.off > other.off;
		if (c.turn == turn && net.ways()[at_(t.from)].lanes == 2 && net.ways()[at_(t.to)].lanes == 2 && std::abs(d.off - other.off) > d.half.y + other.half.y + 0.3f) { continue; }
		if (o.to != t.to && side(t.bend) != side(o.bend) && leftOfIt == (side(t.bend) > side(o.bend))) { continue; }       // our ways part
		return c.driver + 1;
	}
	return 0;
}

/** On a junction: stops before the place where another path crosses when somebody is on it or gets there first. Else two would end up nose to nose. */
void Traffic::Sim::letPass(int i, int turn, float start)
{
	Driver& d = drivers[at_(i)];
	const RoadNet::Turn& t = net.turns()[at_(turn)];
	for (const Claim& c : claims)
	{
		if (c.junction != t.junction || c.driver == i || c.turn == turn || (d.squeeze && c.speed < 0.3f)) { continue; }
		if (c.speed < 0.3f && drivers[at_(c.driver)].leader == i && drivers[at_(c.driver)].still > 1) { continue; }        // it cannot go first: I stand in its way
		for (const RoadNet::Clash& clash : net.clashes(t))
		{
			if (clash.turn != c.turn) { continue; }
			const float mine = start + clash.from - d.front, theirs = clash.theirFrom - c.front;
			if (mine < 0.2f || c.rear > clash.theirTo || mine < d.speed * d.speed / 9) { break; }
			const bool there = theirs <= 0;
			if (!there && (d.still > 1.5f || theirs > mine || (c.speed < 0.3f && theirs > 1) || theirs / std::max(c.speed, 1.0f) > (mine + clash.to - clash.from + d.front + d.back) / std::max(d.speed, 2.0f) + 0.5f)) { break; }
			const float x = std::max(mine - 0.6f, 0.0f);
			if (x < d.stopAt) { d.stopAt = x; d.why = Driver::Why::Line; d.yields = c.driver; }
			break;
		}
	}
}

/** Whether this driver would get off the junction, or stand on it because the road behind it is full. */
bool Traffic::Sim::roomBeyond(int i, int turn) const
{
	const Driver& d = drivers[at_(i)];
	const int to = net.turns()[at_(turn)].to;
	const float slimmer = d.half.y < 0.5f ? 0.5f : 1.0f;
	float room = tailRear[at_(to)] + std::max(tailSpeed[at_(to)], 0.0f) * 2;
	if (tailRear[at_(to)] > 1e8f) { return true; }
	if (tailSpeed[at_(to)] > 3) { return true; }
	for (const Claim& c : claims)
	{
		if (c.driver == i || net.turns()[at_(c.turn)].to != to || c.rear > net.piece(net.pieceOfTurn(c.turn)).length) { continue; }
		room -= (c.front - c.rear + 1.2f) * (drivers[at_(c.driver)].half.y < 0.5f ? 0.5f : 1.0f);
	}
	return room > (d.front + d.back + 1) * slimmer;
}

/** People on a crossing, and those who wait to step on it. Not everybody stops for the second kind. */
void Traffic::Sim::yieldToWalkers(int i)
{
	Driver& d = drivers[at_(i)];
	const float v = d.speed;
	float start = -d.s;
	for (int k = 0; k < d.pieces && start < v * v / 4 + 12; ++k)
	{
		const int p = d.path[at_(k)];
		const float l = net.piece(p).length;
		if (!net.isTurn(p))
		{
			const RoadNet::Edge& e = net.edgeOf(p);
			for (const int c : net.crossingsOf(p >> 1))
			{
				const RoadNet::Crossing& cross_ = net.crossings()[at_(c)];
				const float x = start + (p & 1 ? e.length - cross_.s : cross_.s) - net.ways()[at_(p)].enter - 2.3f - d.front;
				if (x < -1 || x > v * v / 4 + 7 || x < v * v / 9 || x > d.stopAt) { continue; }
				for (const Body& b : bodies)
				{
					if (!walks(b.kind) || !b.crosses) { continue; }
					const Vec2 g = b.at - cross_.at.flat();
					if (std::abs(dot(g, cross_.along)) > 3.2f) { continue; }
					const float aside = std::abs(cross(cross_.along, g)) - e.width / 2;
					if (aside > 1.8f || (aside > 0 && (!cross_.zebra || d.courtesy < 0.35f))) { continue; }
					d.stopAt = std::max(x, 0.0f);
					d.why = Driver::Why::Person;
					break;
				}
			}
		}
		start += l;
	}
}

// ---- Stops --------------------------------------------------------------------------------------------------------------------------------

void Traffic::Sim::callStops(int i, const Scene& scene)
{
	Driver& d = drivers[at_(i)];
	const float v = d.speed;
	const bool bus = d.car.role == TrafficRole::Bus;
	if (d.call == Driver::Call::None)
	{
		if (bus)
		{
			float start = -d.s;
			for (int k = 0; k < d.pieces && start < 70 && d.call == Driver::Call::None; ++k)
			{
				const int p = d.path[at_(k)];
				if (!net.isTurn(p))
				{
					for (const int id : net.stopsOf(p))
					{
						const float s = net.stops()[at_(id)].s + 2, x = start + s - d.front;
						if (id == d.lastStop || x < v * v / 2.8f + 2 || x > 70) { continue; }
						d.lastStop = id;
						if (!d.rng.chance(scene.hour > 20 ? 0.5f : 0.88f)) { continue; }
						d.call = Driver::Call::Coming;
						d.callWay = p; d.callS = s; d.callStop = id; d.callTime = d.rng.range(6, 18);
						break;
					}
				}
				start += net.piece(p).length;
			}
		}
		else if (d.nextCall <= 0 && !net.isTurn(d.path[0]))
		{
			const bool bread = d.car.role == TrafficRole::Bread, school = d.car.role == TrafficRole::SchoolVan, tuk = d.car.kind == K::Tuktuk;
			const float l = net.piece(d.path[0]).length, s = d.s + d.front + v * v / 2.6f + d.rng.range(4, 14);
			d.nextCall = bread ? d.rng.range(25, 60) : school ? d.rng.range(40, 90) : d.rng.range(90, 400);
			const RoadNet::Way& w = net.ways()[at_(d.path[0])];
			if ((bread || school || tuk) && s < l - 18 && s < w.stop - 18 && s > 16)
			{
				d.call = Driver::Call::Coming;
				d.callWay = d.path[0]; d.callS = s; d.callStop = -1; d.callTime = bread ? d.rng.range(18, 40) : d.rng.range(7, 18);
			}
		}
	}
	if (d.call == Driver::Call::Coming)
	{
		float start = -d.s;
		bool found = false;
		for (int k = 0; k < d.pieces && !found; ++k)
		{
			if (d.path[at_(k)] == d.callWay)
			{
				found = true;
				const float x = start + d.callS - d.front;
				if (x < -3) { d.call = Driver::Call::None; break; }
				if (x < d.stopAt) { d.stopAt = std::max(x, 0.0f); d.why = Driver::Why::Call; }
				// People also get in behind another bus that stands at the stop.
				if (v < 0.3f && d.still > 3 && d.leader >= 0 && stands(bodies[at_(d.leader)].kind))
				{
					// Something is parked on the way to the stop.
					d.call = x < 25 ? Driver::Call::Standing : Driver::Call::None;
					break;
				}
				if (v < 0.3f && (x < 1.2f || (x < 13 && d.still > 1.5f && d.why != Driver::Why::Light))) { d.call = Driver::Call::Standing; }
			}
			start += net.piece(d.path[at_(k)]).length;
		}
		if (!found) { d.call = Driver::Call::None; }
	}
	if (d.call == Driver::Call::Standing) { d.stopAt = 0; d.why = Driver::Why::Call; }
}

// ---- The place across the road -------------------------------------------------------------------------------------------------------------

/** How fast one could go on at this place across the road, given everybody seen in that strip. */
float Traffic::Sim::stripSpeed(const Driver& d, float off, float limit, int* leader) const
{
	float best = limit;
	for (int k = 0; k < d.seens; ++k)
	{
		const Seen& o = d.seen[at_(k)];
		if (o.s1 < d.front - 0.2f) { continue; }
		const float gap = std::max(o.s0 - d.front, 0.0f), m = d.speed < 1.5f && std::abs(o.v) < 1 ? std::min(d.margin, 0.16f) : d.margin;
		const float drift = walks(bodies[at_(o.body)].kind) ? o.side * std::min(gap / std::max(d.speed, 2.0f), 2.0f) : 0;
		if (o.lo + std::min(drift, 0.0f) > off + d.half.y + m || o.hi + std::max(drift, 0.0f) < off - d.half.y - m) { continue; }
		const float v = std::max(gap - d.room, 0.0f) / 2.6f + (o.v < -0.5f ? o.v * 1.2f : std::max(o.v, 0.0f));
		if (v < best) { best = std::max(v, 0.0f); if (leader) { *leader = k; } }
	}
	return best;
}

/** Whether nobody is beside us, or comes from behind, where we would go. */
bool Traffic::Sim::sideFree(const Driver& d, float off, bool push) const
{
	const float lo = std::min(off, d.off) - d.half.y - 0.12f, hi = std::max(off, d.off) + d.half.y + 0.12f;
	for (int k = 0; k < d.seens; ++k)
	{
		const Seen& o = d.seen[at_(k)];
		if (o.lo > hi || o.hi < lo || o.s0 > d.front + 0.6f) { continue; }
		const bool inOwn = o.lo < d.off + d.half.y && o.hi > d.off - d.half.y;
		if (o.s1 > -d.back - 0.5f) { if (!inOwn) { return false; } continue; }
		const float closing = o.v - d.speed, gap = -d.back - o.s1;
		if (!inOwn && closing > 0.5f && gap / closing < (push ? 0.7f : 2.0f)) { return false; }
	}
	return true;
}

/** Whether the other half of the road stays empty for so many metres and seconds. */
bool Traffic::Sim::oncomingFree(const Driver& d, int i, float metres, float seconds) const
{
	constexpr float Far = 6;
	std::array<Vec2, 30> place, way;
	std::array<float, 30> right;
	int many = 0;
	float s = d.s;
	int k = 0;
	for (; many < 30; ++many, s += Far)
	{
		while (s > net.piece(d.path[at_(k)]).length && k + 1 < d.pieces) { s -= net.piece(d.path[at_(k)]).length; ++k; }
		if (s > net.piece(d.path[at_(k)]).length) { break; }
		const RoadNet::Spot q = net.spot(d.path[at_(k)], s);
		place[at_(many)] = q.at.flat(); way[at_(many)] = q.along; right[at_(many)] = q.right;
	}
	const float seenTo = static_cast<float>(many - 1) * Far;
	if (seenTo < metres) { return false; }
	for (int b = 0; b < static_cast<int>(bodies.size()); ++b)
	{
		const Body& o = bodies[at_(b)];
		const Vec2 to = o.at - d.axle;
		const float most = seenTo + 12;
		if (b == i || dot(to, to) > most * most || std::abs(o.y - d.height) > 3.5f || walks(o.kind)) { continue; }
		int best = 0;
		float least = Never;
		for (int j = 0; j < many; ++j) { const Vec2 g = o.at - place[at_(j)]; const float l = dot(g, g); if (l < least) { least = l; best = j; } }
		const Vec2 g = o.at - place[at_(best)];
		const float aside = dot(g, leftOf(way[at_(best)])), on = static_cast<float>(best) * Far + dot(g, way[at_(best)]), v = dot(o.speed, way[at_(best)]);
		if (on < -d.back || aside > -right[at_(best)] * 0.5f || aside < -right[at_(best)] - 6) { continue; }
		if (v < -0.5f ? on + v * seconds < metres + 8 : on < metres + 4 && v < 2) { return false; }
	}
	return true;
}

void Traffic::Sim::choosePlace(int i, const Scene& scene)
{
	Driver& d = drivers[at_(i)];
	int k = 0;
	const RoadNet::Spot q = along(d, d.s + 3 + d.speed * 0.4f, &k);
	const int piece = d.path[at_(k)], w = net.isTurn(piece) ? net.turns()[at_(net.turnOf(piece))].to : piece;
	const RoadNet::Way& way = net.ways()[at_(w)];
	const RoadNet::Edge& edge = net.edgeOf(w);
	const float half = d.half.y;
	float hi = q.left - half + (edge.rank >= 3 ? 0.10f : 0.25f), lo = -(q.right - half - 0.12f);
	if (lo > hi) { lo = hi = std::min(lo, hi + 0.45f); }        // too wide for its half: over the edge of the road rather than into the others

	// There is more room on a junction than its lines show, but not where the next road begins: who comes out of it could not get past.
	if (net.isTurn(d.path[0]) && d.still > 1.5f && net.piece(d.path[0]).length - d.s > 5) { lo -= 2.2f; hi += 1.5f; }
	d.lo = lo;
	d.hi = hi;

	// The next turn, for the lane and the indicator.
	RoadNet::Bend next = RoadNet::Bend::Straight;
	float untilTurn = -d.s;
	for (int n = 0; n < d.pieces && untilTurn < 90; ++n)
	{
		if (net.isTurn(d.path[at_(n)]))
		{
			const RoadNet::Bend b = net.turns()[at_(net.turnOf(d.path[at_(n)]))].bend;
			if (b != RoadNet::Bend::Straight) { next = b; break; }
		}
		untilTurn += net.piece(d.path[at_(n)]).length;
	}
	const bool toLeft = next == RoadNet::Bend::Left && untilTurn < 90, toRight = (next == RoadNet::Bend::Right || next == RoadNet::Bend::Back) && untilTurn < 90;

	// Who turns left stays on the left before the junction, who turns right on the right, or they would have to cross each other there.
	if (untilTurn < 28 && !net.isTurn(d.path[0]) && q.left + q.right > 2.7f)
	{
		if (toLeft) { lo = std::min(std::max(lo, -0.2f), hi); }
		if (toRight) { hi = std::max(std::min(hi, 0.2f), lo); }
	}

	bool meeting = false;
	for (int n = 0; n < d.seens; ++n) { meeting |= d.seen[at_(n)].v < -0.5f && d.seen[at_(n)].s0 < 45; }
	float home;
	const bool called = d.call == Driver::Call::Coming || d.call == Driver::Call::Standing;
	if (called) { home = hi + (edge.rank >= 3 ? 0.35f : 0.15f); hi = home; }
	else if (way.lanes == 2) { home = (toLeft ? 1.0f : toRight ? -1.0f : d.lane ? -1.0f : 1.0f) * (q.left + q.right) / 4 + d.habit; }
	else if (q.left + q.right < 2.7f) { home = meeting || d.edge ? std::max(0.0f, hi - 0.5f) : -0.35f; }       // a lane: in the middle until somebody comes
	else if (toRight && untilTurn < 40) { home = lo + 0.15f; }
	else { home = d.edge ? hi - 0.30f - std::abs(d.habit) * 1.5f : d.habit; }
	home = std::clamp(home, lo, hi);

	const float limit = std::max(d.roadSpeed, 1.0f);
	if (called) { d.want = home; d.passing = false; }
	else
	{
		int lead = -1;
		const float plain = stripSpeed(d, home, limit, &lead);
		float best = home, score = plain + 0.25f;
		const bool homeFree = sideFree(d, home, d.call == Driver::Call::Leaving && d.callTime < -4);
		if (!homeFree) { best = std::clamp(d.off, std::min(lo, d.off), std::max(hi, d.off)); score = stripSpeed(d, best, limit); }
		const auto consider = [&](float y, float cost)
		{
			const float u = stripSpeed(d, y, limit) - cost - 0.15f * std::abs(y - home) + (std::abs(y - d.want) < 0.3f ? 0.5f : 0.0f);
			if (u > score && sideFree(d, y, false)) { score = u; best = y; return true; }
			return false;
		};
		bool passes = false;
		if (d.passing)
		{
			// Beside or behind somebody on the wrong half: go on as long as it is safe.
			float until = 0;
			for (int n = 0; n < d.seens; ++n) { const Seen& o = d.seen[at_(n)]; if (o.v > -0.5f && o.hi > home - half && o.s0 < 30) { until = std::max(until, o.s1 + d.back + 2); } }
			const float seconds = until / std::max(d.speed - 4, 2.5f);
			if (until > 0 && oncomingFree(d, i, std::min(d.speed * seconds, 70.0f), seconds)) { passes = true; best = d.want; }
			else if (!homeFree) { best = d.off < lo ? d.off : best; passes = d.off < lo; }              // no way back yet: hurry
		}
		else if (plain < limit - 0.8f && lead >= 0)
		{
			int asked = 0;
			for (int n = 0; n < d.seens && asked < 4; ++n)
			{
				const Seen& o = d.seen[at_(n)];
				if (o.s1 < d.front || o.s0 > 45 || o.lo > hi + half || o.hi < lo - half || o.v < -0.5f) { continue; }
				++asked;
				const Body& b = bodies[at_(o.body)];
				const float right = o.lo - d.margin - half - 0.03f, left = o.hi + d.margin + half + 0.03f;
				if (right >= lo) { consider(right, 0); }
				if (left <= hi && (d.slim || way.lanes == 2 || (o.v < 1 && o.lo + o.hi < -1))) { consider(left, d.slim ? 0.1f : 0.5f); }
				if (right >= lo || !way.oncoming || n != lead || net.isTurn(d.path[0]) || d.passLook > 0) { continue; }
				// Over the middle of the road.
				const bool still = std::abs(o.v) < 0.5f;
				const Driver* other = moves(b.kind) ? &drivers[at_(o.body)] : nullptr;
				const bool queue = other && other->why != Driver::Why::Call && (still || other->why == Driver::Why::Light || other->why == Driver::Why::Line);
				if (queue || walks(b.kind) || right < -(q.right + edge.width / 2) + half + 0.35f) { continue; }
				if (!still && (limit < o.v + 2.2f || d.nerve < 0.25f || d.car.role == TrafficRole::Learner)) { continue; }
				d.passLook = 0.6f;
				float end = o.s1;
				int others = 0;
				for (int m = n + 1; m < d.seens; ++m)
				{
					const Seen& a = d.seen[at_(m)];
					if (a.v > -0.5f && a.hi > home - half && a.lo < home + half && a.s0 < end + d.front + d.back + 6) { end = std::max(end, a.s1); others += a.body != o.body; }
				}
				if (others > (d.nerve > 0.8f ? 3 : 1)) { continue; }
				const float pace = still ? std::max(3.5f, (d.speed + std::min(limit, 8.0f)) / 2) : std::min(limit * 1.1f, d.speed + 4) , gain = std::max(pace - std::max(o.v, 0.0f), 1.8f);
				const float seconds = (end + d.back + 3) / gain + (still ? 1.0f : 0.5f), metres = pace * seconds;
				if (seconds > 13) { continue; }
				bool clear = true;
				float start = -d.s;
				for (int m = 0; m < d.pieces && start < metres + 12; ++m)
				{
					const int p = d.path[at_(m)];
					if (net.isTurn(p))
					{
						const RoadNet::Turn& t = net.turns()[at_(net.turnOf(p))];
						clear &= t.bend == RoadNet::Bend::Straight && (still || (net.ways()[at_(t.from)].turn < 0 && std::none_of(net.clashes(t).begin(), net.clashes(t).end(),
							[&](const RoadNet::Clash& c) { return net.edgeOf(net.turns()[at_(c.turn)].from).rank >= 3; })));
					}
					else { for (const int c : net.crossingsOf(p >> 1)) { const float x = start + (p & 1 ? net.edgeOf(p).length - net.crossings()[at_(c)].s : net.crossings()[at_(c)].s); clear &= still || x < 0 || x > metres + 12; } }
					start += net.piece(p).length;
				}
				// How far one sees into a bend. The bold do it all the same.
				for (float x = 0; x < metres && !still && clear; x += 12) { clear = along(d, d.s + x).speed > (d.nerve > 0.8f ? 11.0f : 14.0f) - 0.1f || edge.rank < 3; }
				if (!clear || !sideFree(d, right, false) || !oncomingFree(d, i, metres, seconds)) { continue; }
				best = right;
				passes = true;
				++figures.overtakes;
				if (d.rng.chance(b.kind == B::Driver ? 0.45f : 0.1f)) { toot(d, d.car.kind == K::Bus ? Horn::Long : Horn::Short, 5); }
				break;
			}
		}
		d.want = best;
		d.passing = passes;
	}

	const bool soon = untilTurn < 32 + d.speed;
	d.car.left = (soon && next == RoadNet::Bend::Left) || (d.call == Driver::Call::Coming && d.why == Driver::Why::Call);
	d.car.right = !d.car.left && ((soon && next == RoadNet::Bend::Right) || d.call == Driver::Call::Leaving || (d.passing && d.nerve < 0.75f));
	if (d.car.kind == K::Pulsar && d.nerve > 0.6f) { d.car.left = false; }
	(void)scene;
}

// ---- Moving -------------------------------------------------------------------------------------------------------------------------------

void Traffic::Sim::toot(Driver& d, Horn horn, float again)
{
	if (d.hornIn > 0) { return; }
	d.car.horn = horn;
	d.hornIn = again * d.rng.range(0.7f, 1.6f);
}

void Traffic::Sim::drive(int i, float dt, const Scene& scene)
{
	Driver& d = drivers[at_(i)];
	d.held -= dt; d.hornIn -= dt; d.asked -= dt; d.backIn -= dt; d.lets -= dt; d.passLook -= dt; d.nextCall -= dt;
	if (d.call == Driver::Call::Standing || d.call == Driver::Call::Leaving)
	{
		d.callTime -= dt;
		if (d.call == Driver::Call::Standing && d.callTime <= 0 && d.held <= 0) { d.call = Driver::Call::Leaving; d.callTime = 0; d.nextLook = 0; }
		if (d.call == Driver::Call::Leaving && (d.callTime < -14 || (d.speed > 3 && std::abs(d.off - d.want) < 0.4f))) { d.call = Driver::Call::None; }
	}
	d.car.doors = d.car.role == TrafficRole::Bus && d.call == Driver::Call::Standing && d.speed < 0.1f;
	d.car.stop = d.car.doors ? d.callStop : -1;
	d.car.tune = d.car.role == TrafficRole::Bread;
	if (d.move != Driver::Move::None) { turnRound(i, dt, scene); return; }

	d.nextLook -= dt;
	if (d.nextLook <= 0) { look(i, scene); }
	d.age += dt;

	const float v = d.speed;
	const float wish = std::max(d.passing ? std::min(d.roadSpeed * 1.12f, d.top) : d.roadSpeed, 0.5f);
	float a = v <= wish ? d.accel * (1 - std::pow(v / wish, 4.0f)) : std::max(-2 * (v - wish), -d.brakes);
	const float free = a, steep = steepest(d), comfort = 2 * std::sqrt(d.accel * d.brakes);
	int leader = -1;
	float least = a;
	for (int k = 0; k < d.seens; ++k)
	{
		const Seen& o = d.seen[at_(k)];
		const float s0 = o.s0 + o.v * d.age - d.gone, s1 = o.s1 + o.v * d.age - d.gone;
		if (s1 < d.front - 0.1f || s0 < d.front - 2.5f) { continue; }       // beside us or behind
		const float gap = std::max(s0 - d.front, 0.03f), y = d.off + std::clamp(d.want - d.off, -steep * gap, steep * gap);
		const bool person = walks(bodies[at_(o.body)].kind);
		const float m = v < 1.5f && std::abs(o.v) < 1 ? std::min(d.margin, 0.12f) : d.margin * 0.8f, drift = person ? o.side * std::min(gap / std::max(v, 2.0f), 1.6f) : 0;
		const float over = std::min(o.hi + std::max(drift, 0.0f) - (y - d.half.y), y + d.half.y - (o.lo + std::min(drift, 0.0f)));
		if (over < -m) { if (over < -m - 0.5f || std::abs(v - o.v) < 4 || gap > 12) { continue; } a = std::min(a, std::max(-1.2f, (6.5f - v) * 0.8f)); continue; }      // close beside: slowly
		const float closing = v - o.v, room = person ? 1.6f : d.squeeze ? 0.1f : d.room;
		const float wanted_ = room + std::max(0.0f, v * d.headway + v * closing / comfort);
		const float brake = free - d.accel * (wanted_ / gap) * (wanted_ / gap);
		if (brake < least) { least = brake; leader = o.body; }
	}
	a = std::min(a, least);
	d.blocked -= dt;
	if (d.blocked <= 0) { d.leader = leader; }
	if (leader >= 0 && d.why == Driver::Why::Free && v < 1) { d.why = Driver::Why::Leader; }
	const float line = d.stopAt - d.gone;
	if (line < 80)
	{
		const float most = std::sqrt(2 * 1.8f * std::max(line - 0.15f, 0.0f));
		if (v > most) { a = std::min(a, std::max((most - v) * 4, -7.5f)); }
		else if (line < 0.3f) { a = std::min(a, 0.0f); }
		else { a = std::min(a, std::max((most - v) * 1.5f, 0.0f)); }
	}
	if (d.lets > 0 && !d.squeeze) { a = std::min(a, -3.0f); }
	a = std::clamp(a, -7.5f, d.accel);
	float now = std::max(v + a * dt, 0.0f);
	if (now < 0.04f && a <= 0.02f) { now = 0; }
	d.speed = now;
	d.car.acceleration = (now - v) / std::max(dt, 1e-4f);
	d.car.brake = a < -0.45f || (now < 0.05f && d.call != Driver::Call::Standing);
	if (now > 0) { ahead(i, (v + now) / 2 * dt, dt); }

	// Two who stand in each other's way would tell each other for ever that there is a light: with every step they are further from it, until nobody believes it.
	const int before = leader >= 0 && moves(bodies[at_(leader)].kind) ? drivers[at_(leader)].queue : 0;
	d.queue = d.why == Driver::Why::Light ? 1 : before > 0 && before < 60 ? before + 1 : 0;
	const bool stands_ = d.speed < 0.15f && !d.queue && d.call != Driver::Call::Standing;
	if (stands_) { d.still += dt; } else if (d.speed > 0.8f || d.queue || d.call == Driver::Call::Standing) { d.still = 0; d.squeeze = false; }
	if (d.refused && d.speed < 1) { d.waited += dt; }
	const bool hooks = leader >= 0 && !d.queue && d.why != Driver::Why::Call;
	if (hooks && walks(bodies[at_(leader)].kind) && v > 3 && a < -1.5f) { toot(d, Horn::Short, 4); }
	else if (hooks && d.still > 3 && d.nerve > 0.4f ) { toot(d, isLong(d) ? Horn::Long : Horn::Short, 9); }
	if (d.still > 1.5f) { unstick(i, scene); }
	settle(d, scene);
}

/** Moves the front axle along the line. The rear axle follows it, as on every vehicle with one pair of steered wheels. */
void Traffic::Sim::ahead(int i, float ds, float)
{
	Driver& d = drivers[at_(i)];
	const float steep = steepest(d), aim = std::clamp((d.want - d.off) / std::max(2.5f, d.speed * 1.1f), -steep, steep);
	const float turn = ds * (d.half.y < 0.5f ? 0.25f : 0.12f), slow = std::max(steep, d.half.y < 0.5f ? 0.9f : 0.5f);
	float slope = d.slope + std::clamp(aim - d.slope, -turn, turn), off = 0, s = 0;
	int k = 0;
	Vec2 to, nose;
	float height = 0;
	const auto pose = [&](float aside)
	{
		s = d.s + ds;
		k = 0;
		off = d.off + aside * ds;
		while (s > net.piece(d.path[at_(k)]).length && k + 1 < d.pieces) { s -= net.piece(d.path[at_(k)]).length; ++k; }
		const RoadNet::Spot q = net.spot(d.path[at_(k)], s, off);
		to = q.at.flat();
		nose = normal(to - (d.axle - d.nose * d.base));
		height = q.at.y;
		return blocker(i, to, nose, d.squeeze || d.still > 20 ? 0.01f : 0.10f, -1);        // the slack is what lets the first of a jam get out
	};
	const int first = pose(slope);
	int by = first;
	if (by >= 0 && d.speed < 3)
	{
		// Shorter steps than this get lost in the rounding, two kilometres from the middle of the map.
		ds = std::max(ds, 0.02f);
		// Straight on, then away from whoever is too close, then the other way. At last along its own nose: that swings no corner out.
		const float side = cross(d.nose, bodies[at_(by)].at - (d.axle - d.nose * d.ahead)) > 0 ? 1.0f : -1.0f;
		pose(0);
		const Vec2 left = leftOf(net.spot(d.path[at_(k)], s, d.off).along);
		const float own = std::clamp(cross(d.nose, to - d.axle) / (std::max(-cross(d.nose, left), 0.4f) * ds), -2.0f, 2.0f);
		for (const float aside : {0.0f, side * steep, side * slow, -side * steep, own})
		{
			const float y = d.off + aside * ds;
			if (by < 0 || (y > d.hi + 0.4f && aside > 0) || (y < d.lo - 0.4f && aside < 0)) { continue; }
			by = pose(aside);
			slope = 0;
		}
	}
	if (by >= 0)
	{
		d.car.bumped = d.speed > 2.5f;
		d.speed = 0;
		d.slope = 0;
		d.blocked = 1;
		d.leader = first;
		return;
	}
	const Vec2 step = to - d.axle;
	if (dot(step, step) > 1e-6f)
	{
		const float steer = std::clamp(wrapped(angleOf(step) - angleOf(nose)), -d.lock, d.lock);
		d.car.steer += std::clamp(steer - d.car.steer, -0.08f - ds * 0.3f, 0.08f + ds * 0.3f);
	}
	d.axle = to;
	d.nose = nose;
	d.height = height;
	d.off = off;
	d.slope = slope;
	d.gone += ds;
	d.tailGone += ds;
	for (; k > 0; --k)
	{
		if (net.isTurn(d.path[0])) { d.tail = d.cameBy = net.turnOf(d.path[0]); d.tailGone = s; }
		for (int n = 0; n + 1 < d.pieces; ++n) { d.path[at_(n)] = d.path[at_(n + 1)]; d.granted[at_(n)] = d.granted[at_(n + 1)]; }
		--d.pieces;
	}
	d.s = s;
	if (d.tail >= 0 && d.tailGone > d.back) { d.tail = -1; }
}

/** No vehicle ever drives into another one: who forbids this pose, or -1. One that is too close already may only move away. People can jump aside. */
int Traffic::Sim::blocker(int i, Vec2 axle, Vec2 nose, float room, float roomForPeople) const
{
	const Driver& d = drivers[at_(i)];
	const Vec2 at = axle - nose * d.ahead, old = d.axle - d.nose * d.ahead;
	for (int k = 0; k < d.closes; ++k)
	{
		const Body& o = bodies[at_(d.close[at_(k)])];
		const float least = walks(o.kind) ? roomForPeople : room;
		if (least < 0) { continue; }
		const float gap = boxGap(at, nose, d.half, o.at, o.along, o.half);
		// Two kilometres from the middle of the map a place is only known to a quarter of a millimetre: who drives past somebody seems to come closer now and then.
		const float blur = gap > 0.005f ? 5e-4f : 1e-5f;
		if (gap < least && gap < boxGap(old, d.nose, d.half, o.at, o.along, o.half) - blur) { return d.close[at_(k)]; }
	}
	return -1;
}

/** Puts the vehicle on the ground: height, nose up or down, and to the side. */
void Traffic::Sim::settle(Driver& d, const Scene& scene) const
{
	const Vec2 middle = d.axle - d.nose * d.ahead, rear = d.axle - d.nose * d.base, side = leftOf(d.nose) * (d.half.y * 0.8f);
	TrafficCar& c = d.car;
	c.speed = d.move == Driver::Move::Reverse || d.move == Driver::Move::Back ? -d.speed : d.speed;
	c.heading = angleOf(d.nose);
	const int p = d.path[0], way = net.isTurn(p) ? net.turns()[at_(net.turnOf(p))].to : p;
	if (scene.ground && !net.edgeOf(way).elevated)
	{
		const float a = scene.ground(d.axle), b = scene.ground(rear), l = scene.ground(middle + side), r = scene.ground(middle - side);
		c.pitch = std::atan((a - b) / d.base);
		c.roll = std::atan((l - r) / (d.half.y * 1.6f));
		c.at = {middle.x, lerp(a, b, d.ahead / d.base), middle.y};
		return;
	}
	const float s0 = std::max(d.s - 3, 0.0f), s1 = std::min(d.s + 1, net.piece(p).length);
	const float grade = s1 > s0 + 0.5f ? (net.spot(p, s1).at.y - net.spot(p, s0).at.y) / (s1 - s0) : std::tan(c.pitch);
	c.pitch += std::clamp(std::atan(grade) - c.pitch, -0.01f, 0.01f);
	c.roll = 0;
	c.at = {middle.x, d.height - d.ahead * std::tan(c.pitch), middle.y};
}

// ---- When nothing moves -------------------------------------------------------------------------------------------------------------------

/** Whether those this one waits for wait for it in the end, because they stand in the way or because they go first. `lowest`: this one is the oldest of them. */
bool Traffic::Sim::inRing(int i, bool& lowest) const
{
	std::array<std::pair<int, bool>, 24> ways;                 // who, and whether everybody on the way there is younger
	size_t many = 0;
	const auto add = [&](int k, bool younger)
	{
		if (k < 0 || k >= static_cast<int>(drivers.size()) || many == ways.size()) { return; }
		const Driver& o = drivers[at_(k)];
		if (k != i && (o.still <= 0 || o.speed > 0.8f || std::any_of(ways.begin(), ways.begin() + static_cast<std::ptrdiff_t>(many), [&](const auto& w) { return w.first == k; }))) { return; }
		ways[many++] = {k, younger && (k == i || o.car.id > drivers[at_(i)].car.id)};
	};
	add(drivers[at_(i)].leader, true);
	add(drivers[at_(i)].yields, true);
	for (size_t n = 0; n < many; ++n)
	{
		const auto [k, younger] = ways[n];
		if (k == i) { lowest = younger; return true; }
		add(drivers[at_(k)].leader, younger);
		add(drivers[at_(k)].yields, younger);
	}
	return false;
}

void Traffic::Sim::unstick(int i, const Scene& scene)
{
	Driver& d = drivers[at_(i)];
	const float line = d.stopAt - d.gone;
	if (d.why == Driver::Why::Turning && line < 1.5f)
	{
		// The front may still be on the junction before a road that is shorter than the vehicle.
		const int p = d.path[0];
		startTurn(i, (net.isTurn(p) ? net.turns()[at_(net.turnOf(p))].to : p) ^ 1);
		return;
	}
	if (d.asked > 0 && d.backIn <= 0 && d.still > 2 && (!d.queue || net.isTurn(d.path[0]))) { startBack(i, 3.5f); return; }
	const int by = d.leader >= 0 ? d.leader : d.yields;
	if (d.queue || by < 0) { return; }
	const Body& b = bodies[at_(by)];
	bool lowest = false;
	const bool ring = moves(b.kind) && inRing(i, lowest);
	const bool turns = moves(b.kind) && drivers[at_(by)].move != Driver::Move::None && drivers[at_(by)].move != Driver::Move::Back;
	if (!ring && !turns && !stands(b.kind) && d.blocked <= 0) { return; }
	if (ring && lowest && d.still > 2.5f) { d.squeeze = true; }
	if (d.still > (ring && lowest ? 10.0f : 5.0f) && d.backIn <= 0) { startBack(i, d.rng.range(2.5f, 5)); return; }
	const int back = d.path[0] ^ 1;
	if (d.still > 28 && stands(b.kind) && !net.isTurn(d.path[0]) && net.ways()[at_(back)].lanes && !isLong(d)) { startTurn(i, back); }
	(void)scene;
}

void Traffic::Sim::startBack(int i, float metres)
{
	Driver& d = drivers[at_(i)];
	d.move = Driver::Move::Back;
	d.moveLeft = metres;
	d.movePause = 0.4f;
	d.moveTime = 0;
	d.backIn = d.rng.range(7, 12);
	d.asked = 0;
	++figures.backed;
}

void Traffic::Sim::startTurn(int i, int out)
{
	Driver& d = drivers[at_(i)];
	if (!net.ways()[at_(out)].lanes) { return; }
	d.move = Driver::Move::Forward;
	d.moveWay = out;
	d.movePause = 0.8f;
	d.moveTime = 0;
}

/** Turning round in a lane takes several goes, forwards with the wheel to the right and back with it to the left. Backing is a part of it. */
void Traffic::Sim::turnRound(int i, float dt, const Scene& scene)
{
	Driver& d = drivers[at_(i)];
	d.nextLook -= dt;
	if (d.nextLook <= 0)
	{
		// Only who is close matters now.
		d.closes = 0;
		for (int b = 0; b < static_cast<int>(bodies.size()); ++b)
		{
			const Body& o = bodies[at_(b)];
			const Vec2 g = o.at - d.axle;
			const float r = d.back + d.front + o.reach + 4;
			if (b != i && dot(g, g) < r * r && d.closes < static_cast<int>(d.close.size()) && std::abs(o.y - d.height) < 3.5f) { d.close[at_(d.closes++)] = b; }
		}
		d.nextLook = 0.12f;
	}
	d.moveTime += dt;
	d.car.brake = d.speed < 0.1f;
	d.car.right = d.move != Driver::Move::Back;
	d.car.left = false;
	d.car.acceleration = 0;
	if (d.movePause > 0)
	{
		if (d.move == Driver::Move::Back) { d.car.steer -= std::clamp(d.car.steer, -dt * 1.6f, dt * 1.6f); }        // wheels straight first
		d.movePause -= dt;
		d.speed = 0;
		settle(d, scene);
		return;
	}

	const bool reverse = d.move != Driver::Move::Forward;
	d.speed = std::min(d.speed + dt * 1.2f, reverse ? 1.3f : 1.8f);
	const float ds = d.speed * dt * (reverse ? -1.0f : 1.0f);
	const float steer = d.move == Driver::Move::Back ? 0 : reverse ? -d.lock : d.lock;
	d.car.steer += std::clamp(steer - d.car.steer, -dt * 1.6f, dt * 1.6f);
	const float bend = ds * std::tan(d.car.steer) / d.base;
	const Vec2 rear = d.axle - d.nose * d.base + d.nose * ds, nose = turned(angleOf(d.nose) + bend), axle = rear + nose * d.base;
	const int by = blocker(i, axle, nose, d.still > 20 ? 0.01f : 0.10f, 0.35f);

	if (d.move == Driver::Move::Back)
	{
		d.moveLeft += ds;
		if (by >= 0 && moves(bodies[at_(by)].kind)) { drivers[at_(by)].asked = 1.5f; }                 // everybody in the queue backs a little
		if (d.moveLeft <= 0 || d.moveTime > 7 || by >= 0)
		{
			// Back to the line: how far along it and how far aside we are now.
			d.move = Driver::Move::None;
			d.speed = 0;
			d.nextLook = 0;
			if (d.still > 15) { d.lets = 6; }
			settle(d, scene);
			return;
		}
		const RoadNet::Spot q = net.spot(d.path[0], d.s);
		const float on = dot(axle - d.axle, q.along);
		if (d.s + on < 0.2f)
		{
			// Off the junction again, on to the road it came from, or on to the junction it came over.
			const bool onTurn = net.isTurn(d.path[0]);
			const int from = onTurn ? net.turns()[at_(net.turnOf(d.path[0]))].from : d.cameBy >= 0 ? net.pieceOfTurn(d.cameBy) : -1;
			if (from < 0) { d.moveLeft = 0; return; }
			d.pieces = std::min(d.pieces, MostPieces - 1);              // the far end is chosen again
			for (int n = d.pieces; n > 0; --n) { d.path[at_(n)] = d.path[at_(n - 1)]; d.granted[at_(n)] = d.granted[at_(n - 1)]; }
			++d.pieces;
			d.path[0] = from;
			d.granted[0] = !onTurn;
			if (onTurn) { d.granted[1] = true; } else { d.tail = d.cameBy = -1; }
			d.s += net.piece(from).length;
		}
		d.axle = axle; d.nose = nose;
		d.s += on;
		d.tailGone += on;
		const RoadNet::Spot now = net.spot(d.path[0], d.s);
		d.off = dot(d.axle - now.at.flat(), leftOf(now.along));
		settle(d, scene);
		return;
	}

	const RoadNet::Edge& e = net.edgeOf(d.moveWay);
	const std::span<const RoadNet::Point> line = net.pointsOf(d.moveWay);
	float least = Never, s = 0, off = 0;
	for (size_t k = 0; k + 1 < line.size(); ++k)
	{
		const Vec2 a = line[k].at.flat(), g = line[k + 1].at.flat() - a;
		const float u = clamp01(dot(axle - a, g) / std::max(dot(g, g), 1e-6f)), l = length(axle - (a + g * u));
		if (l < least) { least = l; s = (static_cast<float>(k) + u) * net.piece(d.moveWay).step; off = dot(axle - (a + g * u), leftOf(normal(g))); }
	}
	const RoadNet::Spot q = net.spot(d.moveWay, s);
	float left = angleOf(q.along) - angleOf(d.nose);           // still to turn, to the right
	left -= 2 * Pi * std::floor(left / (2 * Pi));
	if (left < 0.15f || left > 2 * Pi - 0.6f)
	{
		d.move = Driver::Move::None;
		d.path[0] = d.moveWay;
		d.granted[0] = false;
		d.pieces = 1;
		d.s = s;
		d.off = d.want = off;
		d.slope = 0;
		d.tail = d.cameBy = -1;
		d.speed = 0;
		d.nextLook = 0;
		d.still = 0;
		settle(d, scene);
		return;
	}
	// The corners may reach over the edge of the road, but not into the wall.
	const Vec2 centre = q.at.flat() + leftOf(q.along) * -(e.width / 2 - q.left), aside = leftOf(q.along);
	const bool deadEnd = net.junctions()[at_(net.ways()[at_(d.moveWay)].from)].legs == 1;
	const Vec2 end = line.front().at.flat(), out = line.front().along;
	bool over = false;
	for (const float side : {-1.0f, 1.0f})
	{
		const Vec2 corner = axle + nose * (reverse ? -d.back : d.front) + leftOf(nose) * (d.half.y * side), before = d.axle + d.nose * (reverse ? -d.back : d.front) + leftOf(d.nose) * (d.half.y * side);
		const float y = std::abs(dot(corner - centre, aside)), y0 = std::abs(dot(before - centre, aside));
		over |= y > e.width / 2 + 0.6f && y > y0;
		over |= deadEnd && dot(corner - end, out) < -0.6f && dot(corner - end, out) < dot(before - end, out);
	}
	if (over || by >= 0)
	{
		d.move = reverse ? Driver::Move::Forward : Driver::Move::Reverse;
		d.movePause = over ? 0.5f : 1.2f;
		d.speed = 0;
		settle(d, scene);
		return;
	}
	d.axle = axle;
	d.nose = nose;
	d.height = q.at.y;
	settle(d, scene);
}
}
