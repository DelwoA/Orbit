#include "OrbitCore/Crowd.h"
#include "test_roadnet_help.h"

#include <map>
#include <set>

using namespace orbit;

namespace
{
size_t at_(int i) { return static_cast<size_t>(i); }

Scene afternoon(Vec2 eye = {0, 0}) { Scene s; s.eye = {eye.x, 12, eye.y}; s.hour = 17; s.day = 2; return s; }
RoadUser playerAt(Vec2 p) { RoadUser u; u.id = 1; u.kind = RoadUser::Kind::Player; u.at = {p.x, 0, p.y}; return u; }

/** Fronts of shops along both sides of the main road of net_test::cross(). */
std::vector<Place> shops()
{
	std::vector<Place> out;
	for (int i = 0; i < 24; ++i)
	{
		Place p;
		const bool south = i % 2;
		p.kind = i % 6 == 0 ? Place::Kind::TeaShop : i % 6 == 1 ? Place::Kind::Stall : Place::Kind::Shop;
		p.at = {-130 + static_cast<float>(i) * 11, 0, south ? 9.0f : -9.0f};
		if (std::abs(p.at.x) < 16) { continue; }
		p.out = {0, south ? -1.0f : 1.0f};
		p.width = 5;
		p.space = 4;
		p.seed = static_cast<uint32_t>(i);
		out.push_back(p);
	}
	return out;
}

/** Runs the crowd alone until somebody fits. */
template <class Fits> uint32_t someone(Crowd& crowd, const Scene& scene, Fits&& fits)
{
	for (int i = 0; i < 400; ++i)
	{
		crowd.step(0.05f, scene, {}, {});
		for (const CrowdPerson& p : crowd.people()) { if (!isAnimal(p.kind) && !p.crosses && fits(p)) { return p.id; } }
	}
	return 0;
}
}

TEST(crowd_a_quarter_of_an_hour_at_the_clock_tower)
{
	if (!net_test::haveMap()) { return; }
	const Vec2 eye = net_test::ClockJunction;                 // a bus stop is within reach here
	const RoadNet net = net_test::realNet(eye, 420);
	TrafficSettings t;
	t.most = 90;
	Traffic traffic(net, t);
	CrowdSettings c;
	c.most = 150;
	Crowd crowd(net, c);
	const auto cell = [](float v) { return static_cast<int>(std::floor(v / ChunkSize)); };
	for (int cz = cell(eye.y - 350); cz <= cell(eye.y + 350); ++cz)
	{
		for (int cx = cell(eye.x - 350); cx <= cell(eye.x + 350); ++cx)
		{
			const Arrays a = net_test::square(cx, cz);
			traffic.addSquare(cx, cz, placesOf(a));
			crowd.addSquare(cx, cz, placesOf(a), {}, fieldsOf(cx, cz, a));
		}
	}
	Scene scene = afternoon(eye);
	std::map<uint32_t, float> onRoad;                         // seconds without a break
	std::map<uint32_t, CrowdPerson> before;
	std::map<int, int> acts;
	double seen = 0, strayed = 0, ms = 0;
	float worst = 0;
	int hit = 0, popped = 0, jumps = 0, most = 0;
	constexpr int Steps = 18000;
	for (int i = 0; i < Steps; ++i)
	{
		scene.clock = static_cast<float>(i) * 0.05f;
		traffic.step(0.05f, scene, crowd.users());
		const net_test::Watch watch;
		crowd.step(0.05f, scene, traffic.cars(), {});
		ms += watch.ms();
		std::map<uint32_t, CrowdPerson> now;
		most = std::max(most, crowd.figures().people);
		for (const CrowdPerson& p : crowd.people())
		{
			now[p.id] = p;
			const auto old = before.find(p.id);
			if (old == before.end()) { popped += i > 0 && !p.door && wouldSee(scene, p.at, 28, 90); }
			else if (p.act != Act::Fly) { jumps += length((p.at - old->second.at).flat()) > 0.6f; }
			if (isAnimal(p.kind)) { continue; }
			if (i % 10 == 0) { ++acts[static_cast<int>(p.act)]; }
			++seen;
			float& road = onRoad[p.id];
			road = net.gap(p.at.flat(), 3) < -0.7f && !p.crosses ? road + 0.05f : 0;
			strayed += road > 0;
			worst = std::max(worst, road);
			if (road > 20 && road < 20.06f) { const RoadNet::Near n = net.nearest(p.at.flat()); std::printf("  t%.0f: %u, act %d, is on the road at %.1f %.1f, rank %d, %.1f from the middle of %.1f, speed %.2f\n", i * 0.05, p.id, static_cast<int>(p.act), static_cast<double>(p.at.x), static_cast<double>(p.at.z),
				net.edges()[at_(n.edge)].rank, static_cast<double>(n.off), static_cast<double>(net.edges()[at_(n.edge)].width), static_cast<double>(p.speed)); }
			if (i % 5) { continue; }
			for (const TrafficCar& car : traffic.cars())
			{
				if (std::abs(car.speed) < 1.5f || length((car.at - p.at).flat()) > 9) { continue; }
				const Vec3 size = vehicle::shape(car.kind).size;
				if (boxesMeet(p.at.flat(), {1, 0}, {0.12f, 0.12f}, car.at.flat(), turned(car.heading), {size.z / 2, size.x / 2})) { ++hit; }
			}
		}
		before = std::move(now);
	}
	const Crowd::Figures f = crowd.figures();
	std::printf("  %d people, step %.3f ms; %.2f%% of the time on the road without crossing, longest %.1f s; %u crossed, %u boarded, %u got out, %u served, %u jumped aside, %d touched by a moving vehicle\n", most, ms / Steps,
		100 * strayed / seen, static_cast<double>(worst), f.crossed, f.boarded, f.alighted, f.served, f.jumped, hit);
	std::printf("  acts:"); for (const auto& [a, n] : acts) { std::printf(" %d:%d", a, n); } std::printf("\n");
	CHECK(most > 60);
	CHECK(strayed < seen * 0.02);
	CHECK(worst < 25);
	CHECK(popped == 0);
	CHECK(jumps == 0);
	CHECK(hit < 12);
	CHECK(f.crossed > 20 && f.served > 10);      // whether a bus stops where people wait is chance: buses have a test of their own
	CHECK(traffic.figures().longestStill < 300);
}

