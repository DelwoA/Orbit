#pragma once
// Getting over and up things: a hand on a low wall and over it, a jump to an edge, hanging there and along it, the pull up, and hand over hand up
// the side of a house. It feels the world only through Solids, so it knows nothing of Unreal. While it goes on, it alone moves the body.
#include "OrbitCore/Api.h"
#include "OrbitCore/Math.h"

#include <functional>
#include <optional>

namespace orbit
{
struct Touch
{
	bool hit = false;
	Vec3 at, normal;
	float speed = 0;                             // of the thing that was hit, in m/s: nobody climbs onto a bus that drives
};

struct Solids
{
	std::function<Touch(Vec3 from, Vec3 to)> ray;                      // the first solid thing on the way
	std::function<bool(Vec3 feet)> stands;                             // whether a person has room to stand with the feet there
};

enum class ClimbWay : uint8_t { None, Vault, Jump, Hang, Pull, Wall };

/** What the player asks for: x to the right and y forwards as the body faces, each -1 to 1. */
struct ClimbWish
{
	Vec2 stick;
	bool leap = false;                           // the jump key went down in this step: let go and jump away
};

class ORBITCORE_API Climb
{
public:
	static constexpr float Reach = 2.0f;         // from the feet to the hands of a person who hangs
	static constexpr float Highest = 3.35f;      // an edge up to here is reached with a jump
	static constexpr float VaultBelow = 1.25f;
	static constexpr float Off = 0.32f;          // from a wall to the middle of the body

	/** Looks for something to climb in this direction. `square`: how directly it has to be in front, up to 1. False when there is nothing. */
	bool start(Vec3 feet, Vec2 toward, const Solids& solids, float square = 0.35f);
	/** From the top of a wall or roof: turns round and hangs from the edge in this direction. False when there is no edge or no room. */
	bool lower(Vec3 feet, Vec2 toward, const Solids& solids);
	void step(float dt, const ClimbWish& wish, const Solids& solids);
	/** Hit by something: falls from where he is. */
	void drop() { finish(feet - in(0.06f), {}); }

	ClimbWay way() const { return now; }
	bool going() const { return now != ClimbWay::None; }

	Vec3 feet;                                   // where the body is now, also in the step that ends it
	Vec2 into{0, 1};                             // it faces this way: into the wall
	Vec3 speed;                                  // after the end: what the body leaves with
	float done = 0;                              // 0 to 1 through Vault, Jump and Pull
	float pace = 0;                              // m/s along the wall or the edge, for the speed of the movement
	bool hold = false;                           // the hands are on `left` and `right`
	Vec3 left, right;

private:
	Touch face(Vec3 from, float height, float far, const Solids& solids) const;
	std::optional<Vec3> edge(Vec3 wall, float foot, float low, float high, const Solids& solids) const;
	bool canPull(const Solids& solids) const;
	bool clear(Vec3 from, Vec2 way, float far, const Solids& solids) const;
	Vec3 in(float far) const { return {into.x * far, 0, into.y * far}; }
	Vec2 side() const { return {-into.y, into.x}; }                    // to the right of the climber
	Vec3 top() const { return lip + in(Off) + Vec3{0, 0.05f, 0}; }
	void begin(ClimbWay next);
	void grab();
	void finish(Vec3 at, Vec3 leaving);
	void hang(float dt, const ClimbWish& wish, const Solids& solids);
	void wall(float dt, const ClimbWish& wish, const Solids& solids);

	ClimbWay now = ClimbWay::None;
	Vec3 lip;                                    // on top, right above the face of the wall
	Vec3 from;                                   // where this part began
	bool over = false;                           // nothing to stand on behind the edge
	float whole = 1;                             // seconds this part takes
};
}
