// The street over the real map. Skipped when the map is not there. With ORBIT_STREET_DUMP="<cx>_<cz> <cx>_<cz>" it also writes those
// squares as text for pipeline/unreal/street_preview.py, with the ground control pictures that script unpacked before.
#include "OrbitCore/Street.h"
#include "check.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>
#include <zlib.h>

using namespace orbit;
namespace fs = std::filesystem;

namespace
{
const fs::path World = "Content/World";
const fs::path Models = "../data/work/unreal/street";

std::vector<uint8_t> bytes(const fs::path& path)
{
	std::ifstream f(path, std::ios::binary);
	return {std::istreambuf_iterator<char>(f), {}};
}

Arrays load(const fs::path& path)
{
	const std::vector<uint8_t> packed = bytes(path);
	Arrays a;
	uint32_t size = 0;
	if (packed.size() < 4) { return a; }
	std::memcpy(&size, packed.data(), 4);
	std::vector<uint8_t> raw(size);
	uLongf n = size;
	if (uncompress(raw.data(), &n, packed.data() + 4, packed.size() - 4) == Z_OK) { CHECK(a.read(std::move(raw))); }
	return a;
}

/** The boxes of the models, from street.json: "Name": {"slots": [..], "min": [..], "max": [..] */
struct Bounds { Vec3 low, high; };
std::map<std::string, Bounds> bounds()
{
	const std::vector<uint8_t> raw = bytes(Models / "street.json");
	std::string text(raw.begin(), raw.end());
	text.erase(std::remove_if(text.begin(), text.end(), [](char c) { return c == ' ' || c == '\n'; }), text.end());
	std::map<std::string, Bounds> out;
	for (const char* name : StreetNames)
	{
		const size_t at = text.find("\"" + std::string(name) + "\":{\"slots\"");
		if (at == std::string::npos) { continue; }
		Bounds b;
		const size_t low = text.find("\"min\":[", at), high = text.find("\"max\":[", at);
		if (std::sscanf(text.c_str() + low, "\"min\":[%f,%f,%f]", &b.low.x, &b.low.y, &b.low.z) == 3 && std::sscanf(text.c_str() + high, "\"max\":[%f,%f,%f]", &b.high.x, &b.high.y, &b.high.z) == 3) { out[name] = b; }
	}
	return out;
}

/** Metres from a place in the world to the edge of the nearest road on the ground. */
float gap(const StreetRoads& roads, const std::vector<int>& near, Vec2 p)
{
	float best = 99;
	for (const int i : near)
	{
		const StreetRoads::Edge& e = roads.edges()[static_cast<size_t>(i)];
		if (e.elevated) { continue; }
		const std::span<const Vec3> q = roads.points(e);
		for (size_t k = 1; k < q.size(); ++k)
		{
			const Vec2 a = q[k - 1].flat(), d = q[k].flat() - a;
			if (std::abs(p.x - a.x) > 20 || std::abs(p.y - a.y) > 20) { continue; }
			best = std::min(best, length(p - (a + d * clamp01(dot(p - a, d) / std::max(dot(d, d), 1e-9f)))) - e.width / 2);
		}
	}
	return best;
}

void dump(const std::string& key, const StreetPlaced& s, const Arrays& chunk)
{
	std::ofstream f(Models / ("scene_" + key + ".json"));
	f << "{\"parts\":[";
	for (size_t i = 0; i < s.parts.size(); ++i)
	{
		const Part& p = s.parts[i];
		f << (i ? ",\n" : "") << "[\"" << StreetNames[p.id] << "\"," << p.at.x << ',' << p.at.y << ',' << p.at.z << ',' << p.yaw << ',' << p.pitch << ',' << p.size.x << ',' << p.size.y << ',' << p.size.z
		  << ',' << p.colour.r << ',' << p.colour.g << ',' << p.colour.b << ',' << p.wear << ',' << p.seed << ']';
	}
	f << "],\n\"curves\":[";
	for (size_t i = 0; i < s.curves.size(); ++i)
	{
		const Curve& c = s.curves[i];
		f << (i ? ",\n" : "") << '[' << c.from.x << ',' << c.from.y << ',' << c.from.z << ',' << c.to.x << ',' << c.to.y << ',' << c.to.z << ',' << c.sag << ',' << c.radius << ',' << static_cast<int>(c.kind) << ']';
	}
	f << "],\n\"dials\":[";
	for (size_t i = 0; i < s.dials.size(); ++i) { const Dial& d = s.dials[i]; f << (i ? "," : "") << '[' << d.at.x << ',' << d.at.y << ',' << d.at.z << ',' << d.yaw << ']'; }
	f << "],\n\"hedges\":[";
	for (size_t i = 0; i < s.hedges.size(); ++i) { const Hedge& h = s.hedges[i]; f << (i ? "," : "") << '[' << h.from.x << ',' << h.from.y << ',' << h.from.z << ',' << h.to.x << ',' << h.to.y << ',' << h.to.z << ',' << h.height << ']'; }
	f << "],\n\"paint\":[";
	for (size_t i = 0; i < s.paint.size(); ++i) { const Vec3 p = s.paint[i].at; f << (i ? "," : "") << '[' << p.x << ',' << p.y << ',' << p.z << ']'; }
	f << "],\n\"index\":[";
	for (size_t i = 0; i < s.paintIndex.size(); ++i) { f << (i ? "," : "") << s.paintIndex[i]; }
	f << "],\n\"height\":[";
	const std::span<const float> h = chunk.floats("height");
	for (size_t i = 0; i < h.size(); ++i) { f << (i ? "," : "") << h[i]; }
	f << "]}\n";
}
}

