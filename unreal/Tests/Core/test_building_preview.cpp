// Writes the buildings round a place of the real map for pipeline/unreal/kit_preview.py. Only when asked:
//   ORBIT_BUILDING_SCENE="scene.json -2321 -545 110" unreal/Scripts/test_core.sh building_preview
// The numbers are the place in world metres and how far to go round it. Everything in the scene is in world metres.
#include "check.h"
#include "test_building_help.h"

#include <cstdlib>
#include <map>
#include <sstream>

using namespace orbit;

TEST(building_preview)
{
	const char* wish = std::getenv("ORBIT_BUILDING_SCENE");
	if (!wish) { return; }
	std::istringstream words(wish);
	std::string file, far;
	float px = 0, pz = 0, reach = 100;
	words >> file >> px >> pz >> reach >> far;
	const BuildingDetail detail = far == "far" ? BuildingDetail::Far : BuildingDetail::Full;
	std::ofstream f(file);
	CHECK(f.good());

	std::map<std::pair<int, int>, Arrays> chunks;
	const auto chunkOf = [&](int cx, int cz) -> const Arrays&
	{
		auto [it, fresh] = chunks.try_emplace({cx, cz});
		if (fresh) { building_test::load(building_test::chunkFile(cx, cz), it->second); }
		return it->second;
	};
	const auto index = [](float v) { return static_cast<int>(std::floor(v / ChunkSize)); };
	const auto height = [&](float x, float z)
	{
		const int cx = index(x), cz = index(z);
		return HeightField{chunkOf(cx, cz).floats("height")}.at(x - static_cast<float>(cx) * ChunkSize, z - static_cast<float>(cz) * ChunkSize);
	};

	f << "{\"names\": [";
	for (size_t i = 0; i < KitCount; ++i) { f << (i ? ", \"" : "\"") << KitNames[i] << '"'; }
	f << "],\n\"parts\": [";
	std::ostringstream boards, trees, walls;
	bool first = true;
	size_t houses = 0, parts = 0;
	for (int cz = index(pz - reach); cz <= index(pz + reach); ++cz)
	{
		for (int cx = index(px - reach); cx <= index(px + reach); ++cx)
		{
			const Arrays& a = chunkOf(cx, cz);
			const Vec3 corner{static_cast<float>(cx) * ChunkSize, 0, static_cast<float>(cz) * ChunkSize};
			const HeightFn ground = [&](float x, float z) { return height(x + corner.x, z + corner.z); };
			const std::span<const float> rows = a.floats("bld"), rects = a.floats("rects"), t = a.floats("trees"), w = a.floats("walls");
			for (size_t r = 0; r + Building::Columns <= rows.size(); r += Building::Columns)
			{
				const Building b = Building::read(rows.subspan(r, Building::Columns));
				if (std::hypot(b.at.x - px, b.at.z - pz) > reach) { continue; }
				Placed out;
				BuildingInfo info;
				build(b, rects, a.ints("signs"), corner, ground, detail, out, info);
				for (const BuildingInfo::Gate& g : info.gates) { out.parts.push_back(g.open); }
				++houses;
				parts += out.parts.size();
				for (const Part& p : out.parts)
				{
					f << (first ? "\n[" : ",\n[") << p.id;
					first = false;
					for (const float v : {p.at.x + corner.x, p.at.y, p.at.z + corner.z, p.yaw, p.pitch, p.size.x, p.size.y, p.size.z, p.colour.r, p.colour.g, p.colour.b, p.wear, p.seed, p.extra}) { f << ", " << v; }
					f << ']';
				}
				for (const BuildingInfo::Board& q : info.boards)
				{
					const int sign = q.sign >= 0 ? q.sign : static_cast<int>(b.seed % 900);
					boards << (boards.tellp() > 0 ? ",\n[" : "\n[") << sign << ", " << q.at.x + corner.x << ", " << q.at.y << ", " << q.at.z + corner.z << ", " << q.yaw << ", " << q.width << ", " << q.height << ']';
				}
			}
			for (size_t r = 0; r + 6 <= t.size(); r += 6)
			{
				if (std::hypot(t[r] - px, t[r + 2] - pz) < reach) { trees << (trees.tellp() > 0 ? ", [" : "[") << t[r] << ", " << t[r + 1] << ", " << t[r + 2] << ", " << t[r + 3] << ", " << t[r + 4] << ", " << t[r + 5] << ']'; }
			}
			for (size_t r = 0; r + 9 <= w.size(); r += 9)
			{
				if (std::hypot(w[r] - px, w[r + 2] - pz) > reach) { continue; }
				walls << (walls.tellp() > 0 ? ", [" : "[");
				for (size_t k = 0; k < 9; ++k) { walls << (k ? ", " : "") << w[r + k]; }
				walls << ']';
			}
		}
	}
	f << "],\n\"boards\": [" << boards.str() << "],\n\"trees\": [" << trees.str() << "],\n\"walls\": [" << walls.str() << "],\n\"roads\": [";
	Arrays graph;
	building_test::load("Content/World/graph.bin", graph);
	const std::span<const float> points = graph.floats("pts"), shape = graph.floats("shape");
	const std::span<const int32_t> edges = graph.ints("edges");
	first = true;
	for (size_t e = 0; e * 8 + 8 <= edges.size(); ++e)
	{
		const size_t start = static_cast<size_t>(edges[e * 8 + 2]), n = static_cast<size_t>(edges[e * 8 + 3]);
		bool near = false;
		for (size_t k = start; k < start + n; ++k) { near = near || std::hypot(points[k * 3] - px, points[k * 3 + 2] - pz) < reach * 1.5f; }
		if (!near || n < 2) { continue; }
		f << (first ? "\n" : ",\n") << "{\"width\": " << shape[e * 2] << ", \"points\": [";
		first = false;
		for (size_t k = start; k < start + n; ++k) { f << (k > start ? ", [" : "[") << points[k * 3] << ", " << points[k * 3 + 1] << ", " << points[k * 3 + 2] << ']'; }
		f << "]}";
	}
	constexpr float Step = 4;
	const float x0 = std::floor((px - reach * 2) / Step) * Step, z0 = std::floor((pz - reach * 2) / Step) * Step;
	const int side = static_cast<int>(reach * 4 / Step) + 1;
	f << "],\n\"ground\": {\"x\": " << x0 << ", \"z\": " << z0 << ", \"step\": " << Step << ", \"rows\": " << side << ", \"cols\": " << side << ", \"height\": [";
	for (int j = 0; j < side; ++j) { for (int i = 0; i < side; ++i) { f << (i + j ? ", " : "") << height(x0 + static_cast<float>(i) * Step, z0 + static_cast<float>(j) * Step); } }
	f << "]}}\n";
	std::printf("%zu buildings, %zu parts in %s\n", houses, parts, file.c_str());
}
