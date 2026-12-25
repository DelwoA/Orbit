#include "OrbitCore/SoundVehicle.h"

#include "SoundEngine.h"

namespace orbit::sound
{
using vehicle::Kind;
using vehicle::Surface;

namespace
{
constexpr int Block = 32;                                     // samples between two looks at what is wanted
constexpr float SoundSpeed = 343;

bool isBig(Kind k) { return k == Kind::Bus || k == Kind::Lorry; }
bool isOpen(Kind k) { return k == Kind::Tuktuk || k == Kind::Pulsar || k == Kind::Scooter; }

/** How a kind of ground sounds under rubber. */
struct Rolling { float level, pitch, width, grains, squeals; };
Rolling rollingOn(Surface s)
{
	switch (s)
	{
	case Surface::Asphalt: return {1.0f, 850, 0.8f, 0.02f, 1};
	case Surface::Concrete: return {1.1f, 1050, 0.9f, 0.02f, 1};
	case Surface::Laterite: return {0.8f, 480, 0.6f, 0.35f, 0};
	case Surface::Gravel: return {1.0f, 620, 0.6f, 1.0f, 0};
	case Surface::Grass: return {0.55f, 330, 0.6f, 0.10f, 0};
	case Surface::Mud: return {0.6f, 260, 0.7f, 0.05f, 0};
	case Surface::Metal: return {1.3f, 420, 2.0f, 0.03f, 0.7f};
	}
	return {1, 850, 0.8f, 0, 1};
}

/** Notes of the bread three-wheeler: the beginning of Beethoven's Für Elise (1810, free of rights), arranged here for the two voices of a cheap chime. */
struct Note { int8_t high, low; uint8_t length; };            // semitones from A4, 100 is silence; length in sixteenths
constexpr int8_t Rest = 100;
constexpr Note Song[] = {
	{7, Rest, 1}, {6, Rest, 1}, {7, Rest, 1}, {6, Rest, 1}, {7, Rest, 1}, {2, Rest, 1}, {5, Rest, 1}, {3, Rest, 1},
	{0, -24, 2}, {Rest, -12, 1}, {-9, -9, 1}, {-5, -5, 1}, {0, -12, 1}, {2, -29, 2}, {Rest, -17, 1}, {-5, -13, 1}, {-1, -8, 1}, {2, -17, 1}, {3, -24, 2}, {Rest, -12, 1}, {-5, -9, 1},
	{7, Rest, 1}, {6, Rest, 1}, {7, Rest, 1}, {6, Rest, 1}, {7, Rest, 1}, {2, Rest, 1}, {5, Rest, 1}, {3, Rest, 1},
	{0, -24, 2}, {Rest, -12, 1}, {-9, -9, 1}, {-5, -5, 1}, {0, -12, 1}, {2, -29, 2}, {Rest, -17, 1}, {-5, -13, 1}, {3, -8, 1}, {2, -17, 1}, {0, -24, 3}, {Rest, -12, 1},
	{2, -9, 1}, {3, -9, 1}, {5, -9, 1}, {7, -21, 3}, {-2, -14, 1}, {8, -9, 1}, {7, -14, 1}, {5, -26, 3}, {-4, -14, 1}, {7, -10, 1}, {5, -14, 1}, {3, -24, 3}, {-5, -12, 1}, {5, -9, 1}, {3, -12, 1},
	{2, -29, 4}, {Rest, Rest, 6}};
constexpr float Sixteenth = 0.155f;                           // seconds

float pitchOf(int semitones) { return 440 * std::exp2(static_cast<float>(semitones) / 12); }
}

bool isTwoStroke(Kind kind, uint32_t look) { return kind == Kind::Tuktuk && Rng(look ^ 0x7A3Bu).chance(1.0f / 6); }

struct Voice::Made
{
	Kind kind;
	float rate;
	VoiceInput in;
	EngineVoice engine;
	Noise noise;
	Rng rng;
	int left = 0;                                             // samples until the next look

	// Gains, smoothed for each sample.
	float slow = 0, quick = 0;
	Glide exhaust, intake, iron, all;

	// Tyres.
	Band roll, rollLow, grain, skidOne, skidTwo, spray;
	Glide rolls, grains, sprays, skids, rubs, tread;
	float treadPhase = 0, grainNow = 0, grainChance = 0, treadStep = 0;
	float squealPhase = 0, squealStep = 0, squealWander = 0;
	Pole skidPole;

