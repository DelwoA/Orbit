#pragma once
// Vectors and random numbers for the plain C++ part of the game.
//
// Axes and units are those of the map files: metres, x to the east, y up, z to the south. Unreal wants centimetres with
// z up: its position is (x * 100, z * 100, y * 100). Only the Orbit module converts; nothing in OrbitCore does.
// An angle a turns the x axis towards the z axis: (cos a, sin a) in (x, z).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <utility>

namespace orbit
{
inline constexpr float Pi = 3.14159265358979f;

struct Vec2
{
	float x = 0, y = 0;
	constexpr Vec2 operator+(Vec2 o) const { return {x + o.x, y + o.y}; }
	constexpr Vec2 operator-(Vec2 o) const { return {x - o.x, y - o.y}; }
	constexpr Vec2 operator*(float k) const { return {x * k, y * k}; }
	constexpr bool operator==(const Vec2&) const = default;
};
constexpr float dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
constexpr float cross(Vec2 a, Vec2 b) { return a.x * b.y - a.y * b.x; }
inline float length(Vec2 a) { return std::sqrt(dot(a, a)); }
inline Vec2 normal(Vec2 a) { const float l = length(a); return l > 1e-9f ? a * (1 / l) : Vec2{}; }
inline Vec2 turned(float a) { return {std::cos(a), std::sin(a)}; }

struct Vec3
{
	float x = 0, y = 0, z = 0;
	constexpr Vec3 operator+(Vec3 o) const { return {x + o.x, y + o.y, z + o.z}; }
	constexpr Vec3 operator-(Vec3 o) const { return {x - o.x, y - o.y, z - o.z}; }
	constexpr Vec3 operator-() const { return {-x, -y, -z}; }
	constexpr Vec3 operator*(float k) const { return {x * k, y * k, z * k}; }
	constexpr Vec3& operator+=(Vec3 o) { x += o.x; y += o.y; z += o.z; return *this; }
	constexpr Vec3& operator-=(Vec3 o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
	constexpr bool operator==(const Vec3&) const = default;
	constexpr Vec2 flat() const { return {x, z}; }
};
constexpr float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
constexpr Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(Vec3 a) { return std::sqrt(dot(a, a)); }
inline Vec3 normal(Vec3 a) { const float l = length(a); return l > 1e-9f ? a * (1 / l) : Vec3{}; }

constexpr float lerp(float a, float b, float t) { return a + (b - a) * t; }
constexpr Vec3 lerp(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }
constexpr float clamp01(float a) { return a < 0 ? 0 : a > 1 ? 1 : a; }
constexpr float smooth(float from, float to, float v) { const float t = clamp01((v - from) / (to - from)); return t * t * (3 - 2 * t); }

/** Moves towards `to` at a rate per second, the same at every frame rate. */
inline float ease(float from, float to, float rate, float dt) { return lerp(from, to, 1 - std::exp(-rate * dt)); }

struct Color
{
	float r = 1, g = 1, b = 1;                      // linear light
	constexpr bool operator==(const Color&) const = default;
};
constexpr Color mix(Color a, Color b, float t) { return {lerp(a.r, b.r, t), lerp(a.g, b.g, t), lerp(a.b, b.b, t)}; }

/** Random numbers that are the same on every machine for the same seed, so a building looks the same in every session. */
class Rng
{
public:
	explicit constexpr Rng(uint64_t seed = 0) : state(seed) {}

	constexpr uint32_t next()
	{
		// SplitMix64
		uint64_t z = (state += 0x9E3779B97F4A7C15ull);
		z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
		z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
		return static_cast<uint32_t>((z ^ (z >> 31)) >> 32);
	}
	constexpr float unit() { return static_cast<float>(next() >> 8) * (1.0f / 16777216.0f); }         // 0 to just under 1
	constexpr float range(float from, float to) { return from + (to - from) * unit(); }
	constexpr int below(int n) { return n > 0 ? static_cast<int>(static_cast<uint64_t>(next()) * static_cast<uint64_t>(n) >> 32) : 0; }
	constexpr bool chance(float p) { return unit() < p; }
	template <class List> constexpr const auto& pick(const List& list) { return list[static_cast<size_t>(below(static_cast<int>(std::size(list))))]; }

private:
	uint64_t state;
};
}
