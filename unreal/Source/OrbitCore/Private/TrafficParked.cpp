#include "TrafficSim.h"

#include <algorithm>

namespace orbit
{
namespace
{
using K = vehicle::Kind;
size_t at_(int i) { return static_cast<size_t>(i); }
constexpr K Cars[] = {K::Micra, K::Chr, K::CorollaE80, K::CorollaE70, K::Van, K::Sedan, K::Tucson, K::Sportage};
constexpr float NearLimit = 60, FarLimit = 170;               // as for those that drive; a parked one that comes is noticed less

uint64_t mix(uint64_t a, uint64_t b) { uint64_t h = (a ^ (b + 0x9e3779b97f4a7c15ull + (a << 6) + (a >> 2))) * 0xff51afd7ed558ccdull; return (h ^ (h >> 33)) | 1; }
}

/** Every place near the eye where a vehicle can stand. The same place always has the same vehicle, at the same hours. */
void Traffic::Sim::listSpots(const Scene& scene)
{
	spots.clear();
	const Vec2 eye = scene.eye.flat();
	const float reach = settings.radius;
	const auto offRoad = [&](const ParkSpot& p, float room)
	{
		const Vec2 half = halfOf(p.kind), side = leftOf(p.nose);
		for (const Vec2 c : {Vec2{1, 1}, Vec2{1, -1}, Vec2{-1, 1}, Vec2{-1, -1}}) { if (net.gap(p.at.flat() + p.nose * (half.x * c.x) + side * (half.y * c.y), 6) < room) { return false; } }
		return true;
	};

	// Three-wheelers wait for passengers in a row near the junctions.
	for (size_t i = 0; i < net.ranks().size(); ++i)
	{
		const RoadNet::Rank& r = net.ranks()[i];
		if (length(net.spot(r.way, r.s).at.flat() - eye) > reach) { continue; }
		Rng dice(mix(settings.seed, 0x71000 + i));
		for (int k = 0; k < r.places; ++k)
		{
			ParkSpot p;
			p.id = mix(0x7100000 + i, static_cast<uint64_t>(k) + 1);
			p.role = TrafficRole::Waiting;
			p.look = dice.next();
			const float s = r.s - 1.4f - static_cast<float>(k) * 3.05f, wide = halfOf(p.kind).y;
			const bool there = dice.chance(0.8f);
			p.from = dice.range(5, 8.5f);
			p.to = dice.range(18.5f, 23);
			if (s < 2 || !there) { continue; }
			const RoadNet::Spot q = net.spot(r.way, s);
			p.at = net.spot(r.way, s, q.left + wide + 0.05f).at;
			p.nose = turned(angleOf(q.along) + dice.range(-0.05f, 0.05f));
			if (offRoad(p, -0.25f)) { spots.push_back(p); }
		}
	}

	// In front of shops: motorbikes and three-wheelers with the nose to the road, cars along it.
	for (const auto& [key, places] : squares)
	{
		for (size_t i = 0; i < places.size(); ++i)
		{
			const Place& f = places[i];
			if (length(f.at.flat() - eye) > reach) { continue; }
			Rng dice(mix(mix(settings.seed, f.seed), i));
			const Vec2 along = leftOf(f.out);
			const uint64_t id = mix(mix(static_cast<uint64_t>(key.first + 4096) << 16 | static_cast<uint64_t>(key.second + 4096), i), 77);
			if (f.kind == Place::Kind::Gate)
			{
				// In the yard behind it, as far as the house leaves room.
				if (!dice.chance(0.62f)) { continue; }
				ParkSpot p;
				p.id = id;
				p.look = dice.next();
				p.kind = f.depth > 5.3f && dice.chance(0.5f) ? Cars[dice.below(8)] : f.depth > 3.4f && dice.chance(0.4f) ? K::Tuktuk : K::Pulsar;
				const float l = halfOf(p.kind).x;
				if (f.depth < l * 2 + 0.7f) { continue; }
				p.at = f.at + Vec3{f.out.x, 0, f.out.y} * -(l + 0.6f);
				p.nose = turned(angleOf(f.out) + (dice.chance(0.4f) ? Pi : 0) + dice.range(-0.06f, 0.06f));
				p.from = dice.range(15.5f, 19);                // away at work during the day; some stay
				p.to = dice.range(6.5f, 9);
				if (dice.chance(0.35f)) { p.from = 0; p.to = 24; }
				if (offRoad(p, 0.2f)) { spots.push_back(p); }
				continue;
			}
			if (f.kind == Place::Kind::Home || f.kind == Place::Kind::Temple || f.space < 1.9f || !dice.chance(0.55f)) { continue; }
			const bool wide = f.kind == Place::Kind::Supermarket || f.kind == Place::Kind::Office;
			const K kind = f.space > 2.4f && dice.chance(wide ? 0.7f : 0.3f) ? Cars[dice.below(8)] : f.space > 2.9f && dice.chance(0.4f) ? K::Tuktuk : K::Pulsar;
			const bool across = kind == K::Pulsar || kind == K::Tuktuk || (f.space > 6 && dice.chance(0.8f));
			const Vec2 half = halfOf(kind);
			const float step = across ? half.y * 2 + (kind == K::Pulsar ? 0.15f : 0.55f) : half.x * 2 + 0.8f;
			const int fit = std::max(static_cast<int>((f.width - 0.6f) / step), 1), many = std::min(fit, kind == K::Pulsar ? 1 + dice.below(5) : 1 + dice.below(wide ? 5 : 2));
			const float slide = dice.range(-0.5f, 0.5f) * std::max(f.width - static_cast<float>(many) * step, 0.0f), turn = dice.range(-0.3f, 0.3f);
			const float away = across ? std::min(f.space - half.x - 0.1f, half.x + 1.1f) : std::max(half.y + 0.35f, f.space - half.y - 0.15f);
			const bool turnedIn = dice.chance(0.35f), other = dice.chance(0.5f);
			for (int k = 0; k < many; ++k)
			{
				ParkSpot p;
				p.id = mix(id, static_cast<uint64_t>(k) + 5);
				p.look = dice.next();
				p.kind = kind == K::Pulsar || kind == K::Tuktuk ? kind : Cars[dice.below(8)];
				const float x = slide + (static_cast<float>(k) - static_cast<float>(many - 1) / 2) * step, wobble = dice.range(-0.07f, 0.07f);
				const Vec2 at = f.at.flat() + f.out * away + along * x;
				p.at = {at.x, f.at.y, at.y};
				p.nose = turned(angleOf(across ? f.out : other ? along : along * -1.0f) + (across ? turn + (turnedIn ? Pi : 0) : 0) + wobble);
				const float opens = f.kind == Place::Kind::TeaShop ? 6 : 8.3f;
				p.from = opens + dice.range(0, 4);
				p.to = std::min(p.from + dice.range(1.5f, 9), f.kind == Place::Kind::Supermarket ? 21.8f : 19.6f);
				if (offRoad(p, 0.05f)) { spots.push_back(p); }
			}
		}
	}

	// Beside the road, two wheels on the verge. Not near junctions, stops and crossings: even here drivers know that it would block them.
	for (const int e : near)
	{
		const RoadNet::Edge& edge = net.edges()[at_(e)];
		if (edge.elevated || edge.rank > 5 || (edge.rank == 1 && edge.width < 3)) { continue; }
		for (int w = e * 2; w < e * 2 + 2; ++w)
		{
			const RoadNet::Way& way = net.ways()[at_(w)];
			if (!way.lanes || (edge.oneway && way.lanes == 0)) { continue; }
			const float l = net.piece(w).length;
			for (float cell = 0; cell + 22 < l; cell += 22)
			{
				const uint64_t id = mix(0x9000000 + static_cast<uint64_t>(w), static_cast<uint64_t>(cell) + 3);
				Rng dice(mix(settings.seed, id));
				if (!dice.chance(edge.rank >= 4 ? 0.22f : edge.rank == 3 ? 0.18f : 0.10f)) { continue; }
				const float s = cell + dice.range(4, 18);
				if (s < 16 || s > way.stop - 26) { continue; }
				ParkSpot p;
				p.id = id;
				p.look = dice.next();
				const float roll = dice.unit();
				p.kind = roll < 0.34f ? K::Pulsar : roll < 0.62f ? K::Tuktuk : roll < 0.68f && edge.rank >= 3 ? K::Lorry : Cars[dice.below(8)];
				const RoadNet::Spot q = net.spot(w, s);
				const bool back = w & 1;
				const float along = back ? edge.length - way.enter - s : way.enter + s;
				if (!net.verge(e, along, !back).open || length(q.at.flat() - eye) > reach || q.speed < 6) { continue; }
				const auto close = [&](float a, float b, float room) { return std::abs(a - b) < room; };
				if (std::any_of(net.stopsOf(w).begin(), net.stopsOf(w).end(), [&](int k) { return close(net.stops()[at_(k)].s, s, 20); })) { continue; }
				if (std::any_of(net.crossingsOf(e).begin(), net.crossingsOf(e).end(), [&](int k) { return close(net.crossings()[at_(k)].s, along, 12); })) { continue; }
				// A lane keeps room for a car to pass; on the wider roads a third of the vehicle may stand on the asphalt.
				const float half = halfOf(p.kind).y, over = edge.rank <= 2 ? 0 : std::min(half * 0.6f, std::max(q.left + q.right - 2.5f, 0.0f));
				if (edge.rank <= 2 && p.kind != K::Pulsar && edge.width < 4.2f) { continue; }
				p.at = net.spot(w, s, q.left + half + 0.05f - over).at;
				p.nose = turned(angleOf(q.along) + dice.range(-0.04f, 0.04f));
				// Where two carriageways run side by side, the edge of the one can be the middle of the other.
				const Vec2 out = leftOf(q.along);
				if (net.gap(p.at.flat() + out * half, 4) < 0 || net.gap(p.at.flat() - out * half, 4) < -over - 0.3f) { continue; }
				p.from = dice.range(6, 15);
				p.to = p.from + dice.range(1, 7);
				if (edge.rank <= 2 && dice.chance(0.4f)) { p.from = dice.range(16, 20); p.to = dice.range(6, 9); }
				spots.push_back(p);
			}
		}
	}
}

/** Lets parked vehicles come and go where nobody sees it. True when something changed. */
bool Traffic::Sim::park(const Scene& scene, bool first)
{
	bool changed = false;
	if (first || spotsIn <= 0) { listSpots(scene); spotsIn = 3; }
	const Vec2 eye = scene.eye.flat();
	const auto now = [&](const ParkSpot& p) { return p.from <= p.to ? scene.hour >= p.from && scene.hour <= p.to : scene.hour >= p.from || scene.hour <= p.to; };
	std::vector<uint64_t> taken, due;
	for (const ParkSpot& p : spots) { if (now(p)) { due.push_back(p.id); } }
	std::sort(due.begin(), due.end());
	for (size_t i = parked.size(); i-- > 0;)
	{
		const Parked& p = parked[i];
		const float far = length(p.car.at.flat() - eye);
		const bool over = p.spot && !std::binary_search(due.begin(), due.end(), p.spot);
		if (far > settings.radius * 1.5f || ((over || far > settings.radius + 40) && !wouldSee(scene, p.car.at, NearLimit, FarLimit))) { parked.erase(parked.begin() + static_cast<std::ptrdiff_t>(i)); changed = true; continue; }
		taken.push_back(p.spot);
	}
	std::sort(taken.begin(), taken.end());
	int room = settings.parked - static_cast<int>(parked.size());
	if (room <= 0) { return changed; }
	// Nearest first, so that few of them still fill the street one stands in.
	std::vector<std::pair<float, const ParkSpot*>> free;
	for (const ParkSpot& p : spots)
	{
		if (!now(p) || std::binary_search(taken.begin(), taken.end(), p.id)) { continue; }
		const float far = length(p.at.flat() - eye);
		if (!first && wouldSee(scene, p.at, NearLimit, FarLimit)) { continue; }
		free.push_back({far, &p});
	}
	std::sort(free.begin(), free.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first < b.first : a.second->id < b.second->id; });
	for (const auto& [far, p] : free)
	{
		if (room <= 0) { break; }
		const Vec2 half = halfOf(p->kind);
		if (!isFree(p->at.flat(), p->nose, half, p->role == TrafficRole::Waiting ? 0.05f : 0.08f)) { continue; }
		Parked q;
		q.spot = p->id;
		q.half = half;
		TrafficCar& c = q.car;
		c.id = nextId++;
		c.kind = p->kind; c.role = p->role; c.look = p->look;
		c.at = p->at;
		c.heading = angleOf(p->nose);
		c.engine = false;
		c.people = p->role == TrafficRole::Waiting ? 1 : 0;
		if (scene.ground)
		{
			const Vec2 side = leftOf(p->nose) * half.y;
			const float a = scene.ground(p->at.flat() + p->nose * half.x), b = scene.ground(p->at.flat() - p->nose * half.x), l = scene.ground(p->at.flat() + side), r = scene.ground(p->at.flat() - side);
			c.at.y = (a + b + l + r) / 4;
			c.pitch = std::atan((a - b) / (half.x * 2));
			c.roll = std::atan((l - r) / (half.y * 2));
		}
		parked.push_back(q);
		Body b;
		b.at = c.at.flat(); b.along = p->nose; b.half = half; b.y = c.at.y; b.reach = length(half); b.kind = Body::Kind::Parked; b.id = c.id;
		bodies.push_back(b);
		changed = true;
		--room;
	}
	return changed;
}
}
