#include "street_help.h"

using namespace orbit;
using P = StreetPart;

namespace
{
/** A road of rank 5, 9.6 m wide, from west to east through the square, and a lane that comes in from the south at x 128. */
StreetTown town(float slope = 0)
{
	StreetTown t;
	for (int z = 0; z < 65; ++z) { for (int x = 0; x < 65; ++x) { t.height.push_back(10 + slope * static_cast<float>(x) * 4); } }
	t.road({{-60, 100}, {128, 100}}, 5, 9.6f);
	t.road({{128, 100}, {316, 100}}, 5, 9.6f);
	t.road({{128, 100}, {128, 316}}, 2, 5.4f);
	return t;
}

int count(const StreetPlaced& s, P id)
{
	int n = 0;
	for (const Part& p : s.parts) { n += p.id == static_cast<uint16_t>(id); }
	return n;
}
const Part* first(const StreetPlaced& s, P id)
{
	for (const Part& p : s.parts) { if (p.id == static_cast<uint16_t>(id)) { return &p; } }
	return nullptr;
}
}

TEST(street_walls_reach_the_ground_and_keep_their_height_on_a_slope)
{
	StreetTown t = town(0.12f);
	for (int i = 0; i < 15; ++i) { t.wall({10 + 2.0f * static_cast<float>(i), 105.55f}, {12 + 2.0f * static_cast<float>(i), 105.55f}, 1, 1.6f, 7); }
	const StreetPlaced s = t.build();
	int bodies = 0;
	for (const Part& p : s.parts)
	{
		if (p.id != static_cast<uint16_t>(P::WallPlaster)) { continue; }
		++bodies;
		for (const float x : {-0.5f, 0.0f, 0.5f})
		{
			const Vec3 low = place(p, {x, 0, 0}), high = place(p, {x, 1, 0});
			const float g = 10 + 0.12f * low.x;
			CHECK(low.y < g - 0.05f);
			CHECK(high.y > g + 1.0f && high.y < g + 2.2f);
		}
	}
	CHECK(bodies >= 8);
}

TEST(street_a_gate_is_closed_by_leaves_and_its_walls_stop_at_its_pillars)
{
	StreetTown t = town();
	for (int i = 0; i < 10; ++i) { if (i != 4 && i != 5) { t.wall({20 + 2.0f * static_cast<float>(i), 105.55f}, {22 + 2.0f * static_cast<float>(i), 105.55f}, 1, 1.6f, 7); } }
	t.gate({30, 105.55f}, 0, 1.6f, 7);
	const StreetPlaced s = t.build();
	CHECK(count(s, P::GateLeafSheet) + count(s, P::GateLeafBars) + count(s, P::GateLeafHalf) == 2 || count(s, P::GateSliding) == 1);
	for (const Part& p : s.parts)
	{
		if (p.id != static_cast<uint16_t>(P::WallPlaster)) { continue; }
		CHECK(place(p, {0.5f, 0, 0}).x < 28.3f || place(p, {-0.5f, 0, 0}).x > 31.7f);
	}
}

TEST(street_a_gate_moves_away_from_a_pole_that_stands_before_it)
{
	StreetTown t = town();
	for (int i = 0; i < 20; ++i) { if (i != 9 && i != 10) { t.wall({10 + 2.0f * static_cast<float>(i), 105.55f}, {12 + 2.0f * static_cast<float>(i), 105.55f}, 1, 1.6f, 7); } }
	t.gate({30, 105.55f}, 0, 1.6f, 7);
	t.pole({30.4f, 106.1f}, 9.2f);
	const StreetPlaced s = t.build();
	int hinges = 0;
	for (const Part& p : s.parts)
	{
		const std::string name = StreetNames[p.id];
		if (name.rfind("GateLeaf", 0) != 0 && name != "GateSliding") { continue; }
		const float middle = name == "GateSliding" ? p.at.x : p.at.x + (hinges++ ? -1.8f : 1.8f);
		CHECK(std::abs(middle - 30.4f) > 1.9f);
		CHECK(std::abs(middle - 30.4f) < 4.0f);
	}
	CHECK(hinges == 2 || count(s, P::GateSliding) == 1);
}