	// Air past the ears, and through the brakes.
	Pole windOne, windTwo, windSlow;
	float windK = 0.01f;
	Glide wind;
	float valve = 0, valveFalls = 0.9999f, untilPurge = 20;
	bool braked = false;
	Pole valvePole;
	Glide brakeSqueal;
	float brakePhase = 0, brakePitch = 0;
	bool squeals = false;

	// The starter.
	Glide starter;
	float starterPhase = 0, starterTurn = 0;
	Band starterBox;

	// Gears.
	Glide whine;
	float whinePhase = 0, whineStep = 0;

	// Horn and loudspeaker.
	Glide horn, speaker;
	float hornPhase[3] = {}, hornStep[3] = {};
	int horns = 1;
	float hornEdge = 2;
	Band hornBell, speakerBox;
	Pole speakerPole;
	int note = 0;
	float noteTime = 0, highPhase = 0, lowPhase = 0, highStep = 0, lowStep = 0, ring = 0, ringLow = 0, highFalls = 0, lowFalls = 0;

	// The cabin and the way to the ear.
	Pole wall, wallTwo;
	Glide wallCut, boom;
	Band boomBox;
	Air air;
	float wantedDelay = 0, drift = 0, pull = 0, fadeStep = 0;
	bool placed = false;

	Made(Kind k, uint32_t look, float samplesPerSecond) : kind(k), rate(samplesPerSecond), rng(look * 0x9E37ull + 77)
	{
		engine.begin(makeOf(k, isTwoStroke(k, look)), look, rate);
		noise.state = rng.next() | 1;
		slow = poleForTime(0.06f, rate);
		quick = poleForTime(0.012f, rate);
		air.set(rate);
		pull = 6 / rate;
		fadeStep = 1 / (0.012f * rate);
		squeals = rng.chance(isBig(k) ? 0.45f : 0.12f);
		brakePitch = isBig(k) ? rng.range(1500.0f, 2300.0f) : rng.range(2400.0f, 3400.0f);
		valveFalls = std::exp(-1 / (0.16f * rate));
		untilPurge = rng.range(8.0f, 45.0f);
		starterBox.set(isBig(k) ? 420 : 780, 1.6f, rate);
		boomBox.set(isBig(k) ? 62.0f : 88.0f, 1.4f, rate);
		skidOne.set(isBig(k) ? 520.0f : 880.0f, 6, rate);
		skidTwo.set(isBig(k) ? 1450.0f : 2350.0f, 5, rate);
		grain.set(3100, 1.0f, rate);
		spray.set(4600, 0.6f, rate);

		// One disc for a three-wheeler or a motorbike, two for a car, three trumpets for a bus.
		const float tune = rng.range(0.96f, 1.05f);
		const auto trumpet = [&](std::initializer_list<float> pitches) { horns = 0; for (const float p : pitches) { hornStep[horns++] = p * tune / rate; } };
		if (k == Kind::Bus) { trumpet({311, 370, 466}); hornEdge = 3.2f; hornBell.set(1500, 0.9f, rate); }
		else if (k == Kind::Lorry) { trumpet({277, 349}); hornEdge = 3.0f; hornBell.set(1400, 0.9f, rate); }
		else if (isOpen(k)) { trumpet({k == Kind::Tuktuk ? 415.0f : 460.0f}); hornEdge = 5.0f; hornBell.set(2900, 1.3f, rate); }
		else { trumpet({415, 523}); hornEdge = 3.6f; hornBell.set(2500, 1.1f, rate); }
		speakerBox.set(1500, 0.7f, rate);
		speakerPole.y = 0;
		startNote();
	}

	void startNote()
	{
		const Note& n = Song[note];
		noteTime = static_cast<float>(n.length) * Sixteenth;
		if (n.high != Rest) { highStep = pitchOf(n.high) / rate; ring = 1; highFalls = std::exp(-1 / (0.42f * rate)); }
		if (n.low != Rest) { lowStep = pitchOf(n.low) / rate; ringLow = 0.6f; lowFalls = std::exp(-1 / (0.30f * rate)); }
	}

