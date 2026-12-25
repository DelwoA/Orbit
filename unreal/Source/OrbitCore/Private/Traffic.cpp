#include "TrafficSim.h"

#include <algorithm>

namespace orbit
{
namespace
{
using K = vehicle::Kind;
size_t at_(int i) { return static_cast<size_t>(i); }

constexpr float NearLimit = 75, FarLimit = 170;               // metres: nothing comes or goes closer than this, and this when the camera looks there
constexpr float LostLimit = 25;                               // the same for one who is stuck: behind the camera nobody misses it
constexpr float Beyond = 30;                                  // metres outside the radius before a vehicle goes
constexpr float PerKm[7] = {0, 1.8f, 8, 20, 34, 50, 20};      // vehicles on a kilometre of road at the busiest hour, by rank
}

float trafficAt(float hour, int day)
{
	constexpr Vec2 Curve[] = {{0, 0.05f}, {4, 0.05f}, {5, 0.16f}, {6, 0.48f}, {7, 0.95f}, {8.5f, 1}, {9.5f, 0.76f}, {11, 0.66f}, {13, 0.74f}, {14, 0.78f}, {15, 0.72f}, {16, 0.9f},
		{17.5f, 1}, {19, 0.9f}, {20, 0.6f}, {21, 0.38f}, {22.5f, 0.17f}, {24, 0.05f}};
	const float h = hour - 24 * std::floor(hour / 24);
	float v = Curve[0].y;
	for (size_t i = 0; i + 1 < std::size(Curve); ++i) { if (h >= Curve[i].x) { v = lerp(Curve[i].y, Curve[i + 1].y, clamp01((h - Curve[i].x) / (Curve[i + 1].x - Curve[i].x))); } }
	return day == 6 ? std::min(v, 0.7f) : day == 5 ? std::min(v, 0.85f) : v;
}

Vec2 halfOf(vehicle::Kind kind) { const Vec3 s = vehicle::shape(kind).size; return {s.z / 2, s.x / 2}; }

// ---- The interface -----------------------------------------------------------------------------------------------------------------------

Traffic::Traffic(const RoadNet& net, const TrafficSettings& settings) : sim(std::make_unique<Sim>(net, settings)) {}
Traffic::~Traffic() = default;
Traffic::Traffic(Traffic&&) noexcept = default;

void Traffic::set(const TrafficSettings& settings) { sim->settings = settings; }
void Traffic::addSquare(int cx, int cz, std::vector<Place> places) { sim->squares[{cx, cz}] = std::move(places); sim->spotsIn = 0; }
void Traffic::removeSquare(int cx, int cz) { sim->squares.erase({cx, cz}); sim->spotsIn = 0; }
std::span<const TrafficCar> Traffic::cars() const { return sim->cars; }
Traffic::Figures Traffic::figures() const { return sim->figures; }

const TrafficCar* Traffic::find(uint32_t id) const
{
	for (const TrafficCar& c : sim->cars) { if (c.id == id) { return &c; } }
	return nullptr;
}

void Traffic::step(float dt, const Scene& scene, std::span<const RoadUser> others) { sim->step(std::clamp(dt, 0.0f, 0.1f), scene, others); }

bool Traffic::take(uint32_t id, TrafficCar* out)
{
	const TrafficCar* c = id ? find(id) : nullptr;
	if (!c) { return false; }
	if (out) { *out = *c; }
	std::erase_if(sim->cars, [&](const TrafficCar& o) { return o.id == id; });
	std::erase_if(sim->drivers, [&](const Driver& d) { return d.car.id == id; });
	for (Parked& p : sim->parked) { if (p.car.id == id) { p.car.id = 0; } }      // its place stays empty until nobody is near
	return true;
}

uint32_t Traffic::put(const TrafficCar& car)
{
	Sim& m = *sim;
	const Vec2 nose = turned(car.heading), half = halfOf(car.kind);
	for (const TrafficCar& o : m.cars) { if (boxesMeet(car.at.flat(), nose, half, o.at.flat(), turned(o.heading), halfOf(o.kind), 0.1f)) { return 0; } }
	int way = 0;
	float s = 0, off = 0;
	Driver d;
	m.furnish(d, car.kind, car.role == TrafficRole::Parked || car.role == TrafficRole::Waiting ? TrafficRole::Ordinary : car.role);
	const Vec2 axle = car.at.flat() + nose * d.ahead;
	TrafficCar now = car;
	now.id = m.nextId++;
	const bool drives = car.role != TrafficRole::Parked && m.net.nearestWay(axle, car.heading, way, s, off);
	const float bent = drives ? std::abs(wrapped(angleOf(m.net.spot(way, s).along) - car.heading)) : 0;
	if (drives && bent < 0.6f && std::abs(off) < 4)
	{
		d.car = now;
		d.path[0] = way;
		d.pieces = 1;
		d.s = s;
		d.off = d.want = off;
		d.axle = axle;
		d.nose = nose;
		d.height = car.at.y;
		d.speed = std::max(car.speed, 0.0f);
		m.drivers.push_back(d);
	}
	else
	{
		now.role = TrafficRole::Parked;
		now.speed = now.acceleration = 0;
		now.brake = now.left = now.right = now.engine = false;
		m.parked.push_back({now, half, 0});
	}
	m.cars.push_back(now);
	return now.id;
}

void Traffic::hold(uint32_t id) { for (Driver& d : sim->drivers) { if (d.car.id == id) { d.held = 3; } } }

void Traffic::clear()
{
	sim->drivers.clear();
	sim->parked.clear();
	sim->cars.clear();
	sim->claims.clear();
	sim->waiters.clear();
	sim->started = false;
}

// ---- One step ----------------------------------------------------------------------------------------------------------------------------

Body Traffic::Sim::bodyOf(const Driver& d) const
{
	Body b;
	b.at = d.axle - d.nose * d.ahead;
	b.along = d.nose;
	b.half = d.half;
	b.speed = d.nose * d.speed;
	b.y = d.height;
	b.reach = length(d.half);
	b.kind = Body::Kind::Driver;
	b.id = d.car.id;
	return b;
}

void Traffic::Sim::gather(std::span<const RoadUser> others)
{
	bodies.clear();
	for (const Driver& d : drivers) { bodies.push_back(bodyOf(d)); }
	for (const Parked& p : parked)
	{
		if (!p.car.id) { continue; }
		Body b;
		b.at = p.car.at.flat(); b.along = turned(p.car.heading); b.half = p.half; b.y = p.car.at.y; b.reach = length(p.half); b.kind = Body::Kind::Parked; b.id = p.car.id;
		bodies.push_back(b);
	}
	for (const RoadUser& o : others)
	{
		Body b;
		b.at = o.at.flat(); b.along = turned(o.heading); b.half = o.half; b.speed = o.speed; b.y = o.at.y; b.reach = length(o.half); b.crosses = o.crosses; b.id = o.id;
		b.kind = o.kind == RoadUser::Kind::Person ? Body::Kind::Person : o.kind == RoadUser::Kind::Player ? Body::Kind::Player : o.kind == RoadUser::Kind::Vehicle ? Body::Kind::Vehicle : Body::Kind::Thing;
		bodies.push_back(b);
	}
	follow();
	// Who is on a junction or has been let in, and how much room each way has at its start.
	claims.clear();
	for (const int w : tailed) { tailRear[at_(w)] = 1e9f; tailSpeed[at_(w)] = 0; }
	tailed.clear();
	for (int i = 0; i < static_cast<int>(drivers.size()); ++i)
	{
		const Driver& d = drivers[at_(i)];
		if (d.tail >= 0 && d.tailGone < d.back)
		{
			const float l = net.piece(net.pieceOfTurn(d.tail)).length;
			claims.push_back({d.tail, net.turns()[at_(d.tail)].junction, i, l + d.tailGone + d.front, l + d.tailGone - d.back, d.speed});
		}
		float start = -d.s;
		for (int k = 0; k < d.pieces; ++k)
		{
			const int p = d.path[at_(k)];
			if (net.isTurn(p) && (k == 0 || d.granted[at_(k)])) { claims.push_back({net.turnOf(p), net.turns()[at_(net.turnOf(p))].junction, i, d.front - start, -start - d.back, d.speed}); }
			else if (net.isTurn(p)) { break; }
			start += net.piece(p).length;
		}
		if (!net.isTurn(d.path[0]))
		{
			const size_t w = at_(d.path[0]);
			if (tailRear[w] > 1e8f) { tailed.push_back(d.path[0]); }
			if (d.s - d.back < tailRear[w]) { tailRear[w] = d.s - d.back; tailSpeed[w] = d.speed; }
		}
	}
	std::erase_if(waiters, [&](const Waiter& w) { return w.driver >= static_cast<int>(drivers.size()) || !drivers[at_(w.driver)].refused; });
}

/** Drivers know others by their place in the list of bodies. When somebody came or went, these places have moved. */
void Traffic::Sim::follow()
{
	was.swap(layout);
	layout.clear();
	for (const Body& b : bodies) { layout.push_back((b.kind <= Body::Kind::Parked ? 0 : static_cast<uint64_t>(b.kind)) << 32 | b.id); }
	if (was == layout) { return; }
	std::vector<std::pair<uint64_t, int>> now;
	for (size_t i = 0; i < layout.size(); ++i) { now.push_back({layout[i], static_cast<int>(i)}); }
	std::sort(now.begin(), now.end());
	std::vector<int> to(was.size(), -1);
	for (size_t i = 0; i < was.size(); ++i)
	{
		if (i < layout.size() && was[i] == layout[i]) { to[i] = static_cast<int>(i); continue; }
		const auto it = std::lower_bound(now.begin(), now.end(), std::pair{was[i], -1});
		if (it != now.end() && it->first == was[i]) { to[i] = it->second; }
	}
	const auto moved = [&](int i) { return i >= 0 && i < static_cast<int>(to.size()) ? to[at_(i)] : -1; };
	for (Driver& d : drivers)
	{
		int n = 0;
		for (int k = 0; k < d.seens; ++k) { Seen o = d.seen[at_(k)]; o.body = moved(o.body); if (o.body >= 0) { d.seen[at_(n++)] = o; } }
		d.seens = n;
		n = 0;
		for (int k = 0; k < d.closes; ++k) { const int b = moved(d.close[at_(k)]); if (b >= 0) { d.close[at_(n++)] = b; } }
		d.closes = n;
		d.leader = moved(d.leader);
		d.yields = moved(d.yields);
	}
	for (Waiter& w : waiters) { w.driver = moved(w.driver); }
	std::erase_if(waiters, [](const Waiter& w) { return w.driver < 0; });
}

void Traffic::Sim::step(float dt, const Scene& scene, std::span<const RoadUser> others)
{
	++tick;
	const bool jumped = started && length((scene.eye - lastEye).flat()) > 150;
	lastEye = scene.eye;
	if (jumped) { drivers.clear(); waiters.clear(); std::erase_if(parked, [](const Parked& p) { return p.spot != 0; }); }
	amount = trafficAt(scene.hour, scene.poya ? 6 : scene.day);
	wet = scene.rain;

	for (size_t i = drivers.size(); i-- > 0;)
	{
		const Driver& d = drivers[i];
		const Vec3 at{d.axle.x, d.height, d.axle.y};
		const float far = length(d.axle - scene.eye.flat());
		const bool lost = d.still > 25 && d.why != Driver::Why::Light && d.why != Driver::Why::Call && d.held <= 0;
		const bool last = d.pieces == 1 && !net.isTurn(d.path[0]);
		// Out of the map. The player cannot come near this place, so it may be seen.
		if (last && leaves(d.path[0]) && d.s + d.front + 1 > net.piece(d.path[0]).length) { drivers.erase(drivers.begin() + static_cast<std::ptrdiff_t>(i)); continue; }
		const bool away = far > settings.radius + Beyond, end = last && !leaves(d.path[0]) && net.ways()[at_(d.path[0])].turns == 0;
		if (!away && !lost && !end) { continue; }
		if (away ? !wouldSee(scene, at, NearLimit, FarLimit) || far > settings.radius * 1.6f : !wouldSee(scene, at, lost ? LostLimit : NearLimit, FarLimit))
		{
			figures.removedStuck += lost;
			drivers.erase(drivers.begin() + static_cast<std::ptrdiff_t>(i));
		}
	}
	gather(others);
	listIn -= dt; fillIn -= dt; parkIn -= dt; spotsIn -= dt;
	const bool first = !started || jumped;
	if (first || listIn <= 0) { listRoads(scene); listIn = 0.7f; }
	bool changed = false;
	if (first || parkIn <= 0) { changed = park(scene, first); parkIn = 0.5f; }
	if (first || fillIn <= 0) { const size_t before = drivers.size(); fill(scene, first); fillIn = 0.1f; changed |= drivers.size() != before; }
	if (changed) { gather(others); }
	started = true;

	const int many = static_cast<int>(drivers.size());
	for (int i = 0; i < many; ++i)
	{
		Driver& d = drivers[at_(i)];
		d.car.horn = Horn::None;
		d.car.bumped = false;
		d.owed += dt;
		const float far = length(d.axle - scene.eye.flat());
		const int every = dt > 0.03f || far < 110 ? 1 : far < 200 ? 2 : 3;                       // the far ones are moved less often
		if ((tick + static_cast<uint64_t>(i)) % static_cast<uint64_t>(every)) { continue; }
		drive(i, std::min(d.owed, 0.1f), scene);
		d.owed = 0;
		bodies[at_(i)] = bodyOf(d);
	}
	publish(scene);
}

void Traffic::Sim::publish(const Scene& scene)
{
	cars.clear();
	figures.driving = static_cast<int>(drivers.size());
	figures.wanted = static_cast<int>(wanted);
	figures.waiting = 0;
	const bool dark = scene.hour < 6.1f || scene.hour > 18.15f || scene.rain > 0.55f;
	for (Driver& d : drivers)
	{
		d.car.lamps = dark;
		cars.push_back(d.car);
		figures.waiting += d.speed < 0.3f;
		if (d.why != Driver::Why::Light && d.why != Driver::Why::Call) { figures.longestStill = std::max(figures.longestStill, d.still); }
	}
	for (const Parked& p : parked) { if (p.car.id) { cars.push_back(p.car); } }
}

// ---- Who drives here ----------------------------------------------------------------------------------------------------------------------

void Traffic::Sim::listRoads(const Scene& scene)
{
	const Vec2 eye = scene.eye.flat();
	net.edgesNear(eye, settings.radius, near);
	roads.clear();
	float sum = 0, all = 0;
	for (const int e : near)
	{
		const RoadNet::Edge& edge = net.edges()[at_(e)];
		for (int w = e * 2; w < e * 2 + 2; ++w)
		{
			if (!net.ways()[at_(w)].lanes) { continue; }
			// How much of it lies within the radius, from a few points.
			const std::span<const RoadNet::Point> p = net.pointsOf(w);
			const size_t skip = std::max<size_t>(p.size() / 12, 1);
			int in = 0, of = 0;
			for (size_t k = 0; k < p.size(); k += skip) { in += length(p[k].at.flat() - eye) < settings.radius; ++of; }
			const float km = net.piece(w).length * static_cast<float>(in) / static_cast<float>(of) / 1000;
			const float some = km * PerKm[edge.rank] / (edge.oneway ? 1.0f : 2.0f);
			if (some <= 0) { continue; }
			sum += some;
			roads.push_back({w, sum});
		}
	}
	all = std::min(sum, static_cast<float>(settings.most));
	wanted = all * amount * (1 - 0.12f * scene.rain);
}

vehicle::Kind Traffic::Sim::pick(int rank, const Scene& scene)
{
	const float h = scene.hour;
	const bool buses = h > 5 && h < 21.8f, rush = (h > 6.5f && h < 9) || (h > 16 && h < 19), late = h > 22 || h < 5;
	const float big = rank >= 3 ? 1.0f : 0.0f;
	const std::array<std::pair<K, float>, 12> shares{{
		{K::Tuktuk, late ? 20.0f : 30.0f}, {K::Pulsar, 36 * (1 - 0.55f * scene.rain) * (late ? 0.6f : 1)}, {K::Bus, big * (buses ? (rush ? 7.5f : 5.5f) : 0)},
		{K::Lorry, big * (late ? 9 : rush ? 3.5f : 6)}, {K::Van, 8}, {K::CorollaE80, 5}, {K::CorollaE70, 4}, {K::Micra, 8}, {K::Tucson, 3}, {K::Sportage, 3}, {K::Chr, 5}, {K::Sedan, 7}}};
	float all = 0;
	for (const auto& [kind, share] : shares) { all += share; }
	float at = rng.unit() * all;
	for (const auto& [kind, share] : shares) { at -= share; if (at < 0) { return kind; } }
	return K::Tuktuk;
}

void Traffic::Sim::furnish(Driver& d, K kind, TrafficRole role)
{
	d.rng = Rng(settings.seed * 1000003 + nextId * 7919);
	Rng& r = d.rng;
	const vehicle::VehicleShape& shape = vehicle::shape(kind);
	d.half = halfOf(kind);
	d.ahead = -shape.wheels[0].at.z;
	d.base = d.ahead + shape.wheels[at_(shape.wheelCount - 1)].at.z;
	d.front = d.half.x - d.ahead;
	d.back = d.half.x + d.ahead;
	d.lock = vehicle::model(kind).lock * 0.95f;
	d.car.kind = kind;
	d.car.role = role;
	d.car.look = r.next();
	d.pace = r.range(0.80f, 1.12f);
	d.nerve = r.unit();
	d.courtesy = r.unit();
	d.habit = r.range(-0.22f, 0.22f);
	d.lane = r.chance(0.5f) ? 1 : 0;
	d.nextCall = r.range(20, 240);
	switch (kind)
	{
	case K::Tuktuk: d.accel = 1.3f; d.brakes = 2.5f; d.headway = 0.85f; d.room = 1.0f; d.top = 12.5f; d.slim = d.nerve > 0.35f; d.edge = r.chance(0.8f); d.car.people = static_cast<uint8_t>(1 + (r.chance(0.55f) ? 1 + r.below(3) : 0)); break;
	case K::Pulsar: case K::Scooter: d.accel = 2.3f; d.brakes = 3; d.headway = 0.7f; d.room = 0.7f; d.top = 17; d.bends = 1.15f; d.slim = true; d.edge = r.chance(0.75f); d.car.people = static_cast<uint8_t>(r.chance(0.35f) ? 2 : 1); break;
	case K::Bus: d.accel = 1.05f; d.brakes = 2; d.headway = 0.95f; d.room = 1.4f; d.top = 15.5f; d.bends = 0.85f; d.nerve = 0.45f + d.nerve * 0.55f; d.courtesy *= 0.5f; d.pace += 0.08f; d.car.people = static_cast<uint8_t>(12 + r.below(50)); break;
	case K::Lorry: d.accel = 0.8f; d.brakes = 1.9f; d.headway = 1.4f; d.room = 2; d.top = 12; d.bends = 0.8f; d.nerve *= 0.4f; d.pace = r.range(0.62f, 0.9f); break;
	default: d.accel = 1.7f; d.brakes = 2.6f; d.headway = 1.1f; d.room = 1.4f; d.top = 19; d.car.people = static_cast<uint8_t>(1 + r.below(4)); break;
	}
	switch (role)
	{
	case TrafficRole::Learner: d.pace = 0.6f; d.accel *= 0.55f; d.headway = 2.3f; d.room = 3; d.nerve = 0; d.courtesy = 1; d.car.people = 2; break;
	case TrafficRole::Bread: d.pace = 0.5f; d.edge = true; d.slim = false; d.nerve = 0; d.nextCall = r.range(5, 25); d.car.people = 1; break;
	case TrafficRole::SchoolVan: d.pace = 0.8f; d.nextCall = r.range(5, 30); d.car.people = static_cast<uint8_t>(3 + r.below(8)); break;
	default: break;
	}
}

bool Traffic::Sim::isFree(Vec2 at, Vec2 along, Vec2 half, float room, int except) const
{
	const float reach = length(half) + room;
	for (size_t k = 0; k < bodies.size(); ++k)
	{
		const Body& b = bodies[k];
		const Vec2 d = b.at - at;
		const float r = reach + b.reach;
		if (static_cast<int>(k) != except && dot(d, d) < r * r && boxesMeet(at, along, half, b.at, b.along, b.half, room)) { return false; }
	}
	return true;
}

bool Traffic::Sim::add(K kind, TrafficRole role, int way, float s, const Scene& scene)
{
	Driver d;
	furnish(d, kind, role);
	const RoadNet::Way& w = net.ways()[at_(way)];
	const RoadNet::Piece& p = net.piece(way);
	if (p.length < d.back + d.front + 4) { return false; }
	s = std::clamp(s, d.back + 0.5f, p.length - d.front - 2);
	const RoadNet::Spot q = net.spot(way, s);
	const float most = q.left - d.half.y;
	d.off = w.lanes == 2 ? (d.lane ? -1.0f : 1.0f) * (q.left + q.right) / 4 : d.edge ? std::max(most - 0.4f, 0.0f) : std::min(0.0f, most);
	d.want = d.off;
	d.path[0] = way;
	d.pieces = 1;
	d.s = s;
	d.nose = q.along;
	d.axle = net.spot(way, s, d.off).at.flat();
	const Vec2 middle = d.axle - d.nose * d.ahead;
	if (!isFree(middle, d.nose, d.half, 0.4f)) { return false; }
	// Room ahead and behind at the speed of the road.
	d.speed = std::min({w.limit * d.pace, d.top, q.speed}) * 0.8f;
	for (const Body& b : bodies)
	{
		const Vec2 g = b.at - middle;
		const float ahead = dot(g, d.nose);
		if (std::abs(cross(d.nose, g)) > 2.5f || std::abs(ahead) > 30 || std::abs(b.y - q.at.y) > 3) { continue; }
		const float gap = std::abs(ahead) - b.reach - d.half.x, closing = ahead > 0 ? d.speed - dot(b.speed, d.nose) : dot(b.speed, d.nose) - d.speed;
		if (b.kind != Body::Kind::Person && gap < 4 + std::max(closing, 0.0f) * 2.5f) { return false; }
	}
	d.speed = w.turn >= 0 ? d.speed * 0.6f : d.speed;
	d.car.id = nextId++;
	d.height = q.at.y;
	d.nextLook = 0;
	settle(d, scene);
	drivers.push_back(d);
	bodies.insert(bodies.begin() + static_cast<std::ptrdiff_t>(drivers.size() - 1), bodyOf(d));
	return true;
}

void Traffic::Sim::fill(const Scene& scene, bool first)
{
	if (roads.empty()) { return; }
	int learners = 0, bread = 0, school = 0;
	for (const Driver& d : drivers) { learners += d.car.role == TrafficRole::Learner; bread += d.car.role == TrafficRole::Bread; school += d.car.role == TrafficRole::SchoolVan; }
	const float h = scene.hour;
	const bool bakery = (h > 5.8f && h < 9.5f) || (h > 15 && h < 18.8f), schooldays = scene.day < 5 && !scene.poya && ((h > 6.3f && h < 7.8f) || (h > 13 && h < 14.6f));
	const int tries = first ? 1200 : 14;
	for (int t = 0; t < tries && static_cast<float>(drivers.size()) < wanted; ++t)
	{
		const float at = rng.unit() * roads.back().sum;
		const int way = std::lower_bound(roads.begin(), roads.end(), at, [](const Road& r, float v) { return r.sum < v; })->way;
		// Some come from outside the map, as others drive out of it.
		const bool comes = net.junctions()[at_(net.ways()[at_(way)].from)].leaves && rng.chance(0.4f);
		const float s = comes ? 0 : rng.unit() * net.piece(way).length;
		const int rank = net.edgeOf(way).rank;
		K kind = pick(rank, scene);
		TrafficRole role = kind == K::Bus ? TrafficRole::Bus : TrafficRole::Ordinary;
		if (rank <= 2 && bakery && !bread && rng.chance(0.4f)) { kind = K::Tuktuk; role = TrafficRole::Bread; }
		else if (rank <= 3 && schooldays && school < 2 && rng.chance(0.4f)) { kind = K::Van; role = TrafficRole::SchoolVan; }
		else if (kind == K::Micra && !learners && h > 8 && h < 17 && rng.chance(0.25f)) { role = TrafficRole::Learner; }
		const Vec3 p = net.spot(way, s).at;
		const float far = length((p - scene.eye).flat());
		if (far > settings.radius || (first ? far < 14 : comes ? far < NearLimit : wouldSee(scene, p, NearLimit, std::max(FarLimit, settings.radius * 0.6f)))) { continue; }
		add(kind, role, way, s, scene);
	}
}
}