TEST(street_arms_and_lamps_of_a_pole_reach_over_the_road)
{
	for (const float side : {-1.0f, 1.0f})
	{
		StreetTown t = town();
		t.pole({60, 100 + side * 6.1f}, 9.2f, side);
		const StreetPlaced s = t.build();
		CHECK(s.lights.size() == 1);
		if (s.lights.empty()) { continue; }
		CHECK(std::abs(s.lights[0].at.z - 100) < 5.2f);
		CHECK(s.lights[0].at.y > 16 && s.lights[0].at.y < 18);
	}
}

TEST(street_wires_go_from_pole_to_pole_and_never_through_a_hill)
{
	StreetTown t = town();
	for (int z = 0; z < 65; ++z) { for (int x = 0; x < 65; ++x) { t.height[static_cast<size_t>(z * 65 + x)] = 10 + 4 * std::exp(-std::pow(static_cast<float>(x) * 4 - 80, 2.0f) / 200); } }
	t.pole({62, 106.1f}, 9.2f);
	t.pole({98, 106.1f}, 9.2f);
	t.wire({62, 106.1f}, {98, 106.1f}, 9.2f);
	const StreetPlaced s = t.build();
	int street = 0;
	const HeightField land{t.height};
	for (const Curve& c : s.curves)
	{
		if (c.kind == Curve::Kind::Stay) { continue; }
		++street;
		CHECK(std::abs(c.from.x - 62) < 0.6f && std::abs(c.to.x - 98) < 0.6f);
		for (int i = 0; i <= 32; ++i) { const Vec3 p = c.at(static_cast<float>(i) / 32); CHECK(p.y > land.at(p.x, p.z) + 2.5f); }
	}
	CHECK(street >= 5);
}

TEST(street_a_house_wire_ends_at_the_house)
{
	StreetTown t = town();
	t.pole({62, 106.1f}, 7.6f);
	t.houseWire({62, 106.1f}, 7.6f, {70, 12.9f, 115});
	const StreetPlaced s = t.build();
	CHECK(s.curves.size() == 1);
	if (!s.curves.empty()) { CHECK(length(s.curves[0].to - Vec3{70, 12.9f, 115}) < 0.01f); }
}

TEST(street_traffic_lights_stand_on_the_left_and_face_the_drivers)
{
	StreetTown t = town();
	t.lights = {120, 10, 100, 0, 9.6f, 1, 17};                    // travelling east
	const StreetPlaced s = t.build();
	const Part* post = first(s, P::TrafficPost);
	const Part* head = first(s, P::TrafficHead);
	CHECK(post && head);
	if (!post || !head) { return; }
	CHECK(post->at.z < 95.0f);                                    // left of someone who goes east is north
	const Vec3 front = place(*head, {0, 0, 1}) - head->at;
	CHECK(front.x < -0.9f);
	const Vec3 arm = place(*first(s, P::TrafficArm), {1, 0, 0});
	CHECK(arm.z > 95.5f && arm.z < 100.5f);
	int red = 0, green = 0, countdown = 0;
	for (const Signal& g : s.signals)
	{
		CHECK(g.turn == 1 && g.ahead == 17);
		CHECK(s.parts[static_cast<size_t>(g.part)].id == static_cast<uint16_t>(g.lens == Signal::Lens::Countdown ? P::TrafficCountdown : P::TrafficLens));
		red += g.lens == Signal::Lens::Red; green += g.lens == Signal::Lens::Green; countdown += g.lens == Signal::Lens::Countdown;
	}
	CHECK(red == 2 && green == 2 && countdown == 1);
	const auto lens = [&](Signal::Lens l) { for (const Signal& g : s.signals) { if (g.lens == l) { return s.parts[static_cast<size_t>(g.part)].at.y; } } return 0.0f; };
	CHECK(lens(Signal::Lens::Red) > lens(Signal::Lens::Amber) && lens(Signal::Lens::Amber) > lens(Signal::Lens::Green));
	for (const PaintVertex& p : s.paint) { if (p.kind == PaintVertex::Kind::StopLine) { CHECK(p.at.z < 100 && p.at.z > 95.2f); } }        // only the half of those who wait
}

