#include "OrbitCore/SoundPlaces.h"

namespace orbit::sound
{
namespace
{
/** 1 at an hour, less before and after; midnight is no border. */
float around(float hour, float middle, float width)
{
	float d = std::fmod(std::abs(hour - middle), 24.0f);
	d = std::min(d, 24 - d) / width;
	return std::exp(-d * d);
}
/** 1 between two hours, with an hour to come and go. */
float between(float hour, float from, float to) { return smooth(from - 0.5f, from + 0.5f, hour) * (1 - smooth(to - 0.5f, to + 0.5f, hour)); }

/** Shops open at seven or eight and most have closed at nine. */
float busy(float hour) { return std::clamp(between(hour, 6.0f, 20.5f) * (0.75f + 0.25f * around(hour, 7.8f, 1.2f) + 0.25f * around(hour, 17.6f, 1.4f)), 0.0f, 1.0f); }
}

void addBuildings(std::span<const float> rows, Vec3 at, Around& out)
{
	for (size_t i = 0; i + Building::Columns <= rows.size(); i += Building::Columns)
	{
		const Building b = Building::read(rows.subspan(i, Building::Columns));
		const float d = length((b.at - at).flat());
		if (d > 90) { continue; }
		const float share = 1 - smooth(30, 90, d);
		const bool sells = b.kind == BuildingKind::Shop || b.kind == BuildingKind::Supermarket || b.kind == BuildingKind::Office || b.kind == BuildingKind::Fuel;
		(sells ? out.shops : out.homes) += share;
		const float roof = 1 - smooth(8, 32, d);
		switch (b.roof)
		{
		case BuildingRoof::Metal: out.tin += roof; break;
		case BuildingRoof::Asbestos: out.asbestos += roof; break;
		case BuildingRoof::ClayHip:
		case BuildingRoof::ClayGable:
		case BuildingRoof::Flat:
		case BuildingRoof::Unfinished: out.tiles += roof; break;
		}
	}
}

void settle(Around& a)
{
	a.shops = 1 - std::exp(-a.shops / 5);                     // a dozen shops are a town
	a.homes = 1 - std::exp(-a.homes / 6);
	for (float* roof : {&a.tin, &a.asbestos, &a.tiles}) { *roof = clamp01(*roof * 0.7f); }
}

Beds bedsAt(const Around& a, const Moment& now, const Ears& ears)
{
	Beds out{};
	const auto bed = [&out](Bed b) -> float& { return out[static_cast<size_t>(b)]; };
	const float day = 1 - now.night, dry = 1 - 0.85f * now.rain;
	const float open = (1 - 0.65f * ears.room) * (1 - 0.8f * ears.car);
	const float work = busy(now.hour);

	// Both lie well under the vehicle and the steps close by, which are what one listens to.
	bed(Bed::Town) = a.shops * work * 0.27f * (1 - 0.4f * now.rain) * open;
	bed(Bed::Murmur) = (0.05f + 0.15f * std::max(a.shops, a.homes * 0.5f)) * (0.25f + 0.75f * work) * (1 - 0.3f * now.rain) * open * (1 + 0.3f * smooth(6, 40, ears.high));
	const float green = std::max(a.trees, 0.35f * a.homes);
	bed(Bed::Garden) = day * green * (1 - 0.6f * a.shops) * dry * 0.55f * (0.7f + 0.6f * around(now.hour, 6.8f, 1.4f)) * open;
	bed(Bed::Insects) = std::max(a.trees, 0.6f * a.paddy) * dry * 0.40f * std::max(day * 0.7f, around(now.hour, 18.4f, 0.8f)) * (1 - 0.5f * a.shops) * open;
	bed(Bed::Crickets) = now.night * (0.35f + 0.65f * std::max(green, a.paddy)) * (1 - 0.55f * a.shops * work) * (1 - 0.7f * now.rain) * 0.60f * open;
	// Frogs need water: a paddy, a lake, or any drain after the rain.
	const float puddles = now.wet * (1 - now.rain);
	bed(Bed::Frogs) = std::max(std::max(a.paddy, 0.5f * a.water) * (0.45f + 0.55f * now.wet), 0.40f * puddles * (1 - a.shops)) * std::max(now.night, 0.25f * around(now.hour, 18.5f, 1)) * (1 - 0.6f * now.rain) * 0.75f * open;
	bed(Bed::Lake) = a.water * (0.35f + 0.5f * now.wind) * 0.7f * open;
	bed(Bed::Palms) = clamp01(now.wind * 1.1f - 0.15f) * std::max(a.trees, 0.25f * a.homes) * 0.75f * open;

	// The rain is a sum of what it falls on. Under a roof the drops on that roof are nearest.
	if (now.rain > 0)
	{
		const float r = std::pow(now.rain, 0.7f), sky = (1 - 0.55f * ears.roof) * (1 - 0.75f * ears.room) * (1 - 0.7f * ears.car);
		const float roofs = std::max(a.tin + a.asbestos + a.tiles, 0.01f);
		bed(Bed::RainRoad) = r * 0.60f * sky;
		bed(Bed::RainLeaves) = r * std::max(a.trees, 0.3f * a.homes) * 0.65f * sky;
		const float near = lerp(0.40f, 1.0f, ears.roof) * (1 - 0.7f * ears.car);
		bed(Bed::RainTin) = r * std::max(a.tin * 0.8f, ears.roof * a.tin / roofs) * near * (1 - 0.35f * ears.room);
		bed(Bed::RainAsbestos) = r * std::max(a.asbestos * 0.7f, ears.roof * a.asbestos / roofs) * near * (1 - 0.35f * ears.room) * 0.9f;
		bed(Bed::RainInside) = r * ears.room * 0.75f;
		bed(Bed::RainCar) = r * ears.car * 0.85f;
	}
	for (float& v : out) { v = clamp01(v); }
	return out;
}

float callsPerMinute(Call call, const Around& a, const Moment& now)
{
	const float h = now.hour, day = 1 - now.night, dry = std::max(0.0f, 1 - 1.4f * now.rain), green = std::max(a.trees, 0.5f * a.homes);
	switch (call)
	{
	// The house crow is heard all day wherever people are, and most when crows gather to sleep.
	case Call::Crow: return (day * 2.2f + 5 * around(h, 6.0f, 0.7f) + 6 * around(h, 17.9f, 0.7f)) * std::max(0.25f, std::max(a.shops, a.homes)) * dry;
	// The koha is the bird of the new year in April.
	case Call::Koel:
	{
		const float off = std::abs(static_cast<float>(now.dayOfYear) - 105), season = 0.25f + 0.75f * std::exp(-std::pow(std::min(off, 365 - off) / 60, 2.0f));
		return (1.6f * around(h, 5.6f, 1.0f) + 0.9f * day) * green * season * dry;
	}
	case Call::Squirrel: return day * between(h, 6.5f, 17.5f) * 1.5f * green * dry;
	case Call::Bulbul: return day * (1.0f + 1.4f * around(h, 6.6f, 1.2f)) * green * dry;
	case Call::Robin: return (3.0f * around(h, 5.9f, 0.7f) + 0.9f * around(h, 17.8f, 0.7f) + 0.15f * day) * green * dry;
	case Call::Myna: return day * (0.8f + 1.0f * around(h, 17.6f, 0.9f)) * std::max(a.homes, a.shops) * dry;
	case Call::Barbet: return day * 0.8f * a.trees * dry;
	// "Did he do it": over wet fields, at night as well.
	case Call::Lapwing: return (0.6f + 0.2f * day) * std::max(a.paddy, 0.5f * a.water) * dry;
	case Call::Babbler: return day * 0.7f * green * (1 - 0.7f * a.shops) * dry;
	case Call::Coucal: return (0.8f * around(h, 6.2f, 1.0f) + 0.15f * day) * std::max(a.trees, a.paddy) * dry;
	case Call::Kingfisher: return day * 0.6f * std::max(a.paddy, a.water) * dry;
	case Call::Tailorbird: return day * 0.9f * green * (1 - 0.5f * a.shops) * dry;
	case Call::Dog: return (0.35f + 1.0f * now.night) * std::max(0.15f, a.homes) * (1 - 0.7f * now.rain);
	case Call::Rooster: return (2.6f * around(h, 5.2f, 0.8f) + 0.12f * day) * a.homes * (1 - 0.6f * a.shops) * dry;
	case Call::Gecko: return now.night * 0.7f * a.homes;
	case Call::Toad: return now.night * now.wet * 1.8f * std::max(0.2f, 1 - a.shops);
	case Call::Frog: return now.night * (0.2f + 0.8f * now.wet) * 1.6f * std::max(a.paddy, 0.6f * a.water);
	case Call::Count: break;
	}
	return 0;
}

namespace
{
/** Where a call comes from: how far, and how high. */
struct Spot { float near, far, low, high; };
Spot spotOf(Call c)
{
	switch (c)
	{
	case Call::Crow: return {12, 70, 5, 14};
	case Call::Koel: return {35, 110, 7, 14};
	case Call::Squirrel: return {8, 30, 3, 8};
	case Call::Bulbul: case Call::Robin: case Call::Myna: return {10, 45, 3, 9};
	case Call::Barbet: return {25, 90, 6, 13};
	case Call::Lapwing: return {30, 120, 1, 12};
	case Call::Babbler: case Call::Tailorbird: return {8, 32, 0.5f, 3};
	case Call::Coucal: return {25, 90, 1, 5};
	case Call::Kingfisher: return {15, 60, 3, 7};
	case Call::Dog: return {25, 140, 0.5f, 0.5f};
	case Call::Rooster: return {30, 130, 0.5f, 1.5f};
	case Call::Gecko: return {4, 12, 2, 3.5f};
	case Call::Toad: case Call::Frog: return {6, 30, 0, 0.1f};
	case Call::Count: break;
	}
	return {20, 60, 2, 6};
}
}

void Caller::step(const Around& a, const Moment& now, float dt, std::vector<CallNow>& out)
{
	for (size_t i = 0; i < last.size(); ++i)
	{
		Last& l = last[i];
		l.wait -= dt;
		if (l.wait > 0) { continue; }
		const Call c = static_cast<Call>(i);
		const float each = callsPerMinute(c, a, now);
		if (!rng.chance(1 - std::exp(-each / 60 * dt))) { continue; }
		const Spot s = spotOf(c);
		if (!l.known || rng.chance(0.55f))
		{
			const Vec2 way = turned(rng.range(-Pi, Pi));
			const float far = rng.range(s.near, s.far);
			l.from = {way.x * far, rng.range(s.low, s.high), way.y * far};
			l.known = true;
		}
		CallNow n;
		n.call = c;
		n.from = l.from;
		n.pitch = rng.range(0.96f, 1.04f);
		n.level = rng.range(0.7f, 1.0f);
		n.pick = rng.next();
		out.push_back(n);
		l.wait = rng.range(3.0f, 9.0f);
	}
}

float sourceLevel(Source source, uint32_t seed, const Moment& now)
{
	Rng rng(seed * 31ull + static_cast<uint64_t>(source));
	const float own = rng.unit(), late = rng.range(-0.6f, 0.6f);
	const bool weekend = now.weekday >= 5;
	switch (source)
	{
	// One shop in four has a radio on.
	case Source::Radio: return own < 0.25f ? between(now.hour + late, 6.8f, 20.0f) * (now.poya ? 0.0f : 1.0f) : 0.0f;
	// Generators run when the power fails, and it fails in storms.
	case Source::Generator: return own < 0.12f ? smooth(0.55f, 0.8f, now.rain) * between(now.hour, 7.5f, 21.0f) : 0.0f;
	// Before school, and in the interval at half past ten.
	case Source::School: return weekend || now.poya || now.rain > 0.3f ? 0.0f : std::max(smooth(6.8f, 7.1f, now.hour) * (1 - smooth(7.45f, 7.55f, now.hour)), smooth(10.45f, 10.55f, now.hour) * (1 - smooth(10.8f, 10.9f, now.hour)));
	// Evening worship; on a poya day through the day as well.
	case Source::TempleBell: return std::max(between(now.hour, 18.2f, 19.2f), now.poya ? 0.8f * between(now.hour, 6.5f, 20.5f) : 0.0f);
	}
	return 0;
}

Thunder thunder(Rng& rng)
{
	Thunder t;
	t.distance = 350 + 6500 * std::pow(rng.unit(), 1.5f);
	t.delay = t.distance / 343;
	t.near = t.distance < 1200;
	t.level = clamp01(1.15f * std::pow(350 / t.distance, 0.45f));
	t.cut = std::clamp(9.0e6f / t.distance, 350.0f, 16000.0f);
	return t;
}

Echo echoOf(const std::array<float, 4>& reach, bool roof, float roofHeight)
{
	Echo e;
	float walls = 0, sum = 0, nearest = 30;
	for (const float r : reach)
	{
		const float w = 1 - smooth(10, 30, r);
		walls += w;
		sum += std::min(r, 30.0f) * w;
		nearest = std::min(nearest, r);
	}
	const float mean = walls > 0.01f ? sum / walls : 30;
	// Two walls that face each other throw the sound to and fro; one wall answers once.
	const float facing = std::max((1 - smooth(6, 18, reach[0])) * (1 - smooth(6, 18, reach[2])), (1 - smooth(6, 18, reach[1])) * (1 - smooth(6, 18, reach[3])));
	const float lid = roof ? 1 - smooth(4, 14, roofHeight) : 0.0f;
	e.level = clamp01(0.06f * walls + 0.30f * facing + 0.30f * lid * (0.4f + 0.15f * walls));
	e.seconds = std::clamp(0.25f + 0.045f * mean * (0.4f + 0.6f * std::max(facing, lid)) + 0.35f * lid * walls / 4, 0.2f, 1.6f);
	e.first = std::clamp(2 * nearest / 343, 0.002f, 0.09f);
	e.bright = lerp(0.35f, 0.7f, std::max(facing, lid * 0.6f));
	return e;
}

Damped dampedBy(float blocked)
{
	const float b = clamp01(blocked);
	return {lerp(1.0f, 0.40f, b), 18000 * std::pow(1100.0f / 18000, b)};
}

float gainOf(const Volumes& v, Group group, float paused)
{
	// The ear hears powers, a hand moves a slider in even steps: the square of the slider is close to both.
	const float own = clamp01(v.group[static_cast<size_t>(group)]), all = clamp01(v.master);
	return own * own * all * all * (group == Group::Music ? 1 : lerp(1.0f, 0.12f, clamp01(paused)));
}
}
