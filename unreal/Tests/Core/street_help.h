#pragma once
// A small made-up square for the tests of the street.
#include "OrbitCore/Street.h"
#include "check.h"

#include <cstring>
#include <string>

struct StreetTown
{
	std::vector<float> height, nodes, pts, shape, walls, gates, poles, wires, bld, rects, lights, stops;
	std::vector<int32_t> edges;

	int node(orbit::Vec2 p)
	{
		for (size_t i = 0; i < nodes.size(); i += 3) { if (nodes[i] == p.x && nodes[i + 2] == p.y) { return static_cast<int>(i / 3); } }
		nodes.insert(nodes.end(), {p.x, 0, p.y});
		return static_cast<int>(nodes.size() / 3) - 1;
	}
	void road(const std::vector<orbit::Vec2>& line, int rank, float width, bool oneway = false)
	{
		const int from = static_cast<int>(pts.size() / 3);
		for (size_t i = 0; i + 1 < line.size(); ++i)
		{
			const int n = std::max(1, static_cast<int>(orbit::length(line[i + 1] - line[i]) / 6));
			for (int k = 0; k < n; ++k) { const orbit::Vec2 p = line[i] + (line[i + 1] - line[i]) * (static_cast<float>(k) / static_cast<float>(n)); pts.insert(pts.end(), {p.x, 0, p.y}); }
		}
		pts.insert(pts.end(), {line.back().x, 0, line.back().y});
		const int a = node(line.front()), b = node(line.back());
		edges.insert(edges.end(), {a, b, from, static_cast<int>(pts.size() / 3) - from, rank, oneway, 0, 0});
		shape.insert(shape.end(), {width, 50});
	}
	float ground(orbit::Vec2 p) const { return orbit::HeightField{height}.at(p.x, p.y); }
	void wall(orbit::Vec2 a, orbit::Vec2 b, float style, float h, int seed) { walls.insert(walls.end(), {a.x, ground(a), a.y, b.x, ground(b), b.y, style, h, static_cast<float>(seed)}); }
	void gate(orbit::Vec2 p, float yaw, float h, int seed) { gates.insert(gates.end(), {p.x, ground(p), p.y, yaw, 3.6f, static_cast<float>(seed), h}); }
	void pole(orbit::Vec2 p, float h, float side = 1) { poles.insert(poles.end(), {p.x, ground(p), p.y, 0, h, 1, side}); }
	void wire(orbit::Vec2 a, orbit::Vec2 b, float h) { wires.insert(wires.end(), {a.x, ground(a) + h - 0.5f, a.y, b.x, ground(b) + h - 0.5f, b.y, 0, 0, 0}); }
	void houseWire(orbit::Vec2 a, float h, orbit::Vec3 b) { wires.insert(wires.end(), {a.x, ground(a) + h - 1, a.y, b.x, b.y, b.z, 0, 0, 1}); }
	void house(orbit::Vec2 p, orbit::Vec2 half, float kind)
	{
		const float row = static_cast<float>(rects.size() / 4);
		bld.insert(bld.end(), {p.x, ground(p), p.y, 0, kind, 0, 1, 0, 5, 1, row, 1, 0, 0, 0, 5, 0, 0, 0});
		rects.insert(rects.end(), {p.x, p.y, half.x, half.y});
	}

	template <class T> static void add(std::string& head, std::vector<uint8_t>& data, const char* name, const std::vector<T>& v)
	{
		if (v.empty()) { return; }
		const size_t size = v.size() * sizeof(T);
		head += std::string(head.size() > 1 ? "," : "") + "\"" + name + "\":{\"type\":\"" + (std::is_same_v<T, float> ? "float32" : "int32") + "\",\"shape\":[" + std::to_string(v.size()) + "],\"at\":" +
			std::to_string(data.size()) + ",\"size\":" + std::to_string(size) + "}";
		const uint8_t* from = reinterpret_cast<const uint8_t*>(v.data());
		data.insert(data.end(), from, from + size);
	}
	static orbit::Arrays arrays(const std::string& head, const std::vector<uint8_t>& data)
	{
		std::vector<uint8_t> all(4);
		const uint32_t size = static_cast<uint32_t>(head.size());
		std::memcpy(all.data(), &size, 4);
		all.insert(all.end(), head.begin(), head.end());
		all.insert(all.end(), data.begin(), data.end());
		orbit::Arrays a;
		CHECK(a.read(std::move(all)));
		return a;
	}
	orbit::Arrays graph() const
	{
		std::string head = "{";
		std::vector<uint8_t> data;
		add(head, data, "nodes", nodes); add(head, data, "pts", pts); add(head, data, "shape", shape); add(head, data, "edges", edges);
		return arrays(head + "}", data);
	}
	orbit::StreetPlaced build(bool far = false) const
	{
		std::string head = "{";
		std::vector<uint8_t> data;
		add(head, data, "height", height); add(head, data, "walls", walls); add(head, data, "gates", gates); add(head, data, "poles", poles); add(head, data, "wires", wires);
		add(head, data, "bld", bld); add(head, data, "rects", rects); add(head, data, "lights", lights); add(head, data, "stops", stops);
		const orbit::Arrays chunk = arrays(head + "}", data);
		orbit::StreetRoads roads;
		CHECK(roads.read(graph()));
		const orbit::StreetInput in{chunk, roads, 0, 0, {}};
		return far ? orbit::buildStreetFar(in) : orbit::buildStreet(in);
	}
};