TEST(street_a_bus_shelter_opens_to_the_road_and_its_sign_faces_the_buses)
{
	StreetTown t = town();
	t.stops = {60, 10, 100 + 4.8f + 2.1f, -Pi / 2};               // south of the road, so for buses that go west
	const StreetPlaced s = t.build();
	const Part* shelter = first(s, P::BusShelter);
	const Part* sign = first(s, P::BusStopSign);
	CHECK(shelter && sign);
	if (!shelter || !sign) { return; }
	CHECK(place(*shelter, {0, 0, 1}).z < shelter->at.z - 0.9f);
	CHECK(place(*sign, {0, 0, 1}).x > sign->at.x + 0.9f);
}

TEST(street_junctions_in_a_row_are_announced_once)
{
	StreetTown t;
	for (int i = 0; i < 65 * 65; ++i) { t.height.push_back(10); }
	const std::vector<float> x = {-60, 150, 170, 190, 316};        // three side roads, 20 m apart
	for (size_t i = 0; i + 1 < x.size(); ++i) { t.road({{x[i], 100}, {x[i + 1], 100}}, 5, 9.6f); }
	for (size_t i = 1; i + 1 < x.size(); ++i) { t.road({{x[i], 100}, {x[i], 316}}, 3, 6); }
	const StreetPlaced s = t.build();
	int east = 0, west = 0;
	for (const Part& p : s.parts)
	{
		const P id = static_cast<P>(p.id);
		if (id < P::SignCrossroads || id > P::SignSideRoadRight || std::abs(p.at.z - 100) > 8) { continue; }
		(place(p, {0, 0, 1}).x < p.at.x ? east : west) += 1;       // it faces those who go east, or west
	}
	CHECK(east == 1 && west == 1);
}

TEST(street_drains_and_kerbs_follow_the_slope_beside_the_road)
{
	StreetTown t = town(0.08f);
	for (int i = 0; i < 24; ++i) { t.house({10 + 10.0f * static_cast<float>(i), 88}, {4, 4}, 1); t.house({10 + 10.0f * static_cast<float>(i), 113}, {4, 4}, 1); }
	const StreetPlaced s = t.build();
	int n = 0;
	for (const Part& p : s.parts)
	{
		const std::string name = StreetNames[p.id];
		if (name.rfind("Kerb", 0) != 0 && name.rfind("Drain", 0) != 0 && name.rfind("Pavers", 0) != 0) { continue; }
		++n;
		for (const float z : {-1.5f, 1.5f}) { const Vec3 q = place(p, {0, 0, z}); CHECK_NEAR(q.y, 10 + 0.08f * q.x, 0.03f); }
		const float near = std::abs(place(p, {0, 0, 0}).z - 100), farther = std::abs(place(p, {-0.1f, 0, 0}).z - 100);
		CHECK(farther > near && near > 4.75f);                     // its road side looks at the road
	}
	CHECK(n > 60);
	CHECK(count(s, P::Pavers) + count(s, P::PaversWorn) > 20);
}

