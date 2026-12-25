#pragma once
// A small made-up square for the tests of the plants, and the reader for the real ones.
#include "OrbitCore/Trees.h"
#include "check.h"

#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <zlib.h>

namespace trees_test
{
using namespace orbit;

inline Arrays load(const std::string& path)
{
	std::ifstream f(path, std::ios::binary);
	const std::vector<uint8_t> packed{std::istreambuf_iterator<char>(f), {}};
	Arrays a;
	uint32_t size = 0;
	if (packed.size() < 4) { return a; }
	std::memcpy(&size, packed.data(), 4);
	std::vector<uint8_t> raw(size);
	uLongf n = size;
	if (uncompress(raw.data(), &n, packed.data() + 4, packed.size() - 4) == Z_OK) { CHECK(a.read(std::move(raw))); }
	return a;
}

/** Flat land at 10 m with nothing on it, until a test fills it. Its place is square 0, 0, so that world and chunk metres are the same. */
struct Square
{
	std::vector<float> height = std::vector<float>(65 * 65, 10.0f), water = std::vector<float>(65 * 65, -1000.0f), trees, bld, rects, walls, gates;
	std::vector<uint8_t> ctrl = std::vector<uint8_t>(512 * 512 * 3, 0), soil = std::vector<uint8_t>(64 * 64 * 3, 0);

	void shape(const std::function<float(float, float)>& f) { for (size_t i = 0; i < height.size(); ++i) { height[i] = f(static_cast<float>(i % 65) * 4, static_cast<float>(i / 65) * 4); } }
	/** A road or a yard (channel 2) from the distance to its edge, negative on it. */
	void paint(size_t channel, const std::function<float(Vec2)>& edge)
	{
		for (size_t i = 0; i < 512 * 512; ++i)
		{
			const float d = edge({(static_cast<float>(i % 512) + 0.5f) / 2, (static_cast<float>(i / 512) + 0.5f) / 2});
			ctrl[i * 3 + channel] = static_cast<uint8_t>(std::clamp(128 - d * 31.75f, 0.0f, 255.0f));
		}
	}
	void cover(size_t channel, uint8_t v) { for (size_t i = 0; i < 64 * 64; ++i) { soil[i * 3 + channel] = v; } }
	void tree(Vec2 p, float high, int species) { trees.insert(trees.end(), {p.x, 10, p.y, high, 1, static_cast<float>(species)}); }
	void house(Vec2 p, Vec2 half)
	{
		const float row = static_cast<float>(rects.size() / 4);
		bld.insert(bld.end(), {p.x, 10, p.y, 0, 0, 0, 1, 0, 9, 1, row, 1, 0, 0, 0, 1, 0, 0, 0});
		rects.insert(rects.end(), {p.x, p.y, half.x, half.y});
	}

	Arrays arrays() const
	{
		std::string head = "{";
		std::vector<uint8_t> data;
		const auto add = [&](const char* name, const auto& v)
		{
			if (v.empty()) { return; }
			const size_t size = v.size() * sizeof(v[0]);
			head += std::string(head.size() > 1 ? "," : "") + "\"" + name + "\":{\"type\":\"" + (sizeof(v[0]) == 4 ? "float32" : "uint8") + "\",\"shape\":[" + std::to_string(v.size()) + "],\"at\":" + std::to_string(data.size())
				+ ",\"size\":" + std::to_string(size) + "}";
			const uint8_t* from = reinterpret_cast<const uint8_t*>(v.data());
			data.insert(data.end(), from, from + size);
			while (data.size() % 4) { data.push_back(0); }
		};
		add("height", height); add("water", water); add("trees", trees); add("bld", bld); add("rects", rects); add("walls", walls); add("gates", gates); add("ctrl", ctrl); add("soil", soil);
		head += "}";
		while ((head.size() + 4) % 4) { head += ' '; }
		std::vector<uint8_t> all(4);
		const uint32_t size = static_cast<uint32_t>(head.size());
		std::memcpy(all.data(), &size, 4);
		all.insert(all.end(), head.begin(), head.end());
		all.insert(all.end(), data.begin(), data.end());
		Arrays a;
		CHECK(a.read(std::move(all)));
		return a;
	}
};

inline TreesInput input(const Arrays& a, int cx = 0, int cz = 0) { return {a, cx, cz, {}, {}, {}, {}}; }
inline TreePart partOf(const Part& p) { return static_cast<TreePart>(p.id); }
inline bool same(const Part& a, const Part& b)
{
	return a.id == b.id && a.range == b.range && a.at == b.at && a.yaw == b.yaw && a.pitch == b.pitch && a.size == b.size && a.colour == b.colour && a.wear == b.wear && a.seed == b.seed;
}
}
