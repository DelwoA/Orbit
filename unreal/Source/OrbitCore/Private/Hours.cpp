#include "OrbitCore/Hours.h"

#include <cmath>

namespace orbit
{
bool isSunday(int day) { return day % 7 == 4; }                // the first one is 4 January

bool isPoya(int day)
{
	constexpr double Month = 29.530588, Full = 3.4;           // the first full moon of 2026, on the afternoon of 3 January
	const double since = std::remainder(day + 0.5 - Full, Month);
	return since >= -0.5 && since < 0.5;
}

bool isOpen(const ShopHours& hours, int day, float hour)
{
	if ((hours.closedOnSunday && isSunday(day)) || (hours.closedOnPoya && isPoya(day))) { return false; }
	return hour >= hours.opens && hour < hours.closes;
}
}