TEST(street_no_stall_or_post_box_stands_between_two_carriageways)
{
	StreetTown t;
	for (int i = 0; i < 65 * 65; ++i) { t.height.push_back(10); }
	t.road({{-60, 100}, {316, 100}}, 5, 8, true);
	t.road({{316, 113}, {-60, 113}}, 5, 8, true);                  // 5 m of land between the two
	for (int i = 0; i < 24; ++i) { t.house({10 + 10.0f * static_cast<float>(i), 86}, {4, 4}, 1); t.house({10 + 10.0f * static_cast<float>(i), 127}, {4, 4}, 1); }
	const StreetPlaced s = t.build();
	int outside = 0;
	for (const Part& p : s.parts)
	{
		const P id = static_cast<P>(p.id);
		if (id != P::LotteryBooth && id != P::FruitStall && id != P::KottuCart && id != P::Dustbin && id != P::Crates && id != P::CoconutStall && id != P::PostBox && id != P::Chair) { continue; }
		CHECK(p.at.z < 100 || p.at.z > 113);
		outside += p.at.z < 100 || p.at.z > 113;
	}
	CHECK(outside >= 5);
}

TEST(street_stalls_keep_off_the_road_and_away_from_gates)
{
	StreetTown t = town();
	for (int i = 0; i < 24; ++i) { t.house({10 + 10.0f * static_cast<float>(i), 86}, {4, 4}, 1); t.house({10 + 10.0f * static_cast<float>(i), 115}, {4, 4}, 1); }
	for (int i = 0; i < 6; ++i) { t.gate({20 + 40.0f * static_cast<float>(i), 107}, 0, 1.6f, i); }
	const StreetPlaced s = t.build();
	int stalls = 0;
	for (const Part& p : s.parts)
	{
		const std::string name = StreetNames[p.id];
		if (name != "LotteryBooth" && name != "FruitStall" && name != "KottuCart" && name != "Dustbin" && name != "Crates" && name != "CoconutStall") { continue; }
		++stalls;
		CHECK(std::abs(p.at.z - 100) > 5.1f);
		for (int i = 0; i < 6; ++i) { CHECK(std::abs(p.at.x - (20 + 40.0f * static_cast<float>(i))) > 1.9f || p.at.z < 100 || p.at.z > 109); }
	}
	CHECK(stalls > 4);
}

TEST(street_looks_the_same_every_time)
{
	StreetTown t = town(0.03f);
	for (int i = 0; i < 24; ++i) { t.house({10 + 10.0f * static_cast<float>(i), 86}, {4, 4}, 1); }
	t.pole({62, 106.1f}, 9.2f);
	const StreetPlaced a = t.build(), b = t.build();
	CHECK(a.parts.size() == b.parts.size() && a.curves.size() == b.curves.size() && a.solids.size() == b.solids.size());
	for (size_t i = 0; i < std::min(a.parts.size(), b.parts.size()); ++i)
	{
		CHECK(a.parts[i].id == b.parts[i].id && a.parts[i].at == b.parts[i].at && a.parts[i].yaw == b.parts[i].yaw && a.parts[i].colour == b.parts[i].colour && a.parts[i].seed == b.parts[i].seed);
	}
}

TEST(street_from_far_has_poles_and_walls_only)
{
	StreetTown t = town();
	for (int i = 0; i < 15; ++i) { t.wall({10 + 2.0f * static_cast<float>(i), 105.55f}, {12 + 2.0f * static_cast<float>(i), 105.55f}, 1, 1.6f, 7); }
	t.pole({62, 106.1f}, 9.2f);
	const StreetPlaced s = t.build(true);
	CHECK(count(s, P::PoleTall) + count(s, P::PoleRound) == 1);
	CHECK(count(s, P::WallPlaster) >= 1 && count(s, P::WallPlaster) <= 4);
	CHECK(s.parts.size() < 6 && s.solids.empty() && s.curves.empty());
}

TEST(street_without_any_data_stays_empty)
{
	const Arrays none;
	const StreetRoads roads;
	CHECK(buildStreet({none, roads, 0, 0, {}}).parts.empty());
	StreetRoads broken;
	StreetTown t = town();
	t.edges[1] = 999;                                             // a node that does not exist
	CHECK(!broken.read(t.graph()));
	CHECK(broken.near(0, 0).empty());
}
