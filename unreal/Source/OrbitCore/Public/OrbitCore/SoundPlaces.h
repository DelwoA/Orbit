#pragma once
// What a place sounds like: which layers one hears where and when, which animals call how often, thunder, rain on roofs, echo, and the mix.
// The rules know nothing of files: pipeline/unreal/sound.py makes a sound for each name below. What is heard at a spot is invented (class D)
// from what the map says about it (class B and C).
#include "OrbitCore/Api.h"
#include "OrbitCore/Building.h"

#include <array>
#include <span>
#include <vector>

namespace orbit::sound
{
/** What is round the listener. Shares go from 0 to 1. */
struct Around
{
	float shops = 0, homes = 0;                               // how built up it is, within about 60 m
	float trees = 0, paddy = 0, water = 0;                    // water: how near the shore of a lake is
	float tin = 0, asbestos = 0, tiles = 0;                   // roofs within about 25 m, by what the rain falls on
};

/** Adds the buildings of one square, rows of `bld` as in Building.h. `at` in world metres. Call settle() after the last square. */
ORBITCORE_API void addBuildings(std::span<const float> rows, Vec3 at, Around& out);
ORBITCORE_API void settle(Around& around);

struct Moment
{
	float hour = 12;
	int dayOfYear = 100;
	int weekday = 0;                                          // 0 Monday to 6 Sunday
	bool poya = false;
	float night = 0;                                          // 0 day, 1 night
	float rain = 0;                                           // 0 to 1
	float wet = 0;                                            // stays for a while after the rain
	float wind = 0.3f;                                        // 0 still, 1 a storm
};

/** Where the ears are. */
struct Ears
{
	float roof = 0;                                           // 1: something above keeps the rain off
	float room = 0;                                           // 1: walls all round
	float car = 0;                                            // 1: in a closed car
	float high = 0;                                           // metres above the ground
};

// Long layers that play all the time, louder and quieter. Each is a stereo recording of a minute or more.
#define ORBIT_SOUND_BEDS(X) \
	X(Town) X(Murmur) X(Garden) X(Insects) X(Crickets) X(Frogs) X(Lake) X(Palms) \
	X(RainRoad) X(RainLeaves) X(RainTin) X(RainAsbestos) X(RainInside) X(RainCar)
enum class Bed : uint8_t
{
#define X(n) n,
	ORBIT_SOUND_BEDS(X)
#undef X
	Count
};
inline constexpr const char* BedNames[] = {
#define X(n) #n,
	ORBIT_SOUND_BEDS(X)
#undef X
};
using Beds = std::array<float, static_cast<size_t>(Bed::Count)>;

/** How loud each layer is, 0 to 1. */
ORBITCORE_API Beds bedsAt(const Around& around, const Moment& now, const Ears& ears);

// Single calls that come from somewhere.
#define ORBIT_SOUND_CALLS(X) \
	X(Crow) X(Koel) X(Squirrel) X(Bulbul) X(Robin) X(Myna) X(Barbet) X(Lapwing) X(Babbler) X(Coucal) X(Kingfisher) X(Tailorbird) \
	X(Dog) X(Rooster) X(Gecko) X(Toad) X(Frog)
enum class Call : uint8_t
{
#define X(n) n,
	ORBIT_SOUND_CALLS(X)
#undef X
	Count
};
inline constexpr const char* CallNames[] = {
#define X(n) #n,
	ORBIT_SOUND_CALLS(X)
#undef X
};

/** How often one hears it here and now: calls, or short series of calls, each minute. */
ORBITCORE_API float callsPerMinute(Call call, const Around& around, const Moment& now);

struct CallNow
{
	Call call = Call::Crow;
	Vec3 from;                                                // metres from the listener's feet
	float pitch = 1, level = 1;
	uint32_t pick = 0;                                        // which recording
};

/** Decides when something calls. The same animal does not start again at once, and it answers from about the same place. */
class ORBITCORE_API Caller
{
public:
	explicit Caller(uint64_t seed) : rng(seed) {}
	/** Adds what begins to call in this step. */
	void step(const Around& around, const Moment& now, float dt, std::vector<CallNow>& out);

private:
	struct Last { float wait = 0; Vec3 from; bool known = false; };
	Rng rng;
	std::array<Last, static_cast<size_t>(Call::Count)> last{};
};

/** Things with a fixed place that one hears from the road. */
enum class Source : uint8_t { Radio, Generator, School, TempleBell };
/** How loud it is now, 0 when it is silent. `seed` is that of the place. */
ORBITCORE_API float sourceLevel(Source source, uint32_t seed, const Moment& now);

/** Lightning strikes somewhere: when one hears it, and how. */
struct Thunder
{
	float distance = 2000;                                    // metres
	float delay = 6;                                          // seconds after the flash
	float level = 0.5f;
	float cut = 2000;                                         // hertz: the air swallows what is higher
	bool near = false;                                        // a crack instead of a roll
};
ORBITCORE_API Thunder thunder(Rng& rng);

/** What the walls round the listener give back. `reach` are the metres to a wall ahead, right, behind and left; 30 or more is none. */
struct Echo
{
	float seconds = 0.4f;                                     // until it has died away
	float level = 0;                                          // 0 to 1
	float first = 0.01f;                                      // seconds to the first answer
	float bright = 0.5f;                                      // 0 to 1
};
ORBITCORE_API Echo echoOf(const std::array<float, 4>& reach, bool roof, float roofHeight);

/** What a wall between the listener and a sound does: `blocked` 0 to 1, as it is faded in. */
struct Damped { float level, cut; };
ORBITCORE_API Damped dampedBy(float blocked);

/** The sliders of the options menu. */
enum class Group : uint8_t { Effects, Vehicles, Surroundings, Music, Voices, Count };
struct Volumes
{
	float master = 0.8f;
	std::array<float, static_cast<size_t>(Group::Count)> group{1, 1, 1, 1, 1};
};
/** `paused` 0 to 1: the world steps back, music does not. */
ORBITCORE_API float gainOf(const Volumes& volumes, Group group, float paused);
}
