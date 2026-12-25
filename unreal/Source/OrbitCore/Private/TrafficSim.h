#pragma once
// The inside of Traffic. Traffic.cpp fills the surroundings, TrafficDrive.cpp drives, TrafficParked.cpp puts vehicles beside the road.
#include "OrbitCore/Traffic.h"

#include <array>
#include <map>
#include <vector>

namespace orbit
{
inline constexpr int MostPieces = 14;

/** Somebody in the way, in the strip of road that a driver follows: metres from the front axle along it, and to the left of its line. */
struct Seen
{
	float s0, s1, lo, hi;                                     // the near and the far end, the right and the left side
	float v, side;                                            // speed along the strip and to the left
	int body;
};

struct Driver
{
	TrafficCar car;
	Rng rng;

	// The vehicle
	Vec2 half;
	float front = 0.7f, back = 3.5f;                          // from the front axle to the bumpers
	float ahead = 1.2f, base = 2.5f;                          // from the middle to the front axle, and between the axles
	float lock = 0.6f;

	// The driver
	float accel = 1.6f, brakes = 2.5f, headway = 1.1f, room = 1.5f, top = 17;
	float pace = 1, nerve = 0.5f, courtesy = 0.5f, bends = 1;
	bool slim = false;                                        // passes queues on either side: motorbikes, and three-wheelers where there is room
	bool edge = false;                                        // keeps to the left edge
	float habit = 0;                                          // how far from the usual line this one drives
	int lane = 0;                                             // on roads with two lanes in one direction, 0 is the left one

	// Where
	std::array<int, MostPieces> path{};                       // pieces of the network, the first is the current one
	std::array<bool, MostPieces> granted{};                   // for turns: this driver may go
	int pieces = 0;
	float s = 0, off = 0;                                     // of the front axle
	float lo = -1, hi = 1;                                    // how far across the road this one may go
	float want = 0, slope = 0;                                // the place across the road to go to, and metres to the left for each metre ahead
	Vec2 axle, nose{1, 0};
	float height = 0;
	float speed = 0;
	int tail = -1;                                            // the turn that the rear is still on
	float tailGone = 0;
	int cameBy = -1;                                          // the last turn it took, to back over it

	// What was seen at the last look, and how old that is
	std::array<Seen, 16> seen{};
	int seens = 0;
	std::array<int, 64> close{};                              // more than can stand round a bus: one that is missing here would be driven into
	int closes = 0;
	float age = 0, gone = 0, nextLook = 0, owed = 0;
	float roadSpeed = 8, stopAt = 1e9f;                       // stopAt: from the front bumper at the last look
	int leader = -1;                                          // body
	int yields = -1;                                          // who goes first at a junction, while that keeps this one waiting
	int queue = 0;                                            // the light is what everybody here waits for: 1 at the line, 2 behind that one, and so on. 0 without a light
	float blocked = 0;                                        // counts down after a pose was refused
	float asked = 0;                                          // counts down after somebody ahead wanted to back
	float lets = 0;                                           // went back for somebody wedged: stays there till this has counted down
	float backIn = 0;                                         // not again before this has counted down
	float margin = 0.25f;

	// Waiting
	enum class Why : uint8_t { Free, Leader, Line, Light, Call, Person, Turning } why = Why::Free;
	float still = 0, waited = 0, hornIn = 2, held = 0;
	bool refused = false;                                     // others with a claim keep this one at the line
	bool passing = false, squeeze = false;
	float passLook = 0;

	// Stopping beside the road: a bus stop, or where somebody gets in
	enum class Call : uint8_t { None, Coming, Standing, Leaving } call = Call::None;
	int callWay = -1, callStop = -1, lastStop = -1;
	float callS = 0, callTime = 0, nextCall = 30;

