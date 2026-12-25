#pragma once
// Reading the real map for the building tests. Paths count from the folder `unreal`, where Scripts/test_core.sh runs the tests.
#include "OrbitCore/Building.h"
#include "OrbitCore/Chunk.h"

#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <zlib.h>

namespace building_test
{
inline bool load(const std::string& path, orbit::Arrays& a)
{
	std::ifstream f(path, std::ios::binary);
	const std::vector<uint8_t> packed{std::istreambuf_iterator<char>(f), {}};
	uint32_t size = 0;
	if (packed.size() < 4) { return false; }
	std::memcpy(&size, packed.data(), 4);
	std::vector<uint8_t> raw(size);
	uLongf n = size;
	return uncompress(raw.data(), &n, packed.data() + 4, packed.size() - 4) == Z_OK && a.read(std::move(raw));
}

inline std::string chunkFile(int cx, int cz) { return "Content/World/chunks/" + std::to_string(cx) + "_" + std::to_string(cz) + ".bin"; }
}
