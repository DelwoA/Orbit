#include "check.h"
#include "OrbitCore/Moves.h"

using namespace orbit;

namespace
{
constexpr float Dt = 1.0f / 60;

/** Steps until something lands, and says when; -1 when nothing does. */
float landsAfter(Fight& f, float limit = 2)
{
	for (float t = 0; t < limit; t += Dt) { if (f.step(Dt)) { return t + Dt; } }
	return -1;
}
void wait(Fight& f, float seconds) { for (float t = 0; t < seconds; t += Dt) { f.step(Dt); } }
}

TEST(moves_a_sprint_tires_and_a_rest_brings_it_back)
{
	Breath b;
	float seconds = 0;
	while (b.fastest() > moves::Sprint * 0.75f && seconds < 100) { b.step(Dt, b.fastest()); seconds += Dt; }
	CHECK(seconds > 15 && seconds < 40);
	CHECK(b.heavy() > 0.6f);
	const float tired = b.left;
	for (float t = 0; t < 10; t += Dt) { b.step(Dt, moves::Jog); }
	CHECK(b.left >= tired);                                                    // jogging must not tire them: it is the usual pace
	for (float t = 0; t < 25; t += Dt) { b.step(Dt, 0); }
	CHECK(b.left > 0.95f);
	CHECK(b.heavy() == 0);
}

TEST(moves_pace_follows_the_stick_the_keys_and_the_ground)
{
	const Breath fresh;
	CHECK(pace({}, fresh) == 0);
	CHECK_NEAR(pace({1}, fresh), moves::Jog, 0.01);
	CHECK_NEAR(pace({0.4f}, fresh), moves::Walk, 0.01);
	CHECK_NEAR(pace({1, true}, fresh), moves::Sprint, 0.01);
	CHECK(pace({1, true, true}, fresh) < moves::Walk);                         // strolling wins over running
	CHECK(pace({1, true, false, true}, fresh) <= moves::Walk);                 // nobody sprints behind a guard
	Ask up{1, true}, down{1, true}, deep{1, true}, swim{1, true};
	up.uphill = 0.8f; down.uphill = -0.3f; deep.water = 1.0f; swim.water = 2;
	CHECK(pace(up, fresh) < 5);
	CHECK_NEAR(pace(down, fresh), moves::Sprint, 0.01);                        // a gentle way down is no hindrance
	CHECK(pace(deep, fresh) < 2);
	CHECK(pace(swim, fresh) > 1.5f && pace(swim, fresh) < 2.2f);
}

TEST(moves_wet_mud_is_slippery_and_asphalt_is_not)
{
	using vehicle::Surface;
	CHECK(footing(Surface::Mud, 1) < 0.4f);
	CHECK(footing(Surface::Mud, 1) < footing(Surface::Mud, 0));
	CHECK(footing(Surface::Asphalt, 1) > 0.8f);
	for (int s = 0; s <= static_cast<int>(Surface::Metal); ++s) { CHECK(footing(static_cast<Surface>(s), 9) > 0.2f); }             // never none: they could not stop
}

TEST(moves_a_fall_hurts_by_its_height)
{
	const auto after = [](float metres) { return std::sqrt(2 * 9.81f * 1.15f * metres); };
	CHECK(landing(after(0.2f), 3) == Landing::Step);                           // a kerb
	CHECK(landing(after(0.9f), 0) == Landing::Soft);
	CHECK(fallHarm(after(2.5f)) == 0);                                         // off a garden wall
	CHECK(landing(after(3.4f), 0) == Landing::Hard);
	CHECK(landing(after(3.4f), 5) == Landing::Roll);
	CHECK(fallHarm(after(3.4f)) > 0 && fallHarm(after(3.4f)) < 15);            // from a first floor
	CHECK(landing(after(7), 5) == Landing::Fall);
	CHECK(fallHarm(after(7)) < 60);                                            // from a two-storey roof one survives
	CHECK(fallHarm(after(22)) >= 100);
}

