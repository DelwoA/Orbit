#include "OrbitCore/SoundVehicle.h"
#include "SoundEngine.h"
#include "check.h"
#include "test_sound_help.h"

#include <chrono>

using namespace orbit;
using namespace orbit::sound;
using vehicle::Kind;
using sound_test::Rate;

namespace
{
constexpr int Kinds = static_cast<int>(Kind::Count);

VoiceInput driving(Kind k, float share, float load)
{
	VoiceInput in;
	const vehicle::Engine& e = vehicle::model(k).engine;
	in.rpm = lerp(e.idle, e.limit, share);
	in.load = load;
	in.distance = 2;
	return in;
}

std::vector<float> hear(Voice& voice, float seconds)
{
	std::vector<float> out(static_cast<size_t>(seconds * Rate));
	voice.render(out);
	return out;
}
std::vector<float> hear(Kind k, uint32_t look, const VoiceInput& in, float seconds)
{
	Voice voice(k, look, Rate);
	voice.set(in);
	hear(voice, 0.4f);
	return hear(voice, seconds);
}

/** A number of `look` that gives a four-stroke or a two-stroke. */
uint32_t lookFor(bool two) { uint32_t look = 1; while (isTwoStroke(Kind::Tuktuk, look) != two) { ++look; } return look; }
}

// A change of the pipe or the silencer must not make one vehicle drown all others. Prints what Level in SoundEngine.cpp has to be.
TEST(sound_levels)
{
	bool wrong = false;
	float ratio[Kinds + 1];
	for (int i = 0; i <= Kinds; ++i)
	{
		const Kind k = i < Kinds ? static_cast<Kind>(i) : Kind::Tuktuk;
		const float got = sound_test::rms(hear(k, k == Kind::Tuktuk ? lookFor(i == Kinds) : 3, driving(k, 0.7f, 1), 1));
		ratio[i] = makeOf(k, i == Kinds).loud / got;
		wrong = wrong || ratio[i] < 0.75f || ratio[i] > 1.33f;
	}
	CHECK(!wrong);
	if (wrong) { std::printf("  multiply Level by:"); for (const float r : ratio) { std::printf(" %.4g,", r); } std::printf("\n"); }
}

// The pitch one hears must be that of the engine: explosions per second. A wrong count of cylinders or strokes shows here.
TEST(sound_fires_at_the_right_pitch)
{
	const struct { Kind kind; bool two; float each; } cases[] = {{Kind::Tuktuk, false, 0.5f}, {Kind::Tuktuk, true, 1}, {Kind::Van, false, 1.5f}, {Kind::CorollaE80, false, 2}, {Kind::Bus, false, 3}};
	for (const auto& c : cases)
	{
		const VoiceInput in = driving(c.kind, 0.6f, 1);
		const std::vector<float> x = hear(c.kind, c.kind == Kind::Tuktuk ? lookFor(c.two) : 3, in, 2);
		const float fires = in.rpm / 60 * c.each;
		const float at = sound_test::tone(x, fires), beside = std::max(sound_test::tone(x, fires * 1.13f), sound_test::tone(x, fires * 0.89f));
		CHECK(at > 5 * beside);
	}
}

TEST(sound_grows_with_load_and_speed)
{
	for (int i = 0; i < Kinds; ++i)
	{
		const Kind k = static_cast<Kind>(i);
		const float idle = sound_test::rms(hear(k, 3, driving(k, 0, 0.05f), 1)), full = sound_test::rms(hear(k, 3, driving(k, 0.7f, 1), 1));
		const float over = sound_test::rms(hear(k, 3, driving(k, 0.7f, -0.6f), 1));
		CHECK(idle > 0.002f);                                 // one hears that it runs
		CHECK(full > 2.2f * idle);
		CHECK(full > 1.5f * over);
		if (full <= 1.5f * over) { std::printf("  %s: %.3f at full load, %.3f braking\n", vehicle::model(k).name, static_cast<double>(full), static_cast<double>(over)); }
	}
}

