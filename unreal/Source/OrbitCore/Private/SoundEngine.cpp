#include "SoundEngine.h"

namespace orbit::sound
{
namespace
{
using vehicle::Kind;

EngineMake carMake()
{
	EngineMake m;
	return m;
}

std::array<EngineMake, static_cast<size_t>(Kind::Count) + 1> makes()
{
	std::array<EngineMake, static_cast<size_t>(Kind::Count) + 1> all;
	all.fill(carMake());
	const auto at = [&](Kind k) -> EngineMake& { return all[static_cast<size_t>(k)]; };

	EngineMake& tuk = at(Kind::Tuktuk);                       // 200 cc four-stroke under the seat, a short pipe and a small silencer
	tuk = {.cylinders = 1, .uneven = 0, .rough = 0.10f, .pipe = 0.75f, .reflects = 0.62f, .pipeCut = 2600, .silencer = 1500, .leak = 0.12f,
		.chamber = 165, .chamberQ = 1.1f, .chamberGain = 1.0f, .tail = 520, .tailQ = 1.8f, .tailGain = 0.8f, .gas = 0.35f, .box = 210, .boxQ = 1.6f,
		.block = {1250, 2450, 4100}, .knock = 0.035f, .ticks = 0.035f, .exhaust = 1, .intake = 0.45f, .iron = 0.55f, .level = 1, .loud = 0.15f};

	EngineMake& old = all[static_cast<size_t>(Kind::Count)];  // the old 150 cc two-stroke: an explosion at every turn, a ringing pipe, and it skips when it idles
	old = tuk;
	old.twoStroke = true; old.rough = 0.16f; old.misses = 0.45f; old.pipe = 0.95f; old.reflects = 0.78f; old.pipeCut = 3600; old.silencer = 2300; old.leak = 0.20f;
	old.chamber = 230; old.chamberQ = 2.2f; old.tail = 780; old.tailQ = 2.4f; old.tailGain = 0.9f; old.gas = 0.45f;
	old.block[0] = 1500; old.block[1] = 3100; old.block[2] = 5200; old.knock = 0.06f; old.ticks = 0; old.loud = 0.16f;

	EngineMake& bike = at(Kind::Pulsar);
	bike = tuk;
	bike.rough = 0.07f; bike.pipe = 1.05f; bike.reflects = 0.55f; bike.silencer = 1700; bike.leak = 0.11f; bike.chamber = 135; bike.tail = 430; bike.tailGain = 0.9f;
	bike.box = 260; bike.block[0] = 1600; bike.block[1] = 3000; bike.block[2] = 5000; bike.knock = 0.03f; bike.ticks = 0.04f; bike.loud = 0.13f;

	EngineMake& scooter = at(Kind::Scooter);
	scooter = bike;
	scooter.pipe = 0.7f; scooter.silencer = 950; scooter.leak = 0.08f; scooter.chamber = 180; scooter.tail = 480; scooter.tailGain = 0.5f; scooter.box = 300;
	scooter.gas = 0.22f; scooter.fan = 0.04f; scooter.loud = 0.09f;

	EngineMake& bus = at(Kind::Bus);                          // six cylinders, 5.8 litres, and a turbocharger one can hear in the stands
	bus = {.cylinders = 6, .uneven = 0.16f, .rough = 0.09f, .pipe = 3.2f, .reflects = 0.42f, .pipeCut = 900, .silencer = 700, .leak = 0.13f,
		.chamber = 78, .chamberQ = 1.0f, .chamberGain = 1.0f, .tail = 215, .tailQ = 1.5f, .tailGain = 0.7f, .gas = 0.30f, .box = 105, .boxQ = 1.2f,
		.block = {780, 1450, 2600}, .knock = 0.5f, .ticks = 0.06f, .turbo = 0.05f, .fan = 0.12f, .exhaust = 1, .intake = 0.5f, .iron = 0.85f, .level = 1, .loud = 0.24f};

	EngineMake& lorry = at(Kind::Lorry);                      // four cylinders, 4 litres
	lorry = bus;
	lorry.cylinders = 4; lorry.uneven = 0.12f; lorry.pipe = 2.4f; lorry.silencer = 850; lorry.chamber = 92; lorry.tail = 260; lorry.box = 130;
	lorry.block[0] = 920; lorry.block[1] = 1750; lorry.block[2] = 3000; lorry.turbo = 0.03f; lorry.loud = 0.20f;

	EngineMake& van = at(Kind::Van);                          // three cylinders under the front seats
	van.cylinders = 3; van.uneven = 0.10f; van.rough = 0.06f; van.pipe = 1.9f; van.silencer = 900; van.chamber = 130; van.tail = 380; van.box = 190; van.knock = 0.10f; van.ticks = 0.09f;
	van.leak = 0.07f; van.loud = 0.11f;

	EngineMake& e80 = at(Kind::CorollaE80);
	e80.uneven = 0.09f; e80.leak = 0.08f; e80.gas = 0.28f; e80.knock = 0.10f; e80.ticks = 0.10f; e80.loud = 0.12f; e80.fan = 0.04f;
	EngineMake& e70 = at(Kind::CorollaE70);                   // the oldest car: the silencer has rusted
	e70 = e80;
	e70.uneven = 0.13f; e70.silencer = 1100; e70.leak = 0.13f; e70.pipe = 2.8f; e70.fan = 0.08f; e70.loud = 0.14f;

	EngineMake& micra = at(Kind::Micra);
	micra.cylinders = 3; micra.uneven = 0.05f; micra.silencer = 600; micra.leak = 0.03f; micra.chamber = 110; micra.turbo = 0.02f; micra.ticks = 0.05f; micra.loud = 0.065f;
	for (const Kind k : {Kind::Tucson, Kind::Sportage, Kind::Chr, Kind::Sedan})
	{
		EngineMake& m = at(k);
		m.uneven = 0.04f; m.rough = 0.03f; m.silencer = 560; m.leak = 0.025f; m.gas = 0.14f; m.ticks = 0.03f; m.knock = 0.05f; m.loud = 0.06f;
	}
	at(Kind::Sportage).chamber = 104; at(Kind::Sedan).chamber = 132; at(Kind::Sedan).loud = 0.07f; at(Kind::Chr).turbo = 0.015f; at(Kind::Chr).chamber = 142;

	// Measured by the test "sound_levels", which says what to write here when a number above changes.
	constexpr float Level[] = {39.9f, 21.01f, 8.498f, 8.325f, 28.21f, 18.82f, 18.71f, 10.75f, 14.13f, 13.22f, 10.13f, 16.15f, 18.88f, 18.81f};
	for (size_t i = 0; i < all.size(); ++i)
	{
		all[i].level = Level[i];
		const vehicle::Engine& e = vehicle::model(i < static_cast<size_t>(Kind::Count) ? static_cast<Kind>(i) : Kind::Tuktuk).engine;
		all[i].idle = e.idle;
		all[i].limit = e.limit;
	}
	return all;
}
}

const EngineMake& makeOf(vehicle::Kind kind, bool twoStroke)
{
	static const auto all = makes();
	return all[twoStroke ? static_cast<size_t>(Kind::Count) : static_cast<size_t>(kind)];
}

void EngineVoice::begin(const EngineMake& m, uint32_t look, float r)
{
	make = m;
	rate = r;
	Rng rng(look);
	noise.state = rng.next() | 1;
	for (int i = 0; i < make.cylinders; ++i) { own[static_cast<size_t>(i)] = now[static_cast<size_t>(i)] = 1 + make.uneven * rng.range(-1.0f, 1.0f); }
	// A cycle is one turn of a two-stroke and two of the others. The exhaust opens 130 degrees after the explosion, the inlet 360.
	count = 0;
	const float degree = 1.0f / (make.twoStroke ? 360 : 720);
	for (int i = 0; i < make.cylinders; ++i)
	{
		const float fire = static_cast<float>(i) / static_cast<float>(make.cylinders);
		const auto add = [&](float after, Does does) { const float w = fire + after; events[static_cast<size_t>(count++)] = {w - std::floor(w), does, i}; };
		add(0, Does::Burn);
		add((make.twoStroke ? 105 : 130) * degree, Does::Exhaust);
		add((make.twoStroke ? 200 : 360) * degree, Does::Intake);
	}
	std::sort(events.begin(), events.begin() + count, [](const Event& a, const Event& b) { return a.when < b.when; });
	next = 0;
	phase = 0;

	const float size = rng.range(0.96f, 1.04f);               // no two pipes are quite the same
	pipe.set(make.pipe * size, 480, make.reflects, make.pipeCut, rate);
	hushK = poleFor(make.silencer, rate);
	gasK = poleFor(700, rate);
	mouthK = poleFor(4200, rate);
	chamber.set(make.chamber * size, make.chamberQ, rate);
	tail.set(make.tail * size, make.tailQ, rate);
	box.set(make.box * size, make.boxQ, rate);
	for (int i = 0; i < 3; ++i) { modes[i].set(make.block[i] * size, 3.2f + 0.8f * static_cast<float>(i), rate); }
	hitFalls = std::exp(-1 / (0.0011f * rate));
	slope = rate / (2 * Pi * 300);                            // what leaves a pipe is heard as the change of the flow
	turnPole = poleForTime(0.030f, rate);
	workPole = poleForTime(0.045f, rate);
}

void EngineVoice::aim(float rpm, float load, bool burns)
{
	turnTo = std::clamp(rpm, 0.0f, make.limit * 1.15f) / 60;
	workTo = std::clamp(load, -1.0f, 1.0f);
	burnTo = burns ? 1.0f : 0.0f;
	const float turns = std::max(turn, 1.0f);
	// The gas leaves the cylinder in about 25 degrees of the crank; the air goes in over 90.
	blow.k = poleForTime(0.030f / turns + 0.00020f, rate);
	suck.k = poleForTime(0.085f / turns + 0.0002f, rate);
	wanderTo = noise.next();
}

void EngineVoice::newCycle()
{
	const float idling = 1 - smooth(0.05f, 0.35f, std::max(work, 0.0f));
	for (int i = 0; i < make.cylinders; ++i)
	{
		const size_t c = static_cast<size_t>(i);
		now[c] = own[c] * (1 + make.rough * (1 + idling) * noise.next());
		if (make.misses > 0 && noise.unit() < make.misses * idling) { now[c] *= 0.22f; }
	}
}

void EngineVoice::happen(const Event& e, float since)
{
	const float strength = now[static_cast<size_t>(e.cylinder)];
	const float effort = std::max(work, 0.0f);
	const auto put = [since](Pulse& p, float much) { p.now += much * since; p.later += much * (1 - since); };
	switch (e.does)
	{
	case Does::Burn:
		hit += make.knock * strength * burning * lerp(0.55f, 1.0f, effort);
		break;
	case Does::Exhaust:
		// More air in the cylinder, more gas out. While it brakes the car there is little of it, but not nothing.
		put(blow, strength * lerp(lerp(0.10f, 0.55f, burning) * (1 + 0.6f * std::min(work, 0.0f)), 1.0f, effort) * lerp(0.35f, 1.0f, burning));
		break;
	case Does::Intake:
		put(suck, -strength * lerp(0.16f, 1.0f, effort));
		tick += make.ticks * (0.7f + 0.3f * noise.next());
		break;
	}
}

EngineVoice::Out EngineVoice::step()
{
	turn += (turnTo - turn) * turnPole;
	work += (workTo - work) * workPole;
	burning += (burnTo - burning) * workPole;
	wander += (wanderTo - wander) * 0.0004f;
	const float steady = turn * (1 + 0.10f * wander * (1 - smooth(1.2f, 3.0f, turn * 60 / make.idle)));
	const float step = steady / (make.twoStroke ? 1.0f : 2.0f) / rate;
	phase += step;
	while (step > 1e-7f && phase >= events[static_cast<size_t>(next)].when)
	{
		happen(events[static_cast<size_t>(next)], std::min(1.0f, (phase - events[static_cast<size_t>(next)].when) / step));
		if (++next == count) { next = 0; phase -= 1; newCycle(); }
	}

	const float puff = run(blow);
	const float hiss = noise.next();
	const float gas = puff * (1 + make.gas * (0.4f + 0.6f * std::max(work, 0.0f)) * gasPole.high(hiss, gasK) * 2.2f);
	const float flow = pipe.run(gas);
	const float quiet = hushTwo.low(hush.low(flow, hushK), hushK);
	const float through = quiet + chamber.run(flow) * make.chamberGain * 0.5f + tail.run(flow) * make.tailGain * 0.35f + flow * make.leak;
	Out out;
	out.exhaust = mouth.low((through - flowWas) * slope, mouthK);
	flowWas = through;

	const float draw = run(suck);
	const float air = box.run(draw * (1 + 0.5f * hiss)) + draw * 0.12f;
	out.intake = (air - drawWas) * slope;
	drawWas = air;

	// The blow of the explosion is a short burst, not a click: iron answers at its own pitches.
	hit *= hitFalls;
	const float blowOn = hit * hiss * 1.6f + hit * 0.4f + tick;
	tick = 0;
	out.iron = modes[0].run(blowOn) * 1.0f + modes[1].run(blowOn) * 0.8f + modes[2].run(blowOn) * 0.55f;
	if (make.turbo > 0 || make.fan > 0)
	{
		const float speed = turn * 60 / make.limit;
		spool += (std::max(work, 0.0f) * speed - spool) * 0.00004f * (48000 / rate);
		whistle += (2200 + 5200 * spool) / rate;
		whistle -= std::floor(whistle);
		out.iron += make.turbo * spool * std::sin(2 * Pi * whistle) + make.fan * speed * speed * 0.35f * gasPole.y * 3;
	}
	out.exhaust *= make.exhaust * make.level;
	out.intake *= make.intake * make.level;
	out.iron *= make.iron * make.level;
	return out;
}
}
