#pragma once
// The inside of Crowd. Crowd.cpp fills the surroundings and takes the calls of the game, CrowdWalk.cpp moves people, CrowdPlans.cpp decides what
// they do, CrowdAnimals.cpp has the dogs, cows and birds.
#include "OrbitCore/Crowd.h"

#include <array>
#include <map>
#include <vector>

namespace orbit
{
/** A place on the verge: metres along an edge, which side of it, and which way one walks. */
struct OnVerge
{
	int edge = -1;
	float s = 0;
	bool left = true;                                         // of its points
	bool up = true;                                           // walks along its points
};

/** A place that people go to, and where one leaves the verge for it. */
struct Door
{
	Place place;
	OnVerge from;
	bool reached = true;                                      // no wall in the way
};

struct Walker
{
	enum class Plan : uint8_t { Stroll, ToDoor, AtDoor, ToStop, AtStop, ToBus, ToVerge, Cross, Stay, Listen, Flee, Cower, Argue, Fight, Down, Up, Animal, Gone };

	CrowdPerson p;
	Rng rng;
	float pace = 1.3f, health = 100, lane = 0;                // lane: -1 to 1, which part of the verge they like
	Plan plan = Plan::Stroll;
	float left = 0;                                           // seconds of the plan
	Temper after = Temper::Own;

	OnVerge on;
	Door door;
	int stop = -1;
	uint32_t bus = 0;
	Vec2 aim;

	// Crossing a road
	Plan then = Plan::Stroll;                                 // what comes after it
	float crossAt = 0;                                        // metres along the edge
	bool joins = false;                                       // on the way round a corner to its place on the next verge
	bool wants = false;                                       // crosses as soon as it is there
	bool out = false;                                         // on the road
	OnVerge other;                                            // where they arrive
	bool zebra = false;
	bool again = false;                                       // came to a corner: go on round the junction on the other side
	float waited = 0;

	// What was seen at the last look
	std::array<int, 10> near{};                               // other people close by
	int nears = 0;
	std::array<int, 6> cars{};                                // solid things close by, places in `movers`
	int carsNear = 0;
	float nextLook = 0, owed = 0, glance = 0;
	Vec2 side;                                                // where to step to get out of the way
	float jump = 0;

	float blow = 1;                                           // seconds to the next one
	float circle = 1;
	float round = 0, rounds = 0;                              // counts down after touching something solid, and for how long it has been so
	Vec2 since;                                               // where they were `tried` seconds ago, and have not come away from
	float tried = 0;

	// Animals
	Vec3 home;
	int flock = 0;
	float climb = 0;
};

/** A vehicle, or whatever else stands or moves about, as people see it. */
struct Mover
{
	Vec2 at, along, half, speed;
	float y = 0, fast = 0;
	bool player = false;
	uint32_t id = 0;
};

struct Crowd::Sim
{
	using Plan = Walker::Plan;
	struct Wall { Vec2 at, u, half; float low, high; };
	struct Square { std::vector<Door> doors; std::vector<Wall> walls; std::vector<Vec3> fields; };

	Sim(const RoadNet& n, const CrowdSettings& s) : net(n), settings(s), rng(s.seed * 977 + 5) {}

	void step(float dt, const Scene& scene, std::span<const TrafficCar> cars, std::span<const RoadUser> others);
	Walker* find(uint32_t id);

	// Crowd.cpp
	void addSquare(int cx, int cz, const std::vector<Place>& places, std::span<const Solid> solids, std::vector<Vec3> fields);
	bool wallBetween(Vec2 a, Vec2 b, float y) const;
	void gather(std::span<const TrafficCar> cars, std::span<const RoadUser> others);
	void list(const Scene& scene);
	void fill(const Scene& scene, bool first);
	Walker make(PersonKind kind);
	PersonKind pick(const Scene& scene);
	void clothe(Walker& w, const Scene& scene);
	uint32_t add(Walker w, const Scene& scene);
	bool free(Vec2 at, float room) const;
	OnVerge verge(Vec2 at) const;
	void publish();

	// CrowdWalk.cpp
	Vec3 point(const OnVerge& on, float lane = 0) const;
	OnVerge ahead(const Walker& w, float metres) const;
	void look(int i, const Scene& scene);
	float go(Walker& w, Vec2 to, float speed, float dt);
	void walkVerge(Walker& w, float speed, float dt);
	void corner(Walker& w, int junction);
	void startCross(Walker& w, Plan then);
	void cross_(Walker& w, float dt);
	OnVerge landing(const Walker& w) const;
	Vec2 reach(int edge) const;
	bool roadFree(const Walker& w, Vec2 from, Vec2 to, float speed) const;
	void face(Walker& w, Vec2 along, float dt, float rate = 6);
	void act(Walker& w, Act a);
	void ground(Walker& w, const Scene& scene) const;

	// CrowdPlans.cpp
	void think(int i, float dt, const Scene& scene);
	void stroll(Walker& w, float dt, const Scene& scene);
	void newAim(Walker& w, const Scene& scene);
	void toVerge(Walker& w);
	void atDoor(Walker& w, float dt);
	void atStop(Walker& w, float dt);
	void fight(Walker& w, float dt);
	void take(Walker& w, Temper temper, Vec2 from);
	void buses(float dt, const Scene& scene);
	const Mover* player() const;

	// CrowdAnimals.cpp
	void fillAnimals(const Scene& scene, bool first);
	void animal(Walker& w, float dt, const Scene& scene);

	const RoadNet& net;
	CrowdSettings settings;
	Rng rng;
	uint32_t nextId = 1;
	uint64_t tick = 0;
	bool started = false;
	Vec3 lastEye;
	float listIn = 0, fillIn = 0;
	int flocks = 0;

	std::vector<Walker> walkers;
	std::vector<CrowdPerson> shown;
	std::vector<RoadUser> asUsers;
	std::vector<Mover> movers;
	std::span<const TrafficCar> cars;
	struct Halt { int left = 0; float next = 0; bool open = false; };
	std::map<uint32_t, Halt> halts;                           // buses that stand at a stop, by id: who still gets out

	struct Verge { int edge; float sum; };
	std::vector<Verge> verges;
	std::vector<const Door*> doors;
	std::vector<int> near;
	std::map<std::pair<int, int>, Square> squares;
	float wanted = 0;
	Figures figures;
};

float peopleAt(float hour, int day);
}