// Clicks: a jump of the input, a gear change, the horn and a stall must not make a step in the sound.
TEST(sound_never_clicks_or_clips)
{
	for (int i = 0; i < Kinds; ++i)
	{
		const Kind k = static_cast<Kind>(i);
		Voice voice(k, 5, Rate);
		float most = 0, jump = 0, last = 0;
		VoiceInput in = driving(k, 0.9f, 1);
		Rng rng(9);
		for (int step = 0; step < 120; ++step)
		{
			if (step % 8 == 0)
			{
				in = driving(k, rng.unit(), rng.range(-1, 1));
				in.speed = rng.range(0, 30); in.slide = rng.chance(0.3f) ? rng.range(0, 12) : 0.0f; in.wet = rng.unit(); in.braking = rng.unit();
				in.horn = rng.chance(0.3f); in.tune = k == Kind::Tuktuk && rng.chance(0.5f); in.running = rng.chance(0.85f); in.cranking = !in.running;
				in.surface = static_cast<vehicle::Surface>(rng.below(7)); in.inside = rng.unit(); in.airspeed = in.speed; in.behind = rng.range(-1, 1);
			}
			voice.set(in);
			for (const float x : hear(voice, 1 / 60.0f)) { CHECK(std::isfinite(x)); most = std::max(most, std::abs(x)); jump = std::max(jump, std::abs(x - last)); last = x; }
		}
		CHECK(most <= 1);
		CHECK(jump < 0.7f);                                   // the rattle of a diesel makes steps up to 0.6
		if (jump >= 0.7f || most > 0.98f) { std::printf("  %s: largest step %.2f, peak %.2f\n", vehicle::model(k).name, static_cast<double>(jump), static_cast<double>(most)); }
	}
}

TEST(sound_silent_when_switched_off)
{
	Voice voice(Kind::CorollaE80, 5, Rate);
	VoiceInput in = driving(Kind::CorollaE80, 0.3f, 0.3f);
	voice.set(in);
	hear(voice, 0.5f);
	in.running = false; in.rpm = 0; in.load = 0;
	voice.set(in);
	hear(voice, 1.5f);
	CHECK(sound_test::rms(hear(voice, 0.5f)) < 1e-4f);
}

// Doppler: coming at 20 m/s sounds 6 % higher, leaving 5.5 % lower, and the pitch must follow the way through the air, not a guess.
TEST(sound_doppler)
{
	const auto pitch = [](float speed)
	{
		Voice voice(Kind::Sedan, 5, Rate);
		VoiceInput in;
		in.running = false; in.horn = true;
		in.distance = 60; in.leaving = speed;
		std::vector<float> all;
		for (int i = 0; i < 90; ++i) { voice.set(in); const std::vector<float> x = hear(voice, 1 / 60.0f); if (i >= 30) { all.insert(all.end(), x.begin(), x.end()); } in.distance += speed / 60; }
		return sound_test::strongest(all, 340, 460);
	};
	const float still = pitch(0), coming = pitch(-20), leaving = pitch(20);
	CHECK_NEAR(coming / still, 1 + 20 / 343.0, 0.006);
	CHECK_NEAR(leaving / still, 1 - 20 / 343.0, 0.006);
}

// Far away is late: thunder of an engine 171 m off arrives after half a second.
TEST(sound_arrives_late)
{
	Voice voice(Kind::Sedan, 5, Rate);
	VoiceInput in;
	in.running = false; in.distance = 171.5f;
	voice.set(in);
	hear(voice, 1);
	in.horn = true;
	voice.set(in);
	CHECK(sound_test::rms(hear(voice, 0.45f)) < 1e-4f);
	hear(voice, 0.1f);
	CHECK(sound_test::rms(hear(voice, 0.2f)) > 0.02f);
}

