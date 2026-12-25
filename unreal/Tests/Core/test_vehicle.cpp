// Drives every vehicle over a flat or sloping plane with a small rigid body of our own in the place of Unreal's.
// ORBIT_TABLE=1 unreal/Scripts/test_core.sh figures   prints what each vehicle does.
#include "OrbitCore/VehicleTable.h"
#include "check.h"

#include <cstdlib>
#include <cstring>

using namespace orbit;
using namespace orbit::vehicle;

namespace
{
struct Drive
{
	const VehicleModel& m;
	VehicleState s;
	Body body;
	Controls c;
	float hz = 120;
	float wet = 0, water = 0, slope = 0;                      // the slope rises to the north, which is where the nose points
	Surface surface = Surface::Asphalt;
	Push push;

	explicit Drive(Kind kind, float speed = 0, float steps = 120, float rise = 0) : m(model(kind)), s(ready(m, speed)), hz(steps), slope(rise)
	{
		const float a = std::atan(slope);
		body.turn = Quat::about({1, 0, 0}, a);
		body.at = body.turn.turn(m.centre);
		body.speed = body.turn.turn({0, 0, -speed});
	}

	Contact under(Vec3 from, Vec3 way, float reach) const
	{
		const Vec3 n = normal(Vec3{0, 1, slope});
		Contact k;
		const float down = -dot(way, n);
		if (down < 1e-3f) { return k; }
		const float far = dot(from, n) / down;
		if (far > reach) { return k; }
		k.hit = true;
		k.at = from + way * far;
		k.normal = n;
		k.surface = surface;
		k.wet = wet;
		k.water = water;
		return k;
	}

	void once()
	{
		const float dt = 1 / hz;
		step(m, s, body, c, [this](Vec3 f, Vec3 w, float r) { return under(f, w, r); }, dt, push);
		Vec3 force = push.force + Vec3{0, -Gravity * m.mass, 0}, turning = push.turning;
		// The corners of the body, so that one that has lost a wheel or has tipped over comes to rest on something.
		const Vec3 n = normal(Vec3{0, 1, slope});
		for (int i = 0; i < 8; ++i)
		{
			const float wide = m.twoWheels && !(i & 2) ? 0.16f : 0.45f;      // the footrests are narrower than the bars
			const Vec3 corner{(i & 1 ? wide : -wide) * m.size.x, i & 2 ? m.size.y : m.water.floor * 0.6f, (i & 4 ? 0.47f : -0.47f) * m.size.z};
			const Vec3 arm = body.turn.turn(corner - m.centre);
			const float deep = -dot(body.at + arm, n);
			if (deep <= 0) { continue; }
			const Vec3 v = body.speed + cross(body.spin, arm);
			const float hold = std::max(0.f, m.mass * (120 * deep - 6 * dot(v, n)));
			const Vec3 flat = v - n * dot(v, n);
			const Vec3 f = n * hold - normal(flat) * (0.4f * hold * std::min(1.f, length(flat) * 3));
			force += f;
			turning += cross(arm, f);
		}
		body.speed += force * (dt / m.mass);
		const Vec3 t = body.turn.back().turn(turning), w = body.turn.back().turn(body.spin);
		const Vec3 g = t - cross(w, Vec3{w.x * m.inertia.x, w.y * m.inertia.y, w.z * m.inertia.z});
		body.spin += body.turn.turn({g.x / m.inertia.x, g.y / m.inertia.y, g.z / m.inertia.z}) * dt;
		body.at += body.speed * dt;
		const float angle = length(body.spin) * dt;
		if (angle > 1e-8f) { body.turn = normal(Quat::about(normal(body.spin), angle) * body.turn); }
	}