TEST(crowd_gets_on_and_off_a_bus)
{
	const RoadNet net = net_test::cross(false).net();
	CHECK(!net.stops().empty());
	int id = 0;
	for (int k = 0; k < static_cast<int>(net.stops().size()); ++k) { if (length(net.stops()[at_(k)].at.flat()) < length(net.stops()[at_(id)].at.flat())) { id = k; } }
	const RoadNet::Stop& stop = net.stops()[at_(id)];
	Crowd crowd(net);
	Scene scene = afternoon(stop.at.flat());
	const RoadNet::Spot q = net.spot(stop.way, stop.s, 0.6f);
	TrafficCar bus;
	bus.id = 7;
	bus.kind = vehicle::Kind::Bus;
	bus.role = TrafficRole::Bus;
	bus.at = q.at;
	bus.heading = angleOf(q.along);
	bus.stop = id;
	for (int i = 0; i < 12000; ++i)
	{
		// A bus every two minutes that stands for fifteen seconds.
		const int t = i % 2400;
		bus.doors = t > 2100;
		if (t == 0) { ++bus.id; }
		crowd.step(0.05f, scene, t > 2080 ? std::span<const TrafficCar>(&bus, 1) : std::span<const TrafficCar>{}, {});
	}
	std::printf("  %u got on, %u got off\n", crowd.figures().boarded, crowd.figures().alighted);
	CHECK(crowd.figures().boarded >= 2 && crowd.figures().alighted >= 2);
}

TEST(crowd_nobody_goes_to_a_door_behind_a_wall)
{
	const RoadNet net = net_test::cross(false).net();
	CrowdSettings settings;
	settings.animals = 0;
	const Scene scene = afternoon();
	const auto served = [&](std::span<const Solid> walls)
	{
		Crowd crowd(net, settings);
		std::vector<Place> west, east;
		for (const Place& p : shops()) { (p.at.x < 0 ? west : east).push_back(p); }
		(void)west;
		std::vector<Place> here;
		for (const Place& p : east) { if (p.at.z > 0) { here.push_back(p); } }
		crowd.addSquare(0, 0, here, walls);
		for (int i = 0; i < 6000; ++i) { crowd.step(0.05f, scene, {}, {}); }
		return crowd.figures().served;
	};
	Solid wall;
	wall.at = {70, 1, 6.6f};
	wall.half = {75, 1, 0.1f};
	CHECK(served({}) > 0);
	CHECK(served({&wall, 1}) == 0);
}

