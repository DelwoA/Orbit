#include "test_trees_help.h"

#include <filesystem>
#include <map>

using namespace trees_test;

namespace
{
constexpr float Road = 100, Half = 3;                         // a road from north to south
float edge(Vec2 p) { return std::abs(p.x - Road) - Half; }

/** Trees everywhere in the table, also on the road and in the house. */
Square town()
{
	Square s;
	s.paint(0, edge);
	s.house({130, 100}, {6, 5});
	int k = 0;
	for (float z = 8; z < 250; z += 9) { for (float x = 8; x < 250; x += 9) { s.tree({x, z}, 4 + static_cast<float>(k % 14), k % 9); ++k; } }
	return s;
}

float outside(Vec2 p, Vec2 at, Vec2 half) { return std::max(std::abs(p.x - at.x) - half.x, std::abs(p.y - at.y) - half.y); }
}

TEST(trees_every_name_has_a_model)
{
	const std::filesystem::path models = "../data/work/unreal/trees";
	if (!std::filesystem::exists(models / "trees.json")) { std::printf("  no models here, skipped\n"); return; }
	for (const char* name : TreeNames) { if (!std::filesystem::exists(models / (std::string(name) + ".glb"))) { ++failures; std::printf("  no model for %s\n", name); } }
}

TEST(trees_light_versions_stand_in_the_order_of_the_trees)
{
	for (size_t i = 0; i < TreeCount; ++i)
	{
		const TreePart p = static_cast<TreePart>(i);
		CHECK(TreeShapes[i].height > 0 && TreeShapes[i].reach[11] > 0);
		if (hasLight(p)) { CHECK(std::string(TreeNames[i]) + "Far" == TreeNames[static_cast<size_t>(lightOf(p))]); }
		if (hasLight(p)) { CHECK(std::abs(TreeShapes[i].height / TreeShapes[static_cast<size_t>(lightOf(p))].height - 1) < 0.2f); }
	}
}

TEST(trees_not_on_the_road_nor_in_a_house)
{
	const Square s = town();
	const Arrays a = s.arrays();
	const Placed out = buildTrees(input(a));
	int big = 0;
	for (const Part& p : out.parts)
	{
		const TreeShape& shape = TreeShapes[p.id];
		const Vec2 at = p.at.flat();
		if (hasLight(partOf(p)))
		{
			++big;
			CHECK(edge(at) > shape.trunk * p.size.y);
			CHECK(outside(at, {130, 100}, {6, 5}) > shape.trunk * p.size.y);
			// A bus passes below the branches.
			for (int k = 0; k < 12; ++k) { if (shape.height * p.size.y * static_cast<float>(k + 1) / 12 < 4.5f) { CHECK(edge(at) >= shape.reach[k] * p.size.x - 0.3f); } }
		}
		else { CHECK(edge(at) > 0); CHECK(outside(at, {130, 100}, {6, 5}) > 0); }
	}
	CHECK(big > 300);
	CHECK(!out.solids.empty());
	for (const Solid& b : out.solids) { CHECK(edge(b.at.flat()) > b.half.x); }
}

TEST(trees_stand_in_the_ground_on_a_slope)
{
	Square s = town();
	s.shape([](float x, float z) { return 10 + x * 0.3f + z * 0.15f; });
	const Arrays a = s.arrays();
	const HeightField land{a.floats("height")};
	int seen = 0;
	for (const Part& p : buildTrees(input(a)).parts)
	{
		if (!hasLight(partOf(p))) { continue; }
		++seen;
		const TreeShape& shape = TreeShapes[p.id];
		const float foot = p.at.y - shape.below * p.size.y, r = shape.trunk * p.size.x;
		for (int k = 0; k < 8; ++k)
		{
			const Vec2 q = p.at.flat() + turned(static_cast<float>(k) * Pi / 4) * r;
			CHECK(foot < land.at(q.x, q.y));                    // no light below the trunk on the low side
		}
		CHECK(p.at.y > land.at(p.at.x, p.at.z) - 1.5f);         // and not sunk away either
	}
	CHECK(seen > 200);
}

TEST(trees_are_the_same_every_time_and_from_far_away)
{
	const Square s = town();
	const Arrays a = s.arrays();
	const Placed one = buildTrees(input(a)), two = buildTrees(input(a)), distant = buildTreesFar(input(a));
	CHECK(one.parts.size() == two.parts.size());
	for (size_t i = 0; i < std::min(one.parts.size(), two.parts.size()); ++i) { CHECK(same(one.parts[i], two.parts[i])); }
	std::vector<Part> light;
	for (const Part& p : one.parts) { if (p.range == Range::Far) { light.push_back(p); } }
	CHECK(light.size() == distant.parts.size());
	for (size_t i = 0; i < std::min(light.size(), distant.parts.size()); ++i) { CHECK(same(light[i], distant.parts[i])); }
	CHECK(distant.solids.empty());
}