TEST(sound_tyres)
{
	const auto roll = [](vehicle::Surface s, float speed, float slide, float wet) { VoiceInput in; in.running = false; in.surface = s; in.speed = speed; in.slide = slide; in.wet = wet; in.distance = 2; return hear(Kind::Sedan, 3, in, 1); };
	using vehicle::Surface;
	const float slow = sound_test::rms(roll(Surface::Asphalt, 8, 0, 0)), fast = sound_test::rms(roll(Surface::Asphalt, 16, 0, 0));
	CHECK_NEAR(20 * std::log10(fast / slow), 9.6, 1.5);
	CHECK(sound_test::rms(roll(Surface::Asphalt, 0, 0, 0)) < 1e-4f);
	// A locked wheel sings on dry asphalt, and not on grass.
	const auto sings = [](const std::vector<float>& x) { return sound_test::band(x, 700, 1000) / sound_test::band(x, 100, 400); };
	CHECK(sings(roll(Surface::Asphalt, 12, 8, 0)) > 3 * sings(roll(Surface::Grass, 12, 8, 0)));
	CHECK(sound_test::band(roll(Surface::Asphalt, 14, 0, 1), 3500, 8000) > 1.8f * sound_test::band(roll(Surface::Asphalt, 14, 0, 0), 3500, 8000));
}

TEST(sound_cabin_is_duller)
{
	VoiceInput in = driving(Kind::CorollaE80, 0.5f, 0.8f);
	const std::vector<float> out = hear(Kind::CorollaE80, 3, in, 1);
	in.inside = 1;
	const std::vector<float> inside = hear(Kind::CorollaE80, 3, in, 1);
	CHECK(sound_test::band(inside, 2000, 8000) / sound_test::band(inside, 40, 300) < 0.4f * sound_test::band(out, 2000, 8000) / sound_test::band(out, 40, 300));
}

// The engine of the traffic: goes through the gears, never past the red line, and rests at idle.
TEST(sound_guess_changes_gears)
{
	for (int i = 0; i < Kinds; ++i)
	{
		const vehicle::VehicleModel& m = vehicle::model(static_cast<Kind>(i));
		EngineGuess g;
		float v = 0, most = 0;
		int highest = 1, changes = 0, was = 1;
		for (int k = 0; k < 60 * 25; ++k)
		{
			const float a = v < 14 ? 1.1f : 0.0f;
			v += a / 60;
			g.step(m, v, a, true, 1 / 60.0f);
			most = std::max(most, g.rpm);
			highest = std::max(highest, g.gear);
			changes += g.gear != was;
			was = g.gear;
			CHECK(std::isfinite(g.rpm) && g.load >= -1 && g.load <= 1);
		}
		CHECK(most <= m.engine.limit);
		CHECK(most > m.engine.limit * 0.4f);
		if (m.gearbox.kind != vehicle::Gears::Cvt) { CHECK(highest >= 3); CHECK(changes <= m.gearbox.count); }   // more would be hunting
		for (int k = 0; k < 60 * 12; ++k) { v = std::max(0.0f, v - 2.0f / 60); g.step(m, v, v > 0 ? -2.0f : 0.0f, true, 1 / 60.0f); }
		CHECK_NEAR(g.rpm, m.engine.idle, m.engine.idle * 0.05);
		CHECK(g.gear == 1);
	}
}

TEST(sound_crash_is_not_braking)
{
	CHECK(crashOf({14, 0, 0}, {13.7f, 0, 0}, 1 / 30.0f) == 0);     // the best brakes
	CHECK(crashOf({14, 0, 0}, {12.0f, 0, 0}, 0.25f) == 0 || crashOf({14, 0, 0}, {12.0f, 0, 0}, 0.25f) < 0.05f);   // braking in a very slow frame
	CHECK(crashOf({14, 0, 0}, {2, 0, 0}, 1 / 60.0f) > 0.8f);
	CHECK(crashOf({4, 0, 0}, {1, 0, 0}, 1 / 60.0f) > 0.05f);
}

// Sixty vehicles are heard through at most sixteen voices. The sanitizers make this program several times slower than the game, so the limit is loose.
TEST(sound_cost)
{
	Voice voice(Kind::Bus, 3, 24000);
	VoiceInput in = driving(Kind::Bus, 0.6f, 0.8f);
	in.speed = 14; in.slide = 3; in.horn = true;
	voice.set(in);
	std::vector<float> out(24000 * 4);
	const auto start = std::chrono::steady_clock::now();
	voice.render(out);
	const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
	std::printf("  one voice at 24 kHz takes %.2f %% of a core in this build\n", took / 4 * 100);
	CHECK(took < 2);
}
