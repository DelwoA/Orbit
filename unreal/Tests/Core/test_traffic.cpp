#include "OrbitCore/Traffic.h"
#include "test_roadnet_help.h"

#include <map>

using namespace orbit;
using net_test::Town;

namespace
{
size_t at_(int i) { return static_cast<size_t>(i); }
Vec2 half(vehicle::Kind k) { const Vec3 s = vehicle::shape(k).size; return {s.z / 2, s.x / 2}; }

int overlaps(std::span<const TrafficCar> cars)
{
	int many = 0;
	for (size_t a = 0; a < cars.size(); ++a)
	{
		for (size_t b = a + 1; b < cars.size(); ++b)
		{
			if (std::abs(cars[a].at.x - cars[b].at.x) > 13 || std::abs(cars[a].at.z - cars[b].at.z) > 13 || std::abs(cars[a].at.y - cars[b].at.y) > 3) { continue; }
			const bool meet = boxesMeet(cars[a].at.flat(), turned(cars[a].heading), half(cars[a].kind), cars[b].at.flat(), turned(cars[b].heading), half(cars[b].kind), -0.02f);
			if (meet) { ++many; std::printf("  %u and %u overlap at %.1f %.1f\n", cars[a].id, cars[b].id, static_cast<double>(cars[a].at.x), static_cast<double>(cars[a].at.z)); }
		}
	}
	return many;
}

Scene noon() { Scene s; s.eye = {0, 20, 0}; s.hour = 17.5f; s.day = 2; return s; }

TrafficCar carAt(Vec2 p, Vec2 along, vehicle::Kind kind = vehicle::Kind::Sedan)
{
	TrafficCar c;
	c.kind = kind;
	c.at = {p.x, 0, p.y};
	c.heading = angleOf(along);
	return c;
}

/** An empty town: only what a test puts into it. */
TrafficSettings none() { TrafficSettings s; s.most = 0; s.parked = 0; return s; }
}

TEST(traffic_keeps_left_and_stops_at_red)
{
	const RoadNet net = net_test::cross(true).net();
	TrafficSettings settings;
	settings.most = 40;
	Traffic traffic(net, settings);
	Scene scene = noon();
	std::map<uint32_t, Vec2> before;
	int right = 0, all = 0, red = 0, through = 0;
	for (int i = 0; i < 6000; ++i)
	{
		scene.clock = static_cast<float>(i) * 0.05f;
		traffic.step(0.05f, scene, {});
		for (const TrafficCar& c : traffic.cars())
		{
			const Vec2 p = c.at.flat() + turned(c.heading) * half(c.kind).x;
			// On a straight part, well away from the junction.
			if (c.speed > 3 && length(p) > 30)
			{
				const Vec2 along = std::abs(p.x) > std::abs(p.y) ? Vec2{p.x, 0} : Vec2{0, p.y};
				++all;
				right += dot(p - along, leftOf(turned(c.heading))) < 0;
			}
			// The bumper goes over the stop line.
			const auto old = before.find(c.id);
			if (old != before.end() && std::abs(p.x) < 30 && std::abs(p.y) < 30)
			{
				for (int w = 0; w < static_cast<int>(net.ways().size()); ++w)
				{
					const RoadNet::Way& way = net.ways()[at_(w)];
					if (way.turn < 0) { continue; }
					const RoadNet::Spot line = net.spot(w, way.stop);
					const float a = dot(old->second - line.at.flat(), line.along), b = dot(p - line.at.flat(), line.along);
					if (a > 0.3f || b <= 0.3f || std::abs(dot(p - line.at.flat(), leftOf(line.along))) > 2.5f || dot(turned(c.heading), line.along) < 0.8f) { continue; }
					++through;
					red += RoadNet::light(way.turn, way.ahead, scene.clock) == 0 && RoadNet::light(way.turn, way.ahead, scene.clock - 2) == 0;
				}
			}
			before[c.id] = p;
		}
	}
	std::printf("  %d over the line, %d at red; %.1f%% on the right half\n", through, red, 100.0 * right / std::max(all, 1));
	CHECK(through > 60);
	CHECK(red == 0);
	CHECK(all > 1000 && right * 25 < all);                    // overtaking
}

