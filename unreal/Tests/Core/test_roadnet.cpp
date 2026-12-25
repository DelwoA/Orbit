#include "OrbitCore/RoadNet.h"
#include "test_roadnet_help.h"

using namespace orbit;
using net_test::Town;

namespace
{
size_t at_(int i) { return static_cast<size_t>(i); }
int wayAt(const RoadNet& n, Vec2 p, Vec2 along)
{
	int way = -1;
	float s = 0, off = 0;
	return n.nearestWay(p, angleOf(along), way, s, off) ? way : -1;
}
}

TEST(roadnet_lanes_lie_on_the_left)
{
	const RoadNet n = net_test::cross(false).net();
	for (int w = 0; w < static_cast<int>(n.ways().size()); ++w)
	{
		if (!n.ways()[at_(w)].lanes) { continue; }
		for (const RoadNet::Point& p : n.pointsOf(w))
		{
			const RoadNet::Near near = n.nearest(p.at.flat());
			const float off = dot(p.at.flat() - near.at.flat(), leftOf(p.along));
			CHECK(off > 0.5f && off < n.edgeOf(w).width / 2);
		}
	}
}

TEST(roadnet_turns_join_without_a_jump_and_none_goes_against_a_one_way_street)
{
	Town t = net_test::cross(false);
	const int one = t.road({{0, 0}, {200, 200}}, 3, 6, 40, true);
	const RoadNet n = t.net();
	CHECK(n.ways()[at_(one * 2)].lanes > 0 && n.ways()[at_(one * 2 + 1)].lanes == 0);
	CHECK(n.turns().size() >= 12);
	for (int i = 0; i < static_cast<int>(n.turns().size()); ++i)
	{
		const RoadNet::Turn& u = n.turns()[at_(i)];
		CHECK(n.ways()[at_(u.from)].lanes > 0 && n.ways()[at_(u.to)].lanes > 0);
		if (u.bend == RoadNet::Bend::Back) { continue; }
		const auto a = n.pointsOf(u.from), p = n.pointsOf(n.pieceOfTurn(i)), b = n.pointsOf(u.to);
		CHECK(length(a.back().at.flat() - p.front().at.flat()) < 0.3f && length(b.front().at.flat() - p.back().at.flat()) < 0.3f);
		for (size_t k = 1; k < p.size(); ++k) { CHECK(dot(p[k].along, p[k - 1].along) > 0.7f); }
	}
}

TEST(roadnet_the_smaller_road_gives_way_and_crossing_greens_never_meet)
{
	const RoadNet n = net_test::cross(false).net();
	const int main = wayAt(n, {-60, -2}, {1, 0}), side = wayAt(n, {2, -60}, {0, 1});
	CHECK(main >= 0 && side >= 0);
	bool found = false;
	for (const RoadNet::Turn& t : n.turnsOf(side))
	{
		for (const RoadNet::Clash& c : n.clashes(t))
		{
			const RoadNet::Turn& o = n.turns()[at_(c.turn)];
			if (o.from != main || o.bend != RoadNet::Bend::Straight || t.bend != RoadNet::Bend::Straight) { continue; }
			found = true;
			CHECK(c.first == RoadNet::First::Theirs);
		}
	}
	CHECK(found);
	for (float t = 0; t < 60; t += 0.25f) { CHECK(RoadNet::light(0, 12, t) == 0 || RoadNet::light(1, 12, t) == 0); }
}

TEST(roadnet_routes_obey_one_way_streets_and_say_where_to_turn)
{
	Town t;
	t.road({{0, 0}, {200, 0}}, 4, 7, 45, true);
	t.road({{200, 0}, {200, 150}}, 4, 7, 45);
	t.road({{200, 150}, {0, 150}}, 4, 7, 45);
	t.road({{0, 150}, {0, 0}}, 4, 7, 45);
	const RoadNet n = t.net();
	const RoadNet::Route with = n.route({40, 0}, {160, 0}), against = n.route({160, 0}, {40, 0});
	CHECK(with.found && with.length < 130);
	CHECK(against.found && against.length > 400);
	CHECK(!against.steps.empty());
	for (const int p : against.pieces) { if (!n.isTurn(p)) { CHECK(n.ways()[at_(p)].lanes > 0); } }
	CHECK(!n.route({40, 0}, {9000, 9000}).found);
}

