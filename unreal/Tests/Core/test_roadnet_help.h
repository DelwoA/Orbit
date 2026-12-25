#pragma once
// Made-up roads and the real map for the tests of roads, traffic and people.
#include "OrbitCore/RoadNet.h"
#include "check.h"

#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <zlib.h>

namespace net_test
{
using namespace orbit;

/** Roads drawn as lines. Lines that share an end point meet there. */
struct Town
{
	std::vector<float> nodes, pts, shape, lights;
	std::vector<int32_t> edges;

	int node(Vec2 p)
	{
		for (size_t i = 0; i < nodes.size(); i += 3) { if (nodes[i] == p.x && nodes[i + 2] == p.y) { return static_cast<int>(i / 3); } }
		nodes.insert(nodes.end(), {p.x, 0, p.y});
		return static_cast<int>(nodes.size() / 3) - 1;
	}
	int road(const std::vector<Vec2>& line, int rank, float width, float speed, bool oneway = false)
	{
		const int from = static_cast<int>(pts.size() / 3);
		for (size_t i = 0; i < line.size(); ++i)
		{
			const int n = i ? std::max(1, static_cast<int>(length(line[i] - line[i - 1]) / 6)) : 1;
			for (int k = i ? 1 : 0; k <= (i ? n : 0); ++k)
			{
				const Vec2 p = i ? line[i - 1] + (line[i] - line[i - 1]) * (static_cast<float>(k) / static_cast<float>(n)) : line[0];
				pts.insert(pts.end(), {p.x, 0, p.y});
			}
		}
		const int a = node(line.front()), b = node(line.back());
		edges.insert(edges.end(), {a, b, from, static_cast<int>(pts.size() / 3) - from, rank, oneway ? 1 : 0, 0, 0});
		shape.insert(shape.end(), {width, speed});
		lights.insert(lights.end(), 4, 0.0f);
		return static_cast<int>(edges.size() / 8) - 1;
	}
	void light(int edge, bool back, int turn, float before)
	{
		lights[static_cast<size_t>(edge) * 4 + (back ? 2 : 0)] = static_cast<float>(1 + turn);
		lights[static_cast<size_t>(edge) * 4 + (back ? 3 : 1)] = before;
	}
	template <class T> static void add(std::string& head, std::vector<uint8_t>& data, const char* name, const std::vector<T>& v)
	{
		if (v.empty()) { return; }
		const size_t size = v.size() * sizeof(T);
		head += std::string(head.size() > 1 ? "," : "") + "\"" + name + "\":{\"type\":\"" + (std::is_same_v<T, float> ? "float32" : "int32") + "\",\"shape\":[" +
			std::to_string(v.size()) + "],\"at\":" + std::to_string(data.size()) + ",\"size\":" + std::to_string(size) + "}";
		const uint8_t* from = reinterpret_cast<const uint8_t*>(v.data());
		data.insert(data.end(), from, from + size);
	}
	static Arrays arrays(const std::string& head, const std::vector<uint8_t>& data)
	{
		std::vector<uint8_t> all(4);
		const uint32_t size = static_cast<uint32_t>(head.size());
		std::memcpy(all.data(), &size, 4);
		all.insert(all.end(), head.begin(), head.end());
		all.insert(all.end(), data.begin(), data.end());
		Arrays a;
		CHECK(a.read(std::move(all)));
		return a;
	}
	Arrays graph() const
	{
		std::string head = "{";
		std::vector<uint8_t> data;
		add(head, data, "nodes", nodes); add(head, data, "pts", pts); add(head, data, "shape", shape); add(head, data, "edges", edges); add(head, data, "lights", lights);
		return arrays(head + "}", data);
	}
	RoadNet net(const RoadNet::Area* within = nullptr) const
	{
		RoadNet n;
		CHECK(n.read(graph(), within));
		return n;
	}
};

/** Two main roads that cross in the middle, with a lane into one of them. */
inline Town cross(bool lit, float reach = 300)
{
	Town t;
	const int w = t.road({{-reach, 0}, {0, 0}}, 5, 9.6f, 50), e = t.road({{0, 0}, {reach, 0}}, 5, 9.6f, 50);
	const int n = t.road({{0, -reach}, {0, 0}}, 4, 8.6f, 45), s = t.road({{0, 0}, {0, reach}}, 4, 8.6f, 45);
	if (lit) { t.light(w, false, 0, 12); t.light(e, true, 0, 12); t.light(n, false, 1, 12); t.light(s, true, 1, 12); }
	return t;
}

inline Arrays load(const std::filesystem::path& path)
{
	std::ifstream f(path, std::ios::binary);
	const std::vector<uint8_t> packed{std::istreambuf_iterator<char>(f), {}};
	Arrays a;
	uint32_t size = 0;
	if (packed.size() < 4) { return a; }
	std::memcpy(&size, packed.data(), 4);
	std::vector<uint8_t> raw(size);
	uLongf n = size;
	if (uncompress(raw.data(), &n, packed.data() + 4, static_cast<uLong>(packed.size() - 4)) == Z_OK) { CHECK(a.read(std::move(raw))); }
	return a;
}

inline const std::filesystem::path World = "Content/World";
inline constexpr RoadNet::Area Map{{-20 * ChunkSize, -12 * ChunkSize}, {20 * ChunkSize, 12 * ChunkSize}};
inline bool isIn(const RoadNet::Area& a, Vec2 p, float room = 0.01f) { return p.x > a.lo.x - room && p.x < a.hi.x + room && p.y > a.lo.y - room && p.y < a.hi.y + room; }
inline bool haveMap()
{
	if (std::filesystem::exists(World / "graph.bin")) { return true; }
	std::printf("  skipped: Content/World is not there\n");
	return false;
}

inline Arrays square(int cx, int cz) { return load(World / "chunks" / (std::to_string(cx) + "_" + std::to_string(cz) + ".bin")); }

/** The network of the real map, with the squares round one place read in. */
inline RoadNet realNet(Vec2 middle, float reach)
{
	RoadNet n;
	CHECK(n.read(load(World / "graph.bin"), &Map));
	const auto cell = [](float v) { return static_cast<int>(std::floor(v / ChunkSize)); };
	for (int z = cell(middle.y - reach); z <= cell(middle.y + reach); ++z) { for (int x = cell(middle.x - reach); x <= cell(middle.x + reach); ++x) { n.readSquare(x, z, square(x, z)); } }
	return n;
}
inline constexpr Vec2 ClockTower{-2325, -540}, ClockJunction{-2350, -585};

struct Watch
{
	std::chrono::steady_clock::time_point from = std::chrono::steady_clock::now();
	double ms() const { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count(); }
};
}
