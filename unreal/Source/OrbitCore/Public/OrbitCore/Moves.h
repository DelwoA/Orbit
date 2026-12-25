#pragma once
// What a body can do and stand: how fast it goes, how long a sprint lasts, what a fall or a car does to it, and the rules of a fight.
// The game moves the body and shows it; nothing in here knows Unreal. Speeds are in metres per second, strength goes from 0 to 100.
#include "OrbitCore/Api.h"
#include "OrbitCore/Math.h"
#include "OrbitCore/VehicleTyre.h"

#include <optional>

namespace orbit
{
namespace moves
{
inline constexpr float Stroll = 1.05f, Walk = 1.45f, Jog = 3.2f, Sprint = 6.7f;
inline constexpr float SwimDepth = 1.3f;         // deeper than this the feet leave the ground
inline constexpr float WadeDepth = 0.35f;
}

/** Wind for sprinting: a fit person has about 25 seconds of it, and it is back after 20 of rest. */
struct ORBITCORE_API Breath
{
	float left = 1;                              // 0 out of breath, 1 fresh
	void step(float dt, float speed, bool swims = false);
	float fastest() const;                       // the best sprint now
	float heavy() const { return clamp01((0.75f - left) / 0.6f); }     // how hard they breathe, 0 to 1
};

struct Ask
{
	float push = 0;                              // of the stick, 0 to 1. A key always gives 1.
	bool run = false, stroll = false, guard = false;
	float water = 0;                             // metres deep
	float uphill = 0;                            // slope of the way they go: 1 is 45 degrees up, -1 down
	float health = 100;
};
/** The pace somebody takes. */
ORBITCORE_API float pace(const Ask& ask, const Breath& breath);

/** How hard feet can push on this ground, 1 on dry asphalt. Mud and wet grass give little. */
ORBITCORE_API float footing(vehicle::Surface surface, float wet);

enum class Landing : uint8_t { Step, Soft, Hard, Roll, Fall };
/** What happens when the feet touch the ground at `down` m/s after a jump or a fall; `along` is the speed over the ground. */
ORBITCORE_API Landing landing(float down, float along);
/** Strength lost by it. */
ORBITCORE_API float fallHarm(float down);
/** Strength lost by a vehicle that hits a body, or a body that hits the road, at this speed. */
ORBITCORE_API float knockHarm(float speed);
/** Strength lost in a vehicle that changes its speed by this much in a crash. Nobody passes out at the wheel from it. */
ORBITCORE_API float crashHarm(float change, float health);

// ---- Fights ----------------------------------------------------------------------------------------------------------------------------

enum class Blow : uint8_t { Jab, Cross, Hook, Uppercut, PushKick, Roundhouse, Count };

struct BlowFacts
{
	const char* clip;                            // the movement, as in player.json
	float harm;
	float push;                                  // speed it gives the one who is hit
	float pace;                                  // of the clip
	bool high;                                   // to the head; else to the body
	bool leg;
};
ORBITCORE_API const BlowFacts& facts(Blow blow);

enum class Struck : uint8_t { Missed, Blocked, Hit, Down };

/** One person in a fight: strength left, the blow on its way, the guard, and what a blow from somebody else does. */
class ORBITCORE_API Fight
{
public:
	float health = 100;
	bool guard = false;                          // the owner sets it
	float alert = 0;                             // seconds the fists stay up

	/** Begins a blow that lands after `lands` seconds. False while another one is on its way or they reel; then it is kept for later. */
	bool strike(Blow blow, float lands, bool keep = true);
	/** The next blow of a row of punches: jab, cross, hook, uppercut; or of kicks. */
	Blow next(bool kick) const;
	/** A step aside, during which nothing hits. False when there is no time for it. */
	bool dodge();
	/** True in the step in which the blow lands. The owner then looks who is there. */
	bool step(float dt);
	Struck take(Blow blow, bool fromFront, float share = 1);
	void harm(float amount);                     // from something else than a blow
	void stop();                                 // something else begins

	bool striking() const { return now.has_value(); }
	std::optional<Blow> blow() const { return now; }
	/** The blow that was asked for while there was no time for it. */
	std::optional<Blow> kept();
	float untilLands() const { return now && !landed ? lands - time : -1; }
	bool busy() const { return striking() || stunned > 0 || dodging > 0; }
	bool isDodging() const { return dodging > 0.12f; }
	bool out() const { return health <= 0; }
	float sinceHurt() const { return quiet; }

private:
	std::optional<Blow> now, later;
	float time = 0, lands = 0, stunned = 0, dodging = 0, quiet = 99, laterFor = 0;
	bool landed = false;
	int row = 0;                                 // how many punches in a row landed or were thrown
	float sinceBlow = 99;
};
}