TEST(moves_a_car_hurts_by_its_speed)
{
	CHECK(knockHarm(1) == 0);
	CHECK(knockHarm(5) < 20);
	CHECK(knockHarm(50 / 3.6f) > 40 && knockHarm(50 / 3.6f) < 80);
	CHECK(knockHarm(95 / 3.6f) >= 100);
	CHECK(crashHarm(3, 100) == 0);
	CHECK(crashHarm(60, 100) < 100);                                           // the driver stays awake
	CHECK(crashHarm(60, 0.5f) == 0);
}

TEST(moves_a_blow_lands_once_and_makes_time_for_the_next)
{
	Fight f;
	CHECK(f.strike(Blow::Jab, 0.3f));
	CHECK(!f.strike(Blow::Cross, 0.3f));                                       // still on its way: kept
	CHECK_NEAR(landsAfter(f), 0.3f, 0.02f);
	CHECK(landsAfter(f, 0.1f) < 0);
	const auto next = f.kept();
	CHECK(next && *next == Blow::Cross);
	CHECK(f.strike(*next, 0.3f));
	CHECK(landsAfter(f) > 0);
	wait(f, 0.5f);
	CHECK(!f.busy());
	CHECK(!f.kept());
}

TEST(moves_a_blow_asked_for_long_ago_is_forgotten)
{
	Fight f;
	f.strike(Blow::Jab, 1.2f);
	f.strike(Blow::Cross, 0.3f);
	wait(f, 1.4f);
	CHECK(!f.kept());
}

TEST(moves_punches_follow_in_a_row_and_a_pause_starts_again)
{
	Fight f;
	const Blow wanted[] = {Blow::Jab, Blow::Cross, Blow::Hook, Blow::Uppercut, Blow::Jab};
	for (const Blow b : wanted) { CHECK(f.next(false) == b); CHECK(f.strike(f.next(false), 0.25f)); CHECK(landsAfter(f) > 0); wait(f, 0.3f); }
	CHECK(f.next(true) == Blow::Roundhouse);
	wait(f, 2);
	CHECK(f.next(false) == Blow::Jab);
	CHECK(f.next(true) == Blow::PushKick);
}

TEST(moves_a_guard_stops_blows_from_the_front_only)
{
	Fight f;
	f.guard = true;
	CHECK(f.take(Blow::Roundhouse, true) == Struck::Blocked);
	CHECK(f.health > 95);
	CHECK(f.take(Blow::Roundhouse, false) == Struck::Hit);
	CHECK(f.health < 80);
	f.health = 2;
	f.guard = true;
	CHECK(f.take(Blow::Roundhouse, true) == Struck::Blocked);
	CHECK(!f.out());
}

TEST(moves_a_hit_breaks_off_a_blow_and_enough_of_them_knock_out)
{
	Fight f;
	f.strike(Blow::Uppercut, 0.4f);
	CHECK(f.take(Blow::Jab, true) == Struck::Hit);
	CHECK(landsAfter(f, 1) < 0);
	int blows = 1;
	while (!f.out() && blows < 50) { f.take(Blow::Cross, true); ++blows; }
	CHECK(blows > 5 && blows < 12);
	CHECK(f.take(Blow::Jab, true) == Struck::Missed);                          // nobody is struck while they lie
	CHECK(!f.strike(Blow::Jab, 0.3f));
	wait(f, 20);
	CHECK(f.health == 0);                                                      // only the clinic wakes them up
}

TEST(moves_a_dodge_avoids_the_blow_and_cannot_be_held)
{
	Fight f;
	CHECK(f.dodge());
	CHECK(f.take(Blow::Hook, true) == Struck::Missed);
	CHECK(!f.dodge());
	wait(f, 0.35f);
	CHECK(f.take(Blow::Hook, true) == Struck::Hit);
	CHECK(!f.dodge());                                                         // reels
}

TEST(moves_strength_comes_back_after_a_quiet_while)
{
	Fight f;
	f.harm(50);
	wait(f, 5);
	CHECK(f.health == 50);
	wait(f, 5);
	CHECK(f.health > 60 && f.health < 90);
	wait(f, 20);
	CHECK(f.health == 100);
}
