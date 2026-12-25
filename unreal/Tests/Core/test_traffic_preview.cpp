// Writes a log of traffic and people at one place of the real map, for pipeline/unreal/traffic_picture.py. Only runs when it is asked to:
//   ORBIT_TRAFFIC_LOG=<file> [ORBIT_TRAFFIC_AT="x z radius hour rain seconds day"] <the test program> traffic_preview
#include "OrbitCore/Crowd.h"
#include "test_roadnet_help.h"

#include <cstdlib>
#include <sstream>

using namespace orbit;

TEST(traffic_preview)
{
	const char* path = std::getenv("ORBIT_TRAFFIC_LOG");
	if (!path || !net_test::haveMap()) { return; }
	float x = net_test::ClockJunction.x, z = net_test::ClockJunction.y, radius = 110, hour = 17.5f, rain = 0, seconds = 180;
	int day = 2;
	if (const char* where = std::getenv("ORBIT_TRAFFIC_AT")) { std::istringstream(where) >> x >> z >> radius >> hour >> rain >> seconds >> day; }
	const net_test::Watch reading;
	RoadNet net = net_test::realNet({x, z}, 420);
	std::printf("  network %.0f ms\n", reading.ms());
	TrafficSettings settings;
	settings.most = 120;
	settings.parked = 60;
	settings.radius = 320;
	Traffic traffic(net, settings);
	Crowd crowd(net, {150, 14, 130, 1});
	std::ofstream out(path);
	out << "area " << x << ' ' << z << ' ' << radius << '\n';
	const auto cell = [](float v) { return static_cast<int>(std::floor(v / ChunkSize)); };
	for (int cz = cell(z - 420); cz <= cell(z + 420); ++cz)
	{
		for (int cx = cell(x - 420); cx <= cell(x + 420); ++cx)
		{
			const Arrays a = net_test::square(cx, cz);
			std::vector<Place> places = placesOf(a);
			traffic.addSquare(cx, cz, places);
			crowd.addSquare(cx, cz, places, {}, fieldsOf(cx, cz, a));
			const std::span<const float> b = a.floats("bld"), r = a.floats("rects");
			for (size_t i = 0; i + 19 <= b.size(); i += 19)
			{
				for (size_t k = static_cast<size_t>(b[i + 10]) * 4; k + 4 <= std::min(r.size(), (static_cast<size_t>(b[i + 10]) + static_cast<size_t>(b[i + 11])) * 4); k += 4)
				{
					out << "house " << r[k] << ' ' << r[k + 1] << ' ' << r[k + 2] << ' ' << r[k + 3] << ' ' << b[i + 3] << '\n';
				}
			}
		}
	}
	std::vector<int> near;
	net.edgesNear({x, z}, radius * 1.6f, near);
	for (const int e : near)
	{
		out << "road " << net.edges()[static_cast<size_t>(e)].width << ' ' << net.edges()[static_cast<size_t>(e)].rank;
		for (const Vec3& p : net.line(e)) { out << ' ' << p.x << ' ' << p.z; }
		out << '\n';
	}
	for (const RoadNet::Crossing& c : net.crossings()) { if (length(c.at.flat() - Vec2{x, z}) < radius * 1.6f) { out << "crossing " << c.at.x << ' ' << c.at.z << ' ' << c.along.x << ' ' << c.along.y << ' ' << net.edges()[static_cast<size_t>(c.edge)].width << ' ' << c.zebra << '\n'; } }
	for (const RoadNet::Stop& s : net.stops()) { if (length(s.at.flat() - Vec2{x, z}) < radius * 1.6f) { out << "stop " << s.at.x << ' ' << s.at.z << '\n'; } }

	Scene scene;
	scene.eye = {x, 60, z};
	scene.hour = hour;
	scene.rain = rain;
	scene.day = day;
	double worst = 0, all = 0;
	int steps = 0;
	const float dt = 1.0f / 60;
	for (float t = 0; t < seconds; t += dt, ++steps)
	{
		scene.clock = t;
		const net_test::Watch watch;
		traffic.step(dt, scene, crowd.users());
		const double ms = watch.ms();
		crowd.step(dt, scene, traffic.cars(), {});
		if (steps) { worst = std::max(worst, ms); all += ms; }
		if (steps % 12) { continue; }
		out << "time " << t << '\n';
		for (size_t w = 0; w < net.ways().size(); ++w)
		{
			const RoadNet::Way& way = net.ways()[w];
			if (way.turn < 0) { continue; }
			const RoadNet::Spot q = net.spot(static_cast<int>(w), way.stop);
			out << "light " << q.at.x << ' ' << q.at.z << ' ' << RoadNet::light(way.turn, way.ahead, t) << '\n';
		}
		for (const TrafficCar& c : traffic.cars())
		{
			const Vec3 size = vehicle::shape(c.kind).size;
			out << "car " << c.id << ' ' << static_cast<int>(c.kind) << ' ' << static_cast<int>(c.role) << ' ' << c.at.x << ' ' << c.at.z << ' ' << c.heading << ' ' << size.z << ' ' << size.x << ' ' << c.speed << ' '
				<< c.brake << ' ' << c.left << ' ' << c.right << ' ' << static_cast<int>(c.horn) << ' ' << c.doors << '\n';
		}
		for (const CrowdPerson& p : crowd.people()) { out << "person " << p.id << ' ' << static_cast<int>(p.kind) << ' ' << p.at.x << ' ' << p.at.z << ' ' << p.heading << ' ' << p.speed << ' ' << static_cast<int>(p.act) << ' ' << p.look % 8 << ' ' << p.open << '\n'; }
	}
	const Traffic::Figures f = traffic.figures();
	std::printf("  step %.3f ms, worst %.3f; %d driving of %d, longest still %.0f s, %u overtakes, %u backed, %u removed\n", all / steps, worst, f.driving, f.wanted, static_cast<double>(f.longestStill), f.overtakes, f.backed, f.removedStuck);
}
