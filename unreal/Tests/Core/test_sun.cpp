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

// Drawing all shadows in every frame halves the frame rate; a light that lags behind makes shadows jump.
TEST(the_light_of_the_sun_turns_seldom_and_never_lags)
{
	const float each = 24.0f / (48 * 60) / 60;                 // hours in one frame of play: a day takes 48 minutes
	Vec3 shown = sunDirection(359, 0);
	int turns = 0, daily = 0, frames = 0;
	float most = 0;
	for (float hour = 0; hour < 24; hour += each)
	{
		const Vec3 now = sunDirection(359, hour);
		const bool high = now.y > 0.3f;
		if (lightHasTurned(shown, now)) { shown = now; ++turns; daily += high; }
		frames += high;
		most = std::max(most, length(now - shown) * 180 / Pi);
	}
	std::printf("  %d turns in a day of 48 minutes, at most %.2f degrees behind\n", turns, most);
	CHECK(most < 0.26f);
	CHECK(daily * 90 < frames);                                // while shadows are strong, at most once in 1.5 seconds
	CHECK(lightHasTurned(sunDirection(359, 9), sunDirection(359, 9.1f)));       // a jump in time shows at once
}

// A flash that only fades looks like a lamp that is switched off, and one that never ends would leave the night lit.
TEST(lightning_flickers_and_is_over_within_a_second)
{
	for (uint32_t seed = 0; seed < 200; ++seed)
	{
		CHECK(lightning(0, seed) > 0.99f);
		int strokes = 1;
		bool dark = false;
		for (float t = 0; t < 1.5f; t += 0.005f)
		{
			const float now = lightning(t, seed);
			CHECK(now >= 0 && now <= 1);
			if (now < 0.25f) { dark = true; }
			if (dark && now > 0.4f) { ++strokes; dark = false; }
		}
		CHECK(strokes >= 2 && strokes <= 3);
		CHECK(lightning(0.95f, seed) == 0);
	}
}