TEST(roadnet_a_goal_far_beside_the_road_gets_the_same_way_as_one_on_it)
{
	// Two ways lead to the end of a lane. Which one is quicker changes with the speed of the first, and a goal in the fields behind the lane changes nothing.
	int first = 0, second = 0;
	for (float speed = 20; speed <= 90; speed += 1)
	{
		Town t;
		t.road({{-500, -300}, {-300, -300}}, 4, 7, 45);
		t.road({{-300, -300}, {0, 0}}, 4, 7, speed);
		t.road({{-300, -300}, {0, -300}}, 4, 7, 45);
		t.road({{0, -300}, {0, 0}}, 4, 7, 100);
		t.road({{0, 0}, {0, 40}}, 4, 7, 100);
		const RoadNet n = t.net();
		const RoadNet::Route on = n.route({-450, -300}, {0, 40}), beside = n.route({-450, -300}, {0, 430});
		CHECK(on.found && beside.found);
		CHECK(std::abs(on.seconds - beside.seconds) < 0.1f);
		(on.length < 640 ? first : second)++;
	}
	CHECK(first > 5 && second > 5);
}

TEST(roadnet_ends_where_the_map_ends)
{
	Town t = net_test::cross(true);
	t.road({{150, 150}, {250, 150}}, 2, 5, 30);               // wholly outside
	t.road({{-60, 60}, {-60, 140}, {-20, 140}, {-20, 60}}, 2, 5, 30);        // out and in again
	t.road({{96, 50}, {140, 50}}, 1, 3, 20);                  // four metres of it are inside
	const RoadNet::Area map{{-100, -100}, {100, 100}};
	const RoadNet n = t.net(&map);
	CHECK(n.edges().size() == 6);
	int ends = 0;
	for (int e = 0; e < static_cast<int>(n.edges().size()); ++e) { for (const Vec3& p : n.line(e)) { CHECK(net_test::isIn(map, p.flat())); } }
	for (const RoadNet::Junction& j : n.junctions()) { ends += j.leaves && j.legs == 1; }
	CHECK(ends == 6);
	for (int e = 0; e < 4; ++e) { CHECK(std::abs(n.edges()[static_cast<size_t>(e)].length - 100) < 0.1f); }
	// Whoever drives to the edge does not turn round there, and the light in the middle still stands where it stood.
	for (const RoadNet::Way& w : n.ways()) { CHECK(!n.junctions()[static_cast<size_t>(w.to)].leaves || (w.lanes > 0 && w.turns == 0)); }
	const RoadNet whole = net_test::cross(true).net();
	for (const int way : {0, 3, 4, 7})
	{
		const RoadNet::Way &a = n.ways()[static_cast<size_t>(way)], &b = whole.ways()[static_cast<size_t>(way)];
		CHECK(a.turn == b.turn && a.turn >= 0);
		CHECK(std::abs((n.piece(way).length - a.stop) - (whole.piece(way).length - b.stop)) < 0.1f);
	}
	CHECK(n.route({-90, 3}, {3, 90}).found);
	const RoadNet::Area nowhere{{900, 900}, {1000, 1000}};
	RoadNet none;
	CHECK(!none.read(t.graph(), &nowhere) && none.edges().empty());
}

TEST(roadnet_damaged_tables_give_no_roads)
{
	Town t = net_test::cross(false);
	t.edges[2] = 1 << 20;                                     // its points begin far behind the end of the table
	RoadNet n;
	CHECK(!n.read(t.graph()));
	CHECK(n.edges().empty());
	CHECK(!n.read(Arrays{}));
	CHECK(n.nearest({0, 0}).edge < 0 && !n.route({0, 0}, {10, 0}).found);
}

TEST(roadnet_of_the_real_map)
{
	if (!net_test::haveMap()) { return; }
	const Arrays graph = net_test::load(net_test::World / "graph.bin");
	RoadNet n;
	const net_test::Watch reading;
	CHECK(n.read(graph, &net_test::Map));
	CHECK(reading.ms() < 4000);                               // with sanitizers; about 0.1 s without
	CHECK(n.edges().size() > 6500);                           // the file has 9,800, a quarter of them outside the map
	for (int e = 0; e < static_cast<int>(n.edges().size()); ++e) { for (const Vec3& p : n.line(e)) { CHECK(net_test::isIn(net_test::Map, p.flat())); } }
	int stuck = 0, lanes = 0;
	for (const RoadNet::Way& w : n.ways()) { lanes += w.lanes > 0; stuck += w.lanes > 0 && w.turns == 0; }
	std::printf("  %zu links, %d ways, %d without a way on, %.0f ms\n", n.edges().size(), lanes, stuck, reading.ms());
	CHECK(stuck < lanes / 50);
	const RoadNet::Route r = n.route(net_test::ClockTower, {-354, 103});
	CHECK(r.found && r.length > 2000 && r.length < 5000 && r.seconds > 100);
	for (size_t i = 1; i < r.line.size(); ++i) { CHECK(length((r.line[i] - r.line[i - 1]).flat()) < 30); }
}
