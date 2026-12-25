// The plants over the real map, with the houses and the street the game gives them. Skipped when the map is not there.
// ORBIT_TREES_ALL=1 takes every square and not one in six. ORBIT_TREES_DUMP="<cx>_<cz>" writes that square for pipeline/unreal/trees_preview.py.
#include "OrbitCore/Building.h"
#include "test_trees_help.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <map>

using namespace trees_test;
namespace fs = std::filesystem;

namespace
{
const fs::path World = "Content/World";

struct Beside { StreetPlaced street; Placed houses; BuildingInfo info; std::vector<Solid> solids; std::vector<Part> parts; };

Beside beside(const Arrays& chunk, const StreetRoads& roads, int cx, int cz)
{
	Beside b;
	b.street = buildStreet({chunk, roads, cx, cz, chunk.bytes("ctrl")});
	const HeightField land{chunk.floats("height")};
	const HeightFn ground = [&land](float x, float z) { return land.at(std::clamp(x, 0.0f, 255.99f), std::clamp(z, 0.0f, 255.99f)); };
	const std::span<const float> rows = chunk.floats("bld");
	for (size_t i = 0; i + Building::Columns <= rows.size(); i += Building::Columns)
	{
		build(Building::read(rows.subspan(i, Building::Columns)), chunk.floats("rects"), chunk.ints("signs"), {static_cast<float>(cx) * ChunkSize, 0, static_cast<float>(cz) * ChunkSize}, ground, BuildingDetail::Full, b.houses, b.info);
	}
	b.solids = b.houses.solids;
	b.solids.insert(b.solids.end(), b.street.solids.begin(), b.street.solids.end());
	b.parts = b.houses.parts;
	b.parts.insert(b.parts.end(), b.street.parts.begin(), b.street.parts.end());
	return b;
}

/** Whether a point lies near the middle of a road, from the lines of the map and not from the picture that the rules and the ground read.
 *  Where a road bends at a junction the picture cuts the corner and the lines do not (up to 4 m), so a few plants may do this. Many mean a wrong axis or corner. */
bool onAsphalt(const StreetRoads& roads, const std::vector<int>& near, Vec2 p)
{
	for (const int i : near)
	{
		const StreetRoads::Edge& e = roads.edges()[static_cast<size_t>(i)];
		if (e.elevated) { continue; }
		const std::span<const Vec3> q = roads.points(e);
		for (size_t k = 1; k < q.size(); ++k)
		{
			const Vec2 a = q[k - 1].flat(), d = q[k].flat() - a;
			if (length(p - (a + d * clamp01(dot(p - a, d) / std::max(dot(d, d), 1e-9f)))) < std::min(0.8f, e.width / 2 - 0.9f)) { return true; }
		}
	}
	return false;
}

/** Whether the ground shows asphalt here: the pixel of the picture itself. */
bool painted(std::span<const uint8_t> ctrl, Vec2 p)
{
	const auto pixel = [](float v) { return static_cast<size_t>(std::clamp(v * 2, 0.0f, 511.0f)); };
	return ctrl[(pixel(p.y) * 512 + pixel(p.x)) * 3] > 136;     // a quarter of a metre inside the edge
}

struct House { Vec2 at, half; float yaw; };
std::vector<House> houses(const Arrays& chunk, Vec2 corner)
{
	std::vector<House> out;
	const std::span<const float> b = chunk.floats("bld"), q = chunk.floats("rects");
	for (size_t i = 0; i + Building::Columns <= b.size(); i += Building::Columns)
	{
		const Building h = Building::read(b.subspan(i, Building::Columns));
		for (int k = h.firstRect; k < h.firstRect + h.rectCount; ++k) { const size_t e = static_cast<size_t>(k) * 4; out.push_back({Vec2{q[e], q[e + 1]} - corner, {q[e + 2], q[e + 3]}, h.angle}); }
	}
	return out;
}

bool within(const House& h, Vec2 p, float by)
{
	const Vec2 x = turned(h.yaw), d = p - h.at;
	return std::abs(dot(d, x)) < h.half.x - by && std::abs(cross(x, d)) < h.half.y - by;
}

void dump(const std::string& key, const Placed& s, const Arrays& chunk, int cx, int cz)
{
	std::ofstream f("../data/work/unreal/trees/scene_" + key + ".json");
	const Vec2 corner{static_cast<float>(cx) * ChunkSize, static_cast<float>(cz) * ChunkSize};
	f << "{\"parts\":[";
	const char* gap = "";
	for (const Part& p : s.parts)
	{
		f << gap << "[\"" << TreeNames[p.id] << "\"," << static_cast<int>(p.range) << ',' << p.at.x << ',' << p.at.y << ',' << p.at.z << ',' << p.yaw << ',' << p.pitch << ',' << p.size.x << ',' << p.size.y << ',' << p.size.z << ','
		  << p.colour.r << ',' << p.colour.g << ',' << p.colour.b << ']';
		gap = ",\n";
	}
	f << "],\n\"grass\":[";
	std::vector<GrassTuft> grass;
	for (int z = 0; z < GrassTiles; ++z) { for (int x = 0; x < GrassTiles; ++x) { growGrass(chunk, cx, cz, x, z, grass); } }
	gap = "";
	for (const GrassTuft& t : grass) { const Color c = t.colour(); f << gap << '[' << static_cast<int>(t.part) << ',' << t.at.x << ',' << t.at.y << ',' << t.at.z << ',' << t.yaw << ',' << t.size << ',' << c.r << ',' << c.g << ',' << c.b << ']'; gap = ","; }
	f << "],\n\"names\":[";
	for (size_t i = 0; i < TreeCount; ++i) { f << (i ? "," : "") << '"' << TreeNames[i] << '"'; }
	f << "],\n\"houses\":[";
	gap = "";
	const HeightField land{chunk.floats("height")};
	const auto level = [&](Vec2 p) { return land.at(std::clamp(p.x, 0.0f, 255.9f), std::clamp(p.y, 0.0f, 255.9f)); };
	for (const House& h : houses(chunk, corner)) { f << gap << '[' << h.at.x << ',' << level(h.at) << ',' << h.at.y << ',' << h.half.x << ',' << h.half.y << ',' << h.yaw << ']'; gap = ","; }
	const auto list = [&](const char* name, auto values) { f << "],\n\"" << name << "\":["; for (size_t i = 0; i < values.size(); ++i) { f << (i ? "," : "") << static_cast<float>(values[i]); } };
	list("walls", chunk.floats("walls"));
	list("height", chunk.floats("height"));
	list("water", chunk.floats("water"));
	list("ctrl", chunk.bytes("ctrl"));
	list("soil", chunk.bytes("soil"));
	f << "],\n\"corner\":[" << corner.x << ',' << corner.y << "]}\n";
}
}

