#include "OrbitCore/Climb.h"

namespace orbit
{
namespace
{
constexpr float WindUp = 0.16f;                  // seconds before the feet leave the ground in a jump
constexpr float Shimmy = 0.7f, UpWall = 1.05f, AlongWall = 0.7f;
}

/** The wall in front at this height. Two rays side by side, so that posts and tree trunks do not count. */
Touch Climb::face(Vec3 at, float height, float far, const Solids& solids) const
{
	const Vec3 s{side().x * 0.2f, 0, side().y * 0.2f}, p = at + Vec3{0, height, 0};
	Touch a = solids.ray(p - s, p - s + in(far));
	const Touch b = solids.ray(p + s, p + s + in(far));
	if (!a.hit || !b.hit || a.normal == Vec3{} || b.normal == Vec3{}) { return {}; }                 // without a side the ray began inside something
	a.at = (a.at + b.at) * 0.5f;
	a.speed = std::max(a.speed, b.speed);
	return a;
}

/** The top of the wall at `at`, between two heights above the feet. */
std::optional<Vec3> Climb::edge(Vec3 at, float foot, float low, float high, const Solids& solids) const
{
	for (const float deep : {0.07f, 0.22f})
	{
		const Vec3 p = Vec3{at.x, foot + high + 0.1f, at.z} + in(deep);
		const Touch t = solids.ray(p, {p.x, foot + low, p.z});
		if (!t.hit || t.normal.y < 0.6f) { continue; }
		const Vec3 above = t.at + Vec3{0, 0.25f, 0} - in(deep + 0.35f);
		if (solids.ray(above, above + in(0.75f)).hit) { continue; }                                  // a floor inside the house, with the wall in front of it
		if (solids.ray(t.at + Vec3{0, 0.1f, 0}, t.at + Vec3{0, 0.5f, 0}).hit) { continue; }          // no room for the hands
		return Vec3{at.x, t.at.y, at.z};
	}
	return {};
}

bool Climb::clear(Vec3 at, Vec2 way, float far, const Solids& solids) const
{
	for (const float height : {0.4f, 1.2f, 1.7f})
	{
		const Vec3 p = at + Vec3{0, height, 0};
		if (solids.ray(p, p + Vec3{way.x * far, 0, way.y * far}).hit) { return false; }
	}
	return true;
}

/** Room on top, and nothing over the head on the way there. */
bool Climb::canPull(const Solids& solids) const
{
	return solids.stands(top()) && !solids.ray(feet + Vec3{0, 1, 0}, {feet.x, lip.y + 1.75f, feet.z}).hit;
}

bool Climb::start(Vec3 at, Vec2 toward, const Solids& solids, float square)
{
	now = ClimbWay::None;
	toward = normal(toward);
	if (toward == Vec2{}) { return false; }
	feet = from = at;
	into = toward;
	Touch hit;
	for (const float height : {0.45f, 1.0f, 1.55f}) { if ((hit = face(at, height, 0.95f, solids)).hit) { break; } }
	if (!hit.hit || std::abs(hit.normal.y) > 0.5f || hit.speed > 0.8f) { return false; }
	into = normal(Vec2{} - hit.normal.flat());
	if (dot(into, toward) < square) { return false; }

	if (const auto found = edge(hit.at, at.y, 0.45f, Highest, solids))
	{
		lip = *found;
		const Vec3 behind = lip + in(0.7f);
		over = !solids.ray(behind + Vec3{0, 0.3f, 0}, behind - Vec3{0, 0.45f, 0}).hit;
		if (lip.y - at.y < VaultBelow)
		{
			if (!solids.stands(top())) { return false; }
			begin(ClimbWay::Vault);
		}
		else { begin(ClimbWay::Jump); }
		return true;
	}
	// No edge in reach: a wall that goes on can be climbed.
	if (!face(at, 0.5f, 0.95f, solids).hit || !face(at, 1.6f, 0.95f, solids).hit || !face(at, 2.3f, 0.95f, solids).hit) { return false; }
	const Vec3 beside = Vec3{hit.at.x, at.y + 0.12f, hit.at.z} - in(Off);
	if (!solids.stands(beside)) { return false; }
	feet = beside;
	begin(ClimbWay::Wall);
	return true;
}

bool Climb::lower(Vec3 at, Vec2 toward, const Solids& solids)
{
	now = ClimbWay::None;
	toward = normal(toward);
	if (toward == Vec2{}) { return false; }
	into = Vec2{} - toward;
	const Vec3 out = at - in(1.1f) - Vec3{0, 0.25f, 0};
	if (solids.ray(at + Vec3{0, 0.5f, 0}, out + Vec3{0, 0.75f, 0}).hit) { return false; }            // a parapet or a wall is in the way
	const Touch hit = solids.ray(out, out + in(1.1f));
	if (!hit.hit || std::abs(hit.normal.y) > 0.5f) { return false; }
	into = normal(Vec2{} - hit.normal.flat());
	if (dot(into, toward) > -0.5f) { return false; }
	const auto found = edge(hit.at, at.y - Reach, Reach - 0.5f, Reach + 0.3f, solids);
	if (!found) { return false; }
	const Vec3 hanging = *found - in(Off + 0.03f) - Vec3{0, Reach, 0};
	if (!solids.stands(hanging)) { return false; }
	lip = *found;
	over = false;
	feet = from = at;
	begin(ClimbWay::Hang);
	feet = lip - in(Off) - Vec3{0, Reach, 0};
	return true;
}

void Climb::begin(ClimbWay next)
{
	now = next;
	from = feet;
	done = pace = 0;
	speed = {};
	hold = false;
	const float rise = lip.y - Reach - feet.y;
	switch (next)
	{
	case ClimbWay::Vault: whole = 0.55f + 0.3f * (lip.y - feet.y); grab(); break;
	case ClimbWay::Jump: whole = WindUp + 0.2f + 0.16f * std::max(rise, 0.0f); break;
	case ClimbWay::Pull: whole = 1.25f; grab(); break;
	case ClimbWay::Hang: grab(); break;
	default: break;
	}
}

void Climb::grab()
{
	const Vec3 s{side().x * 0.23f, 0, side().y * 0.23f}, middle = lip + in(0.06f);
	hold = true;
	left = middle - s;
	right = middle + s;
}

void Climb::finish(Vec3 at, Vec3 leaving)
{
	now = ClimbWay::None;
	feet = at;
	speed = leaving;
	hold = false;
	pace = 0;
}

void Climb::step(float dt, const ClimbWish& wish, const Solids& solids)
{
	switch (now)
	{
	case ClimbWay::None: return;
	case ClimbWay::Vault:
	{
		done = std::min(done + dt / whole, 1.0f);
		// Up first, so that the knees clear the wall, then across.
		const Vec3 to = top();
		feet = lerp(from, to, smooth(0.25f, 1, done));
		feet.y = lerp(from.y, to.y, smooth(0, 0.65f, done));
		if (done > 0.8f) { hold = false; }
		if (done < 1) { return; }
		if (!solids.stands(to)) { finish(from, {}); return; }                  // something came into the way: back
		finish(to, in(over ? 3.0f : 1.0f));
		return;
	}
	case ClimbWay::Jump:
	{
		done = std::min(done + dt / whole, 1.0f);
		const float u = clamp01((done * whole - WindUp) / (whole - WindUp));
		const Vec3 to = lip - in(Off) - Vec3{0, Reach, 0};
		feet = lerp(from, to, u);
		feet.y = lerp(from.y, to.y, 1 - (1 - u) * (1 - u));
		if (u > 0.4f) { grab(); }
		if (done < 1) { return; }
		feet = to;
		begin(ClimbWay::Hang);
		return;
	}
	case ClimbWay::Hang: hang(dt, wish, solids); return;
	case ClimbWay::Pull:
	{
		done = std::min(done + dt / whole, 1.0f);
		const Vec3 to = top();
		feet = lerp(from, to, smooth(0.55f, 1, done));
		feet.y = lerp(from.y, to.y, smooth(0, 0.75f, done));
		if (done > 0.75f) { hold = false; }
		if (done < 1) { return; }
		if (!solids.stands(to)) { feet = from; begin(ClimbWay::Hang); return; }
		finish(to, in(over ? 1.6f : 0));
		return;
	}
	case ClimbWay::Wall: wall(dt, wish, solids); return;
	}
}

void Climb::hang(float dt, const ClimbWish& wish, const Solids& solids)
{
	pace = 0;
	if (wish.leap) { finish(feet - in(0.06f), Vec3{0, 2.6f, 0} - in(2.6f)); return; }
	const auto still = edge(lip, feet.y, Reach - 0.35f, Reach + 0.35f, solids);
	if (!still) { finish(feet - in(0.06f), {}); return; }                      // what he held on to is gone
	if (wish.stick.y > 0.5f && canPull(solids)) { begin(ClimbWay::Pull); return; }
	if (wish.stick.y < -0.5f)
	{
		// Down the wall when there is one to climb, else he lets go.
		if (face(feet, 0.5f, 0.75f, solids).hit && face(feet, 1.6f, 0.75f, solids).hit) { feet.y -= 0.35f; begin(ClimbWay::Wall); }
		else { finish(feet - in(0.06f), {}); }
		return;
	}
	if (std::abs(wish.stick.x) < 0.2f) { return; }
	const Vec2 way = side() * (wish.stick.x > 0 ? 1.0f : -1.0f);
	const float far = Shimmy * std::abs(wish.stick.x) * dt;
	if (!clear(feet, way, 0.42f, solids)) { return; }
	// The edge has to go on under the outer hand.
	const auto next = edge(lip + Vec3{way.x * (0.3f + far), 0, way.y * (0.3f + far)}, feet.y, Reach - 0.25f, Reach + 0.25f, solids);
	if (!next) { return; }
	lip += Vec3{way.x * far, 0, way.y * far};
	lip.y = ease(lip.y, next->y, 6, dt);
	const Vec3 behind = lip + in(0.7f);
	over = !solids.ray(behind + Vec3{0, 0.3f, 0}, behind - Vec3{0, 0.45f, 0}).hit;
	feet = lip - in(Off) - Vec3{0, Reach, 0};
	pace = Shimmy * wish.stick.x;
	grab();
}

void Climb::wall(float dt, const ClimbWish& wish, const Solids& solids)
{
	pace = 0;
	if (wish.leap) { finish(feet - in(0.06f), Vec3{0, 2.6f, 0} - in(2.6f)); return; }
	const Touch hit = face(feet, 1.2f, 0.75f, solids);
	if (!hit.hit) { finish(feet - in(0.06f), {}); return; }
	if (std::abs(hit.normal.y) < 0.6f) { into = normal(Vec2{} - hit.normal.flat()); }
	if (wish.stick.y > 0.1f)
	{
		if (const auto found = edge(hit.at, feet.y, 1.3f, 2.25f, solids))
		{
			lip = *found;
			const Vec3 behind = lip + in(0.7f);
			over = !solids.ray(behind + Vec3{0, 0.3f, 0}, behind - Vec3{0, 0.45f, 0}).hit;
			if (canPull(solids)) { begin(ClimbWay::Pull); return; }
		}
	}
	float up = wish.stick.y * UpWall, along = wish.stick.x * AlongWall;
	if (up > 0 && (solids.ray(feet + Vec3{0, 1.2f, 0}, feet + Vec3{0, 2.05f, 0}).hit || !face(feet, 2.0f, 0.75f, solids).hit)) { up = 0; }
	if (along != 0)
	{
		const Vec2 way = side() * (along > 0 ? 1.0f : -1.0f);
		const Vec3 next = feet + Vec3{way.x * 0.5f, 1.2f, way.y * 0.5f};
		if (!clear(feet, way, 0.42f, solids) || !solids.ray(next, next + in(0.75f)).hit) { along = 0; }
	}
	const Vec3 next = Vec3{hit.at.x, feet.y + up * dt, hit.at.z} - in(Off) + Vec3{side().x * along * dt, 0, side().y * along * dt};
	if (solids.ray(next + Vec3{0, 0.9f, 0}, next + Vec3{0, 1.75f, 0}).hit || !face(next, 1.2f, 0.75f, solids).hit) { return; }              // where the wall steps out, that may be under or in something
	feet = next;
	pace = std::abs(up) > 0.05f ? up : along;
	// Down to the ground or a lower roof.
	if (up < 0 && solids.ray(feet + Vec3{0, 0.5f, 0}, feet - Vec3{0, 0.08f, 0}).hit) { finish(feet - in(0.06f), {}); }
}
}
