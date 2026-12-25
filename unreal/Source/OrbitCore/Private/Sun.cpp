#include "OrbitCore/Sun.h"

#include "OrbitCore/Area.h"

namespace orbit
{
namespace
{
constexpr float Latitude = float(area::North), Longitude = float(area::East);
constexpr float ZoneMeridian = 82.5f;                         // Sri Lanka's clock is 5 h 30 min ahead of Greenwich
constexpr float Rad = Pi / 180;

/** Direction from the angle past noon and the declination, both in radians. */
Vec3 direction(float past, float declination)
{
	const float lat = Latitude * Rad;
	const float up = std::sin(lat) * std::sin(declination) + std::cos(lat) * std::cos(declination) * std::cos(past);
	const float north = std::cos(lat) * std::sin(declination) - std::sin(lat) * std::cos(declination) * std::cos(past);
	const float east = -std::cos(declination) * std::sin(past);
	return normal(Vec3{east, up, -north});
}

float declinationOf(float day) { return -23.44f * Rad * std::cos(2 * Pi / 365.0f * (day + 10)); }

/** Hours that the sun is ahead of an even clock at this place: the equation of time and the distance from the middle of the zone. */
float ahead(float day)
{
	const float b = 2 * Pi / 364.0f * (day - 81);
	const float minutes = 9.87f * std::sin(2 * b) - 7.53f * std::cos(b) - 1.5f * std::sin(b);
	return (minutes + 4 * (Longitude - ZoneMeridian)) / 60;
}
}

Vec3 sunDirection(int day, float hour)
{
	const float d = static_cast<float>(day);
	return direction((hour + ahead(d) - 12) * 15 * Rad, declinationOf(d));
}

Vec3 moonDirection(int day, float hour, float age)
{
	const float d = static_cast<float>(day);
	const float turn = age / 29.53f;                           // how far it lags behind the sun, in whole turns
	return direction((hour + ahead(d) - 12) * 15 * Rad - turn * 2 * Pi, declinationOf(d + turn * 365.0f));
}

bool lightHasTurned(Vec3 shown, Vec3 now)
{
	const float step = lerp(0.04f, 0.25f, smooth(0.0f, 0.25f, std::abs(now.y))) * Rad;
	return length(now - shown) > step;                         // for small angles as good as the angle itself
}

float lightning(float seconds, uint32_t seed)
{
	if (seconds < 0 || seconds > 0.9f) { return 0; }
	Rng rng(seed);
	float at = 0, strength = 1, sum = 0;
	for (int stroke = 2 + rng.below(2); stroke > 0; --stroke)
	{
		const float since = seconds - at;
		if (since >= 0) { sum += strength * (0.85f * std::exp(-since / 0.035f) + 0.15f * std::exp(-since / 0.15f)); }
		at += rng.range(0.10f, 0.22f);
		strength = rng.range(0.45f, 0.9f);
	}
	return std::min(sum, 1.0f);
}
}