	void run(float seconds) { const int n = static_cast<int>(std::lround(seconds * hz)); for (int i = 0; i < n; ++i) { once(); } }
	float speed() const { return dot(body.speed, body.turn.turn({0, 0, -1})); }
	float kmh() const { return speed() * 3.6f; }
	float upright() const { return body.turn.turn({0, 1, 0}).y; }
	float height() const { return (body.at - body.turn.turn(m.centre)).y; }
	bool sane() const
	{
		const float all = body.at.x + body.at.y + body.at.z + body.speed.x + body.speed.y + body.speed.z + body.spin.x + body.spin.y + body.spin.z + s.engine + push.force.y + push.turning.x;
		return std::isfinite(all) && length(body.speed) < 120 && length(body.spin) < 60;
	}
	float energy() const
	{
		const Vec3 w = body.turn.back().turn(body.spin);
		float sum = 0.5f * m.mass * dot(body.speed, body.speed) + 0.5f * (w.x * w.x * m.inertia.x + w.y * w.y * m.inertia.y + w.z * w.z * m.inertia.z) + m.mass * Gravity * body.at.y;
		for (int i = 0; i < m.wheelCount; ++i) { const size_t n = static_cast<size_t>(i); sum += 0.5f * m.wheels[n].inertia * s.wheels[n].spin * s.wheels[n].spin; }
		return sum;
	}
};

/** Seconds of full throttle from a stand to this speed, or -1. */
float sprint(Kind k, float kmh, float hz = 120, float limit = 90)
{
	Drive d(k, 0, hz);
	d.run(1);
	d.c.throttle = 1;
	for (float t = 0; t < limit; t += 1 / hz) { d.once(); if (d.kmh() >= kmh) { return t; } }
	return -1;
}

float brakingFrom(Kind k, float kmh, float wet, float hz = 120)
{
	Drive d(k, kmh / 3.6f, hz);
	d.wet = wet;
	d.run(0.5f);
	const float fast = d.speed();
	const Vec3 from = d.body.at;
	d.c.brake = 1;
	for (int i = 0; i < static_cast<int>(hz * 20) && d.speed() > 0.1f; ++i) { d.once(); }
	const float squared = kmh / 3.6f / fast;                  // it rolls a little slower by then
	return length(d.body.at - from) * squared * squared;
}

float topSpeed(Kind k)
{
	Drive d(k, model(k).gearbox.count > 0 ? 14.f : 0.f);
	d.c.throttle = 1;
	float best = 0;
	for (int i = 0; i < 150; ++i) { d.run(1); best = std::max(best, d.kmh()); }
	return best;
}

struct Bend { float pull = 0, lean = 0, lifted = 0; bool over = false; };

/** Turns the wheel more and more at one speed, on a dry road, and gives the most sideways pull (in g) it holds for half a second. */
Bend bend(Kind k, float kmh, float hz = 120)
{
	Drive d(k, kmh / 3.6f, hz);
	d.c.keys = false;
	d.run(1);
	Bend out;
	float smoothed = 0;
	const float most = d.m.lock;
	for (float t = 0; t < 14; t += 1 / hz)
	{
		const float want = std::min(most, std::atan(d.m.wheelbase * Gravity * 1.3f / std::max(d.speed() * d.speed(), 1.f)) + 0.12f);
		d.c.steer = std::min(1.f, t / 12) * want / most;
		d.c.throttle = clamp01((kmh / 3.6f - d.speed()) * 0.8f);
		const Vec3 before = d.body.speed;
		d.once();
		const float pull = dot((d.body.speed - before) * hz, d.body.turn.turn({1, 0, 0})) / Gravity;
		smoothed = lerp(smoothed, pull, 1 / (hz * 0.5f));
		if (d.upright() < 0.5f) { out.over = true; break; }
		if (smoothed > out.pull) { out.pull = smoothed; const Vec3 r = d.body.turn.turn({1, 0, 0}); out.lean = std::asin(r.y) * 180 / Pi; }
		float airborne = 0;
		for (int i = 0; i < d.m.wheelCount; ++i) { if (!d.s.wheels[static_cast<size_t>(i)].onGround) { airborne += 1 / hz; } }
		out.lifted += airborne;
	}
	return out;
}

constexpr int All = static_cast<int>(Kind::Count);
}

