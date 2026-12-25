#include "CrowdSim.h"

#include <algorithm>

namespace orbit
{
namespace
{
using Plan = Walker::Plan;
size_t at_(int i) { return static_cast<size_t>(i); }

constexpr float NearLimit = 35, Beyond = 20;                  // nobody comes or goes nearer than this; metres outside the radius before they go
constexpr float PerKm[7] = {0, 7, 18, 45, 70, 90, 0};         // people on a kilometre of road at the busiest hour, by rank
}

float peopleAt(float hour, int day)
{
	constexpr Vec2 Curve[] = {{0, 0.03f}, {4, 0.03f}, {5.5f, 0.2f}, {6.5f, 0.6f}, {7.5f, 1}, {9, 0.8f}, {11, 0.75f}, {13.5f, 0.9f}, {15, 0.7f}, {17, 1}, {18.5f, 0.95f}, {20, 0.55f}, {21, 0.3f},
		{22, 0.1f}, {24, 0.03f}};
	const float h = hour - 24 * std::floor(hour / 24);
	float v = Curve[0].y;
	for (size_t i = 0; i + 1 < std::size(Curve); ++i) { if (h >= Curve[i].x) { v = lerp(Curve[i].y, Curve[i + 1].y, clamp01((h - Curve[i].x) / (Curve[i + 1].x - Curve[i].x))); } }
	return day == 6 ? v * 0.8f : v;
}

std::vector<Vec3> fieldsOf(int cx, int cz, const Arrays& chunk)
{
	std::vector<Vec3> out;
	const std::span<const uint8_t> soil = chunk.bytes("soil");
	const std::span<const float> height = chunk.floats("height");
	if (soil.size() != 64 * 64 * 3 || height.size() != 65 * 65) { return out; }
	for (size_t z = 2; z < 62; z += 6)
	{
		for (size_t x = 2; x < 62; x += 6)
		{
			bool all = true;                                  // paddy round it too: not at the foot of a house
			for (const auto& [dx, dz] : {std::pair{0, 0}, {2, 0}, {-2, 0}, {0, 2}, {0, -2}}) { all &= soil[((z + static_cast<size_t>(dz)) * 64 + x + static_cast<size_t>(dx)) * 3 + 1] > 170; }
			if (all) { out.push_back({(static_cast<float>(cx) + static_cast<float>(x) / 64) * ChunkSize, height[z * 65 + x], (static_cast<float>(cz) + static_cast<float>(z) / 64) * ChunkSize}); }
		}
	}
	return out;
}

// ---- The interface -----------------------------------------------------------------------------------------------------------------------

Crowd::Crowd(const RoadNet& net, const CrowdSettings& settings) : sim(std::make_unique<Sim>(net, settings)) {}
Crowd::~Crowd() = default;
Crowd::Crowd(Crowd&&) noexcept = default;

void Crowd::set(const CrowdSettings& settings) { sim->settings = settings; }
void Crowd::addSquare(int cx, int cz, std::vector<Place> places, std::span<const Solid> solids, std::vector<Vec3> fields) { sim->addSquare(cx, cz, places, solids, std::move(fields)); }
void Crowd::removeSquare(int cx, int cz) { sim->squares.erase({cx, cz}); sim->doors.clear(); sim->listIn = 0; }
std::span<const CrowdPerson> Crowd::people() const { return sim->shown; }
std::span<const RoadUser> Crowd::users() const { return sim->asUsers; }
Crowd::Figures Crowd::figures() const { return sim->figures; }
const CrowdPerson* Crowd::find(uint32_t id) const { for (const CrowdPerson& p : sim->shown) { if (p.id == id) { return &p; } } return nullptr; }
void Crowd::step(float dt, const Scene& scene, std::span<const TrafficCar> cars, std::span<const RoadUser> others) { sim->step(std::clamp(dt, 0.0f, 0.1f), scene, cars, others); }

bool Crowd::knocked(uint32_t id, Vec2 direction, float v, Temper after)
{
	Walker* w = sim->find(id);
	if (!w) { return false; }
	w->health = std::max(w->health - std::abs(v) * 5, 1.0f);
	w->plan = Plan::Down;
	w->after = after;
	// After a bad accident they stay down until somebody helps them.
	w->left = std::abs(v) > 11 ? 90.0f : 1.2f + std::abs(v) * 0.5f;
	w->p.speed = w->p.sideways = 0;
	w->p.crosses = false;
	w->side = normal(direction);
	sim->act(*w, isAnimal(w->p.kind) ? Act::Run : Act::Lie);
	if (isAnimal(w->p.kind)) { w->plan = Plan::Animal; w->left = 6; }
	return true;
}

Crowd::Blow Crowd::struck(uint32_t id, Vec2 direction, float power)
{
	Walker* w = sim->find(id);
	if (!w || w->plan == Plan::Down || w->plan == Plan::Up) { return Blow::Missed; }
	if (isAnimal(w->p.kind)) { threatened(id, w->p.at - Vec3{direction.x, 0, direction.y}); return Blow::Hit; }
	const bool fights = w->plan == Plan::Fight;
	if (fights && w->p.act == Act::Guard && w->rng.chance(0.35f)) { return Blow::Blocked; }
	w->health -= power;
	w->p.shouts = w->rng.chance(0.6f);
	if (w->health <= 0 || (power > 22 && w->rng.chance(0.4f)))
	{
		const bool out = w->health <= 0;
		w->plan = Plan::Down;
		w->left = out ? w->rng.range(12, 20) : w->rng.range(1.5f, 3);
		w->after = out ? Temper::Flees : fights ? Temper::Fights : Temper::Own;
		if (out) { w->health = 40; }
		w->p.speed = w->p.sideways = 0;
		w->side = normal(direction);
		sim->act(*w, Act::Lie);
		return Blow::Down;
	}
	if (!fights) { sim->take(*w, Temper::Own, w->p.at.flat() - direction); }
	else if (w->health < 28 && w->rng.chance(0.4f)) { sim->take(*w, Temper::Flees, w->p.at.flat() - direction); }
	sim->act(*w, Act::Reel);
	return Blow::Hit;
}

bool Crowd::threatened(uint32_t id, Vec3 from)
{
	Walker* w = sim->find(id);
	if (!w || w->plan == Plan::Down || w->plan == Plan::Up || w->plan == Plan::Fight || w->plan == Plan::Flee) { return w != nullptr; }
	if (isAnimal(w->p.kind)) { w->left = 0; w->side = normal(w->p.at.flat() - from.flat()); w->jump = 5; return true; }
	const float dice = w->rng.unit();
	if (dice < 0.4f)
	{
		w->plan = Plan::Cower;
		w->left = w->rng.range(4, 7);
		w->p.speed = 0;
		w->p.watches = true;
		w->p.eyes = from + Vec3{0, 1.5f, 0};
		sim->act(*w, Act::HandsUp);
	}
	else { sim->take(*w, dice < 0.55f ? Temper::Cowers : Temper::Flees, from.flat()); }
	return true;
}

bool Crowd::pushed(uint32_t id, Vec2 direction)
{
	Walker* w = sim->find(id);
	if (!w || w->plan == Plan::Down || w->plan == Plan::Up) { return w != nullptr; }
	w->side = normal(direction);
	w->jump = std::max(w->jump, 0.35f);
	if (!isAnimal(w->p.kind) && w->plan != Plan::Fight) { w->p.shouts = w->rng.chance(0.25f); w->glance = 2; }
	return true;
}

bool Crowd::spokenTo(uint32_t id, Vec3 from)
{
	Walker* w = sim->find(id);
	if (!w || isAnimal(w->p.kind) || w->out) { return false; }
	switch (w->plan)
	{
	case Plan::Stroll: case Plan::ToDoor: case Plan::ToStop: case Plan::Stay: case Plan::AtStop: case Plan::AtDoor: case Plan::Listen: break;
	default: return false;
	}
	if (w->plan == Plan::Stroll || w->plan == Plan::ToDoor || w->plan == Plan::ToStop) { w->then = w->plan; w->plan = Plan::Listen; }
	else if (w->plan != Plan::Listen) { w->glance = 6; }
	if (w->plan == Plan::Listen) { w->left = 6; sim->act(*w, Act::Listen); }
	w->p.speed = 0;
	w->p.watches = true;
	w->p.eyes = from;
	return true;
}

void Crowd::alarm(Vec3 at, float reach)
{
	for (Walker& w : sim->walkers)
	{
		const float far = length(w.p.at - at);
		if (far > reach || w.plan == Plan::Down || w.plan == Plan::Up || w.plan == Plan::Fight || w.plan == Plan::Flee) { continue; }
		if (isAnimal(w.p.kind)) { threatened(w.p.id, at); continue; }
		if (w.rng.chance(far < reach * 0.4f ? 0.75f : 0.35f)) { sim->take(w, Temper::Flees, at.flat()); continue; }
		if (w.out) { continue; }                               // not in the middle of the road
		w.plan = Plan::Cower;
		w.left = w.rng.range(5, 9);
		w.p.speed = 0;
		w.p.watches = true;
		w.p.eyes = at + Vec3{0, 1.2f, 0};
		sim->act(w, Act::Nervous);
	}
}

bool Crowd::rest(uint32_t id, Vec3 at, float heading)
{
	Walker* w = sim->find(id);
	if (!w || w->plan != Plan::Down) { return false; }
	w->p.at = at;
	w->p.heading = heading;
	w->left = std::max(w->left, 0.6f);
	return true;
}

uint32_t Crowd::adopt(PersonKind kind, uint32_t look, Vec3 at, float heading, Temper temper)
{
	Walker w = sim->make(kind);
	w.p.look = look;
	w.p.at = at;
	w.p.heading = heading;
	w.p.door = true;
	const uint32_t id = w.p.id;
	sim->take(w, temper, at.flat() - turned(heading));
	sim->walkers.push_back(w);
	sim->shown.push_back(w.p);
	return id;
}

bool Crowd::take(uint32_t id, CrowdPerson* out)
{
	const CrowdPerson* p = id ? find(id) : nullptr;
	if (!p) { return false; }
	if (out) { *out = *p; }
	std::erase_if(sim->walkers, [&](const Walker& w) { return w.p.id == id; });
	std::erase_if(sim->shown, [&](const CrowdPerson& o) { return o.id == id; });
	for (Walker& w : sim->walkers) { w.nears = 0; w.nextLook = 0; }
	return true;
}

void Crowd::clear()
{
	sim->walkers.clear();
	sim->shown.clear();
	sim->asUsers.clear();
	sim->halts.clear();
	sim->started = false;
}

// ---- Places ------------------------------------------------------------------------------------------------------------------------------

void Crowd::Sim::addSquare(int cx, int cz, const std::vector<Place>& places, std::span<const Solid> solids, std::vector<Vec3> fields)
{
	Square& q = squares[{cx, cz}];
	q = {};
	const Vec2 corner{static_cast<float>(cx) * ChunkSize, static_cast<float>(cz) * ChunkSize};
	for (const Solid& s : solids)
	{
		if (std::abs(s.pitch) > 0.3f || s.half.y < 0.25f) { continue; }                          // a roof, a kerb
		q.walls.push_back({s.at.flat() + corner, turned(s.yaw), {s.half.x, s.half.z}, s.at.y - s.half.y, s.at.y + s.half.y});
	}
	q.fields = std::move(fields);
	for (const Place& p : places)
	{
		Door d;
		d.place = p;
		if (p.space > 14 || p.kind == Place::Kind::Fuel) { continue; }
		d.from = verge(p.at.flat() + p.out * std::min(p.space, 3.0f));
		if (d.from.edge < 0) { continue; }
		const Vec2 ends = reach(d.from.edge);
		if (ends.y - ends.x < 2) { continue; }
		d.from.s = std::clamp(d.from.s, ends.x + 0.8f, ends.y - 0.8f);
		const Vec2 start = point(d.from).flat(), end = p.at.flat() + p.out * 1.0f;
		d.reached = length(start - end) < 18 && dot(start - p.at.flat(), p.out) > 0 && !wallBetween(start, end, p.at.y);
		if (d.reached) { q.doors.push_back(d); }
	}
	doors.clear();                                            // they pointed into the old list
	listIn = 0;
}

/** Whether somebody 0.4 m wide would touch a wall on the straight way. Only knows the walls that addSquare() was given. */
bool Crowd::Sim::wallBetween(Vec2 a, Vec2 b, float y) const
{
	const Vec2 middle = (a + b) * 0.5f, u = normal(b - a), half{length(b - a) / 2, 0.2f};
	if (half.x < 1e-3f) { return false; }
	const auto cell = [](float v) { return static_cast<int>(std::floor(v / ChunkSize)); };
	for (int z = cell(middle.y - 20); z <= cell(middle.y + 20); ++z)
	{
		for (int x = cell(middle.x - 20); x <= cell(middle.x + 20); ++x)
		{
			const auto it = squares.find({x, z});
			if (it == squares.end()) { continue; }
			for (const Wall& w : it->second.walls)
			{
				const float reach = half.x + w.half.x + w.half.y;
				const Vec2 d = w.at - middle;
				if (w.high > y + 0.45f && w.low < y + 1.6f && dot(d, d) < reach * reach && boxesMeet(middle, u, half, w.at, w.u, w.half)) { return true; }
			}
		}
	}
	return false;
}

/** The nearest place on an edge's verge that is not on another road. Edge -1 when there is none. */
OnVerge Crowd::Sim::verge(Vec2 at) const
{
	OnVerge best;
	float least = 1e9f;
	std::vector<int> close;
	for (const float reach : {12.0f, 30.0f})
	{
		net.edgesNear(at, reach, close);
		for (const int e : close)
		{
			const RoadNet::Edge& edge = net.edges()[at_(e)];
			if (edge.rank > 5 || edge.elevated) { continue; }
			const std::span<const Vec3> p = net.line(e);
			float s = 0, far = 1e9f;
			for (size_t k = 0; k + 1 < p.size(); ++k)
			{
				const Vec2 g = p[k + 1].flat() - p[k].flat(), d = at - p[k].flat();
				const float u = clamp01(dot(d, g) / std::max(dot(g, g), 1e-6f)), l = length(d - g * u);
				if (l < far) { far = l; s = (static_cast<float>(k) + u) * edge.step; }
			}
			for (const bool left : {true, false})
			{
				const OnVerge on{e, s, left, true};
				const Vec2 q = point(on).flat();
				const float l = length(q - at) + (net.verge(e, s, left).open ? 0.0f : 3.0f);
				if (l < least && net.gap(q, 2) > -0.5f) { least = l; best = on; }
			}
		}
		if (best.edge >= 0) { break; }
	}
	return best;
}

// ---- One step ----------------------------------------------------------------------------------------------------------------------------

Walker* Crowd::Sim::find(uint32_t id)
{
	for (Walker& w : walkers) { if (w.p.id == id && id) { return &w; } }
	return nullptr;
}

const Mover* Crowd::Sim::player() const
{
	for (const Mover& m : movers) { if (m.player) { return &m; } }
	return nullptr;
}

void Crowd::Sim::gather(std::span<const TrafficCar> all, std::span<const RoadUser> others)
{
	cars = all;
	movers.clear();
	for (const RoadUser& o : others)
	{
		if (o.kind == RoadUser::Kind::Person) { continue; }
		movers.push_back({o.at.flat(), turned(o.heading), o.half, o.speed, o.at.y, length(o.speed), o.kind == RoadUser::Kind::Player, o.id});
	}
	for (const TrafficCar& c : all)
	{
		const Vec2 u = turned(c.heading);
		const Vec3 size = vehicle::shape(c.kind).size;
		movers.push_back({c.at.flat(), u, {size.z / 2, size.x / 2}, u * c.speed, c.at.y, std::abs(c.speed), false, c.id});
	}
}

void Crowd::Sim::step(float dt, const Scene& scene, std::span<const TrafficCar> all, std::span<const RoadUser> others)
{
	++tick;
	const bool jumped = started && length((scene.eye - lastEye).flat()) > 100;
	lastEye = scene.eye;
	if (jumped) { walkers.clear(); halts.clear(); }
	gather(all, others);
	const bool night = scene.hour < 5.6f || scene.hour > 18.6f;
	const size_t before = walkers.size();
	std::erase_if(walkers, [&](const Walker& w)
	{
		const float far = length((w.p.at - scene.eye).flat());
		if (w.plan == Plan::Gone) { return true; }
		const bool leaves = far > settings.radius + Beyond || (night && isBird(w.p.kind));
		return leaves && (far > settings.radius * 1.7f || !wouldSee(scene, w.p.at, NearLimit, settings.radius * 0.8f));
	});
	if (walkers.size() != before) { for (Walker& w : walkers) { w.nears = 0; w.nextLook = 0; } }          // they know each other by their place in the list
	listIn -= dt; fillIn -= dt;
	const bool first = !started || jumped;
	if (first || listIn <= 0) { list(scene); listIn = 0.8f; }
	for (Walker& w : walkers) { w.p.door = w.p.lands = w.p.shouts = false; }
	if (first || fillIn <= 0) { fill(scene, first); fillAnimals(scene, first); fillIn = 0.15f; }
	started = true;
	buses(dt, scene);

	for (int i = 0; i < static_cast<int>(walkers.size()); ++i)
	{
		Walker& w = walkers[at_(i)];
		w.owed += dt;
		const float far = length((w.p.at - scene.eye).flat());
		const int every = dt > 0.03f || far < 35 ? 1 : far < 70 ? 2 : 4;                          // the far ones are moved less often
		if ((tick + static_cast<uint64_t>(i)) % static_cast<uint64_t>(every)) { continue; }
		const float own = std::min(w.owed, 0.1f);
		w.owed = 0;
		w.nextLook -= own;
		if (w.nextLook <= 0) { look(i, scene); }
		w.p.actTime += own;
		if (isAnimal(w.p.kind)) { animal(w, own, scene); } else { think(i, own, scene); }
		const float stride = (0.62f + 0.55f * std::abs(w.p.speed)) * w.p.size;                    // metres of a double step
		w.p.phase += std::hypot(w.p.speed, w.p.sideways) * own / stride;
		w.p.phase -= std::floor(w.p.phase);
		if (w.p.act != Act::Fly) { ground(w, scene); }
	}
	publish();
}

void Crowd::Sim::publish()
{
	shown.clear();
	asUsers.clear();
	figures.people = 0;
	for (const Walker& w : walkers)
	{
		if (w.plan == Plan::Gone) { continue; }
		shown.push_back(w.p);
		figures.people += !isAnimal(w.p.kind);
		if (isBird(w.p.kind)) { continue; }
		RoadUser u;
		u.id = w.p.id;
		u.kind = w.p.kind == PersonKind::Cow ? RoadUser::Kind::Thing : RoadUser::Kind::Person;
		u.at = w.p.at;
		u.heading = w.p.heading;
		u.half = w.p.kind == PersonKind::Cow ? Vec2{1.05f, 0.35f} : w.p.act == Act::Lie ? Vec2{0.85f, 0.3f} : Vec2{0.25f, 0.25f};
		u.speed = turned(w.p.heading) * w.p.speed + leftOf(turned(w.p.heading)) * w.p.sideways;
		u.crosses = w.p.crosses;
		asUsers.push_back(u);
	}
	figures.wanted = static_cast<int>(wanted);
}

// ---- Who is here --------------------------------------------------------------------------------------------------------------------------

void Crowd::Sim::list(const Scene& scene)
{
	const Vec2 eye = scene.eye.flat();
	net.edgesNear(eye, settings.radius, near);
	verges.clear();
	float sum = 0;
	for (const int e : near)
	{
		const RoadNet::Edge& edge = net.edges()[at_(e)];
		if (edge.elevated || edge.rank > 5 || edge.length < 4) { continue; }
		const std::span<const Vec3> p = net.line(e);
		const size_t skip = std::max<size_t>(p.size() / 8, 1);
		int in = 0, of = 0;
		for (size_t k = 0; k < p.size(); k += skip) { in += length(p[k].flat() - eye) < settings.radius; ++of; }
		const float some = edge.length * static_cast<float>(in) / static_cast<float>(of) / 1000 * PerKm[edge.rank];
		if (some <= 0) { continue; }
		sum += some;
		verges.push_back({e, sum});
	}
	doors.clear();
	float visits = 0;
	for (const auto& [where, q] : squares)
	{
		for (const Door& d : q.doors)
		{
			if (length(d.place.at.flat() - eye) > settings.radius || !isOpen(d.place, scene.hour, scene.day)) { continue; }
			doors.push_back(&d);
			visits += d.place.kind == Place::Kind::Market ? 12.0f : d.place.kind >= Place::Kind::Gate ? 0.1f : 1.1f;
		}
	}
	wanted = std::min(sum + visits, static_cast<float>(settings.most)) * peopleAt(scene.hour, scene.poya ? 6 : scene.day) * (1 - 0.5f * scene.rain);
}

PersonKind Crowd::Sim::pick(const Scene& scene)
{
	const float h = scene.hour, dice = rng.unit();
	const bool school = scene.day < 5 && !scene.poya && ((h > 6.4f && h < 7.8f) || (h > 13.3f && h < 14.5f));
	const float children = school ? 0.42f : h > 7 && h < 20 ? 0.07f : 0.0f;
	if (dice < children) { return rng.chance(0.5f) ? PersonKind::Boy : PersonKind::Girl; }
	if (dice < children + 0.012f) { return PersonKind::Monk; }
	if (dice < children + 0.13f && h > 5 && h < 21) { return rng.chance(0.5f) ? PersonKind::OldMan : PersonKind::OldWoman; }
	return rng.chance(h > 20 || h < 5 ? 0.8f : 0.55f) ? PersonKind::Man : PersonKind::Woman;
}

Walker Crowd::Sim::make(PersonKind kind)
{
	Walker w;
	w.rng = Rng(settings.seed * 1000003 + nextId * 7919);
	w.p.id = nextId++;
	w.p.kind = kind;
	w.p.look = w.rng.next();
	const bool old = kind == PersonKind::OldMan || kind == PersonKind::OldWoman, child = kind == PersonKind::Boy || kind == PersonKind::Girl;
	w.p.size = child ? w.rng.range(0.68f, 0.95f) : w.rng.range(0.94f, 1.05f);
	w.pace = old ? w.rng.range(0.7f, 1.0f) : child ? w.rng.range(1.0f, 1.5f) : w.rng.range(1.0f, 1.5f);
	w.health = w.rng.range(55, 100);
	w.lane = w.rng.range(-1, 1);
	w.circle = w.rng.chance(0.5f) ? 1.0f : -1.0f;
	w.p.phase = w.rng.unit();
	return w;
}

void Crowd::Sim::clothe(Walker& w, const Scene& scene)
{
	Rng& r = w.rng;
	CrowdPerson& p = w.p;
	const float h = scene.hour;
	const bool child = p.kind == PersonKind::Boy || p.kind == PersonKind::Girl, old = p.kind == PersonKind::OldMan || p.kind == PersonKind::OldWoman, woman = p.kind == PersonKind::Woman || p.kind == PersonKind::OldWoman;
	const bool weekday = scene.day < 5 && !scene.poya, office = weekday && ((h > 6.5f && h < 9.2f) || (h > 16.3f && h < 19));
	if (p.kind == PersonKind::Monk) { p.dress = Dress::Robe; }
	else if (scene.poya && r.chance(0.35f)) { p.dress = Dress::White; }
	else if (child && weekday && ((h > 6.2f && h < 8) || (h > 13.2f && h < 15))) { p.dress = Dress::School; p.carry = Carry::SchoolBag; }
	else if (!child && !old && office && r.chance(0.35f)) { p.dress = Dress::Office; }
	else if (r.chance(old ? 0.6f : child ? 0.0f : 0.14f)) { p.dress = Dress::Traditional; }
	else if (p.kind == PersonKind::Man && h > 7 && h < 18 && r.chance(0.09f)) { p.dress = Dress::Worker; }
	else if (p.kind == PersonKind::Man && r.chance(0.012f)) { p.dress = Dress::Police; }
	const bool sun = h > 9.5f && h < 15.5f && scene.rain < 0.05f;
	if (scene.rain > 0.12f ? r.chance(child ? 0.45f : 0.75f) : sun && woman && r.chance(0.22f)) { p.carry = Carry::Umbrella; p.open = true; }
	else if (p.carry == Carry::Nothing && !child) { p.carry = r.chance(woman ? 0.45f : 0.16f) ? Carry::Bag : r.chance(0.05f) ? Carry::Basket : Carry::Nothing; }
}

bool Crowd::Sim::free(Vec2 at, float room) const
{
	for (const Walker& w : walkers) { const Vec2 d = w.p.at.flat() - at; if (dot(d, d) < room * room) { return false; } }
	for (const Mover& m : movers) { if (boxesMeet(at, {1, 0}, {0.25f, 0.25f}, m.at, m.along, m.half, 0.15f)) { return false; } }
	return true;
}

uint32_t Crowd::Sim::add(Walker w, const Scene& scene)
{
	const uint32_t id = w.p.id;
	w.nextLook = w.rng.range(0, 0.2f);
	w.p.actTime = w.rng.range(0, 4);
	ground(w, scene);
	walkers.push_back(w);
	return id;
}

void Crowd::Sim::fill(const Scene& scene, bool first)
{
	Scene wider = scene;
	wider.sight += 0.05f;                                     // nobody starts at the very edge of the picture and is in it a step later
	const auto unseen = [&](Vec3 at)
	{
		const float far = length((at - scene.eye).flat());
		return far < settings.radius && (first ? far > 4 : !wouldSee(wider, at, NearLimit, settings.radius * 0.8f));
	};
	int people = 0;
	for (const Walker& w : walkers) { people += !isAnimal(w.p.kind); }
	const int tries = first ? 1500 : 10;
	for (int t = 0; t < tries && static_cast<float>(people) < wanted; ++t)
	{
		// In front of a shop, out of a door, or along the road.
		const float dice = rng.unit();
		if (!doors.empty() && dice < 0.45f)
		{
			const Door& d = *doors[at_(rng.below(static_cast<int>(doors.size())))];
			const bool home = d.place.kind >= Place::Kind::Gate;
			if (home && !rng.chance(0.2f)) { continue; }
			const Vec2 along = leftOf(d.place.out), foot = d.place.at.flat() + along * rng.range(-0.35f, 0.35f) * d.place.width;
			if (!first && dice < 0.12f && length((d.place.at - scene.eye).flat()) > 6)
			{
				// Out of the door, also in view.
				Walker w = make(pick(scene));
				clothe(w, scene);
				const Vec2 at = d.place.at.flat() + d.place.out * 0.35f;
				if (!free(at, 0.6f)) { continue; }
				w.p.at = {at.x, d.place.at.y, at.y};
				w.p.heading = angleOf(d.place.out);
				w.p.door = true;
				w.on = d.from;
				w.on.up = w.rng.chance(0.5f);
				w.plan = Plan::ToVerge;
				add(w, scene);
				++people;
				continue;
			}
			const Vec2 middle = foot + d.place.out * std::min(1.3f, std::max(d.place.space * 0.6f, 0.8f));
			if (home || !unseen({middle.x, d.place.at.y, middle.y}) || !free(middle, 1.6f) || net.gap(middle, 4) < 0.7f) { continue; }
			// One to three: they talk, look at a phone, or are customers.
			const int many = 1 + rng.below(3);
			const float turn = rng.range(0, 2 * Pi), stay = rng.range(20, 90);
			uint32_t with = 0;
			for (int k = 0; k < many; ++k)
			{
				Walker w = make(pick(scene));
				clothe(w, scene);
				w.on = d.from;
				w.on.up = w.rng.chance(0.5f);
				const Vec2 at = many > 1 ? middle + turned(turn + 2 * Pi * static_cast<float>(k) / static_cast<float>(many)) * 0.5f : middle;
				w.p.at = {at.x, d.place.at.y, at.y};
				if (!unseen(w.p.at)) { continue; }
				w.left = stay + w.rng.range(0, 3);
				if (many > 1)
				{
					w.plan = Plan::Stay;
					w.p.heading = angleOf(middle - at);
					w.p.with = with;
					if (Walker* o = find(with)) { if (!o->p.with) { o->p.with = w.p.id; } }
					act(w, k ? Act::Listen : Act::Talk);
				}
				else { w.door = d; w.plan = Plan::ToDoor; w.aim = foot + d.place.out * 0.6f; w.p.heading = angleOf(d.place.out * -1.0f); w.on.s = d.from.s; w.again = true; }
				with = add(w, scene);
				++people;
			}
			continue;
		}
		if (verges.empty()) { continue; }
		const float at = rng.unit() * verges.back().sum;
		OnVerge on;
		on.edge = std::lower_bound(verges.begin(), verges.end(), at, [](const Verge& v, float x) { return v.sum < x; })->edge;
		const RoadNet::Edge& e = net.edges()[at_(on.edge)];
		on.s = rng.unit() * e.length;
		on.left = rng.chance(0.5f);
		on.up = rng.chance(0.5f);
		const Vec3 p = point(on);
		if (!net.verge(on.edge, on.s, on.left).open || !unseen(p) || !free(p.flat(), 1.0f) || net.gap(p.flat(), 3) < 0.1f) { continue; }
		// Two or three who go the same way, or one alone. Children go to school together.
		Walker w = make(pick(scene));
		clothe(w, scene);
		w.on = on;
		w.p.at = p;
		w.plan = Plan::Stroll;
		w.p.heading = angleOf((net.beside(on.edge, on.s + (on.up ? 1.0f : -1.0f), on.left) - p).flat());
		w.p.speed = w.pace;
		act(w, Act::Walk);
		if (w.rng.chance(0.75f)) { newAim(w, scene); }
		const Walker lead = w;
		add(w, scene);
		++people;
		const bool child = lead.p.kind == PersonKind::Boy || lead.p.kind == PersonKind::Girl;
		const int more = rng.chance(child ? 0.7f : 0.25f) ? 1 + rng.below(2) : 0;
		for (int k = 1; k <= more; ++k)
		{
			Walker o = make(child ? (rng.chance(0.5f) ? PersonKind::Boy : PersonKind::Girl) : pick(scene));
			clothe(o, scene);
			o.on = on;
			o.on.s += (on.up ? -0.95f : 0.95f) * static_cast<float>(k);
			if (o.on.s < 0.5f || o.on.s > e.length - 0.5f) { continue; }
			o.p.at = point(o.on);
			if (!free(o.p.at.flat(), 0.5f) || !unseen(o.p.at)) { continue; }
			o.p.heading = lead.p.heading;
			o.pace = lead.pace * 1.02f;
			o.p.speed = lead.p.speed;
			o.p.with = lead.p.id;
			act(o, Act::Walk);
			add(o, scene);
			++people;
		}
	}
}
}
