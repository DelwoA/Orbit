#pragma once
// Rules of the map and the display that need no Unreal, so that Tests/Core/test_ui.cpp can check them in a second.
// Map places are metres, x to the east and y here is z of the world, to the south. Screen places are pixels, y down.
#include "OrbitCore/Area.h"
#include "OrbitCore/Math.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace orbit::ui
{
// ---- The view of a map -------------------------------------------------------------------------------------------------------------------

struct View
{
	Vec2 middle;                                              // the place that is drawn at `pin`
	float scale = 1;                                          // pixels for one metre
	float turn = 0;                                           // radians the map is turned clockwise on the screen
	Vec2 pin;                                                 // pixels

	Vec2 toScreen(Vec2 p) const { const Vec2 d = (p - middle) * scale, t = turned(turn); return {pin.x + d.x * t.x - d.y * t.y, pin.y + d.x * t.y + d.y * t.x}; }
	Vec2 toMap(Vec2 s) const { const Vec2 d = (s - pin) * (1 / scale), t = turned(turn); return {middle.x + d.x * t.x + d.y * t.y, middle.y - d.x * t.y + d.y * t.x}; }

	/** Zooms so that the place under `at` stays there. */
	void zoom(float by, Vec2 at, float least, float most)
	{
		const Vec2 under = toMap(at);
		scale = std::clamp(scale * by, least, most);
		middle = middle + (under - toMap(at));
	}
};

struct Box
{
	Vec2 from{1e30f, 1e30f}, to{-1e30f, -1e30f};
	void add(Vec2 p) { from = {std::min(from.x, p.x), std::min(from.y, p.y)}; to = {std::max(to.x, p.x), std::max(to.y, p.y)}; }
	bool meets(const Box& o) const { return from.x < o.to.x && o.from.x < to.x && from.y < o.to.y && o.from.y < to.y; }
	bool holds(Vec2 p) const { return p.x >= from.x && p.x < to.x && p.y >= from.y && p.y < to.y; }
	Box grown(float by) const { return {{from.x - by, from.y - by}, {to.x + by, to.y + by}}; }
};

/** The part of the map that a turned view shows, as an upright box in metres. */
inline Box seen(const View& v, Vec2 size)
{
	Box b;
	for (const Vec2 c : {Vec2{0, 0}, Vec2{size.x, 0}, Vec2{0, size.y}, size}) { b.add(v.toMap(c)); }
	return b;
}

/** Whether a table of starts can be followed blindly: `lists` + 1 numbers that never fall, from 0 on, and what they count lies within `size`. */
inline bool followed(std::span<const int32_t> starts, size_t lists, size_t each, size_t size)
{
	return starts.size() == lists + 1 && starts.front() >= 0 && std::is_sorted(starts.begin(), starts.end()) && static_cast<size_t>(starts.back()) * each <= size;
}

/** The middle of a view that shows as little as it can beyond the edge of the map. `half` is half of what it shows, in metres. */
inline Vec2 kept(Vec2 middle, Vec2 half, const Box& whole)
{
	const auto one = [](float at, float reach, float from, float to) { return to - from <= reach * 2 ? (from + to) / 2 : std::clamp(at, from + reach, to - reach); };
	return {one(middle.x, half.x, whole.from.x, whole.to.x), one(middle.y, half.y, whole.from.y, whole.to.y)};
}

/** Where a place of the map is on the earth, in degrees. The same map as `to_lonlat` in pipeline/config.py, to a few centimetres. */
struct Degrees { double north, east; };
inline Degrees onEarth(Vec2 p)
{
	using namespace area;
	constexpr double Rad = 3.14159265358979323846 / 180;
	constexpr double A = 6378137, E2 = 0.00669437999014;                                                   // the size of the earth, and how flat it is
	const double s = std::sin(North * Rad), w = 1 - E2 * s * s, across = A / std::sqrt(w), along = across * (1 - E2) / w;
	const double up = -double(p.y) / along, north = North * Rad + up - double(p.x) * p.x * std::tan(North * Rad + up) / (2 * along * across);
	return {north / Rad, East + p.x / (across * std::cos(North * Rad + up)) / Rad};
}

/** The page of Google Maps, or of Street View, for a place. These addresses need no key: developers.google.com/maps/documentation/urls. Nothing comes back into the game. */
inline std::string earthPage(Vec2 p, bool bStreetView)
{
	const Degrees d = onEarth(p);
	char text[160];
	std::snprintf(text, sizeof text, bStreetView ? "https://www.google.com/maps/@?api=1&map_action=pano&viewpoint=%.6f%%2C%.6f" : "https://www.google.com/maps/search/?api=1&query=%.6f%%2C%.6f", d.north, d.east);
	return text;
}

/** Names that are already on the map. A new one is only written where none is in its way. */
class Taken
{
public:
	bool free(const Box& b) const
	{
		for (const Box& o : boxes) { if (o.meets(b)) { return false; } }
		return true;
	}
	void add(const Box& b) { boxes.push_back(b); }
	bool take(const Box& b)
	{
		if (!free(b)) { return false; }
		add(b);
		return true;
	}

private:
	std::vector<Box> boxes;
};

/** From the player to the edge of the small map, for a mark that lies outside it. `inside` says whether it was in already. */
inline Vec2 onEdge(Vec2 p, const Box& frame, Vec2 from, bool& inside)
{
	inside = frame.holds(p);
	if (inside) { return p; }
	const Vec2 d = p - from;
	float k = 1;
	if (d.x > 0) { k = std::min(k, (frame.to.x - from.x) / d.x); }
	if (d.x < 0) { k = std::min(k, (frame.from.x - from.x) / d.x); }
	if (d.y > 0) { k = std::min(k, (frame.to.y - from.y) / d.y); }
	if (d.y < 0) { k = std::min(k, (frame.from.y - from.y) / d.y); }
	return from + d * std::max(k, 0.0f);
}

// ---- Searching ---------------------------------------------------------------------------------------------------------------------------

inline bool isBreak(char16_t c) { return c == u' ' || c == u'-' || c == u'.' || c == u',' || c == u'(' || c == u'/' || c == u'&'; }

/**
 * How well a name fits what was typed: 0 it starts with it, 1 a word starts with it, 2 all typed words are in it at the start of words, 3 somewhere
 * inside, -1 not at all. Both in small letters.
 */
inline int fits(std::u16string_view name, std::u16string_view typed)
{
	while (!typed.empty() && typed.back() == u' ') { typed.remove_suffix(1); }
	while (!typed.empty() && typed.front() == u' ') { typed.remove_prefix(1); }
	if (typed.empty()) { return 0; }
	const auto word = [&](std::u16string_view part)           // 0 at the start, 1 at the start of a word, 2 inside, -1 nowhere
	{
		int best = -1;
		for (size_t at = name.find(part); at != std::u16string_view::npos; at = name.find(part, at + 1))
		{
			if (at == 0) { return 0; }
			if (isBreak(name[at - 1])) { best = 1; }
			else if (best < 0) { best = 2; }
		}
		return best;
	};
	if (const int whole = word(typed); whole >= 0) { return whole == 2 ? 3 : whole; }
	int worst = 0;
	while (!typed.empty())
	{
		const size_t end = std::min(typed.find(u' '), typed.size());
		if (end > 0)
		{
			const int one = word(typed.substr(0, end));
			if (one < 0) { return -1; }
			worst = std::max(worst, one);
		}
		typed.remove_prefix(std::min(end + 1, typed.size()));
	}
	return worst < 2 ? 2 : 3;
}

// ---- The way by road ---------------------------------------------------------------------------------------------------------------------

struct Progress { size_t at = 0; float along = 0, off = 1e30f; };       // the piece of the line one is on, metres from its start, metres beside it

/** Where one is on a way. It looks from where one was onwards, and only `reach` metres ahead: a way that comes back past here does not confuse it. */
inline Progress follow(std::span<const Vec3> line, const Progress& before, Vec2 p, float reach = 150)
{
	Progress best;
	float along = 0;
	for (size_t i = 0; i + 1 < line.size(); ++i)
	{
		const Vec2 a = line[i].flat(), d = line[i + 1].flat() - a;
		const float step = length(d);
		if (along > before.along + reach) { break; }
		if (along + step >= before.along - 40)
		{
			const float t = step > 0 ? clamp01(dot(p - a, d) / (step * step)) : 0;
			const float off = length(p - (a + d * t));
			if (off < best.off) { best = {i, along + step * t, off}; }
		}
		along += step;
	}
	return best;
}

/** Metres as one says them: 40, 350, then 1.2 kilometres. */
struct Said { float number; bool kilometres; };
inline Said said(float metres)
{
	if (metres < 95) { return {std::max(10.0f, std::round(metres / 10) * 10), false}; }
	if (metres < 975) { return {std::round(metres / 50) * 50, false}; }
	return {std::round(metres / 100) / 10, true};
}

// ---- The first start --------------------------------------------------------------------------------------------------------------------

/**
 * Low 0 to Ultra 3 for a processor as macOS names it ("Apple M3 Pro") and its memory. The first start should be smooth, so this is one step lower than
 * what a Mac can just about show: an M3 Pro has 36 pictures a second with Medium and 25 with High (docs/performance.md). A Max has about twice the
 * graphics cores of a Pro. Medium needs more than 8 GB.
 */
inline int presetFor(std::string_view chip, float gigabytes)
{
	const auto has = [&](std::string_view word) { return chip.find(word) != std::string_view::npos; };
	if (!has("Apple M") || gigabytes < 15) { return 0; }
	return has("Max") || has("Ultra") ? 2 : 1;
}

// ---- Things that come and go -------------------------------------------------------------------------------------------------------------

/** How clearly something is seen, 0 to 1: it comes quickly and goes slowly. */
struct Shown
{
	float now = 0;
	void step(bool wanted, float dt, float in = 0.16f, float out = 0.6f) { now = clamp01(now + (wanted ? dt / in : -dt / out)); }
	float alpha() const { return now * now * (3 - 2 * now); }
};

/** A stick or an arrow key that is held down: at once, after 0.4 seconds, then faster and faster. */
struct Held
{
	float time = 0, next = 0;
	int step(bool down, float dt)
	{
		if (!down) { time = next = 0; return 0; }
		const bool first = time == 0;
		time += dt;
		if (first) { next = 0.4f; return 1; }
		if (time < next) { return 0; }
		next += time > 1.6f ? 0.04f : 0.1f;
		return 1;
	}
};
}