TEST(traffic_a_bus_leaves_its_stop)
{
	net_test::Town t;
	t.road({{-600, 0}, {600, 0}}, 5, 9.6f, 50);
	const RoadNet net = t.net();
	CHECK(!net.stops().empty());
	Traffic traffic(net, none());
	int stood = 0, left = 0;
	for (int n = 0; n < 6; ++n)
	{
		traffic.clear();
		Scene scene = noon();
		TrafficCar bus = carAt({-280, -2.4f}, {1, 0}, vehicle::Kind::Bus);
		bus.role = TrafficRole::Bus;
		traffic.step(0.05f, scene, {});
		const uint32_t id = traffic.put(bus);
		CHECK(id != 0);
		bool doors = false;
		for (int i = 0; i < 1600 && traffic.find(id); ++i)
		{
			traffic.step(0.05f, scene, {});
			const TrafficCar* c = traffic.find(id);
			if (!c) { break; }
			if (c->doors) { CHECK(c->speed < 0.2f && c->stop >= 0); }
			stood += c->doors && !doors;
			left += !c->doors && doors;
			doors = c->doors;
		}
	}
	CHECK(stood >= 3);
	CHECK(left == stood);
}

TEST(traffic_stops_for_a_person_and_goes_round_a_vehicle_left_on_the_road)
{
	net_test::Town t;
	t.road({{-400, 0}, {400, 0}}, 4, 8.6f, 45);
	const RoadNet net = t.net();
	const Scene scene = noon();
	{
		Traffic traffic(net, none());
		traffic.step(0.05f, scene, {});
		const uint32_t id = traffic.put(carAt({-100, -2.1f}, {1, 0}));
		RoadUser player;
		player.kind = RoadUser::Kind::Player;
		player.at = {0, 0, -2.1f};
		for (int i = 0; i < 600; ++i) { traffic.step(0.05f, scene, {&player, 1}); }
		const TrafficCar* c = traffic.find(id);
		CHECK(c && c->speed < 0.1f && c->at.x < -2.4f && c->at.x > -12);
	}
	Traffic traffic(net, none());
	traffic.step(0.05f, scene, {});
	const uint32_t id = traffic.put(carAt({-100, -2.1f}, {1, 0}));
	RoadUser wreck;
	wreck.kind = RoadUser::Kind::Vehicle;
	wreck.at = {0, 0, -2.1f};
	wreck.half = {2.2f, 0.9f};
	float furthest = -100;
	for (int i = 0; i < 800; ++i)
	{
		traffic.step(0.05f, scene, {&wreck, 1});
		const TrafficCar* c = traffic.find(id);
		if (!c) { break; }
		furthest = std::max(furthest, c->at.x);
		CHECK(!boxesMeet(c->at.flat(), turned(c->heading), half(c->kind), wreck.at.flat(), {1, 0}, wreck.half));
	}
	CHECK(furthest > 40);
}

TEST(traffic_taken_out_and_put_back)
{
	const RoadNet net = net_test::cross(false).net();
	TrafficSettings settings;
	settings.most = 20;
	Traffic traffic(net, settings);
	const Scene scene = noon();
	for (int i = 0; i < 40; ++i) { traffic.step(0.05f, scene, {}); }
	uint32_t id = 0;
	for (const TrafficCar& c : traffic.cars()) { if (c.role == TrafficRole::Ordinary && c.speed > 4) { id = c.id; } }
	TrafficCar car;
	CHECK(traffic.take(id, &car));
	CHECK(!traffic.find(id) && !traffic.take(id) && !traffic.take(0));
	const uint32_t back = traffic.put(car);
	CHECK(back != 0 && back != id);
	CHECK(traffic.put(car) == 0);                             // there is one already
	const Vec3 from = car.at;
	for (int i = 0; i < 60 && traffic.find(back); ++i) { traffic.step(0.05f, scene, {}); }
	const TrafficCar* c = traffic.find(back);
	CHECK(c && length((c->at - from).flat()) > 3);
	// In a garden it stays where it is put.
	const uint32_t garden = traffic.put(carAt({60, 60}, {0, 1}));
	for (int i = 0; i < 60; ++i) { traffic.step(0.05f, scene, {}); }
	const TrafficCar* g = traffic.find(garden);
	CHECK(g && g->role == TrafficRole::Parked && g->speed == 0 && std::abs(g->at.x - 60) < 0.01f);
}

