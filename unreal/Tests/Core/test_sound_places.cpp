#include "OrbitCore/SoundPlaces.h"
#include "check.h"

using namespace orbit;
using namespace orbit::sound;

namespace
{
float level(Bed b, const Around& a, const Moment& m, const Ears& e = {}) { return bedsAt(a, m, e)[static_cast<size_t>(b)]; }
const Around Town{.shops = 0.9f, .homes = 0.4f, .trees = 0.1f, .tin = 0.5f};
const Around Lane{.shops = 0.05f, .homes = 0.8f, .trees = 0.6f, .asbestos = 0.5f};
const Around Field{.homes = 0.1f, .trees = 0.2f, .paddy = 1};
Moment at(float hour) { Moment m; m.hour = hour; m.night = hour < 5.5f || hour > 18.8f ? 1.0f : 0.0f; return m; }

/** One building as a row of the file. */
void house(std::vector<float>& rows, float x, float z, BuildingKind kind, BuildingRoof roof)
{
	std::vector<float> r(Building::Columns, 0.0f);
	r[0] = x; r[1] = 0; r[2] = z; r[4] = static_cast<float>(kind); r[5] = static_cast<float>(roof); r[6] = 1;
	rows.insert(rows.end(), r.begin(), r.end());
}
}

TEST(sound_places_differ)
{
	CHECK(level(Bed::Town, Town, at(10)) > 0.15f);
	CHECK(level(Bed::Town, Town, at(17)) + level(Bed::Murmur, Town, at(17)) < 0.55f);       // more would cover one's own engine and steps
	CHECK(level(Bed::Town, Lane, at(10)) < 0.036f);
	CHECK(level(Bed::Town, Town, at(2)) < 0.007f);             // the town sleeps
	CHECK(level(Bed::Frogs, Field, at(21)) > 5 * level(Bed::Frogs, Field, at(12)));
	CHECK(level(Bed::Crickets, Lane, at(22)) > 0.2f);
	CHECK(level(Bed::Crickets, Lane, at(12)) == 0);
	Moment after = at(21);
	after.wet = 1;
	CHECK(level(Bed::Frogs, Lane, after) > 3 * level(Bed::Frogs, Lane, at(21)));
}

// A square of the map must not jump in loudness between two frames: every layer changes little when the hour moves by a minute.
TEST(sound_places_no_steps)
{
	for (const Around& a : {Town, Lane, Field})
	{
		Beds was = bedsAt(a, at(6), {});
		for (float h = 6; h < 18; h += 1 / 60.0f)
		{
			const Beds now = bedsAt(a, at(h), {});
			for (size_t i = 0; i < now.size(); ++i) { CHECK(std::abs(now[i] - was[i]) < 0.03f); CHECK(now[i] >= 0 && now[i] <= 1); }
			was = now;
		}
	}
}

TEST(sound_rain_falls_on_roofs)
{
	Moment m = at(15);
	CHECK(level(Bed::RainRoad, Town, m) == 0);
	m.rain = 1;
	CHECK(level(Bed::RainRoad, Town, m) > 0.4f);
	const Ears under{.roof = 1};
	CHECK(level(Bed::RainTin, Town, m, under) > 1.8f * level(Bed::RainTin, Town, m));
	CHECK(level(Bed::RainAsbestos, Town, m, under) < 0.05f);  // no asbestos here
	CHECK(level(Bed::RainAsbestos, Lane, m, under) > 0.6f);
	const Ears car{.roof = 1, .car = 1};
	CHECK(level(Bed::RainCar, Lane, m, car) > level(Bed::RainRoad, Lane, m, car));
}

TEST(sound_reads_buildings)
{
	std::vector<float> rows;
	for (int i = 0; i < 12; ++i) { house(rows, 1000 + static_cast<float>(i) * 6, 500, BuildingKind::Shop, BuildingRoof::Metal); }
	house(rows, 1400, 500, BuildingKind::House, BuildingRoof::Asbestos);
	Around a, far;
	addBuildings(rows, {1030, 0, 508}, a);
	settle(a);
	CHECK(a.shops > 0.7f && a.tin > 0.5f && a.asbestos == 0 && a.homes == 0);
	addBuildings(rows, {1200, 0, 508}, far);
	settle(far);
	CHECK(far.shops == 0 && far.homes == 0);
	addBuildings(std::span<const float>(rows).first(7), {1000, 0, 500}, far);   // a cut off row
	CHECK(far.shops == 0);
}

