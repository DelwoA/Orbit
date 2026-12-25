#pragma once
// The vehicles of other people, as rules: who drives where, how fast, and what they do about each other. The game draws cars() and plays their
// sounds; physics is not used until something hits one of them. All of it is invented (class D) on real roads.
//
// Each driver follows a line through the network (RoadNet) and chooses a place across the road, so a motorbike can pass between a queue and
// the kerb and a car can go round a parked lorry. Speed follows the Intelligent Driver Model behind whatever is ahead in that strip.
#include "OrbitCore/TrafficTypes.h"
#include "OrbitCore/VehicleTable.h"

#include <memory>

namespace orbit
{
enum class TrafficRole : uint8_t { Ordinary, Learner, Bus, Bread, SchoolVan, Parked, Waiting };          // Waiting: a three-wheeler at its park, driver aboard
enum class Horn : uint8_t { None, Short, Long };                                                         // begins in this step

struct TrafficCar
{
	uint32_t id = 0;                                          // the same for as long as the vehicle exists, never 0
	vehicle::Kind kind = vehicle::Kind::Tuktuk;
	TrafficRole role = TrafficRole::Ordinary;
	uint32_t look = 0;                                        // seed for paint, driver, load and stickers
	Vec3 at;                                                  // on the ground under its middle, as in VehicleTable.h
	float heading = 0;                                        // of the nose, see Math.h
	float pitch = 0, roll = 0;                                // radians; nose up and left side up are positive
	float speed = 0, acceleration = 0;                        // along the nose; negative speed: it backs
	float steer = 0;                                          // of the front wheels, radians, right is positive
	bool brake = false, left = false, right = false, lamps = false;
	bool engine = true;
	bool doors = false;                                       // a bus that takes people on
	bool tune = false;                                        // the bread three-wheeler plays its tune
	bool bumped = false;                                      // something stopped it dead in this step: the game may let physics take over
	Horn horn = Horn::None;
	int stop = -1;                                            // of RoadNet::stops, while a bus stands there
	uint8_t people = 1;                                       // aboard, with the driver
};

struct TrafficSettings
{
	int most = 80;                                            // vehicles that drive, at the busiest hour on busy roads: Low 25, Ultra 120
	int parked = 40;                                          // and that stand
	float radius = 300;                                       // metres round the eye, 200 to 400
	uint64_t seed = 1;
};

class ORBITCORE_API Traffic
{
public:
	/** The network must outlive the traffic. */
	explicit Traffic(const RoadNet& net, const TrafficSettings& settings = {});
	~Traffic();
	Traffic(Traffic&&) noexcept;
	Traffic& operator=(Traffic&&) = delete;

	void set(const TrafficSettings& settings);
	/** Fronts and gates of a loaded square: vehicles stand there. */
	void addSquare(int cx, int cz, std::vector<Place> places);
	void removeSquare(int cx, int cz);

	/** One step of the game, up to 0.1 s. `others` are all who are not in cars(): people, the player, vehicles that physics moves. */
	void step(float dt, const Scene& scene, std::span<const RoadUser> others);
	std::span<const TrafficCar> cars() const;
	const TrafficCar* find(uint32_t id) const;

	/** Takes a vehicle out: the player drives it, or it was hit and physics has it. From then on the game passes it in `others`. */
	bool take(uint32_t id, TrafficCar* out = nullptr);
	/** Gives a vehicle back. It drives on when it stands on a road in about the right direction, else it stays as a parked one. Returns its new id, 0 when it touches another. */
	uint32_t put(const TrafficCar& car);
	/** Somebody stands at the door: the driver waits, for a few seconds after the last call. */
	void hold(uint32_t id);
	/** Removes everything, for example before a jump to another place. The next step fills the surroundings again, in view too. */
	void clear();

	/** For tests and tuning. */
	struct Figures { int driving = 0, wanted = 0, waiting = 0; float longestStill = 0; uint32_t overtakes = 0, backed = 0, removedStuck = 0; };
	Figures figures() const;

private:
	struct Sim;
	std::unique_ptr<Sim> sim;
};
}