TEST(vehicle_figures_are_those_of_its_class)
{
	struct Want { float sixty, sixtyBy, hundred, hundredBy, top, topBy, stop, stopBy; };
	// Seconds to 60 and to 100 km/h, top speed in km/h, metres to stop from 50 km/h on a dry road, each with what it may differ.
	const Want want[All] = {
		{17.0f, 5, -1, 0, 64, 6, 14.5f, 2.5f}, {6.0f, 1.2f, 19.5f, 3, 110, 6, 11.5f, 2}, {21, 6, -1, 0, 86, 6, 16, 2.5f}, {13, 4, 55, 25, 104, 10, 15, 2.5f},
		{8.5f, 2, 26, 6, 120, 10, 13.5f, 2}, {5.8f, 1.2f, 14, 2.5f, 157, 9, 13, 2}, {6.3f, 1.3f, 16.5f, 3, 148, 10, 13.5f, 2}, {5.2f, 1, 12.2f, 1.8f, 175, 10, 11, 1.5f},
		{4.8f, 1, 11.3f, 1.8f, 181, 10, 11, 1.5f}, {4.8f, 1, 11, 1.8f, 183, 10, 11, 1.5f}, {5, 1, 11.6f, 1.8f, 184, 12, 11, 1.5f}, {4.5f, 1, 10.2f, 1.5f, 196, 11, 10.6f, 1.5f},
		{9, 3, -1, 0, 84, 8, 11.5f, 2.5f}};
	const bool print = std::getenv("ORBIT_TABLE") != nullptr;
	if (print) { std::printf("  %-12s %6s %6s %6s %7s %7s %7s\n", "", "0-60", "0-100", "top", "50 dry", "50 wet", "bend g"); }
	for (int i = 0; i < All; ++i)
	{
		const Kind k = static_cast<Kind>(i);
		const Want& w = want[i];
		const float sixty = sprint(k, 60), hundred = w.hundred > 0 ? sprint(k, 100) : -1, top = topSpeed(k), dry = brakingFrom(k, 50, 0), wet = brakingFrom(k, 50, 1);
		if (print) { std::printf("  %-12s %6.1f %6.1f %6.0f %7.1f %7.1f %7.2f\n", model(k).name, sixty, hundred, top, dry, wet, bend(k, k == Kind::Tuktuk ? 30.f : 50.f).pull); }
		const int before = failures;
		CHECK_NEAR(sixty, w.sixty, w.sixtyBy);
		if (w.hundred > 0) { CHECK_NEAR(hundred, w.hundred, w.hundredBy); }
		CHECK_NEAR(top, w.top, w.topBy);
		CHECK_NEAR(dry, w.stop, w.stopBy);
		CHECK(wet > dry * 1.15f && wet < dry * 1.8f);
		if (failures != before) { std::printf("  ... %s\n", model(k).name); }
	}
}

TEST(vehicle_holds_a_bend_as_its_class_does)
{
	// A wrong roll centre, load loss or track would let a bus hold a bend like a car.
	const float want[All] = {0, 0, 0.55f, 0.62f, 0.70f, 0.78f, 0.75f, 0.85f, 0.82f, 0.82f, 0.86f, 0.90f, 0};
	for (int i = 0; i < All; ++i)
	{
		if (want[i] == 0) { continue; }
		const Bend b = bend(static_cast<Kind>(i), 50);
		const int before = failures;
		CHECK_NEAR(b.pull, want[i], 0.10);
		CHECK(!b.over);
		CHECK(b.lean > 0.5f && b.lean < 9);                   // it leans out of the bend, not into it
		if (failures != before) { std::printf("  ... %s: lean %g\n", model(static_cast<Kind>(i)).name, b.lean); }
	}
}

TEST(vehicle_three_wheeler_lifts_a_wheel_and_a_car_does_not)
{
	const Bend tuk = bend(Kind::Tuktuk, 32);
	CHECK(tuk.lifted > 0.3f);
	for (Kind k : {Kind::CorollaE80, Kind::Micra, Kind::Sedan, Kind::Chr}) { const Bend b = bend(k, 50); CHECK(b.lifted < 0.05f && !b.over); }
	// With keys the lock is held back, and a normal bend does not put it on its side.
	Drive d(Kind::Tuktuk, 25 / 3.6f);
	d.c.steer = 0.6f; d.c.throttle = 0.3f;
	d.run(6);
	CHECK(d.upright() > 0.95f);
}