TEST(crowd_a_person_who_was_hit_lies_and_gets_up)
{
	const RoadNet net = net_test::cross(false).net();
	Crowd crowd(net);
	const Scene scene = afternoon();
	const uint32_t id = someone(crowd, scene, [](const CrowdPerson& p) { return p.act == Act::Walk; });
	CHECK(crowd.knocked(id, {1, 0}, 4));
	CHECK(!crowd.knocked(99999, {1, 0}, 4));
	crowd.step(0.05f, scene, {}, {});
	CHECK(crowd.find(id)->act == Act::Lie);
	const Vec3 there = crowd.find(id)->at + Vec3{1.5f, 0, 0.5f};
	for (int i = 0; i < 100; ++i) { CHECK(crowd.rest(id, there, 1)); crowd.step(0.05f, scene, {}, {}); CHECK(crowd.find(id)->act == Act::Lie); }       // still moving
	CHECK(length((crowd.find(id)->at - there).flat()) < 0.01f);
	bool rose = false, walked = false;
	for (int i = 0; i < 900 && crowd.find(id); ++i)
	{
		crowd.step(0.05f, scene, {}, {});
		const CrowdPerson* p = crowd.find(id);
		if (!p) { break; }
		rose |= p->act == Act::Rise;
		walked |= rose && (p->act == Act::Walk || p->act == Act::Run);
	}
	CHECK(rose && walked);
}

TEST(crowd_a_fight_and_a_flight)
{
	const RoadNet net = net_test::cross(false).net();
	const Scene scene = afternoon();
	bool fought = false, landed = false, fled = false, blocked = false, down = false;
	for (uint64_t seed = 1; seed < 9; ++seed)
	{
		CrowdSettings settings;
		settings.seed = seed;
		Crowd crowd(net, settings);
		const uint32_t id = someone(crowd, scene, [](const CrowdPerson& p) { return p.kind == PersonKind::Man; });
		if (!id) { continue; }
		Vec2 me = crowd.find(id)->at.flat() + Vec2{1.1f, 0};
		const Vec2 start = me;
		crowd.struck(id, {-1, 0}, 8);
		for (int i = 0; i < 500 && crowd.find(id); ++i)
		{
			const RoadUser player = playerAt(me);
			crowd.step(0.05f, scene, {}, {&player, 1});
			const CrowdPerson* p = crowd.find(id);
			if (!p) { break; }
			fought |= p->act == Act::Strike;
			if (p->lands) { landed = true; CHECK(length(p->at.flat() - me) < 1.4f); }
			fled |= p->act == Act::Run && length(p->at.flat() - start) > 12;
			if (i % 40 == 39 && p->act == Act::Guard)
			{
				const Crowd::Blow b = crowd.struck(id, {-1, 0}, 14);
				blocked |= b == Crowd::Blow::Blocked;
				down |= b == Crowd::Blow::Down;
			}
		}
	}
	CHECK(fought && landed && fled && blocked && down);
}

TEST(crowd_runs_from_an_alarm_and_listens_to_the_player)
{
	const RoadNet net = net_test::cross(false).net();
	Crowd crowd(net);
	crowd.addSquare(0, 0, shops());
	const Scene scene = afternoon();
	const uint32_t id = someone(crowd, scene, [](const CrowdPerson& p) { return p.act == Act::Walk && !p.with; });
	const Vec3 eyes = crowd.find(id)->at + Vec3{1.5f, 1.6f, 0};
	CHECK(crowd.spokenTo(id, eyes));
	crowd.step(0.05f, scene, {}, {});
	CHECK(crowd.find(id)->act == Act::Listen && crowd.find(id)->watches && crowd.find(id)->speed == 0);
	std::map<uint32_t, float> far;
	const Vec3 shot{20, 0, 5};
	for (const CrowdPerson& p : crowd.people()) { far[p.id] = length(p.at - shot); }
	crowd.alarm(shot, 60);
	std::set<uint32_t> ran;
	int away = 0, closer = 0;
	for (int i = 0; i < 80; ++i) { crowd.step(0.05f, scene, {}, {}); for (const CrowdPerson& p : crowd.people()) { if (p.act == Act::Run && !isAnimal(p.kind)) { ran.insert(p.id); } } }
	for (const CrowdPerson& p : crowd.people()) { if (ran.count(p.id) && far.count(p.id) && far[p.id] < 60) { (length(p.at - shot) > far[p.id] + 3 ? away : closer) += 1; } }
	std::printf("  %d ran away, %d did not get away\n", away, closer);
	CHECK(away >= 4 && closer * 4 <= away);
}

