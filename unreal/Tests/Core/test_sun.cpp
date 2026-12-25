#include "OrbitCore/Sun.h"
#include "check.h"

using namespace orbit;

static float height(int day, float hour) { return std::asin(sunDirection(day, hour).y) * 180 / Pi; }

// Times and heights for Piliyandala from the usual almanac formulas: sunrise about 6:18 and sunset about 17:59 on 25 December.
TEST(the_sun_rises_and_sets_when_it_does_in_sri_lanka)
{
	CHECK_NEAR(height(359, 6.30f), 0, 1.5);
	CHECK_NEAR(height(359, 17.98f), 0, 1.5);
	CHECK_NEAR(height(359, 12.17f), 90 - 6.8 - 23.4, 1);
	CHECK(height(359, 0) < -60);
}

TEST(the_sun_is_in_the_east_before_noon_and_in_the_south_in_december)
{
	CHECK(sunDirection(359, 9).x > 0.5f);
	CHECK(sunDirection(359, 16).x < -0.5f);
	CHECK(sunDirection(359, 12.2f).z > 0.4f);                  // z points south
	CHECK(sunDirection(172, 12.2f).z < -0.2f);                 // and it passes on the north side in June
}

TEST(a_full_moon_is_up_at_midnight_and_a_new_moon_is_not)
{
	CHECK(moonDirection(359, 0, 14.8f).y > 0.7f);
	CHECK(moonDirection(359, 0, 0).y < -0.5f);
}