	void look()
	{
		const float dt = Block / rate;
		const float v = std::abs(in.speed), kmh = v * 3.6f;
		const float inside = isOpen(kind) ? 0.0f : clamp01(in.inside);
		engine.aim(in.rpm, in.load, in.running);

		// The exhaust is at the back; the intake and the engine are in front, except in what has its engine behind or below.
		const float back = in.behind * (kind == Kind::Tuktuk || kind == Kind::Scooter ? -0.15f : 1.0f);
		exhaust.to = 1 + 0.35f * back;
		intake.to = 1 - 0.40f * back;
		iron.to = (1 - 0.45f * back) * (1 + 0.5f * inside);

		// Tyres. Their power grows with nearly the fourth power of the speed: twice as fast is 10 dB louder.
		const Rolling ground = rollingOn(in.surface);
		const float heavy = isBig(kind) ? 1.9f : isOpen(kind) ? 0.45f : 1.0f;
		const float rolling = 0.055f * std::pow(std::min(kmh, 140.0f) / 60, 1.6f) * heavy * clamp01(in.grounded);
		rolls.to = rolling * ground.level * lerp(1.0f, 0.8f, in.wet);
		roll.set(ground.pitch * lerp(0.85f, 1.2f, clamp01(kmh / 90)), ground.width, rate);
		rollLow.set(isBig(kind) ? 95.0f : 135.0f, 0.8f, rate);
		sprays.to = 0.10f * in.wet * heavy * std::pow(std::min(kmh, 120.0f) / 60, 1.8f) * clamp01(in.grounded) * (ground.squeals > 0 ? 1.0f : 0.4f);
		grains.to = ground.grains * 0.16f * heavy * clamp01(kmh / 25 + in.slide * 0.2f) * clamp01(in.grounded);
		grainChance = (v + in.slide * 2) * 28 / rate;
		tread.to = isBig(kind) ? rolling * 0.10f * ground.squeals : 0.0f;
		treadStep = v / 0.075f / rate;                        // the blocks of a lorry tyre are 75 mm apart

		// Rubber that slides sings on a hard dry road and only rubs elsewhere.
		const float sliding = smooth(0.6f, 5.0f, in.slide) * clamp01(in.grounded);
		skids.to = sliding * ground.squeals * lerp(0.16f, 0.02f, in.wet);
		rubs.to = sliding * lerp(0.10f, 0.05f, in.wet) * (1.3f - ground.squeals * 0.6f);
		squealWander = lerp(squealWander, noise.next(), 0.02f);
		const float pitch = (isBig(kind) ? 430.0f : 760.0f) * (1 + 0.10f * smooth(2, 12, in.slide)) * (1 + 0.5f * squealWander);
		squealStep = pitch / rate;

		const float air_ = in.airspeed * 3.6f;
		wind.to = 0.075f * std::pow(std::min(air_, 160.0f) / 80, 2.0f) * (isOpen(kind) ? 1.6f : 1 - 0.55f * inside);
		windK = poleFor(180 + 9 * air_, rate);

		// Air brakes: they breathe out when the pedal comes up, and the dryer of the compressor blows off now and then.
		if (isBig(kind))
		{
			const bool brakes = in.braking > 0.12f;
			if (braked && !brakes) { valve = std::max(valve, 0.9f); }
			braked = brakes;
			if (in.running && (untilPurge -= dt) < 0) { valve = 1.3f; untilPurge = rng.range(22.0f, 60.0f); }
		}
		brakeSqueal.to = squeals && in.braking > 0.15f && v > 0.25f && v < 4.5f ? 0.035f * smooth(0.2f, 1.2f, v) : 0.0f;

		starter.to = in.cranking && !in.running ? 0.13f : 0.0f;

		// Straight teeth sing: reverse in every gearbox, and all gears of a bus or a three-wheeler a little.
		whine.to = (in.reverse && v > 0.1f ? 0.030f : isBig(kind) ? 0.016f : kind == Kind::Tuktuk ? 0.010f : kind == Kind::Scooter ? 0.006f : 0.002f) * smooth(0.5f, 6.0f, v) * (0.35f + 0.65f * std::abs(in.load));
		whineStep = (in.reverse ? v * 210 : v * (isBig(kind) ? 62.0f : 95.0f)) / rate;

		horn.to = in.horn ? (isBig(kind) ? 0.42f : isOpen(kind) ? 0.24f : 0.30f) : 0.0f;
		speaker.to = in.tune ? 0.34f : 0.0f;

		wallCut.to = poleFor(lerp(16000.0f, isBig(kind) ? 1500.0f : 900.0f, inside), rate);
		boom.to = inside * 0.9f;
		all.to = 1 - 0.35f * inside;

		wantedDelay = std::max(in.distance, 0.0f) / SoundSpeed * rate;
		drift = std::clamp(in.leaving, -90.0f, 90.0f) / SoundSpeed;
		if (!placed) { placed = true; air.delay = static_cast<double>(std::min(wantedDelay, air.most)); all.now = 0; }
	}

