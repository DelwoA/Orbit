#pragma once
// The files of the map: named arrays in one block. pipeline/binfile.py writes them.
#include "OrbitCore/Api.h"
#include "OrbitCore/Math.h"

#include <cstddef>
#include <span>
#include <string_view>
#include <vector>

namespace orbit
{
inline constexpr float ChunkSize = 256.0f;                 // metres; one file holds one square of this size

/**
 * One unpacked file. The caller inflates it first: on disk it is the unpacked size as a 32 bit number, then zlib data.
 * All views point into the bytes this object owns.
 */
class ORBITCORE_API Arrays
{
public:
	/** False when the bytes are damaged; then the object is empty. */
	bool read(std::vector<uint8_t> unpacked);

	bool has(std::string_view name) const { return find(name) != nullptr; }
	std::span<const float> floats(std::string_view name) const { return view<float>(name, Kind::Float); }
	std::span<const int32_t> ints(std::string_view name) const { return view<int32_t>(name, Kind::Int); }
	std::span<const uint8_t> bytes(std::string_view name) const { return view<uint8_t>(name, Kind::Byte); }

private:
	enum class Kind : uint8_t { Float, Int, Byte };
	struct Entry { std::string_view name; Kind kind; size_t at, size; };

	const Entry* find(std::string_view name) const;
	template <class T> std::span<const T> view(std::string_view name, Kind kind) const
	{
		const Entry* e = find(name);
		if (!e || e->kind != kind) { return {}; }
		return {reinterpret_cast<const T*>(all.data() + e->at), e->size / sizeof(T)};
	}

	std::vector<uint8_t> all;
	std::vector<Entry> entries;
};

/** The height of the land in one chunk: 65 by 65 numbers, 4 m apart, row by row from the north west corner. */
struct ORBITCORE_API HeightField
{
	static constexpr int Side = 65;
	static constexpr float Step = 4.0f;
	std::span<const float> height;

	/** Metres above the sea at a place inside the chunk (x and z from its corner). It follows the two triangles of each square. */
	float at(float x, float z) const;
};
}