TEST(crowd_taken_out_and_adopted)
{
	const RoadNet net = net_test::cross(false).net();
	Crowd crowd(net);
	const Scene scene = afternoon();
	const uint32_t id = someone(crowd, scene, [](const CrowdPerson&) { return true; });
	CrowdPerson p;
	CHECK(crowd.take(id, &p) && p.id == id && !crowd.find(id) && !crowd.take(id) && !crowd.take(0));
	const uint32_t driver = crowd.adopt(PersonKind::Man, 42, {40, 0, 1.5f}, 0, Temper::Argues);
	CHECK(crowd.find(driver) && crowd.find(driver)->look == 42);
	const RoadUser player = playerAt({42, 1.5f});
	bool argued = false;
	for (int i = 0; i < 600 && crowd.find(driver); ++i) { crowd.step(0.05f, scene, {}, {&player, 1}); argued |= crowd.find(driver) && crowd.find(driver)->act == Act::Argue; }
	CHECK(argued);
	CHECK(!crowd.find(driver) || net.gap(crowd.find(driver)->at.flat(), 5) > -0.7f || crowd.find(driver)->crosses);      // does not stay in the lane
}

TEST(crowd_fits_the_hour_and_the_day)
{
	const RoadNet net = net_test::cross(false).net();
	const auto count = [&](float hour, int day, bool poya, float rain, auto&& of)
	{
		Crowd crowd(net);
		crowd.addSquare(0, 0, shops());
		Scene scene = afternoon();
		scene.hour = hour; scene.day = day; scene.poya = poya; scene.rain = rain;
		for (int i = 0; i < 200; ++i) { crowd.step(0.05f, scene, {}, {}); }
		int n = 0;
		for (const CrowdPerson& p : crowd.people()) { n += !isAnimal(p.kind) && of(p); }
		return n;
	};
	const auto all = [](const CrowdPerson&) { return true; };
	const auto uniform = [](const CrowdPerson& p) { return p.dress == Dress::School; };
	const auto umbrella = [](const CrowdPerson& p) { return p.open; };
	const auto white = [](const CrowdPerson& p) { return p.dress == Dress::White; };
	CHECK(count(23, 2, false, 0, all) * 5 < count(17, 2, false, 0, all));
	CHECK(count(7.2f, 2, false, 0, uniform) >= 4 && count(7.2f, 5, false, 0, uniform) == 0 && count(7.2f, 2, true, 0, uniform) == 0);
	CHECK(count(17, 2, false, 0.8f, umbrella) >= 5 && count(18, 2, false, 0, umbrella) == 0);
	CHECK(count(9, 2, true, 0, white) >= 4 && count(9, 2, false, 0, white) == 0);
}

TEST(crowd_same_seed_same_people)
{
	const RoadNet net = net_test::cross(false).net();
	Crowd a(net), b(net);
	a.addSquare(0, 0, shops());
	b.addSquare(0, 0, shops());
	const Scene scene = afternoon();
	for (int i = 0; i < 2000; ++i) { a.step(0.05f, scene, {}, {}); b.step(0.05f, scene, {}, {}); }
	CHECK(a.people().size() > 8 && a.people().size() == b.people().size());
	for (size_t i = 0; i < std::min(a.people().size(), b.people().size()); ++i) { CHECK(a.people()[i].id == b.people()[i].id && a.people()[i].at == b.people()[i].at && a.people()[i].act == b.people()[i].act); }
}

TEST(crowd_birds_fly_up_and_come_down_again)
{
	const RoadNet net = net_test::cross(false).net();
	CrowdSettings settings;
	settings.most = 0;
	settings.animals = 40;
	Crowd crowd(net, settings);
	crowd.addSquare(0, 0, {}, {}, {{30, 0, 30}, {60, 0, 60}});
	Scene scene = afternoon();
	scene.hour = 9;
	crowd.step(0.05f, scene, {}, {});
	uint32_t bird = 0;
	for (const CrowdPerson& p : crowd.people()) { if (p.kind == PersonKind::Egret) { bird = p.id; } }
	CHECK(bird != 0);
	if (!bird) { return; }
	const RoadUser player = playerAt(crowd.find(bird)->at.flat() + Vec2{3, 0});
	float highest = 0;
	bool down = false;
	for (int i = 0; i < 1200 && crowd.find(bird); ++i)
	{
		crowd.step(0.05f, scene, {}, {&player, 1});
		const CrowdPerson* p = crowd.find(bird);
		if (!p) { break; }
		highest = std::max(highest, p->at.y);
		down |= highest > 2 && p->act == Act::Peck;
	}
	CHECK(highest > 2 && down);
}
