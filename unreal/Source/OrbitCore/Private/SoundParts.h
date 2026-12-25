#pragma once
// Small filters and oscillators for the sound models.
#include "OrbitCore/Math.h"

#include <cmath>
#include <cstdint>
#include <vector>

namespace orbit::sound
{
/** White noise, -1 to 1. */
struct Noise
{
	uint32_t state = 0x9E3779B9u;
	float next()
	{
		state ^= state << 13; state ^= state >> 17; state ^= state << 5;
		return static_cast<float>(static_cast<int32_t>(state)) * (1.0f / 2147483648.0f);
	}
	float unit() { return next() * 0.5f + 0.5f; }
};

/** The share of the way a one pole filter goes in each sample. */
inline float poleFor(float hertz, float rate) { return 1 - std::exp(-2 * Pi * std::min(hertz, rate * 0.45f) / rate); }
inline float poleForTime(float seconds, float rate) { return 1 - std::exp(-1 / (std::max(seconds, 1e-5f) * rate)); }

struct Pole
{
	float y = 0;
	float low(float x, float k) { y += (x - y) * k; return y; }
	float high(float x, float k) { return x - low(x, k); }
};

/** A resonance: passes a band round `hertz`; the peak is 1 whatever the width. */
struct Band
{
	float b = 0, a1 = 0, a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
	void set(float hertz, float q, float rate)
	{
		const float w = 2 * Pi * std::min(hertz, rate * 0.45f) / rate, alpha = std::sin(w) / (2 * q), a0 = 1 + alpha;
		b = alpha / a0; a1 = -2 * std::cos(w) / a0; a2 = (1 - alpha) / a0;
	}
	float run(float x)
	{
		const float y = b * (x - x2) - a1 * y1 - a2 * y2;
		x2 = x1; x1 = x; y2 = y1; y1 = y;
		return y;
	}
};

/** Goes to a new value without a step. */
struct Glide
{
	float now = 0, to = 0;
	float step(float k) { now += (to - now) * k; return now; }
};

/** Limits softly: straight up to about 0.6, never more than 1. */
inline float soften(float x)
{
	const float a = std::abs(x);
	if (a <= 0.6f) { return x; }
	const float over = (a - 0.6f) / 0.4f;
	return std::copysign(0.6f + 0.4f * over / (1 + over), x);
}

/** A pipe, shut at the engine and open at the other end: what comes back is turned over and duller. */
struct Pipe
{
	std::vector<float> line;
	size_t at = 0;
	float rest = 0, back = 0.5f, dull = 0.5f;
	Pole end;

	/** `metres` long, with gas in which sound goes `speed` metres per second. */
	void set(float metres, float speed, float reflects, float cut, float rate)
	{
		const float samples = std::max(2.0f, 2 * metres / speed * rate);
		line.assign(static_cast<size_t>(samples) + 1, 0.0f);
		rest = samples - std::floor(samples);
		back = reflects;
		dull = poleFor(cut, rate);
		at = 0;
	}
	float run(float x)
	{
		const size_t next = at + 1 == line.size() ? 0 : at + 1;
		const float far = line[at] * rest + line[next] * (1 - rest);
		const float y = x - back * end.low(far, dull);
		line[at] = y;
		at = next;
		return y;
	}
};

/** The way through the air: sound arrives later from further away, and the pitch follows by itself. */
struct Air
{
	std::vector<float> line;
	uint32_t at = 0, mask = 0;
	double delay = 0;                                         // samples
	float fade = 1, most = 0;

	void set(float rate)
	{
		uint32_t size = 1;
		while (static_cast<float>(size) < rate * 0.65f) { size *= 2; }
		line.assign(size, 0.0f);
		mask = size - 1;
		most = rate * 0.6f;
	}
	/** `wanted` samples of delay; `drift` is how much it grows with each sample. */
	float run(float x, float wanted, float drift, float pull, float fadeStep)
	{
		wanted = std::min(wanted, most);
		at = (at + 1) & mask;
		line[at] = x;
		const double off = static_cast<double>(wanted) - delay;
		// A jump, for example a camera that cuts to another place: out and in again.
		if (std::abs(off) > static_cast<double>(most) * 0.12) { fade -= fadeStep; if (fade <= 0) { fade = 0; delay = static_cast<double>(wanted); } }
		else { fade = std::min(1.0f, fade + fadeStep); delay += static_cast<double>(drift) + off * static_cast<double>(pull); }
		delay = std::clamp(delay, 1.0, static_cast<double>(most));
		const uint32_t whole = static_cast<uint32_t>(delay);
		const float t = static_cast<float>(delay - whole);
		const float a = line[(at - whole + 1) & mask], b = line[(at - whole) & mask], c = line[(at - whole - 1) & mask], d = line[(at - whole - 2) & mask];
		const float m = (c - a) * 0.5f, n = (d - b) * 0.5f;
		const float y = ((2 * (b - c) + m + n) * t + (3 * (c - b) - 2 * m - n)) * t * t + m * t + b;
		return y * fade;
	}
};
}
