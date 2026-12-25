#pragma once
// A piston engine as sound: explosions, a pipe, a silencer, an air filter and the iron round it.
#include "OrbitCore/VehicleTable.h"
#include "SoundParts.h"

#include <array>

namespace orbit::sound
{
/** How an engine is built, as far as one can hear it. */
struct EngineMake
{
	int cylinders = 4;
	bool twoStroke = false;
	float uneven = 0.08f;                                     // how different the cylinders are, as a share
	float rough = 0.05f;                                      // how different one explosion is from the next
	float misses = 0;                                         // share of weak explosions when it idles: two-strokes skip

	float pipe = 2.5f, reflects = 0.5f, pipeCut = 1500;       // metres to the silencer, how much comes back, and up to what pitch
	float silencer = 800;                                     // lets through what is lower, hertz
	float leak = 0.05f;                                       // and this share of everything
	float chamber = 120, chamberQ = 1.2f, chamberGain = 0.8f;
	float tail = 340, tailQ = 2, tailGain = 0.4f;
	float gas = 0.2f;                                         // hiss of the gas

	float box = 160, boxQ = 1.5f;                             // the air filter box
	float block[3] = {900, 1900, 3400};                       // the iron rings at these
	float knock = 0.1f;                                       // how hard it is hit: a diesel burns with a blow
	float ticks = 0.04f;                                      // valves
	float turbo = 0, fan = 0;

	float exhaust = 1, intake = 0.5f, iron = 0.5f;            // the mix, before `level`
	float level = 1;                                          // brings all of it to the loudness below
	float loud = 0.1f;                                        // loudness (root mean square) at full load and 70 % of the highest speed, close by
	float idle = 800, limit = 6000;
};

const EngineMake& makeOf(vehicle::Kind kind, bool twoStroke);

class EngineVoice
{
public:
	void begin(const EngineMake& make, uint32_t look, float rate);
	/** Once for each block of samples. `throttle` like `load`, without the engine braking. */
	void aim(float rpm, float load, bool burns);
	/** One sample, split by where it comes from. */
	struct Out { float exhaust, intake, iron; };
	Out step();

private:
	enum class Does : uint8_t { Burn, Exhaust, Intake };
	struct Event { float when; Does does; int cylinder; };
	void happen(const Event& e, float since);
	void newCycle();

	EngineMake make;
	float rate = 48000;
	std::array<Event, 18> events{};
	int count = 0, next = 0;
	float phase = 0;
	float turn = 0, work = 0, burning = 0;                    // smoothed: turns per second, load, 1 while it burns
	float turnTo = 0, workTo = 0, burnTo = 0;
	float turnPole = 0, workPole = 0;

	std::array<float, 6> own{}, now{};                        // strength of each cylinder: always, and in this cycle
	Noise noise;
	float wander = 0, wanderTo = 0;                           // no engine turns quite evenly

	struct Pulse { float now = 0, later = 0, y1 = 0, y2 = 0, k = 0.1f; } blow, suck;
	static float run(Pulse& p) { const float x = p.now; p.now = p.later; p.later = 0; p.y1 += (x - p.y1) * p.k; p.y2 += (p.y1 - p.y2) * p.k; return p.y2; }
	Pipe pipe;
	Pole hush, hushTwo, gasPole, mouth;
	Band chamber, tail, box, modes[3];
	float hushK = 0, gasK = 0, mouthK = 0.5f, flowWas = 0, drawWas = 0, slope = 1;
	float hit = 0, hitFalls = 0.9f, tick = 0;
	float spool = 0, whistle = 0;
};
}
