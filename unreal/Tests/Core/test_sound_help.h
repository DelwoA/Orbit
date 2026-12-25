#pragma once
// Measuring sound without ears.
#include <algorithm>
#include <cmath>
#include <span>
#include <vector>

namespace sound_test
{
inline constexpr float Rate = 48000;

inline float rms(std::span<const float> x) { double s = 0; for (const float v : x) { s += static_cast<double>(v) * static_cast<double>(v); } return static_cast<float>(std::sqrt(s / static_cast<double>(std::max<size_t>(x.size(), 1)))); }

/** How strong one pitch is (Goertzel, with a Hann window). */
inline float tone(std::span<const float> x, float hertz, float rate = Rate)
{
	const double w = 2 * 3.14159265358979 * static_cast<double>(hertz) / static_cast<double>(rate), c = 2 * std::cos(w);
	double a = 0, b = 0;
	for (size_t i = 0; i < x.size(); ++i)
	{
		const double hann = 0.5 - 0.5 * std::cos(2 * 3.14159265358979 * static_cast<double>(i) / static_cast<double>(x.size()));
		const double y = static_cast<double>(x[i]) * hann + c * a - b;
		b = a; a = y;
	}
	return static_cast<float>(std::sqrt(std::max(0.0, a * a + b * b - c * a * b)) / static_cast<double>(x.size()) * 4);
}

/** The strongest pitch between two, to about 0.1 %. */
inline float strongest(std::span<const float> x, float from, float to)
{
	float best = from, most = 0;
	for (float f = from; f < to; f *= 1.0008f) { const float t = tone(x, f); if (t > most) { most = t; best = f; } }
	return best;
}

/** The strength of a band, from samples of its pitches. */
inline float band(std::span<const float> x, float from, float to)
{
	double s = 0;
	int n = 0;
	for (float f = from; f < to; f *= 1.03f, ++n) { const double t = static_cast<double>(tone(x, f)); s += t * t; }
	return static_cast<float>(std::sqrt(s / std::max(n, 1)));
}
}