TEST(street_over_the_real_map)
{
	if (!fs::exists(World / "graph.bin")) { std::printf("  no map here, skipped\n"); return; }
	StreetRoads roads;
	CHECK(roads.read(load(World / "graph.bin")));
	const std::map<std::string, Bounds> boxes = bounds();
	if (boxes.empty()) { std::printf("  no street.json, so the sizes of the models are not checked\n"); }

	std::vector<std::string> keys, wanted;
	const char* asked = std::getenv("ORBIT_STREET_DUMP");
	if (asked) { std::istringstream words(asked); std::string w; while (words >> w) { wanted.push_back(w); } }
	for (const fs::directory_entry& f : fs::directory_iterator(World / "chunks")) { keys.push_back(f.path().stem().string()); }
	std::sort(keys.begin(), keys.end());
	const char* every = std::getenv("ORBIT_STREET_ALL");
	std::map<std::string, int> onRoad, total;
	double slowest = 0, sum = 0;
	size_t most = 0, mostFar = 0, parts = 0, curves = 0, blocked = 0;
	std::string slowKey, mostKey;
	int done = 0, gates = 0;
	for (size_t i = 0; i < keys.size(); ++i)
	{
		const std::string& key = keys[i];
		const bool dumped = std::find(wanted.begin(), wanted.end(), key) != wanted.end();
		if (asked ? !dumped : !every && i % 4) { continue; }            // a quarter of the map takes long enough with the sanitizers
		int cx = 0, cz = 0;
		CHECK(std::sscanf(key.c_str(), "%d_%d", &cx, &cz) == 2);
		const Arrays chunk = load(World / "chunks" / (key + ".bin"));
		const std::span<const uint8_t> ctrl = chunk.bytes("ctrl");
		const StreetInput in{chunk, roads, cx, cz, ctrl};
		const auto start = std::chrono::steady_clock::now();
		const StreetPlaced s = buildStreet(in);
		const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
		const StreetPlaced distant = buildStreetFar(in);
		++done;
		sum += ms;
		if (ms > slowest) { slowest = ms; slowKey = key; }
		if (s.parts.size() > most) { most = s.parts.size(); mostKey = key; }
		mostFar = std::max(mostFar, distant.parts.size());
		parts += s.parts.size();
		curves += s.curves.size();
		if (dumped) { dump(key, s, chunk); }

		const HeightField land{chunk.floats("height")};
		const std::vector<int> near = roads.near(cx, cz);
		const Vec2 corner{static_cast<float>(cx) * ChunkSize, static_cast<float>(cz) * ChunkSize};
		std::vector<const Part*> posts;
		for (const Part& p : s.parts)
		{
			CHECK(p.set == PartSet::Street && p.id < StreetNames.size());
			CHECK(std::isfinite(p.at.x + p.at.y + p.at.z + p.yaw + p.pitch + p.size.x + p.size.y + p.size.z));
			CHECK(p.size.x > 0 && p.size.y > 0 && p.size.z > 0);
			const std::string name = StreetNames[p.id];
			++total[name];
			if (name.rfind("Pole", 0) == 0) { posts.push_back(&p); }
			gates += name.rfind("GateLeaf", 0) == 0 || name == "GateSliding" || name == "GateWicket";
			const auto box = boxes.find(name);
			if (!boxes.empty()) { CHECK(box != boxes.end()); }
			if (box == boxes.end() || liesOnRoad(static_cast<StreetPart>(p.id))) { continue; }
			if (p.at.y + box->second.low.y > land.at(p.at.x, p.at.z) + 3.0f) { continue; }          // it hangs over the road
			if (name == "FuelCanopy" || name == "BoTerrace" || name == "Stupa") { continue; }                 // the map gave them their room
			const Bounds& b = box->second;
			const float wide = name == "StayAnchor" || name == "Umbrella" || name == "LotteryBooth" || name == "FruitStall" ? 0.4f : 0.9f;              // high parts may reach out
			bool bad = false;
			for (const float x : {b.low.x, b.high.x}) { for (const float z : {b.low.z, b.high.z}) { bad |= gap(roads, near, corner + place(p, {x * wide, 0, z * wide}).flat()) < -0.10f; } }
			onRoad[name] += bad;
			if (bad) { std::printf("  %s on a road at %.1f, %.1f in %s\n", name.c_str(), corner.x + p.at.x, corner.y + p.at.z, key.c_str()); }
		}
		for (const Solid& q : s.solids) { CHECK(q.half.x > 0 && q.half.y > 0 && q.half.z > 0); }
		for (const Curve& c : s.curves)
		{
			for (int k = 1; k < 16; ++k) { const Vec3 p = c.at(static_cast<float>(k) / 16); CHECK(p.y > land.at(p.x, p.z) + (c.kind == Curve::Kind::Stay ? -0.5f : 1.9f)); }
		}
		// A pole in front of a gate: the leaf reaches 1.8 m from its hinge.
		for (const Part& p : s.parts)
		{
			if (std::strncmp(StreetNames[p.id], "GateLeaf", 8) != 0) { continue; }
			for (const Part* q : posts) { if (length((place(p, {0.9f, 0, 0}) - q->at).flat()) < 0.9f) { ++blocked; std::printf("  a pole before a gate at %.1f, %.1f in %s\n", corner.x + q->at.x, corner.y + q->at.z, key.c_str()); } }
		}
		for (const int32_t k : s.paintIndex) { CHECK(k >= 0 && static_cast<size_t>(k) < s.paint.size()); }
		for (const Signal& g : s.signals) { CHECK(g.part >= 0 && static_cast<size_t>(g.part) < s.parts.size()); }
	}
	CHECK(done > 0);
	int bad = 0;
	for (const auto& [name, n] : onRoad) { if (n) { std::printf("  %s: %d of %d reach onto a road\n", name.c_str(), n, total[name]); bad += n; } }
	CHECK(bad == 0);
	CHECK(blocked == 0);
	std::printf("  %d squares, %.1f ms on average, slowest %s %.1f ms, most parts %s %zu, far %zu, parts %zu, wires %zu, gate leaves %d, blocked %zu\n", done, sum / done, slowKey.c_str(), slowest, mostKey.c_str(),
		most, mostFar, parts, curves, gates, blocked);
	if (every || asked) { for (const char* name : StreetNames) { std::printf("  %-20s %d\n", name, total[name]); } }
}