TEST(vehicle_stands_still_on_a_slope_with_the_handbrake)
{
	for (int i = 0; i < All; ++i)
	{
		for (float side : {0.08f, -0.08f})
		{
			Drive d(static_cast<Kind>(i), 0, 120, side);
			d.c.handbrake = true;
			d.c.brake = 0;
			d.run(4);
			const Vec3 at = d.body.at;
			d.run(20);
			const int before = failures;
			CHECK(length(d.body.at - at) < 0.005f);
			CHECK(length(d.body.speed) < 0.005f);
			CHECK(d.upright() > 0.99f);
			if (failures != before) { std::printf("  ... %s on %g: moved %g, speed %g\n", d.m.name, side, length(d.body.at - at), length(d.body.speed)); }
		}
	}
}

TEST(vehicle_stands_at_the_height_of_its_model)
{
	for (int i = 0; i < All; ++i)
	{
		Drive d(static_cast<Kind>(i));
		d.run(6);
		CHECK_NEAR(d.height(), 0, 0.012);
		for (int w = 0; w < d.m.wheelCount; ++w) { CHECK_NEAR(d.s.wheels[static_cast<size_t>(w)].travel, 0, 0.012); }
	}
}

TEST(vehicle_runs_straight_without_steering)
{
	for (int i = 0; i < All; ++i)
	{
		Drive d(static_cast<Kind>(i), 14);
		d.c.throttle = 0.4f;
		d.run(12);
		CHECK(std::abs(d.body.at.x) < 0.05f);
		CHECK(d.body.at.z < -100);
	}
}

// Keys know only full throttle: on a wet road or on grass no vehicle may turn round because of it.
TEST(vehicle_does_not_spin_at_full_throttle)
{
	for (int i = 0; i < All; ++i)
	{
		if (model(static_cast<Kind>(i)).twoWheels) { continue; }
		for (const auto& [surface, wet] : {std::pair{Surface::Asphalt, 1.f}, std::pair{Surface::Laterite, 1.f}, std::pair{Surface::Grass, 0.f}, std::pair{Surface::Grass, 1.f}})
		{
			Drive d(static_cast<Kind>(i));
			d.surface = surface;
			d.wet = wet;
			d.run(1);
			float most = 0;
			for (int k = 0; k < 1200; ++k)
			{
				if (k % 120 == 60) { d.body.spin.y += k / 120 % 2 ? -0.2f : 0.2f; }         // the road is never quite even
				pedals(d.c, 1, d.speed());
				d.once();
				if (length(d.body.speed) > 3) { most = std::max(most, std::atan2(std::abs(dot(d.body.speed, d.body.turn.turn({1, 0, 0}))), d.speed())); }
			}
			CHECK(most < 0.3f);
			CHECK(d.kmh() > 15);
			if (most >= 0.3f || d.kmh() <= 15) { std::printf("  ... %s on ground %d, wet %g: %g degrees off its way, %g km/h\n", d.m.name, static_cast<int>(surface), wet, most * 180 / Pi, d.kmh()); }
		}
	}
}

TEST(vehicle_never_gains_energy)
{
	for (int i = 0; i < All; ++i)
	{
		// Dropped from half a metre with the engine off, at a run and turning: the sum of all energy only falls, but for what the springs give back.
		Drive d(static_cast<Kind>(i), 12);
		d.c.ignition = false;
		d.s.running = false;
		d.s.engine = 0;
		d.s.gear = 0;
		d.c.byHand = true;
		d.body.at.y += 0.5f;
		const float start = d.energy();
		float least = start;
		bool gains = false;
		for (int k = 0; k < 40; ++k)
		{
			d.run(0.25f);
			const float now = d.energy();
			gains = gains || now > start * 1.001f || (k > 20 && now > least + d.m.mass * 0.05f);
			least = std::min(least, now);
		}
		CHECK(!gains);
		if (gains) { std::printf("  ... %s\n", d.m.name); }
		CHECK(d.sane());
	}
}