TEST(sound_calls)
{
	CHECK(callsPerMinute(Call::Crow, Town, at(17.9f)) > callsPerMinute(Call::Crow, Town, at(13)));
	CHECK(callsPerMinute(Call::Koel, Lane, at(23)) < 0.05f);
	Moment april = at(6), october = at(6);
	april.dayOfYear = 105; october.dayOfYear = 290;
	CHECK(callsPerMinute(Call::Koel, Lane, april) > 2 * callsPerMinute(Call::Koel, Lane, october));
	Moment storm = at(9);
	storm.rain = 1;
	CHECK(callsPerMinute(Call::Bulbul, Lane, storm) == 0);

	Caller caller(3);
	std::vector<CallNow> out;
	const float dt = 1 / 30.0f;
	int crows = 0;
	for (int i = 0; i < 30 * 60 * 20; ++i)
	{
		const size_t before = out.size();
		caller.step(Lane, at(9), dt, out);
		CHECK(out.size() - before <= 3);
	}
	for (const CallNow& c : out) { crows += c.call == Call::Crow; CHECK(length(c.from.flat()) >= 7.9f || c.call == Call::Gecko || c.call == Call::Toad); CHECK(c.call != Call::Gecko && c.call != Call::Toad); }
	const float wanted = callsPerMinute(Call::Crow, Lane, at(9)) * 20;
	CHECK(static_cast<float>(crows) > wanted * 0.5f && static_cast<float>(crows) < wanted * 1.3f);
}

TEST(sound_sources_keep_hours)
{
	int radios = 0;
	for (uint32_t s = 0; s < 400; ++s) { radios += sourceLevel(Source::Radio, s, at(12)) > 0.5f; CHECK(sourceLevel(Source::Radio, s, at(23)) < 0.01f); }
	CHECK(radios > 70 && radios < 130);
	Moment m = at(7.2f);
	CHECK(sourceLevel(Source::School, 1, m) > 0.9f);
	m.weekday = 6;
	CHECK(sourceLevel(Source::School, 1, m) == 0);
	CHECK(sourceLevel(Source::School, 1, at(9)) < 0.01f);
	CHECK(sourceLevel(Source::TempleBell, 1, at(18.7f)) > 0.9f);
}

TEST(sound_thunder_is_late)
{
	Rng rng(5);
	bool near = false, far = false;
	for (int i = 0; i < 300; ++i)
	{
		const Thunder t = thunder(rng);
		CHECK_NEAR(t.delay, t.distance / 343, 0.01);
		CHECK(t.level > 0.1f && t.level <= 1);
		near = near || t.near; far = far || t.delay > 10;
	}
	CHECK(near && far);
}

TEST(sound_echo)
{
	const Echo open = echoOf({30, 30, 30, 30}, false, 0), lane = echoOf({30, 2, 30, 2}, false, 0), hall = echoOf({6, 6, 6, 6}, true, 4), wall = echoOf({30, 4, 30, 30}, false, 0);
	CHECK(open.level < 0.01f);
	CHECK(lane.level > 0.3f);
	CHECK(wall.level < 0.5f * lane.level);
	CHECK(hall.seconds > lane.seconds);
	CHECK(lane.first < 0.02f);
}

TEST(sound_mix)
{
	Volumes v;
	v.master = 1;
	CHECK_NEAR(gainOf(v, Group::Vehicles, 0), 1, 1e-5);
	CHECK(gainOf(v, Group::Vehicles, 1) < 0.2f);
	CHECK_NEAR(gainOf(v, Group::Music, 1), 1, 1e-5);
	v.group[static_cast<size_t>(Group::Vehicles)] = 0;
	CHECK(gainOf(v, Group::Vehicles, 0) == 0);
	CHECK(dampedBy(1).cut < 1500 && dampedBy(0).cut > 15000 && dampedBy(0).level == 1);
}