TEST(trees_over_the_real_map)
{
	if (!fs::exists(World / "graph.bin")) { std::printf("  no map here, skipped\n"); return; }
	StreetRoads roads;
	CHECK(roads.read(load((World / "graph.bin").string())));
	std::vector<std::string> keys;
	const char* asked = std::getenv("ORBIT_TREES_DUMP");
	if (asked) { keys.push_back(asked); }
	else { for (const fs::directory_entry& f : fs::directory_iterator(World / "chunks")) { keys.push_back(f.path().stem().string()); } }
	std::sort(keys.begin(), keys.end());

	std::map<std::string, int> wrong, kinds;
	const auto bad = [&](const char* what, const std::string& key, const Part& p) { if (++wrong[what] <= 3) { std::printf("  %s: %s at %.1f %.1f %.1f of %s\n", what, TreeNames[p.id], p.at.x, p.at.y, p.at.z, key.c_str()); } };
	using Clock = std::chrono::steady_clock;
	const auto ms = [](Clock::time_point from) { return std::chrono::duration<double, std::milli>(Clock::now() - from).count(); };
	double slowNear = 0, slowFar = 0, slowGrass = 0, sumGrass = 0, sumNear = 0, sumFar = 0;
	size_t most = 0, mostFar = 0, mostGrass = 0, parts = 0, wanted = 0, stood = 0, onLines = 0, trunksOnLines = 0;
	int done = 0;
	const size_t step = asked || std::getenv("ORBIT_TREES_ALL") ? 1 : 6;     // with the sanitizers a sixth of the map takes long enough
	for (size_t i = 0; i < keys.size(); i += step)
	{
		const std::string& key = keys[i];
		int cx = 0, cz = 0;
		CHECK(std::sscanf(key.c_str(), "%d_%d", &cx, &cz) == 2);
		const Arrays chunk = load((World / "chunks" / (key + ".bin")).string());
		const Vec2 corner{static_cast<float>(cx) * ChunkSize, static_cast<float>(cz) * ChunkSize};
		const Beside b = beside(chunk, roads, cx, cz);
		const TreesInput in{chunk, cx, cz, b.street.hedges, b.info.doors, b.solids, b.parts};

		Clock::time_point start = Clock::now();
		const Placed s = buildTrees(in);
		const double t = ms(start);
		start = Clock::now();
		const Placed distant = buildTreesFar(input(chunk, cx, cz));
		const double tf = ms(start);
		slowNear = std::max(slowNear, t); slowFar = std::max(slowFar, tf); sumNear += t; sumFar += tf;
		++done;
		parts += s.parts.size();
		most = std::max(most, s.parts.size());
		mostFar = std::max(mostFar, distant.parts.size());
		if (asked) { dump(key, s, chunk, cx, cz); }

		const HeightField land{chunk.floats("height")};
		const std::span<const uint8_t> ctrl = chunk.bytes("ctrl");
		const std::span<const float> water = chunk.floats("water");
		std::vector<int> near;
		for (size_t e = 0; e < roads.edges().size(); ++e)
		{
			for (const Vec3& p : roads.points(roads.edges()[e])) { const Vec2 q = p.flat() - corner; if (q.x > -30 && q.y > -30 && q.x < 286 && q.y < 286) { near.push_back(static_cast<int>(e)); break; } }
		}
		const std::vector<House> homes = houses(chunk, corner);
		const std::span<const float> table = chunk.floats("trees");
		for (size_t k = 0; k + 6 <= table.size(); k += 6) { const int kind = static_cast<int>(table[k + 5]); if (kind != 6 && kind != 7) { ++wanted; } }
		size_t light = 0;
		for (const Part& p : s.parts)
		{
			const TreePart id = partOf(p);
			const TreeKind kind = kindOf(id);
			const TreeShape& shape = TreeShapes[p.id];
			const Vec2 at = p.at.flat();
			if (p.set != PartSet::Trees || p.id >= TreeCount) { bad("no such part", key, p); continue; }
			const float over = kind == TreeKind::Wall ? 20.0f : 0.0f;    // a wall may run past the edge of its square
			if (!(at.x >= -over && at.y >= -over && at.x <= ChunkSize + over && at.y <= ChunkSize + over && std::isfinite(p.at.y + p.yaw + p.pitch) && p.size.x > 0.3f && p.size.x < 3 && p.size.y > 0.3f && p.size.y < 3)) { bad("odd place or size", key, p); }
			if (kind == TreeKind::Light) { ++light; continue; }
			++kinds[TreeNames[p.id]];
			if (kind == TreeKind::Wall) { continue; }
			if (kind != TreeKind::Water && painted(ctrl, at)) { bad("on the road", key, p); }
			if (kind != TreeKind::Water && onAsphalt(roads, near, at + corner)) { ++onLines; }
			for (const House& h : homes) { if (within(h, at, 0.05f)) { bad("in a house", key, p); } }
			for (const BuildingInfo::Door& d : b.info.doors)
			{
				const Vec2 x = turned(d.yaw), q = at - d.at.flat();
				const float out = cross(x, q);
				if (std::abs(dot(q, x)) < 0.45f && out > 0 && out < 1.4f && std::abs(d.at.y - p.at.y) < 1.5f) { bad("in a doorway", key, p); }
			}
			const float ground = land.at(at.x, at.y);
			if (kind == TreeKind::Water)
			{
				if (id == TreePart::Reeds) { continue; }          // these also stand in wet fields
				float level = -1000;
				for (int n = 0; n < 4; ++n) { level = std::max(level, water[static_cast<size_t>(std::min(static_cast<int>(at.y / 4) + n / 2, 64) * 65 + std::min(static_cast<int>(at.x / 4) + n % 2, 64))]); }
				if (std::abs(p.at.y - level) > 0.05f) { bad("not on the water", key, p); }
				continue;
			}
			// A pot stands on a porch, a sacred fig on its terrace; the rest is rooted.
			if (kind == TreeKind::Pot ? p.at.y < ground - 0.05f || p.at.y > ground + 2 : id != TreePart::BoTree && p.at.y - (kind == TreeKind::Tree ? shape.below * p.size.y : 0) > ground + (kind == TreeKind::Field ? 0.12f : 0.02f)) { bad("in the air", key, p); }
			if (p.at.y < ground - 1.6f) { bad("below the ground", key, p); }
		}
		stood += light;
		if (light > distant.parts.size()) { ++wrong["more trees near than far"]; }
		for (const Solid& q : s.solids)
		{
			if (painted(ctrl, q.at.flat())) { ++wrong["a trunk on the road"]; }
			if (onAsphalt(roads, near, q.at.flat() + corner)) { ++trunksOnLines; }
		}

		for (int k = 0; k < GrassTiles; ++k)                    // one tile of each row
		{
			std::vector<GrassTuft> grass;
			start = Clock::now();
			growGrass(chunk, cx, cz, (k * 3 + static_cast<int>(i)) % GrassTiles, k, grass);
			const double tg = ms(start);
			slowGrass = std::max(slowGrass, tg); sumGrass += tg;
			mostGrass = std::max(mostGrass, grass.size());
			for (size_t g = 0; g < grass.size(); g += 7)
			{
				const Vec2 at = grass[g].at.flat();
				if (painted(ctrl, at)) { ++wrong["grass on the road"]; }
				for (const House& h : homes) { if (within(h, at, 0.05f)) { ++wrong["grass in a house"]; } }
				if (std::abs(grass[g].at.y - land.at(at.x, at.y)) > 0.15f) { ++wrong["grass in the air"]; }
			}
		}
	}
	CHECK(onLines * 1000 < parts);
	std::printf("  %zu plants and %zu trunks where a road of the graph bends away from its picture\n", onLines, trunksOnLines);
	for (const auto& [what, n] : wrong) { ++failures; std::printf("  %d times: %s\n", n, what.c_str()); }
	std::printf("  %d squares: %.1f parts each, most %zu near and %zu far; %zu big plants from %zu in the table\n", done, static_cast<double>(parts) / done, most, mostFar, stood, wanted);
	std::printf("  near %.1f ms, slowest %.1f; far %.2f ms, slowest %.2f; a tile of grass %.2f ms, slowest %.2f, at most %zu tufts\n", sumNear / done, slowNear, sumFar / done, slowFar, sumGrass / done / GrassTiles, slowGrass, mostGrass);
	for (const auto& [name, n] : kinds) { std::printf("  %s %d", name.c_str(), n); }
	std::printf("\n");
}