TEST(vehicle_is_the_same_at_every_step_rate)
{
	for (Kind k : {Kind::Sedan, Kind::Tuktuk, Kind::Bus, Kind::Pulsar, Kind::Chr})
	{
		const float a = sprint(k, 60, 60), b = sprint(k, 60, 120), c = sprint(k, 60, 240);
		CHECK_NEAR(a / c, 1, 0.04);
		CHECK_NEAR(b / c, 1, 0.03);
		const float p = brakingFrom(k, 50, 0, 60), q = brakingFrom(k, 50, 0, 240);
		CHECK_NEAR(p / q, 1, 0.05);
		Vec3 at[3];
		int n = 0;
		for (float hz : {60.f, 120.f, 240.f})
		{
			Drive d(k, 6.5f, hz);                              // away from the speeds at which the gears change
			d.c.steer = 0.35f; d.c.throttle = 0.25f;
			d.run(5);
			at[n++] = d.body.at;
		}
		CHECK(length(at[0] - at[2]) < 0.05f * length(at[2]));
		CHECK(length(at[1] - at[2]) < 0.04f * length(at[2]));
		if (length(at[0] - at[2]) >= 0.05f * length(at[2])) { std::printf("  ... %s ends %g m apart after %g m\n", model(k).name, length(at[0] - at[2]), length(at[2])); }
	}
}

TEST(vehicle_motorbike_stays_up)
{
	for (Kind k : {Kind::Pulsar, Kind::Scooter})
	{
		for (float kmh : {5.f, 10.f, 20.f, 40.f, 60.f, 80.f})
		{
			if (k == Kind::Scooter && kmh > 70) { continue; }       // that is its top speed uphill or in a bend
			Drive d(k, kmh / 3.6f);
			const auto hold = [&](float seconds) { for (int i = 0; i < static_cast<int>(seconds * d.hz); ++i) { d.c.throttle = clamp01((kmh / 3.6f - d.speed()) * 0.5f); d.once(); } };
			hold(6);
			const int before = failures;
			CHECK(d.upright() > 0.995f);
			d.body.spin += Vec3{0, 0, 0.5f};                  // a gust
			hold(4);
			CHECK(d.upright() > 0.99f);
			d.c.steer = 0.6f;
			hold(1.5f);
			const float from = std::atan2(d.body.speed.x, -d.body.speed.z);
			if (kmh > 15) { CHECK(d.s.lean > 0.1f); }
			hold(0.5f);
			const float turned = std::remainder(std::atan2(d.body.speed.x, -d.body.speed.z) - from, 2 * Pi);
			CHECK(turned > 0.02f);                            // to the right, the way it leans
			hold(3);
			d.c.steer = 0;
			hold(4);
			CHECK(!d.s.fallen && d.upright() > 0.98f);
			CHECK_NEAR(d.kmh(), kmh, 5);
			if (failures != before) { std::printf("  ... %s at %g km/h: upright %g, turned %g, lean %g\n", d.m.name, kmh, d.upright(), turned, d.s.lean); }
		}
	}
}

TEST(vehicle_motorbike_steers_left_to_lean_right)
{
	Drive d(Kind::Pulsar, 17);
	d.run(1);
	d.c.steer = 1;
	float left = 0;
	for (int i = 0; i < 40; ++i) { d.once(); left = std::min(left, d.s.steer); }
	CHECK(left < -0.004f);
	d.run(1);
	CHECK(d.s.lean > 0.3f && !d.s.fallen);
}

TEST(vehicle_motorbike_falls_when_hit_or_when_it_slides)
{
	Drive hit(Kind::Pulsar, 12);
	hit.run(0.5f);
	hit.body.speed += Vec3{4, 0, 3};
	knock(hit.m, hit.s, {4, 0, 3});
	CHECK(hit.s.events.fell);
	hit.run(3);
	CHECK(hit.upright() < 0.7f && hit.s.fallen && !hit.s.running);
	raise(hit.s);
	CHECK(!hit.s.fallen);

	Drive mud(Kind::Pulsar, 16);
	mud.run(0.5f);
	mud.c.steer = 1; mud.c.lean = 1;
	mud.run(0.9f);
	mud.surface = Surface::Mud; mud.wet = 1;                  // leaned over on asphalt, then the road is gone
	mud.run(4);
	CHECK(mud.s.fallen);
	CHECK(mud.sane());
}

