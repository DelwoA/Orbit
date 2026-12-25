#pragma once
// When shops are open.
#include "OrbitCore/Api.h"

namespace orbit
{
/** Days of the year 2026, 1 January is 1. The clock of the game never leaves that year. */
ORBITCORE_API bool isSunday(int day);
/** Full moon days are holidays in Sri Lanka. By the mean length of a month, so it can be one day beside the official one. */
ORBITCORE_API bool isPoya(int day);

struct ShopHours
{
	float opens = 8, closes = 20;                             // the same day, 0 to 24. Both 0: never open
	bool closedOnSunday = false, closedOnPoya = false;
};
ORBITCORE_API bool isOpen(const ShopHours& hours, int day, float hour);
}