TEST(traffic_knows_who_is_about_to_be_hit)
{
	const auto user = [](Vec2 at, Vec2 speed, vehicle::Kind kind, float y = 0) { RoadUser u; u.at = {at.x, y, at.y}; u.speed = speed; u.half = half(kind); return u; };
	const Vec2 lorry = half(vehicle::Kind::Lorry), bike = half(vehicle::Kind::Pulsar), car = half(vehicle::Kind::Sedan);
	const RoadUser comes = user({0, 0}, {10, 0}, vehicle::Kind::Lorry);
	const auto ahead = [&](float metres, float y = 0) { return user({lorry.x + bike.x + metres, 0}, {}, vehicle::Kind::Pulsar, y); };
	CHECK(willHit(comes, ahead(1), 0.15f) && willHit(ahead(1), comes, 0.15f));
	CHECK(!willHit(comes, ahead(3), 0.15f));                                   // there is still time
	CHECK(!willHit(comes, ahead(1, 6), 0.15f));                                // on the bridge above
	CHECK(!willHit(comes, user({lorry.x + bike.x + 1, 0}, {10, 0}, vehicle::Kind::Pulsar), 0.15f));       // goes as fast
	CHECK(!willHit(user({0, 0}, {15, 0}, vehicle::Kind::Sedan), user({0, 2 * car.y + 0.2f}, {}, vehicle::Kind::Sedan), 0.15f));       // passes close by
	CHECK(!willHit(user({0, 0}, {-4, 0}, vehicle::Kind::Sedan), user({2 * car.x - 0.05f, 0}, {}, vehicle::Kind::Sedan), 0.15f));      // backs away after a touch
	// At full speed after a long frame it does not jump over a motorbike that stands across the road.
	RoadUser across = user({12, 0}, {}, vehicle::Kind::Pulsar);
	across.heading = Pi / 2;
	CHECK(willHit(user({0, 0}, {40, 0}, vehicle::Kind::Sedan), across, 0.4f));
}

TEST(traffic_nothing_comes_or_goes_in_view_and_the_same_seed_gives_the_same)
{
	const RoadNet net = net_test::cross(false).net();
	TrafficSettings settings;
	settings.most = 40;
	settings.radius = 250;
	Traffic a(net, settings), b(net, settings);
	Scene scene = noon();
	scene.look = {1, 0};
	std::map<uint32_t, Vec3> here;
	for (int i = 0; i < 4000; ++i)
	{
		scene.clock = static_cast<float>(i) * 0.05f;
		a.step(0.05f, scene, {});
		b.step(0.05f, scene, {});
		std::map<uint32_t, Vec3> now;
		for (const TrafficCar& c : a.cars()) { now[c.id] = c.at; }
		if (i)
		{
			for (const auto& [id, at] : now) { if (!here.count(id)) { CHECK(!wouldSee(scene, at, 60, 140)); } }
			for (const auto& [id, at] : here) { if (!now.count(id)) { CHECK(!wouldSee(scene, at, 20, 140)); } }       // 20: one that was stuck behind the camera
		}
		here = std::move(now);
	}
	CHECK(a.cars().size() > 10 && a.cars().size() == b.cars().size());
	for (size_t i = 0; i < std::min(a.cars().size(), b.cars().size()); ++i) { CHECK(a.cars()[i].id == b.cars()[i].id && a.cars()[i].at.x == b.cars()[i].at.x && a.cars()[i].at.z == b.cars()[i].at.z); }
}

TEST(traffic_drives_out_of_the_map_and_into_it)
{
	const RoadNet::Area map{{-250, -250}, {120, 250}};
	const RoadNet net = net_test::cross(false).net(&map);
	TrafficSettings settings;
	settings.most = 40;
	Traffic traffic(net, settings);
	Scene scene = noon();
	scene.look = {1, 0};                                      // the player looks at the place where the road leaves
	std::map<uint32_t, float> last;
	std::map<uint32_t, bool> seen;
	int out = 0, in = 0;
	for (int i = 0; i < 6000; ++i)
	{
		scene.clock = static_cast<float>(i) * 0.05f;
		traffic.step(0.05f, scene, {});
		std::map<uint32_t, float> now;
		for (const TrafficCar& c : traffic.cars())
		{
			if (c.role == TrafficRole::Parked) { continue; }
			CHECK(net_test::isIn(map, c.at.flat() + turned(c.heading) * half(c.kind).x, 0.5f));
			CHECK(c.at.x < 90 || c.speed > 1 || c.heading > 1 || c.heading < -1 || i < 100);          // nobody waits at the edge to get out
			now[c.id] = c.at.x;
			if (!seen[c.id]) { seen[c.id] = true; in += i > 20 && c.at.x > 100; }
		}
		for (const auto& [id, x] : last) { out += !now.contains(id) && x > 100; }
		last = std::move(now);
	}
	std::printf("  %d drove out in five minutes, %d came in\n", out, in);
	CHECK(out > 10 && in > 10);
}