	// Turning round and backing
	enum class Move : uint8_t { None, Forward, Reverse, Back } move = Move::None;
	float moveLeft = 0, movePause = 0, moveTime = 0;
	int moveWay = -1;
};

struct Body
{
	enum class Kind : uint8_t { Driver, Parked, Person, Player, Vehicle, Thing };
	Vec2 at, along, half, speed;
	float y = 0, reach = 1;
	Kind kind = Kind::Thing;
	bool crosses = false;
	uint32_t id = 0;
};

struct Claim { int turn, junction, driver; float front, rear, speed; };                       // metres of the bumpers along the turn
struct Waiter { int turn, junction, driver; float waited; };

struct Parked
{
	TrafficCar car;
	Vec2 half;
	uint64_t spot = 0;                                        // which place; 0 for one that was put there
};
struct ParkSpot
{
	uint64_t id = 0;
	vehicle::Kind kind = vehicle::Kind::Tuktuk;
	TrafficRole role = TrafficRole::Parked;
	Vec3 at;
	Vec2 nose;
	float from = 0, to = 24;                                  // hours
	uint32_t look = 0;
};

struct Traffic::Sim
{
	Sim(const RoadNet& n, const TrafficSettings& s) : net(n), settings(s), rng(s.seed), tailRear(n.ways().size(), 1e9f), tailSpeed(n.ways().size(), 0) {}

	void step(float dt, const Scene& scene, std::span<const RoadUser> others);

	// Traffic.cpp
	void gather(std::span<const RoadUser> others);
	void follow();
	Body bodyOf(const Driver& d) const;
	void fill(const Scene& scene, bool first);
	void listRoads(const Scene& scene);
	bool add(vehicle::Kind kind, TrafficRole role, int way, float s, const Scene& scene);
	vehicle::Kind pick(int rank, const Scene& scene);
	void furnish(Driver& d, vehicle::Kind kind, TrafficRole role);
	bool isFree(Vec2 at, Vec2 along, Vec2 half, float room, int except = -1) const;
	/** Whether this way ends at the edge of the map, where the road goes on without us. */
	bool leaves(int way) const { return net.junctions()[static_cast<size_t>(net.ways()[static_cast<size_t>(way)].to)].leaves; }
	void publish(const Scene& scene);

	// TrafficParked.cpp
	bool park(const Scene& scene, bool first);
	void listSpots(const Scene& scene);

	// TrafficDrive.cpp
	void drive(int i, float dt, const Scene& scene);
	void look(int i, const Scene& scene);
	void extend(Driver& d, float need);
	int choose(Driver& d, int way);
	void claimTurns(int i, const Scene& scene);
	enum class Answer : uint8_t { Yes, No, Later };
	Answer mayGo(int i, int at, float start, float x, bool chained, const Scene& scene);
	bool roomBeyond(int i, int turn) const;
	int besideMe(int i, int turn, float start) const;
	void letPass(int i, int turn, float start);
	void yieldToWalkers(int i);
	void callStops(int i, const Scene& scene);
	void choosePlace(int i, const Scene& scene);
	bool oncomingFree(const Driver& d, int i, float metres, float seconds) const;
	float stripSpeed(const Driver& d, float off, float limit, int* leader = nullptr) const;
	bool sideFree(const Driver& d, float off, bool push) const;
	void ahead(int i, float ds, float dt);
	void turnRound(int i, float dt, const Scene& scene);
	void startTurn(int i, int out);
	void startBack(int i, float metres);
	int blocker(int i, Vec2 axle, Vec2 nose, float room, float roomForPeople) const;
	void settle(Driver& d, const Scene& scene) const;
	void unstick(int i, const Scene& scene);
	bool inRing(int i, bool& lowest) const;
	void toot(Driver& d, Horn horn, float again);
	RoadNet::Spot along(const Driver& d, float s, int* at = nullptr) const;

	const RoadNet& net;
	TrafficSettings settings;
	Rng rng;
	uint32_t nextId = 1;
	uint64_t tick = 0;
	bool started = false;
	Vec3 lastEye;
	float fillIn = 0, listIn = 0, parkIn = 0, spotsIn = 0;

	std::vector<Driver> drivers;
	std::vector<Parked> parked;
	std::vector<Body> bodies;                                 // drivers first, in their order, then parked ones, then others
	std::vector<uint64_t> layout, was;                         // who each body is; drivers remember bodies by their place in the list
	std::vector<Claim> claims;
	std::vector<Waiter> waiters;
	std::vector<float> tailRear, tailSpeed;                   // by way: the last vehicle on it
	std::vector<int> tailed;
	std::vector<TrafficCar> cars;

	struct Road { int way; float sum; };
	std::vector<Road> roads;
	float wanted = 0;
	std::vector<int> near;
	std::map<std::pair<int, int>, std::vector<Place>> squares;
	std::vector<ParkSpot> spots;
	Figures figures;
	float amount = 1, wet = 0;
};

float trafficAt(float hour, int day);
/** The size of the ground a vehicle covers, half its length and half its width. */
Vec2 halfOf(vehicle::Kind kind);
}
