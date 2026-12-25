#include "OrbitCore/Vehicle.h"

namespace orbit::vehicle
{
namespace
{
constexpr float SubStep = 0.001f;                             // seconds: a wheel on its tyre swings at up to 25 Hz, the tread faster still
constexpr float AirDensity = 1.16f;                           // at sea level and 30 degrees
constexpr float WaterDensity = 1000;

float sign(float a) { return a < 0 ? -1.f : 1.f; }
float clampTo(float a, float limit) { return std::clamp(a, -limit, limit); }
float towards(float from, float to, float by) { return from + clampTo(to - from, by); }

/** Gear ratio from the engine to the wheels; negative in reverse, 0 in neutral. */
float ratioNow(const VehicleModel& m, const VehicleState& s)
{
	const Gearbox& g = m.gearbox;
	if (s.gear == 0) { return 0; }
	if (s.gear < 0) { return -g.reverse * g.final; }
	if (g.kind == Gears::Cvt) { return s.ratio * g.final; }
	return g.ratio[static_cast<size_t>(std::min(s.gear, g.count) - 1)] * g.final;
}

float share(const VehicleModel& m, const VehicleModel::Wheel& w)
{
	const Axle& a = m.axles[static_cast<size_t>(w.axle)];
	return a.single ? a.drives : a.drives / 2;
}

float drivenRadius(const VehicleModel& m)
{
	float r = 0;
	for (int i = 0; i < m.wheelCount; ++i) { r += share(m, m.wheels[static_cast<size_t>(i)]) * m.wheels[static_cast<size_t>(i)].radius; }
	return std::max(r, 0.1f);
}

/** The slip at which a tyre grips best along its line. */
float bestSlip(const Tyre& t, const SurfaceGrip& g) { return 2.42f * t.grip * g.grip / (t.along * g.stiffness); }

float dragOf(const Engine& e, float rpm) { return e.drag + e.dragPerRpm * rpm; }

/** The driver's right foot and hand: which gear, and whether a change is going on. */
void changeGears(const VehicleModel& m, VehicleState& s, const Controls& c, float throttle, float dt)
{
	const Gearbox& g = m.gearbox;
	s.demand = ease(s.demand, throttle, throttle > s.demand ? 6.f : 1.5f, dt);
	s.sinceChange += dt;
	if (s.changing > 0)
	{
		s.changing -= dt;
		if (s.changing <= 0) { s.changing = 0; s.sinceChange = 0; }
		return;
	}
	const int highest = g.kind == Gears::Cvt ? 1 : g.count;
	int want = s.gear;
	const bool turnsBack = c.reverse != (s.gear < 0);
	if (c.byHand) { want = std::clamp(s.gear + std::clamp(c.shift, -1, 1), -1, highest); if (want < 0 && s.speed > 2) { want = s.gear; } }
	else if (turnsBack)
	{
		if (std::abs(s.speed) < 1.2f || (s.speed < 0) == c.reverse) { want = c.reverse ? -1 : 1; }
	}
	else if (s.gear == 0) { want = 1; }
	else if (s.gear > 0 && highest > 1)
	{
		// By the speed on the road, not of the wheels: wheels that spin should not lead to a higher gear.
		const float roadRpm = std::max(s.speed, 0.f) / drivenRadius(m) * g.final / RpmToRad;
		const auto rpmIn = [&](int gear) { return roadRpm * g.ratio[static_cast<size_t>(gear - 1)]; };
		const float up = lerp(0.45f, 0.94f, s.demand) * m.engine.limit;
		const float wait = throttle > 0.9f ? 0.5f : 0.9f;
		if (s.gear < highest && s.sinceChange > wait && rpmIn(s.gear) > up && rpmIn(s.gear + 1) > m.engine.idle * 1.3f) { want = s.gear + 1; }
		else if (s.gear > 1 && s.sinceChange > 0.4f && rpmIn(s.gear - 1) < up * 0.80f) { want = s.gear - 1; }
	}
	if (want == s.gear) { return; }
	const bool still = std::abs(s.speed) < 0.5f;
	s.gear = want;
	s.changing = g.kind == Gears::Cvt || still ? 0.1f : g.changeTime;
	s.events.gearChanged = true;
}

void turnRatio(const VehicleModel& m, VehicleState& s, float dt)
{
	const Gearbox& g = m.gearbox;
	const float wheel = std::max(s.speed, 0.1f) / drivenRadius(m) * g.final;
	const float want = lerp(std::min(m.engine.idle * 1.7f, m.engine.limit * 0.35f), m.engine.limit * 0.93f, s.demand) * RpmToRad;
	const float goal = std::clamp(want / wheel, g.ratio[1], g.ratio[0]);
	if (s.ratio <= 0) { s.ratio = goal; }
	s.ratio *= std::exp(clampTo(std::log(goal / s.ratio), dt * 1.6f));
}

float gripUnder(const VehicleModel& m, const std::array<Contact, MaxWheels>& contacts)
{
	float sum = 0; int n = 0;
	for (int i = 0; i < m.wheelCount; ++i)
	{
		const Contact& c = contacts[static_cast<size_t>(i)];
		if (c.hit) { sum += gripOf(c.surface, c.wet).grip * m.axles[static_cast<size_t>(m.wheels[static_cast<size_t>(i)].axle)].tyre.grip; ++n; }
	}
	return n ? sum / static_cast<float>(n) : 1;
}

void steerCar(const VehicleModel& m, VehicleState& s, const Controls& c, float grip, float dt)
{
	const float v = std::abs(s.speed);
	float lock = m.lock;
	if (c.keys)
	{
		// Enough for the tightest bend the tyres can hold at this speed, and a little more, so that keys do not throw it off the road.
		const float bend = std::atan(m.wheelbase * grip * Gravity / std::max(v * v, 1.f)) + 0.075f;
		lock = std::min(lock, bend);
	}
	const float goal = std::clamp(c.steer, -1.f, 1.f) * lock;
	const float hands = std::min(2.0f, (c.keys ? 17.f : 26.f) / m.steeringRatio);
	const bool backToMiddle = std::abs(goal) < std::abs(s.steer) || goal * s.steer < 0;
	s.steer = towards(s.steer, goal, dt * hands * (backToMiddle ? 1.6f : 1.f));
}

/** The rider leans the bike by steering: to lean right the bars first go left. Returns the turning push about the nose that the body of the rider
 *  and a foot on the ground can give: all of it when slow, little at speed. */
float ride(const VehicleModel& m, VehicleState& s, const Controls& c, float leanRate, float grip, float dt)
{
	const float v = std::abs(s.speed), h = m.centre.y, lever = Gravity * h;
	const float roll = m.gyration.x * m.gyration.x + h * h;    // about the line where the tyres stand, per kg
	const float tightest = std::atan(v * v * std::tan(m.lock * 0.8f) / (m.wheelbase * Gravity));
	// Loose ground lets go sooner, and whoever brakes in a bend sits up a little.
	const float trusts = lerp(0.60f, 0.80f, smooth(0.5f, 0.8f, grip)) * lerp(1, 0.75f, c.brake);
	const float sensible = std::min({0.64f, tightest, std::atan(grip * trusts)});
	const float weight = std::clamp(c.lean, -1.f, 1.f) * 0.35f * smooth(3, 8, v);
	const float goal = std::clamp(c.steer, -1.f, 1.f) * sensible + weight;
	const float goalRate = clampTo((goal - s.wantedLean) * 4.5f, 1.6f);
	s.wantedLean += goalRate * std::min(dt, 0.1f);

	const float gain = 22, damping = 9;
	const float off = s.lean - s.wantedLean;
	const float wantedTurn = -gain * off - damping * (leanRate - goalRate);
	// The sideways speeding up of the tyres that gives this lean, and the angle of the bars for it.
	const float side = (lever * std::sin(s.lean) - roll * wantedTurn) / (h * std::max(0.3f, std::cos(s.lean)));
	const float slow = smooth(1.5f, 5.0f, v);
	const float byLean = std::atan(m.wheelbase * clampTo(side, 1.2f * grip * Gravity) / std::max(v * v, 6.f));
	const float byHand = std::clamp(c.steer, -1.f, 1.f) * m.lock * (c.keys ? lerp(1.f, 0.5f, clamp01(v / 4)) : 1.f);
	s.steer = towards(s.steer, clampTo(lerp(byHand, byLean, slow), m.lock), dt * lerp(2.5f, 6.f, slow));

	const bool foot = v < 1.4f && std::abs(s.lean) < 0.6f;
	if (foot && !s.foot) { s.events.footDown = true; }
	s.foot = foot;
	const float strongest = m.mass * lever * (foot ? 0.7f : lerp(0.75f, 0.12f, smooth(1.5f, 7, v)));
	return clampTo(m.mass * (roll * wantedTurn - (1 - slow) * lever * std::sin(s.lean)), strongest);
}
}

float torqueAt(const Engine& e, float rpm)
{
	if (rpm <= e.curve.front().rpm) { return e.curve.front().torque * clamp01(rpm / std::max(e.curve.front().rpm, 1.f)); }
	for (size_t i = 1; i < e.curve.size(); ++i)
	{
		const TorquePoint a = e.curve[i - 1], b = e.curve[i];
		if (rpm <= b.rpm) { return lerp(a.torque, b.torque, (rpm - a.rpm) / std::max(b.rpm - a.rpm, 1.f)); }
	}
	return e.curve.back().torque;
}

float ackermann(float steer, float wheelbase, float side)
{
	if (std::abs(steer) < 1e-4f) { return steer; }
	return std::atan(wheelbase / (wheelbase / std::tan(steer) - side));
}

void pedals(Controls& c, float forward, float speed)
{
	c.throttle = c.brake = 0;
	if (forward > 0.01f) { if (speed < -0.8f) { c.brake = forward; } else { c.throttle = forward; c.reverse = false; } }
	else if (forward < -0.01f) { if (speed > 0.8f) { c.brake = -forward; } else { c.throttle = -forward; c.reverse = true; } }
}

void prepare(VehicleModel& m, const std::array<WheelPlace, MaxWheels>& places, int count)
{
	m.wheelCount = count;
	float ends[2] = {0, 0};
	for (int i = 0; i < count; ++i)
	{
		const WheelPlace& p = places[static_cast<size_t>(i)];
		VehicleModel::Wheel& w = m.wheels[static_cast<size_t>(i)];
		w.at = p.at;
		w.radius = p.radius;
		w.width = p.width;
		w.axle = p.at.z < 0 ? 0 : 1;
		const Axle& a = m.axles[static_cast<size_t>(w.axle)];
		w.side = a.single ? 0.f : sign(p.at.x);
		ends[w.axle] = p.at.z;
		w.pair = -1;
		for (int k = 0; k < count; ++k) { if (k != i && !a.single && (places[static_cast<size_t>(k)].at.z < 0) == (p.at.z < 0)) { w.pair = k; } }
	}
	m.wheelbase = ends[1] - ends[0];
	m.axles[1].weight = 1 - m.axles[0].weight;
	m.centre.z = lerp(ends[1], ends[0], m.axles[0].weight);
	m.inertia = Vec3{m.gyration.z * m.gyration.z, m.gyration.y * m.gyration.y, m.gyration.x * m.gyration.x} * m.mass;
	m.peakTorque = 0;
	for (const TorquePoint& p : m.engine.curve) { m.peakTorque = std::max(m.peakTorque, p.torque); }
	for (int i = 0; i < count; ++i)
	{
		VehicleModel::Wheel& w = m.wheels[static_cast<size_t>(i)];
		const Axle& a = m.axles[static_cast<size_t>(w.axle)];
		const float carried = m.mass * a.weight / (a.single ? 1.f : 2.f);
		const float swing = 2 * Pi * a.frequency;
		w.load = carried * Gravity;
		w.spring = carried * swing * swing;
		w.bump = 2 * a.bump * carried * swing;
		w.rebound = 2 * a.rebound * carried * swing;
		w.bar = a.single ? 0 : a.antiRoll * w.spring;
		w.tyreSpring = w.load / a.tyre.squash;
		w.inertia = 0.55f * a.wheelMass * w.radius * w.radius;
		const float onePart = m.mass * Gravity * w.radius / (a.single ? 1.f : 2.f);
		w.brake = a.brakes * onePart;
		w.handbrake = a.handbrakes * onePart;
		w.slipDamping = 0.7f * std::sqrt(carried * a.tyre.settleAlong / (a.tyre.along * w.load));
	}
}

VehicleState ready(const VehicleModel& m, float speed)
{
	VehicleState s;
	s.speed = speed;
	const float roadRpm = std::max(speed, 0.f) / drivenRadius(m) * m.gearbox.final / RpmToRad;
	if (m.gearbox.kind != Gears::Cvt)
	{
		while (s.gear < m.gearbox.count && roadRpm * m.gearbox.ratio[static_cast<size_t>(s.gear - 1)] > m.engine.limit * 0.55f) { ++s.gear; }
	}
	else { turnRatio(m, s, 0); }
	s.engine = std::clamp(speed / drivenRadius(m) * ratioNow(m, s), m.engine.idle * RpmToRad, m.engine.limit * RpmToRad);
	for (int i = 0; i < m.wheelCount; ++i) { s.wheels[static_cast<size_t>(i)].spin = speed / m.wheels[static_cast<size_t>(i)].radius; }
	return s;
}

void knock(const VehicleModel& m, VehicleState& s, Vec3 change)
{
	if (m.twoWheels && !s.fallen && length(change) > 3.5f) { s.fallen = true; s.events.fell = true; }
}

void raise(VehicleState& s) { s.fallen = false; s.lean = s.wantedLean = s.steer = 0; }

void step(const VehicleModel& m, VehicleState& s, const Body& start, const Controls& given, const Ground& ground, float dt, Push& out)
{
	out = {};
	s.events = {};
	if (!(dt > 0) || m.wheelCount == 0) { return; }

	Controls c = given;
	c.throttle = clamp01(c.throttle);
	c.brake = clamp01(c.brake);
	c.clutch = clamp01(c.clutch);

	Quat turn = normal(start.turn);
	Vec3 right = turn.turn({1, 0, 0}), up = turn.turn({0, 1, 0}), nose = turn.turn({0, 0, -1});
	s.speed = dot(start.speed, nose);

	// ---- What is under the wheels. Places are measured from the centre of mass at the start, which keeps the numbers small.
	std::array<Contact, MaxWheels> contacts;
	float waterLevel = 0; int inWater = 0;
	for (int i = 0; i < m.wheelCount; ++i)
	{
		const size_t n = static_cast<size_t>(i);
		const VehicleModel::Wheel& w = m.wheels[n];
		const Axle& a = m.axles[static_cast<size_t>(w.axle)];
		const float above = a.up + w.radius * 0.6f;
		const Vec3 top = start.at + turn.turn(w.at - m.centre) + up * above;
		contacts[n] = ground(top, -up, above + w.radius * 1.5f + a.down);
		Contact& k = contacts[n];
		if (!k.hit) { continue; }
		k.normal = normal(k.normal);
		k.at -= start.at;
		if (dot(k.normal, up) < 0.05f) { k.hit = false; continue; }                       // a wall, not ground
		if (k.water > 0) { waterLevel += k.at.y + k.water; ++inWater; }
	}
	if (inWater) { waterLevel /= static_cast<float>(inWater); }
	const float grip = gripUnder(m, contacts);

	// ---- The engine: starts, stops, drowns.
	const Vec3 intake = turn.turn(Vec3{0, m.water.intake, m.wheels[0].at.z} - m.centre);
	s.wetEngine = inWater && waterLevel > intake.y ? s.wetEngine + dt : std::max(0.f, s.wetEngine - dt);
	if (s.wetEngine > 0.6f && !s.drowned) { s.drowned = true; s.running = false; s.events.flooded = true; }
	const bool canRun = c.ignition && !s.drowned && !s.damage.engineDead && !s.fallen;
	if (!canRun) { s.running = false; s.starting = 0; }
	else if (!s.running && (!c.ownClutch || c.clutch > 0.5f || s.gear == 0))
	{
		s.starting += dt;
		if (s.starting > 0.8f) { s.running = true; s.starting = 0; s.engine = m.engine.idle * RpmToRad; s.events.started = true; }
	}

	// ---- The driver.
	if (!c.byHand && c.throttle < 0.01f && std::abs(s.speed) < 0.4f) { c.brake = std::max(c.brake, 0.4f); }   // holds it still at a stop
	changeGears(m, s, c, c.throttle, dt);
	if (m.gearbox.kind == Gears::Cvt) { turnRatio(m, s, dt); }
	float throttle = s.changing > 0 || !s.running ? 0 : c.throttle;
	// Keys know only full throttle. A driver without traction control eases off when the tail swings out.
	const Vec3 tail = start.speed + cross(start.spin, turn.turn(Vec3{0, 0, m.wheelbase * 0.5f}));
	const bool swings = c.keys && !m.twoWheels && std::abs(dot(tail, right)) > 0.04f * std::max(std::abs(s.speed), 8.f);
	bool spins = false;
	for (int i = 0; i < m.wheelCount && (m.tractionControl || swings); ++i)
	{
		const size_t n = static_cast<size_t>(i);
		const Axle& a = m.axles[static_cast<size_t>(m.wheels[n].axle)];
		spins = spins || (a.drives > 0 && s.wheels[n].onGround && std::abs(s.wheels[n].along) > 1.1f * bestSlip(a.tyre, gripOf(contacts[n].surface, contacts[n].wet)));
	}
	s.cut = clamp01(s.cut + dt * (spins ? 9.f : -3.f));
	throttle *= 1 - 0.95f * s.cut;
	s.lean = std::atan2(-right.y, up.y);
	bool rides = false;
	if (!m.twoWheels) { steerCar(m, s, c, grip, dt); }
	else if (!s.fallen)
	{
		for (int i = 0; i < m.wheelCount; ++i) { rides = rides || contacts[static_cast<size_t>(i)].hit; }
		if (std::abs(s.lean) > 1.15f) { s.fallen = true; s.events.fell = true; rides = false; }
	}

	// ---- Small steps, on a copy of the body that moves as the real one will.
	const int steps = std::max(1, static_cast<int>(std::ceil(dt / SubStep - 0.01f)));
	const float h = dt / static_cast<float>(steps);
	const Engine& e = m.engine;
	const Gearbox& box = m.gearbox;
	Vec3 at, speed = start.speed, spin = start.spin, sumForce, sumTurning;
	float worked = 0;
	for (int k = 0; k < steps; ++k)
	{
		if (k > 0) { right = turn.turn({1, 0, 0}); up = turn.turn({0, 1, 0}); nose = turn.turn({0, 0, -1}); }
		Vec3 force, turning;
		const auto push = [&](Vec3 f, Vec3 where) { force += f; turning += cross(where - at, f); };
		std::array<float, MaxWheels> before{}, holds{};
		std::array<Vec3, MaxWheels> axles{};
		std::array<float, 2> side{};
		float pull = 0;

		for (int i = 0; i < m.wheelCount; ++i)
		{
			const size_t n = static_cast<size_t>(i);
			const VehicleModel::Wheel& w = m.wheels[n];
			const Axle& a = m.axles[static_cast<size_t>(w.axle)];
			const Contact& road = contacts[n];
			const WheelDamage& hurt = s.damage.wheels[n];
			WheelState& q = s.wheels[n];
			before[n] = q.spin;

			q.steer = ackermann(s.steer * a.steers, m.wheelbase, w.at.x) + hurt.bend;
			const float cs = std::cos(q.steer), sn = std::sin(q.steer);
			const Vec3 axle = right * cs - nose * sn;
			axles[n] = axle;
			const Vec3 arm = turn.turn(w.at - m.centre + Vec3{0, q.travel, 0});
			const Vec3 hub = at + arm;

			Tyre tyre = a.tyre;
			float radius = w.radius;
			if (hurt.lost) { radius *= 0.45f; tyre.grip = 0.4f; tyre.across = tyre.along = 8; }                  // it drags on the brake disc
			else if (hurt.flat) { radius *= 0.86f; tyre.grip *= 0.6f; tyre.across *= 0.4f; tyre.rolling *= 7; }
			radius += tyre.squash + hurt.buckle * std::sin(q.turned);

			// How deep the tyre is in the ground. It is a ring with a round edge, so a leaning wheel stands on its side.
			float load = 0;
			Vec3 tyrePush, touch;
			const float acrossUp = std::clamp(dot(axle, road.normal), -0.98f, 0.98f);
			const float edge = std::min(w.width * 0.5f, radius * 0.5f);
			if (road.hit)
			{
				const Vec3 spoke = normal(road.normal - axle * acrossUp);
				touch = hub - spoke * (radius - edge) - road.normal * edge;
				const float deep = std::min(dot(road.at - touch, road.normal), radius * 0.4f);
				if (deep > 0)
				{
					const Vec3 slides = speed + cross(spin, touch - at) + up * q.travelSpeed - road.speed;
					const float closing = -dot(slides, road.normal);
					load = std::clamp(w.tyreSpring * deep + 0.12f * std::sqrt(w.tyreSpring * a.wheelMass) * closing, 0.f, w.load * 9);
					const Vec3 ahead = normal(cross(road.normal, axle)), aside = cross(ahead, road.normal);
					const float along = dot(slides, ahead), across = dot(slides, aside);
					const float slip = along - q.spin * radius;

					SurfaceGrip g = gripOf(road.surface, road.wet);
					if (road.water > 0.002f)                                                              // it starts to swim
					{
						g.grip *= lerp(1, 0.25f, smooth(19, 30, std::abs(along)) * clamp01(road.water / 0.007f));
					}
					const float rate = std::abs(along) * h;
					q.along = (q.along - slip * h / tyre.settleAlong) / (1 + rate / tyre.settleAlong);
					q.across = (q.across - across * h / tyre.settleAcross) / (1 + rate / tyre.settleAcross);
					const float total = std::sqrt(q.along * q.along + q.across * q.across);
					if (total > 2.5f) { q.along *= 2.5f / total; q.across *= 2.5f / total; }
					// Near standstill the rubber is a spring and needs something that calms it.
					const float calm = std::abs(along) < 3 ? w.slipDamping * 0.5f * (1 + std::cos(Pi * along / 3)) : 0;
					const float lean = std::asin(-acrossUp);
					const TyreForce f = tyreForce(tyre, g, load, w.load, q.along - calm * slip, q.across - calm * across, lean);
					q.force = {f.along, f.across};
					q.slip = f.used;
					q.slide = f.used > 1 ? std::sqrt(slip * slip + across * across) : 0;
					q.surface = road.surface;
					q.at = touch + start.at;
					tyrePush = road.normal * load + ahead * f.along + aside * f.across;
					if (road.water > 0.004f)
					{
						const float wave = 0.3f * WaterDensity * w.width * std::min(road.water, 2 * radius) * along * std::abs(along);
						tyrePush -= ahead * clampTo(wave, 0.5f * m.mass * Gravity);
					}
					holds[n] = tyre.rolling * g.rolling * load * radius * (1 + along * along * 0.0006f);
					q.spin -= f.along * radius * h / w.inertia;
				}
			}
			q.onGround = load > 0;
			q.load = load;
			if (!q.onGround) { q.along = q.across = 0; q.force = {}; q.slip = q.slide = 0; holds[n] = 0.3f; }

			// The spring, the damper, the bar to the other side and the stops.
			const float opposite = w.pair < 0 ? q.travel : s.wheels[static_cast<size_t>(w.pair)].travel;
			float spring = w.load + w.spring * q.travel + w.bar * (q.travel - opposite);
			float damping = q.travelSpeed > 0 ? w.bump : w.rebound;
			const float over = q.travel - a.up, under = q.travel + a.down;
			if (over > 0) { spring += w.spring * 9 * over; damping += w.bump * 1.5f; }
			if (under < 0) { spring += w.spring * 9 * under; damping += w.rebound; }
			if (over > 0.003f && !s.atStop[n] && q.travelSpeed > 0.25f) { s.events.bumpStop = true; }
			s.atStop[n] = over > 0;
			// Part of a side force does not lean the body: the links pass it straight to the outer wheel.
			const float track = 2 * std::abs(w.at.x);
			float link = a.single || !q.onGround ? 0 : s.axleSide[static_cast<size_t>(w.axle)] * a.rollCentre / track * w.side;
			const float linkHeight = a.antiDive * m.centre.y;
			if (q.onGround) { link += s.pull * linkHeight / m.wheelbase * (w.axle == 0 ? 1.f : -1.f) / (a.single ? 1.f : 2.f); }
			const float upwards = dot(tyrePush, up);
			q.travelSpeed = (q.travelSpeed + h * (upwards - spring + link) / a.wheelMass) / (1 + h * damping / a.wheelMass);
			q.travel = std::clamp(q.travel + h * q.travelSpeed, -a.down - 0.06f, a.up + 0.10f);
			push(up * (spring + damping * q.travelSpeed), hub);
			if (q.onGround)
			{
				const Vec3 flat = tyrePush - up * upwards;
				const float sideways = dot(flat, right);
				side[static_cast<size_t>(w.axle)] += sideways;
				pull += dot(flat, nose);
				push(flat - right * sideways, touch + up * linkHeight);
				push(right * sideways, touch + up * (a.single ? 0.f : a.rollCentre));
			}
		}
		s.axleSide = side;
		s.pull = pull;

		// The engine by itself.
		const float rpm = s.rpm();
		float torque = 0;
		if (s.running)
		{
			float opened = throttle;
			opened = std::max(opened, clamp01((e.idle * 1.04f - rpm) / (e.idle * 0.2f)));
			if (rpm > e.limit) { opened = 0; }
			const float drag = dragOf(e, rpm);
			torque = opened * (torqueAt(e, rpm) * s.damage.power + drag) - drag;
			s.engine = std::max(0.f, s.engine + torque * h / e.inertia);
		}
		else { s.engine = std::max(0.f, s.engine - dragOf(e, rpm) * 1.5f * h / e.inertia); }
		worked += torque;

		// The clutch or the converter, and the gears.
		const float ratio = s.changing > 0 ? 0 : ratioNow(m, s);
		if (ratio != 0)
		{
			float shaft = 0, eases = 1 / e.inertia;
			for (int i = 0; i < m.wheelCount; ++i)
			{
				const size_t n = static_cast<size_t>(i);
				const float part = share(m, m.wheels[n]) * ratio;
				shaft += part * s.wheels[n].spin;
				eases += part * part / m.wheels[n].inertia;
			}
			const float strongest = box.clutch * m.peakTorque;
			const float fastest = std::max(s.engine, shaft) / RpmToRad;
			float passes = 0, raised = 1;
			const bool converter = box.kind == Gears::Automatic && (s.gear < 2 || shaft / RpmToRad < e.idle * 1.6f);
			if (c.ownClutch) { passes = strongest * (1 - c.clutch) * (1 - c.clutch); }
			else if (!converter)
			{
				// The driver lets the clutch in as the engine speeds up, and presses it before the engine stalls. A scooter's does this by itself.
				// For a quick start the driver lets the engine speed up more.
				const float from = e.idle * 1.15f, until = lerp(e.idle * 2.55f, std::max(e.idle * 2.55f, e.limit * 0.47f), throttle);
				const float t = clamp01((fastest - from) / (until - from));
				passes = strongest * t * std::sqrt(t) * std::min(1.f, 0.15f + s.sinceChange / 0.25f);
			}
			float impulse = 0;
			if (converter)
			{
				const float stall = std::max(2300 * RpmToRad, e.idle * 2.4f * RpmToRad), size = m.peakTorque / (stall * stall);
				const float turns = s.engine > 1 ? shaft / s.engine : 0;
				if (turns <= 1) { impulse = size * s.engine * s.engine * std::min(1.f, (1 - turns) / 0.15f); raised = lerp(1.9f, 1, clamp01(turns / 0.85f)); }
				else { impulse = -0.6f * size * shaft * shaft * std::min(1.f, (turns - 1) / 0.15f); }
				impulse *= h;
			}
			else { impulse = clampTo((s.engine - shaft) / eases, passes * h); }
			s.engine = std::max(0.f, s.engine - impulse / e.inertia);
			const float arrives = impulse * raised * (impulse > 0 ? box.efficiency : 1);
			for (int i = 0; i < m.wheelCount; ++i)
			{
				const size_t n = static_cast<size_t>(i);
				if (!s.damage.wheels[n].lost) { s.wheels[n].spin += arrives * ratio * share(m, m.wheels[n]) / m.wheels[n].inertia; }
			}
		}
		if (c.ownClutch && s.running && s.rpm() < e.idle * 0.4f) { s.running = false; s.events.stalled = true; }

		// Limited slip, then the brakes: they can hold a wheel but not turn it back.
		for (int i = 0; i < m.wheelCount; ++i)
		{
			const VehicleModel::Wheel& w = m.wheels[static_cast<size_t>(i)];
			const float locks = m.axles[static_cast<size_t>(w.axle)].locks;
			if (locks <= 0 || w.pair <= i) { continue; }
			WheelState& one = s.wheels[static_cast<size_t>(i)];
			WheelState& two = s.wheels[static_cast<size_t>(w.pair)];
			const float apart = one.spin - two.spin;
			const float moved = clampTo(apart * locks * h / w.inertia, std::abs(apart) / 2);
			one.spin -= moved;
			two.spin += moved;
		}
		for (int i = 0; i < m.wheelCount; ++i)
		{
			const size_t n = static_cast<size_t>(i);
			const VehicleModel::Wheel& w = m.wheels[n];
			const Axle& a = m.axles[static_cast<size_t>(w.axle)];
			WheelState& q = s.wheels[n];
			if (s.damage.wheels[n].lost) { q.spin = 0; }
			float pressed = w.brake * c.brake, pulled = c.handbrake ? w.handbrake : 0.f;
			q.release = 0;
			if (m.abs && pressed + pulled > 0 && std::abs(s.speed) > 1.5f)
			{
				// Holds the wheel just short of locking: never more than the road can take. A leaning bike needs a part of that for the bend.
				const SurfaceGrip g = gripOf(contacts[n].surface, contacts[n].wet);
				const float bend = m.twoWheels ? std::min(1.f, 1.5f * std::abs(std::tan(s.lean)) / (a.tyre.grip * g.grip)) : 0.f;
				// And its rear wheel, light under braking, swings out when it has nothing to spare.
				const float left = std::sqrt(std::max(0.01f, 1 - bend * bend)) * (!m.twoWheels ? 1.f : w.axle == 0 ? 0.87f : 0.50f);
				const float slips = -q.along * sign(s.speed) / (bestSlip(a.tyre, g) * left);
				const float road = mostForce(a.tyre, g, q.load, w.load) * w.radius * left * lerp(1.12f, 0.75f, clamp01((slips - 0.7f) / 0.6f));
				if (pressed > road) { q.release = 1 - road / pressed; pressed = road; }
				if (m.twoWheels) { pulled = std::min(pulled, road - pressed); }
			}
			const float held = holds[n] + pressed + pulled;
			q.spin = sign(q.spin) * std::max(0.f, std::abs(q.spin) - held * h / w.inertia);
			q.turned = std::remainder(q.turned + q.spin * h, 2 * Pi);
			turning += axles[n] * (w.inertia * (q.spin - before[n]) / h);
		}

		// Air, water and the rider.
		const float fast = length(speed);
		push(speed * (-0.5f * AirDensity * m.dragArea * fast) + up * (0.5f * AirDensity * m.lift * fast * fast), at);
		if (inWater)
		{
			const float deep = std::min(waterLevel - (at + turn.turn(Vec3{0, m.water.floor - m.centre.y, 0})).y, m.size.y * 0.6f);
			if (deep > 0)
			{
				const float area = m.size.x * m.size.z * 0.75f;
				push({0, 0.35f * WaterDensity * Gravity * area * deep, 0}, at);
				push(speed * (-m.mass * std::min(4.f, deep * (0.8f + 0.5f * fast))), at);
				turning -= spin * (m.inertia.x * std::min(3.f, deep * 3));
			}
		}
		if (rides)
		{
			s.lean = std::atan2(-right.y, up.y);
			turning += nose * ride(m, s, c, dot(spin, nose), grip, h);
		}

		sumForce += force;
		sumTurning += turning;
		speed += (force * (1 / m.mass) + Vec3{0, -Gravity, 0}) * h;
		const Vec3 own = turn.back().turn(spin), twist = turn.back().turn(turning);
		const Vec3 momentum{own.x * m.inertia.x, own.y * m.inertia.y, own.z * m.inertia.z};
		const Vec3 gyro = twist - cross(own, momentum);
		spin += turn.turn({gyro.x / m.inertia.x, gyro.y / m.inertia.y, gyro.z / m.inertia.z}) * h;
		at += speed * h;
		const float angle = length(spin) * h;
		if (angle > 1e-7f) { turn = normal(Quat::about(normal(spin), angle) * turn); }
	}
	s.steeringWheel = s.steer * m.steeringRatio;
	const float whole = 1 / static_cast<float>(steps);
	out.force = sumForce * whole;
	out.turning = sumTurning * whole;
	const float strongest = std::max(1.f, torqueAt(e, s.rpm()));
	s.load = std::clamp(worked * whole / strongest, -1.f, 1.f);
}
}