// The keys know only full brake and full steering, so whoever brakes in a bend must not fall for it. On loose ground that ends at about 50 km/h.
TEST(vehicle_motorbike_brakes_in_a_bend)
{
	struct Road { Surface surface; float wet, fastest, slows; };
	for (Kind k : {Kind::Pulsar, Kind::Scooter})
	{
		for (Road road : {Road{Surface::Asphalt, 0, 70, 3}, Road{Surface::Asphalt, 1, 70, 2}, Road{Surface::Laterite, 0, 45, 1.5f}, Road{Surface::Grass, 0, 45, 1.5f}})
		{
			for (float kmh = 15; kmh <= road.fastest; kmh += 10)
			{
				for (float steer : {0.f, 0.5f, 1.f})
				{
					for (int how = 0; how < 3; ++how)           // the bars go straight, stay turned, or it is the handbrake
					{
						Drive d(k, kmh / 3.6f);
						d.surface = road.surface;
						d.wet = road.wet;
						d.run(0.5f);
						d.c.steer = steer;
						for (int i = 0; i < 144; ++i) { pedals(d.c, 0.6f, d.speed()); d.once(); }
						const bool turned = !d.s.fallen;
						const float before = d.speed();
						if (how == 0) { d.c.steer = 0; }
						d.c.handbrake = how == 2;
						const auto brake = [&](int times) { for (int i = 0; i < times; ++i) { pedals(d.c, how == 2 ? 0.f : -1.f, d.speed()); d.once(); } };
						brake(120);
						const float after = d.speed();
						brake(300);
						CHECK(!d.s.fallen);
						CHECK(how == 2 || before - after > std::min(road.slows, before - 2));
						if (d.s.fallen) { std::printf("  ... %s at %g km/h, steering %g, ground %d, way %d: fell %s\n", d.m.name, kmh, steer, static_cast<int>(road.surface), how, turned ? "braking" : "in the bend"); }
					}
				}
			}
		}
	}
}

TEST(vehicle_foot_goes_down_at_a_stop)
{
	Drive d(Kind::Pulsar, 6);
	d.c.brake = 0.5f;
	bool foot = false;
	for (int i = 0; i < 600; ++i) { d.once(); foot = foot || d.s.events.footDown; }
	CHECK(foot && d.s.foot);
	CHECK(d.upright() > 0.99f && std::abs(d.speed()) < 0.05f);
}

TEST(vehicle_bus_is_heavy)
{
	CHECK(sprint(Kind::Bus, 40) > 1.7f * sprint(Kind::Sedan, 40));
	CHECK(brakingFrom(Kind::Bus, 50, 0) > 1.2f * brakingFrom(Kind::Sedan, 50, 0));
	// It takes longer to answer the wheel.
	const auto answers = [](Kind k)
	{
		Drive d(k, 11);
		d.run(1);
		d.c.steer = 1;
		for (int i = 0; i < 600; ++i) { d.once(); if (-d.body.spin.y > 0.2f) { return static_cast<float>(i) / 120; } }
		return 9.f;
	};
	CHECK(answers(Kind::Bus) > 1.4f * answers(Kind::Sedan));
}

