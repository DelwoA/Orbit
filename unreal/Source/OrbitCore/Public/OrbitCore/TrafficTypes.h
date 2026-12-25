#pragma once
// What traffic and people both need to know about the moment and about the places beside the road.
#include "OrbitCore/Parts.h"
#include "OrbitCore/RoadNet.h"

#include <functional>

namespace orbit
{
/** The moment as the game knows it. The two functions are optional and are only asked for a few places in each step. */
struct Scene
{
	Vec3 eye;                                                 // of the camera
	Vec2 look{0, -1};                                         // where it looks, length 1, seen from above
	float sight = 0.9f;                                       // half the angle it sees, radians, with a margin for turning quickly
	float clock = 0;                                          // seconds, the same clock as for the traffic lights that are drawn (Signal in Street.h)
	float hour = 12;                                          // 0 to 24
	float rain = 0;                                           // 0 to 1
	int day = 0;                                              // 0 Monday to 6 Sunday
	bool poya = false;                                        // full moon: a holiday, people go to the temple in white
	std::function<bool(Vec3)> hidden;                         // whether a house or a hill stands between the eye and this place
	std::function<float(Vec2)> ground;                        // height of the land; without it vehicles and people stand at the height of the road
};

/** Somebody or something that moves by itself or stands in the way: the player, people, vehicles that physics moves, a fallen tree. */
struct RoadUser
{
	enum class Kind : uint8_t { Person, Player, Vehicle, Thing };
	uint32_t id = 0;
	Kind kind = Kind::Thing;
	Vec3 at;                                                  // on the ground, under its middle
	Vec2 speed;                                               // metres per second
	float heading = 0;
	Vec2 half{0.25f, 0.25f};                                  // half its length and half its width
	bool crosses = false;                                     // on a crossing, or waiting to step on it
};

/** A place beside the road that people go to. */
struct Place
{
	enum class Kind : uint8_t { Shop, Stall, TeaShop, Market, Supermarket, Office, School, Temple, Fuel, Gate, Home };
	Kind kind = Kind::Shop;
	Vec3 at;                                                  // the middle of the foot of its front, or the gate
	Vec2 out{0, 1};                                           // away from it, towards the road
	float width = 3;
	float space = 2;                                          // metres from the front to the road
	float depth = 0;                                          // of a gate: metres behind it before the house begins, in the middle
	uint32_t seed = 0;
};

/** Whether a place serves people at this hour. */
ORBITCORE_API bool isOpen(const Place& place, float hour, int day);

/**
 * The places of one square, worked out from its table of buildings (class C: which shops are stalls or tea shops is invented). The game can give
 * better ones when it knows them from the storefronts.
 */
ORBITCORE_API std::vector<Place> placesOf(const Arrays& chunk);

/** Whether the eye would notice something that comes or goes here: `near` is the distance within which it always would. */
ORBITCORE_API bool wouldSee(const Scene& scene, Vec3 at, float near, float far);

/** Metres between two boxes on the ground, given by middle, direction and half length and width. Negative when they overlap; never more than the real distance. */
ORBITCORE_API float boxGap(Vec2 a, Vec2 alongA, Vec2 halfA, Vec2 b, Vec2 alongB, Vec2 halfB);
/** Whether they touch or are closer than `room`. */
inline bool boxesMeet(Vec2 a, Vec2 alongA, Vec2 halfA, Vec2 b, Vec2 alongB, Vec2 halfB, float room = 0) { return boxGap(a, alongA, halfA, b, alongB, halfB) < room; }
/** Whether one runs into the other within these seconds, faster than a gentle touch, when both go on as they do now. */
ORBITCORE_API bool willHit(const RoadUser& a, const RoadUser& b, float seconds);
}