TEST(traffic_is_thin_at_night)
{
	const RoadNet net = net_test::cross(false).net();
	Traffic traffic(net);
	Scene scene = noon();
	traffic.step(0.05f, scene, {});
	const int busy = traffic.figures().driving;
	traffic.clear();
	scene.hour = 2;
	traffic.step(0.05f, scene, {});
	CHECK(busy > 10 && traffic.figures().driving * 5 < busy);
	for (const TrafficCar& c : traffic.cars()) { CHECK(c.lamps || c.role == TrafficRole::Parked || c.role == TrafficRole::Waiting); }
}

TEST(traffic_turns_round_in_a_dead_end_shorter_than_a_vehicle)
{
	Town t;
	for (int k = -4; k < 4; ++k)
	{
		const float x = static_cast<float>(k) * 40;
		t.road({{x, 0}, {x + 40, 0}}, 2, 5.4f, 40);
		t.road({{x, 0}, {x, k % 2 ? 4.0f : -6.0f}}, 2, 5.4f, 40);
	}
	const RoadNet net = t.net();
	for (uint64_t seed = 1; seed <= 4; ++seed)
	{
		TrafficSettings settings;
		settings.most = 30;
		settings.parked = 0;
		settings.seed = seed;
		Traffic traffic(net, settings);
		Scene scene = noon();
		for (int i = 0; i < 6000; ++i) { scene.clock = static_cast<float>(i) * 0.05f; traffic.step(0.05f, scene, {}); }
		CHECK(traffic.figures().driving > 0 && traffic.figures().longestStill < 60);
	}
}

/** An hour at the busiest junction of the real map: a quarter of an hour at each of four times of the day. */
TEST(traffic_an_hour_at_the_clock_tower)
{
	if (!net_test::haveMap()) { return; }
	const Vec2 eye = net_test::ClockJunction;
	const RoadNet net = net_test::realNet(eye, 420);
	TrafficSettings settings;
	settings.most = 120;
	settings.parked = 60;
	settings.radius = 320;
	const auto cell = [](float v) { return static_cast<int>(std::floor(v / ChunkSize)); };
	int touching = 0;
	// In the fifth one two stood nose to nose for 14 minutes at the mouth of a narrow road, until whoever came in could back out over the junction again.
	// In the last one two on the junction stood in each other's way, and each took the other for the end of the queue at the light.
	for (const auto& [hour, seed] : {std::pair{7.5f, 7}, {12.0f, 12}, {17.5f, 17}, {21.0f, 21}, {17.5f, 24}, {7.5f, 24}})
	{
		settings.seed = static_cast<uint64_t>(seed);
		Traffic traffic(net, settings);
		for (int cz = cell(eye.y - 420); cz <= cell(eye.y + 420); ++cz) { for (int cx = cell(eye.x - 420); cx <= cell(eye.x + 420); ++cx) { traffic.addSquare(cx, cz, placesOf(net_test::square(cx, cz))); } }
		Scene scene;
		scene.eye = {eye.x, 20, eye.y};
		scene.hour = hour;
		scene.day = 2;
		std::map<uint32_t, bool> came;
		double speed = 0;
		int64_t seen = 0, moving = 0;
		for (int i = 0; i < 18000; ++i)
		{
			scene.clock = static_cast<float>(i) * 0.05f;
			traffic.step(0.05f, scene, {});
			if (i % 20) { continue; }
			touching += overlaps(traffic.cars());
			for (const TrafficCar& c : traffic.cars())
			{
				if (c.role == TrafficRole::Parked || c.role == TrafficRole::Waiting) { continue; }
				++seen; speed += static_cast<double>(std::abs(c.speed)); moving += std::abs(c.speed) > 0.3f;
				if (length(c.at.flat() - eye) < 40) { came[c.id] = true; }
			}
		}
		const Traffic::Figures f = traffic.figures();
		std::printf("  %.1f h: %d driving, %.1f m/s, %.0f%% moving, %zu through the junction, longest still %.0f s, %u removed\n", static_cast<double>(hour), f.driving, speed / static_cast<double>(seen),
			100.0 * static_cast<double>(moving) / static_cast<double>(seen), came.size(), static_cast<double>(f.longestStill), f.removedStuck);
		CHECK(moving * 2 > seen);
		CHECK(came.size() > (hour > 20 ? 60u : 150u));
		CHECK(f.longestStill < 420);
	}
	CHECK(touching == 0);
}
