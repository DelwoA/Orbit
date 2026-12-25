#include "OrbitCore/Moves.h"

namespace orbit
{
namespace
{
constexpr float SprintSeconds = 25, RestSeconds = 20;
constexpr float After = 0.24f;                   // seconds from landing a blow to the next one
constexpr float KeepFor = 0.5f;                  // a blow asked for too early is thrown when there is time, but not much later
constexpr float DodgeSeconds = 0.42f;
constexpr float HealAfter = 6, HealRate = 6;

constexpr BlowFacts Facts[] = {
	{"jab", 8, 1.2f, 1.15f, true, false},
	{"cross", 13, 1.9f, 1.05f, true, false},
	{"hook", 15, 1.7f, 1.05f, true, false},
	{"uppercut", 17, 1.5f, 1.0f, true, false},
	{"push_kick", 14, 4.2f, 1.1f, false, true},
	{"roundhouse", 24, 3.0f, 1.0f, true, true},
};
static_assert(std::size(Facts) == static_cast<size_t>(Blow::Count));
}

void Breath::step(float dt, float speed, bool swims)
{
	const float work = swims ? smooth(1.0f, 1.9f, speed) * 0.6f : smooth(moves::Jog + 0.6f, moves::Sprint - 0.6f, speed);
	// A jog holds the breath where it is; a walk brings it back slowly, standing brings it back at the full rate.
	const float rest = swims ? 0.35f * (1 - work) : 1 - smooth(0.5f, moves::Jog + 0.3f, speed) * 0.95f;
	left = clamp01(left + (work > 0.01f ? -work / SprintSeconds : rest / RestSeconds) * dt);
}

float Breath::fastest() const { return lerp(moves::Sprint * 0.70f, moves::Sprint, smooth(0.0f, 0.3f, left)); }

float pace(const Ask& ask, const Breath& breath)
{
	if (ask.push < 0.05f) { return 0; }
	float v = lerp(moves::Walk, moves::Jog, clamp01((ask.push - 0.5f) * 2));
	if (ask.run) { v = breath.fastest(); }
	if (ask.stroll) { v = moves::Stroll; }
	if (ask.guard) { v = std::min(v, moves::Walk); }
	if (ask.water > moves::SwimDepth) { return ask.run ? 1.9f : 1.3f; }
	if (ask.water > moves::WadeDepth) { v = std::min(v, lerp(moves::Jog, 0.9f, clamp01((ask.water - moves::WadeDepth) / (moves::SwimDepth - moves::WadeDepth)))); }
	// Slower up a steep slope and, for safety, down a very steep one.
	const float slope = std::max(ask.uphill, -0.5f * ask.uphill - 0.15f);
	v *= 1 - 0.45f * clamp01(slope);
	if (ask.health < 25) { v = std::min(v, 4.2f); }                            // limps
	return v;
}

float footing(vehicle::Surface surface, float wet)
{
	using vehicle::Surface;
	wet = clamp01(wet);
	switch (surface)
	{
	case Surface::Mud: return lerp(0.6f, 0.3f, wet);
	case Surface::Grass: return lerp(0.95f, 0.6f, wet);
	case Surface::Laterite: return lerp(0.95f, 0.55f, wet);
	case Surface::Gravel: return lerp(0.85f, 0.8f, wet);
	case Surface::Metal: return lerp(0.9f, 0.5f, wet);
	default: return lerp(1.0f, 0.85f, wet);
	}
}

Landing landing(float down, float along)
{
	if (down < 2.2f) { return Landing::Step; }
	if (down < 6.0f) { return Landing::Soft; }                                 // up to 1.8 m
	if (down < 11.5f) { return along > 3.0f ? Landing::Roll : Landing::Hard; }   // up to 6.7 m
	return Landing::Fall;
}

float fallHarm(float down) { return down < 8 ? 0 : (down - 8) * 8.5f; }        // 4 m costs a little, 20 m everything

float knockHarm(float speed) { return speed < 1.5f ? 0 : (speed - 1.5f) * 4.4f; }                    // 24 m/s, 87 km/h, takes everything

float crashHarm(float change, float health) { return change < 7 ? 0 : std::min((change - 7) * 3.5f, std::max(health - 1, 0.0f)); }

const BlowFacts& facts(Blow blow) { return Facts[static_cast<size_t>(blow)]; }

bool Fight::strike(Blow blow, float after, bool keep)
{
	if (out()) { return false; }
	if (stunned > 0 || dodging > 0 || (now && !(landed && time > lands + 0.05f)))
	{
		if (keep) { later = blow; laterFor = KeepFor; }
		return false;
	}
	row = facts(blow).leg ? 0 : row + 1;
	now = blow;
	later.reset();
	guard = false;
	landed = false;
	time = 0;
	lands = after;
	sinceBlow = 0;
	alert = 3.5f;
	return true;
}

Blow Fight::next(bool kick) const
{
	if (kick) { return row >= 2 ? Blow::Roundhouse : Blow::PushKick; }
	constexpr Blow Row[] = {Blow::Jab, Blow::Cross, Blow::Hook, Blow::Uppercut};
	return Row[row % 4];
}

std::optional<Blow> Fight::kept()
{
	if (!later || stunned > 0 || dodging > 0 || (now && !(landed && time > lands + 0.05f))) { return {}; }
	const auto out = later;
	later.reset();
	return out;
}

bool Fight::dodge()
{
	if (out() || stunned > 0 || dodging > 0 || (now && !landed)) { return false; }
	now.reset();
	dodging = DodgeSeconds;
	alert = 3.5f;
	return true;
}

bool Fight::step(float dt)
{
	stunned = std::max(stunned - dt, 0.0f);
	dodging = std::max(dodging - dt, 0.0f);
	alert = std::max(alert - dt, 0.0f);
	quiet += dt;
	if ((laterFor -= dt) < 0) { later.reset(); }
	if ((sinceBlow += dt) > 1.6f) { row = 0; }
	if (quiet > HealAfter && health > 0) { health = std::min(health + HealRate * dt, 100.0f); }
	if (!now) { return false; }
	time += dt;
	if (!landed && time >= lands) { landed = true; return true; }
	if (landed && time > lands + After) { now.reset(); }
	return false;
}

Struck Fight::take(Blow blow, bool fromFront, float share)
{
	if (out() || isDodging()) { return Struck::Missed; }
	const BlowFacts& f = facts(blow);
	alert = 5;
	quiet = 0;
	if (guard && fromFront)
	{
		health = std::max(health - f.harm * share * 0.15f, 1.0f);              // nobody goes down behind their guard
		stunned = 0.12f;
		return Struck::Blocked;
	}
	now.reset();
	later.reset();
	row = 0;
	health = std::max(health - f.harm * share, 0.0f);
	stunned = 0.32f + f.harm * share * 0.012f;
	return out() ? Struck::Down : Struck::Hit;
}

void Fight::harm(float amount)
{
	if (amount <= 0) { return; }
	health = std::max(health - amount, 0.0f);
	quiet = 0;
}

void Fight::stop()
{
	now.reset();
	later.reset();
	guard = false;
	stunned = dodging = 0;
}
}
