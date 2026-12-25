#pragma once
#include "OrbitCore/Api.h"
#include "OrbitCore/Math.h"

namespace orbit
{
/** Where the sun stands over the middle of the map. `day` is the day of the year (1 January is 1), `hour` the clock in Sri Lanka, 0 to 24. */
ORBITCORE_API Vec3 sunDirection(int day, float hour);

/** Where the moon stands, near enough for a game: `age` is days since new moon, 0 to 29.5. */
ORBITCORE_API Vec3 moonDirection(int day, float hour, float age);

/** How bright a stroke of lightning is, 0 to 1, some seconds after it began. Two or three strokes follow each other in the same channel. */
ORBITCORE_API float lightning(float seconds, uint32_t seed);
}
