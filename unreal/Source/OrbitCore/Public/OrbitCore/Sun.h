#pragma once
#include "OrbitCore/Api.h"
#include "OrbitCore/Math.h"

namespace orbit
{
/** Where the sun stands over the middle of the map. `day` is the day of the year (1 January is 1), `hour` the clock in Sri Lanka, 0 to 24. */
ORBITCORE_API Vec3 sunDirection(int day, float hour);

/** Where the moon stands, near enough for a game: `age` is days since new moon, 0 to 29.5. */
ORBITCORE_API Vec3 moonDirection(int day, float hour, float age);

/**
 * Whether the sun or the moon has moved so far since it was last `shown` that its light has to turn. All shadows of the town are drawn again when
 * it does, so the light stands still for about two seconds of play at a time, and for a third of one near the horizon, where shadows are long.
 */
ORBITCORE_API bool lightHasTurned(Vec3 shown, Vec3 now);

/** How bright a stroke of lightning is, 0 to 1, some seconds after it began. Two or three strokes follow each other in the same channel. */
ORBITCORE_API float lightning(float seconds, uint32_t seed);
}