TEST(trees_fill_what_the_satellite_sees_as_wood)
{
	const auto crowned = [](uint8_t cover)
	{
		Square s;
		s.paint(0, edge);
		s.cover(0, cover);
		s.tree({40, 40}, 12, 2);
		const Arrays a = s.arrays();
		const Placed out = buildTrees(input(a)), distant = buildTreesFar(input(a));
		std::vector<Vec3> crowns;                             // where, and how wide
		for (const Part& p : out.parts) { if (hasLight(partOf(p))) { crowns.push_back({p.at.x, TreeShapes[p.id].reach[11] * p.size.x, p.at.z}); } }
		CHECK(distant.parts.size() == crowns.size());
		int under = 0, all = 0;
		for (float z = 6; z < 250; z += 4)
		{
			for (float x = 6; x < 250; x += 4)
			{
				if (edge({x, z}) < 5) { continue; }
				++all;
				for (const Vec3& c : crowns) { if (length(Vec2{x, z} - c.flat()) < c.y) { ++under; break; } }
			}
		}
		return static_cast<float>(under) / static_cast<float>(all);
	};
	const float none = crowned(0), half = crowned(128), full = crowned(255);
	std::printf("  %.0f%% under trees where the satellite sees none, %.0f%% at half, %.0f%% at full\n", 100 * none, 100 * half, 100 * full);
	CHECK(none < 0.02f);
	CHECK(half > 0.30f && half < 0.75f);
	CHECK(full > 0.75f);
}

TEST(trees_leave_doors_free_and_put_pots_beside_them)
{
	int pots = 0;
	for (int k = 0; k < 12; ++k)                              // not every house has pots
	{
		Square s = town();
		const float x = 130 + static_cast<float>(k) * 0.7f;
		s.bld[0] = s.rects[0] = x;
		s.cover(0, 200);
		const Arrays a = s.arrays();
		const std::vector<BuildingInfo::Door> doors{{{x, 10.15f, 95}, Pi, true}};        // looks north
		TreesInput in = input(a);
		in.doors = doors;
		for (const Part& p : buildTrees(in).parts)
		{
			const Vec2 d = p.at.flat() - Vec2{x, 95};
			if (kindOf(partOf(p)) == TreeKind::Pot) { ++pots; CHECK(d.y < 0); }
			CHECK(!(std::abs(d.x) < 0.55f && d.y < 0 && d.y > -1.8f));
		}
	}
	CHECK(pots > 6);
}

TEST(trees_nothing_from_a_damaged_square)
{
	const Arrays none;
	CHECK(buildTrees(input(none)).parts.empty());
	CHECK(buildTreesFar(input(none)).parts.empty());
	std::vector<GrassTuft> grass;
	growGrass(none, 0, 0, 0, 0, grass);
	const Arrays a = Square().arrays();
	growGrass(a, 0, 0, 8, 0, grass);
	growGrass(a, 0, 0, 0, -1, grass);
	CHECK(grass.empty());
}

TEST(trees_rice_only_in_paddies_and_level_with_the_ground)
{
	Square s;
	s.cover(1, 255);
	s.paint(0, edge);
	const Arrays a = s.arrays();
	std::map<TreePart, int> rice;
	for (int c = 0; c < 6; ++c)
	{
		for (const Part& p : buildTrees(input(a, c * 3, c)).parts)
		{
			if (kindOf(partOf(p)) != TreeKind::Field) { continue; }
			++rice[partOf(p)];
			CHECK(edge(p.at.flat()) > 1.5f);
			CHECK_NEAR(p.at.y, 10, 0.05);
		}
	}
	CHECK(rice.size() >= 2);
	const Arrays dry = town().arrays();
	for (const Part& p : buildTrees(input(dry)).parts) { CHECK(kindOf(partOf(p)) != TreeKind::Field); }
}

TEST(trees_water_plants_only_in_water)
{
	Square s;
	s.shape([](float x, float) { return x < 128 ? 10.0f : 8.0f; });
	for (float& w : s.water) { w = 9.2f; }
	const Arrays a = s.arrays();
	int seen = 0;
	for (const Part& p : buildTrees(input(a)).parts)
	{
		if (kindOf(partOf(p)) != TreeKind::Water) { continue; }
		++seen;
		CHECK(p.at.x > 124);
		if (partOf(p) != TreePart::Reeds) { CHECK_NEAR(p.at.y, 9.2, 0.02); }
	}
	CHECK(seen > 100);
}

TEST(trees_grass_not_on_asphalt_nor_in_a_house)
{
	Square s = town();
	s.house({112, 16}, {4, 4});
	s.paint(2, [](Vec2 p) { return outside(p, {112, 28}, {3, 3}); });
	const Arrays a = s.arrays();
	std::vector<GrassTuft> grass, again;
	growGrass(a, 0, 0, 3, 0, grass);
	growGrass(a, 0, 0, 3, 0, again);
	CHECK(grass.size() > 800 && grass.size() <= 5000);
	CHECK(grass.size() == again.size() && std::memcmp(grass.data(), again.data(), grass.size() * sizeof(GrassTuft)) == 0);
	for (const GrassTuft& t : grass)
	{
		const Vec2 p = t.at.flat();
		CHECK(edge(p) > 0);
		CHECK(outside(p, {112, 16}, {4, 4}) > 0);
		CHECK(outside(p, {112, 28}, {3, 3}) > -0.1f);
		CHECK(p.x >= 96 && p.x <= 128 && p.y >= 0 && p.y <= 32);
		CHECK_NEAR(t.at.y, 10, 0.05);
		CHECK(kindOf(static_cast<TreePart>(t.part)) == TreeKind::Grass);
	}
}

TEST(trees_first_tenth_of_the_grass_is_spread_over_the_tile)
{
	const Arrays a = Square().arrays();
	std::vector<GrassTuft> grass;
	growGrass(a, 0, 0, 2, 2, grass);
	CHECK(grass.size() > 2000);
	int count[16] = {};
	const size_t tenth = grass.size() / 10;
	for (size_t i = 0; i < tenth; ++i) { ++count[static_cast<int>((grass[i].at.x - 64) / 8) + 4 * static_cast<int>((grass[i].at.z - 64) / 8)]; }
	for (const int n : count) { CHECK(n > static_cast<int>(tenth) / 40); }
}