TEST(vehicle_with_damage_still_gives_numbers)
{
	for (int i = 0; i < All; ++i)
	{
		for (int what = 0; what < 5; ++what)
		{
			Drive d(static_cast<Kind>(i), 15);
			d.run(0.5f);
			WheelDamage& w = d.s.damage.wheels[static_cast<size_t>(what % d.m.wheelCount)];
			if (what == 0) { w.lost = true; }
			if (what == 1) { w.bend = 0.25f; w.buckle = 0.02f; }
			if (what == 2) { w.flat = true; }
			if (what == 3) { for (WheelDamage& all : d.s.damage.wheels) { all.lost = true; } }
			if (what == 4) { d.body.turn = Quat::about({0, 0, 1}, Pi); d.body.at.y = 2.5f; }     // on its roof
			d.c.throttle = 0.6f; d.c.steer = 0.2f;
			bool fine = true;
			for (int k = 0; k < 120 * 8; ++k) { d.once(); fine = fine && d.sane(); }
			CHECK(fine);
			if (!fine) { std::printf("  ... %s, damage %d\n", d.m.name, what); }
		}
	}
	// A bent wheel pulls to its side, a flat tyre slows it down.
	Drive bent(Kind::Micra, 15);
	bent.s.damage.wheels[0].bend = 0.06f;
	bent.run(4);
	CHECK(bent.body.at.x > 1);
	Drive flat(Kind::Micra, 15), good(Kind::Micra, 15);
	flat.s.damage.wheels[2].flat = true;
	flat.s.gear = good.s.gear = 0;
	flat.c.byHand = good.c.byHand = true;
	flat.run(6);
	good.run(6);
	CHECK(flat.speed() < good.speed() - 0.3f);
	Drive dead(Kind::Micra);
	dead.s.damage.engineDead = true;
	dead.c.throttle = 1;
	dead.run(3);
	CHECK(!dead.s.running && std::abs(dead.speed()) < 0.1f);
}

TEST(vehicle_engine_drowns_in_deep_water_only)
{
	Drive ford(Kind::Sedan, 4);
	ford.water = 0.15f;
	ford.c.throttle = 0.3f;
	ford.run(5);
	CHECK(ford.s.running && ford.speed() > 2);
	Drive deep(Kind::Sedan, 4);
	deep.water = 0.95f;
	deep.c.throttle = 0.5f;
	bool flooded = false;
	for (int i = 0; i < 600; ++i) { deep.once(); flooded = flooded || deep.s.events.flooded; }
	CHECK(flooded && !deep.s.running && deep.s.drowned);
	CHECK(std::abs(deep.speed()) < 1.5f && deep.sane());
	deep.water = 0;
	deep.run(3);
	CHECK(!deep.s.running);                                   // it does not start again by itself
}

TEST(vehicle_slides_further_on_loose_ground)
{
	const auto stop = [](Surface where, float wet)
	{
		Drive d(Kind::CorollaE80, 12);
		d.surface = where; d.wet = wet;
		d.c.brake = 1;
		for (int i = 0; i < 2400 && d.speed() > 0.1f; ++i) { d.once(); }
		return length(d.body.at);
	};
	const float asphalt = stop(Surface::Asphalt, 0), laterite = stop(Surface::Laterite, 0), grass = stop(Surface::Grass, 1);
	CHECK(asphalt < laterite && laterite < grass);
	// Deep mud nearly stops a car that rolls freely.
	Drive mud(Kind::CorollaE80, 12), road(Kind::CorollaE80, 12);
	mud.surface = Surface::Mud;
	mud.s.gear = road.s.gear = 0;
	mud.c.byHand = road.c.byHand = true;
	mud.run(5);
	road.run(5);
	CHECK(mud.speed() < road.speed() - 3);
}

TEST(vehicle_gears_change_by_themselves_and_by_hand)
{
	Drive d(Kind::Micra);
	d.c.throttle = 1;
	int changes = 0, highest = 0;
	for (int i = 0; i < 120 * 40; ++i) { d.once(); changes += d.s.events.gearChanged; highest = std::max(highest, d.s.gear); CHECK(d.s.rpm() < d.m.engine.limit * 1.06f); }
	CHECK(highest >= 4 && changes <= 6);                      // up through the box, not back and forth
	d.c.throttle = 0; d.c.brake = 0.4f;
	d.run(20);
	CHECK(d.s.gear == 1 && d.s.running && std::abs(d.speed()) < 0.1f);

	Drive hand(Kind::Micra);
	hand.c.byHand = hand.c.ownClutch = true;
	hand.c.brake = 1;
	bool stalled = false;
	for (int i = 0; i < 240; ++i) { hand.once(); stalled = stalled || hand.s.events.stalled; }
	CHECK(stalled && !hand.s.running);                        // in gear with the clutch up and the brake on
	hand.c.clutch = 1;
	hand.run(2);
	CHECK(hand.s.running);
	hand.c.shift = 1;
	hand.once();
	hand.c.shift = 0;
	CHECK(hand.s.gear == 2);
}