	float sample()
	{
		if (left-- <= 0) { look(); left = Block - 1; }
		const float n = noise.next();

		const EngineVoice::Out e = engine.step();
		float x = e.exhaust * exhaust.step(slow) + e.intake * intake.step(slow) + e.iron * iron.step(slow);

		const float rolled = roll.run(n);
		x += rolls.step(slow) * (rolled * 1.6f + rollLow.run(n) * 1.8f) + sprays.step(slow) * spray.run(n) * 1.5f;
		if (tread.step(slow) > 1e-5f) { treadPhase += treadStep; treadPhase -= std::floor(treadPhase); x += tread.now * std::sin(2 * Pi * treadPhase) * (1 + rolled); }
		grainNow *= 0.96f;
		if (grains.step(slow) > 1e-5f)
		{
			if (noise.unit() < grainChance) { const float size = noise.unit(); grainNow += size * size * 3; }
			x += grains.now * grain.run(grainNow * n) * 2.2f;
		}

		const float skid = skids.step(quick * 0.4f), rub = rubs.step(quick * 0.4f);
		if (skid + rub > 1e-5f)
		{
			// Sticks and slips: a saw, never quite steady, through the ring of the tyre wall.
			squealPhase += squealStep * (1 + 0.05f * skidPole.low(n, 0.02f) * 8);
			squealPhase -= std::floor(squealPhase);
			const float saw = 2 * squealPhase - 1;
			x += skid * (skidOne.run(saw) + 0.5f * skidTwo.run(saw + 0.3f * n)) * 1.5f + rub * rolled * 1.6f;
		}

		if (wind.step(slow) > 1e-5f) { const float gust = 1 + 4 * windSlow.low(n, 0.0006f * 48000 / rate); x += wind.now * gust * windTwo.low(windOne.low(n, windK), windK) * 4; }
		if (valve > 1e-4f) { valve *= valveFalls; x += valve * 0.20f * valvePole.high(n, 0.25f) * std::min(1.0f, valve * 3); }
		if (brakeSqueal.step(slow) > 1e-5f) { brakePhase += brakePitch * (1 + 0.004f * squealWander) / rate; brakePhase -= std::floor(brakePhase); x += brakeSqueal.now * (std::sin(2 * Pi * brakePhase) + 0.3f * std::sin(4 * Pi * brakePhase)); }
		if (starter.step(quick) > 1e-5f)
		{
			// The motor whines and labours at each compression.
			starterTurn += (isBig(kind) ? 7.5f : 9.5f) / rate; starterTurn -= std::floor(starterTurn);
			const float labour = 0.75f + 0.25f * std::cos(2 * Pi * starterTurn);
			starterPhase += (isBig(kind) ? 170.0f : 290.0f) * labour / rate; starterPhase -= std::floor(starterPhase);
			x += starter.now * labour * starterBox.run((2 * starterPhase - 1) + 0.6f * n) * 1.8f;
		}
		if (whine.step(slow) > 1e-5f) { whinePhase += whineStep; whinePhase -= std::floor(whinePhase); x += whine.now * (std::sin(2 * Pi * whinePhase) + 0.4f * std::sin(4 * Pi * whinePhase)); }

		// Inside, everything comes through the walls and the floor. Horn and loudspeaker as well.
		if (horn.step(quick) > 1e-5f)
		{
			float h = 0;
			for (int i = 0; i < horns; ++i)
			{
				hornPhase[i] += hornStep[i] * (0.93f + 0.07f * std::min(1.0f, horn.now / std::max(horn.to, 0.05f)));
				hornPhase[i] -= std::floor(hornPhase[i]);
				const float s = std::sin(2 * Pi * hornPhase[i]) + 0.25f;
				h += std::tanh(hornEdge * s) - 0.2f;
			}
			h /= static_cast<float>(horns);
			x += horn.now * (0.45f * h + 1.1f * hornBell.run(h));
		}
		if (speaker.step(slow) > 1e-5f)
		{
			if ((noteTime -= 1 / rate) <= 0) { note = (note + 1) % static_cast<int>(std::size(Song)); startNote(); }
			ring *= highFalls; ringLow *= lowFalls;
			highPhase += highStep; highPhase -= std::floor(highPhase);
			lowPhase += lowStep; lowPhase -= std::floor(lowPhase);
			// A square with round corners, as the chip gives it, through a small horn that is turned up too far.
			const float chip = ring * std::tanh(4 * std::sin(2 * Pi * highPhase)) + ringLow * std::tanh(4 * std::sin(2 * Pi * lowPhase));
			x += speaker.now * std::tanh(2.2f * speakerBox.run(chip));
		}

		const float k = wallCut.step(slow);
		const float low = boomBox.run(x);
		x = wallTwo.low(wall.low(x, k), k) + boom.step(slow) * low;
		return soften(air.run(x * all.step(slow), wantedDelay, drift, pull, fadeStep));
	}
};

Voice::Voice(Kind kind, uint32_t look, float samplesPerSecond) : made(std::make_unique<Made>(kind, look, samplesPerSecond)) {}
Voice::~Voice() = default;
Voice::Voice(Voice&&) noexcept = default;
Voice& Voice::operator=(Voice&&) noexcept = default;

void Voice::set(const VoiceInput& input) { made->in = input; }
void Voice::render(std::span<float> out) { for (float& x : out) { x = made->sample(); } }

void EngineGuess::step(const vehicle::VehicleModel& m, float speed, float acceleration, bool turning, float dt)
{
	const vehicle::Engine& e = m.engine;
	if (!turning) { rpm = ease(rpm, 0, 5, dt); load = 0; gear = 1; changing = 0; return; }
	const float v = std::abs(speed), radius = m.wheels[static_cast<size_t>(std::max(m.wheelCount - 1, 0))].radius;
	const float turns = v / radius / vehicle::RpmToRad;       // of the driven wheels, each minute
	const auto rpmIn = [&](int g) { return turns * m.gearbox.ratio[static_cast<size_t>(g - 1)] * m.gearbox.final; };

	// What the wheels need: to speed up, against the air and to roll.
	const float force = m.mass * (acceleration * (speed < 0 ? -1 : 1) + 0.16f) + 0.6f * m.dragArea * v * v;
	const float hurry = clamp01(acceleration / 1.6f);
	float ratio = 1, wanted = e.idle;
	if (m.gearbox.kind == vehicle::Gears::Cvt)
	{
		// The belt keeps the engine where the pull is wanted, not where the speed would put it.
		const float cruise = lerp(e.idle * 1.3f, e.limit * 0.55f, clamp01(v / 25));
		wanted = v < 0.3f ? e.idle : std::clamp(lerp(cruise, e.limit * 0.72f, hurry), rpmIn(2), std::max(rpmIn(1), e.idle * 1.4f));
		ratio = wanted / std::max(turns, 1.0f);
		gear = 1;
	}
	else
	{
		const float up = lerp(0.46f, 0.72f, hurry) * e.limit, down = lerp(0.24f, 0.36f, hurry) * e.limit;
		changing = std::max(0.0f, changing - dt);
		if (changing <= 0)
		{
			if (speed < -0.2f) { gear = 1; }
			else if (gear < m.gearbox.count && rpmIn(gear) > up) { ++gear; changing = m.gearbox.changeTime; }
			else if (gear > 1 && rpmIn(gear) < down) { --gear; changing = m.gearbox.changeTime * 0.6f; }
		}
		ratio = m.gearbox.ratio[static_cast<size_t>(gear - 1)] * m.gearbox.final;
		wanted = rpmIn(gear);
		// The clutch slips until the wheels catch up.
		const float least = v < 0.3f && acceleration < 0.2f ? e.idle : lerp(e.idle, e.limit * 0.38f, hurry);
		wanted = std::max(wanted, gear == 1 ? least : e.idle);
	}
	const float torque = force * radius / std::max(ratio * m.gearbox.efficiency, 0.01f);
	float pull = std::clamp(torque / std::max(vehicle::torqueAt(e, std::max(wanted, e.idle)), 1.0f), -0.5f, 1.0f);
	if (v < 0.3f && acceleration < 0.2f) { pull = 0.05f; }
	if (changing > 0) { pull = -0.1f; }
	rpm = ease(rpm, std::min(wanted, e.limit), changing > 0 ? 7.0f : 10.0f, dt);
	load = ease(load, pull, 9, dt);
}

float crashOf(Vec3 before, Vec3 after, float dt)
{
	// The best brakes take 10 m/s2, and a hard bump in the road a little more. A slow frame must not hide a crash, so the time counts at most 0.05 s.
	const float change = length(after - before) - 22 * std::clamp(dt, 0.004f, 0.05f);
	return clamp01((change - 0.7f) / 11);
}
}
