#pragma once
// People and animals beside the road, as rules: who is where, what they do and whom they look at. The game shows people() with whatever bodies
// and clips it has, and tells the crowd what happens to somebody. All of it is invented (class D) on real roads and at real buildings.
//
// People keep to the verges of RoadNet and cross where it makes sense. Only the way to a door leaves the verge; walls given to addSquare() keep
// them from places that cannot be reached in a straight line.
#include "OrbitCore/Parts.h"
#include "OrbitCore/Traffic.h"

#include <memory>

namespace orbit
{
enum class PersonKind : uint8_t { Man, Woman, OldMan, OldWoman, Boy, Girl, Monk, Dog, Cow, Crow, Myna, Egret };
constexpr bool isAnimal(PersonKind k) { return k >= PersonKind::Dog; }
constexpr bool isBird(PersonKind k) { return k >= PersonKind::Crow; }

/** What they wear; colours and the rest come from `look`. White: for the temple. */
enum class Dress : uint8_t { Everyday, Traditional, Office, School, White, Robe, Worker, Police };
enum class Carry : uint8_t { Nothing, Umbrella, Bag, SchoolBag, Basket };

enum class Act : uint8_t
{
	Stand, Walk, Run,                                         // Walk and Run: use speed and phase
	Talk, Listen,                                             // to the one they look at
	Phone, Wait,                                              // Wait: at a bus stop or for a three-wheeler
	Sit,                                                      // on a bench or a chair 0.45 m high
	Buy,                                                      // at a counter, facing it
	Nervous,                                                  // looks at something frightening
	Cower, Argue, HandsUp,
	Guard, Strike,                                            // a fight: fists up; a blow, which lands after 0.35 s
	Reel,                                                     // was struck and stays on their feet
	Lie,                                                      // a ragdoll, or lying still
	Rise,                                                     // gets up, takes RiseSeconds
	Sleep, Graze, Bark, Peck, Fly                             // animals
};
inline constexpr float RiseSeconds = 2.4f;

struct CrowdPerson
{
	uint32_t id = 0;                                          // the same for as long as they are here, never 0
	PersonKind kind = PersonKind::Man;
	Dress dress = Dress::Everyday;
	Carry carry = Carry::Nothing;
	bool open = false;                                        // the umbrella is up
	uint32_t look = 0;                                        // seed for face, body, hair, colours
	float size = 1;                                           // height as a share of the usual one for the kind
	Vec3 at;                                                  // the ground between the feet; a bird that flies: the bird
	float heading = 0;                                        // where the chest points, see Math.h
	float speed = 0;                                          // metres per second along the way they go
	float sideways = 0;                                       // and to the left, while they step aside or circle in a fight
	Act act = Act::Stand;
	float actTime = 0;                                        // seconds since it began
	float phase = 0;                                          // 0 to 1 over a double step; left foot down at 0
	bool watches = false;
	Vec3 eyes;                                                // the point they look at, when `watches`
	uint32_t with = 0;                                        // whom they talk to or walk with
	bool crosses = false;                                     // on a crossing or about to step on it
	bool lands = false;                                       // a blow reaches the player in this step
	bool shouts = false;                                      // calls out in this step: for the sound
	bool door = false;                                        // came out of a door or a bus in this step: may appear in view
};

/** What a person does about something done to them, when the game wants to decide it. */
enum class Temper : uint8_t { Own, Flees, Fights, Argues, Cowers };

struct CrowdSettings
{
	int most = 80;                                            // people at the busiest hour at a busy place: Low 30, Ultra 150
	int animals = 14;
	float radius = 130;                                       // metres round the eye
	uint64_t seed = 1;
};

class ORBITCORE_API Crowd
{
public:
	/** The network must outlive the crowd. */
	explicit Crowd(const RoadNet& net, const CrowdSettings& settings = {});
	~Crowd();
	Crowd(Crowd&&) noexcept;
	Crowd& operator=(Crowd&&) = delete;

	void set(const CrowdSettings& settings);
	/** Doors and gates of a loaded square. `solids` are optional, in metres from the corner of the square as in Parts.h; `fields` are places in paddies. */
	void addSquare(int cx, int cz, std::vector<Place> places, std::span<const Solid> solids = {}, std::vector<Vec3> fields = {});
	void removeSquare(int cx, int cz);

	/** One step of the game, up to 0.1 s. `cars` are those of Traffic; `others` the player and vehicles that physics moves. */
	void step(float dt, const Scene& scene, std::span<const TrafficCar> cars, std::span<const RoadUser> others);
	std::span<const CrowdPerson> people() const;
	const CrowdPerson* find(uint32_t id) const;
	/** All people as Traffic::step wants them. Valid until the next step. */
	std::span<const RoadUser> users() const;

	// ---- What happens to them. False when there is nobody with this id. ------------------------------------------------------------

	/** A vehicle or a fast runner knocks them over. They lie until the ragdoll rests; `metresPerSecond` decides for how long. */
	bool knocked(uint32_t id, Vec2 direction, float metresPerSecond, Temper after = Temper::Own);
	enum class Blow : uint8_t { Missed, Blocked, Hit, Down };
	/** The player strikes; `power` is about 10 for a jab and 30 for a kick. Down: the game lets them fall. */
	Blow struck(uint32_t id, Vec2 direction, float power);
	/** Somebody points a weapon at them or drives at them. */
	bool threatened(uint32_t id, Vec3 from);
	/** Somebody walks into them. */
	bool pushed(uint32_t id, Vec2 direction);
	/** The player speaks to them: they stop and look for a few seconds. */
	bool spokenTo(uint32_t id, Vec3 from);
	/** Something frightening for everybody round it: a crash, a shot. */
	void alarm(Vec3 at, float reach);
	/** Where the body of somebody who lies has come to; the game calls it while a ragdoll moves. Each call puts off getting up. */
	bool rest(uint32_t id, Vec3 at, float heading);
	/** Somebody gets out of a vehicle, or is pulled out of it. Returns the id. */
	uint32_t adopt(PersonKind kind, uint32_t look, Vec3 at, float heading, Temper temper);
	/** Takes somebody out, for example because they get into the player's vehicle. */
	bool take(uint32_t id, CrowdPerson* out = nullptr);
	/** Removes everybody, for example before a jump. The next step fills the surroundings again, in view too. */
	void clear();

	/** For tests and tuning. */
	struct Figures { int people = 0, wanted = 0; uint32_t crossed = 0, boarded = 0, alighted = 0, served = 0, jumped = 0; };
	Figures figures() const;

private:
	struct Sim;
	std::unique_ptr<Sim> sim;
};

/** Places in the paddies of one square, for the egrets. */
ORBITCORE_API std::vector<Vec3> fieldsOf(int cx, int cz, const Arrays& chunk);
}