TEST(vehicle_reverses_with_the_back_key)
{
	for (int i = 0; i < All; ++i)
	{
		Drive d(static_cast<Kind>(i), 5);
		if (d.m.gearbox.reverse == 0) { continue; }
		for (int k = 0; k < 120 * 9; ++k) { pedals(d.c, -1, d.speed()); d.once(); }
		CHECK(d.s.gear == -1 && d.speed() < -1.5f);
		for (int k = 0; k < 120 * 9; ++k) { pedals(d.c, 1, d.speed()); d.once(); }
		CHECK(d.s.gear >= 1 && d.speed() > 1.5f);
	}
}

TEST(vehicle_survives_a_drop_and_hits_its_stops)
{
	Drive d(Kind::CorollaE70);
	d.body.at.y += 0.9f;
	bool stop = false;
	for (int i = 0; i < 360; ++i) { d.once(); stop = stop || d.s.events.bumpStop; CHECK(d.sane()); }
	CHECK(stop);
	CHECK_NEAR(d.height(), 0, 0.03);
}

TEST(vehicle_tyre_gives_less_with_both_slips_and_more_load)
{
	const Tyre t;
	const SurfaceGrip road = gripOf(Surface::Asphalt, 0);
	const TyreForce only = tyreForce(t, road, 3000, 3000, 0, 0.12f, 0), both = tyreForce(t, road, 3000, 3000, 0.12f, 0.12f, 0);
	CHECK(both.across < only.across && std::hypot(both.along, both.across) <= 3000 * t.grip * 1.001f);
	const float one = tyreForce(t, road, 3000, 3000, 0, 0.15f, 0).across, heavy = tyreForce(t, road, 6000, 3000, 0, 0.15f, 0).across;
	CHECK(heavy > one && heavy < 2 * one);
	CHECK(tyreForce(t, road, 0, 3000, 1, 1, 0).along == 0);
	for (int w = 0; w < 2; ++w) { for (Surface s : {Surface::Concrete, Surface::Laterite, Surface::Gravel, Surface::Grass, Surface::Mud, Surface::Metal}) { CHECK(gripOf(s, static_cast<float>(w)).grip < 1); } }
}

TEST(vehicle_inner_wheel_turns_more)
{
	CHECK(ackermann(0.4f, 2.5f, 0.7f) > 0.4f && ackermann(0.4f, 2.5f, -0.7f) < 0.4f);
	CHECK(ackermann(-0.4f, 2.5f, -0.7f) < -0.4f);
	CHECK(ackermann(0, 2.5f, 0.7f) == 0);
}

/** Shoulders are 0.46 m wide. The passengers of the bus once sat half outside its wall. */
TEST(vehicle_everybody_sits_inside_the_walls)
{
	for (int i = 0; i < All; ++i)
	{
		const VehicleShape& s = shape(Kind(i));
		if (model(Kind(i)).twoWheels) { continue; }
		CHECK(s.size.x / 2 - std::abs(s.driver.x) > 0.25f);
		for (const Vec3& p : s.passengers) { CHECK(s.size.x / 2 - std::abs(p.x) > 0.25f); }
	}
}

TEST(vehicle_lists_agree)
{
	for (int i = 0; i < All; ++i)
	{
		const Kind k = static_cast<Kind>(i);
		Kind found = Kind::Count;
		CHECK(std::strcmp(model(k).name, shape(k).name) == 0);
		CHECK(find(model(k).name, found) && found == k);
		const VehicleModel& m = model(k);
		CHECK(m.wheelCount == shape(k).wheelCount && m.wheelCount == (m.twoWheels ? 2 : k == Kind::Tuktuk ? 3 : 4));
		for (int w = 0; w < m.wheelCount; ++w) { const auto& q = m.wheels[static_cast<size_t>(w)]; CHECK_NEAR(q.at.y, q.radius, 0.02); CHECK((q.axle == 0) == (q.at.z < 0)); }
		CHECK_NEAR(m.axles[0].drives + m.axles[1].drives, 1, 1e-5);
	}
	Kind none;
	CHECK(!find("rocket", none));
}
