#include "OrbitCore/Chunk.h"
#include "check.h"

#include <cstring>

using namespace orbit;

static std::vector<uint8_t> file(const std::string& head, const std::vector<uint8_t>& data)
{
	std::vector<uint8_t> out(4);
	const uint32_t size = static_cast<uint32_t>(head.size());
	std::memcpy(out.data(), &size, 4);
	out.insert(out.end(), head.begin(), head.end());
	out.insert(out.end(), data.begin(), data.end());
	return out;
}

TEST(arrays_keep_their_numbers_when_they_start_at_an_odd_byte)
{
	std::vector<uint8_t> data{7, 8, 9, 0, 0, 0, 0, 0, 0, 0, 0};
	const float two[2] = {1.5f, -2.0f};
	std::memcpy(data.data() + 3, two, 8);
	Arrays a;
	CHECK(a.read(file(R"({"soil":{"type":"uint8","shape":[3],"at":0,"size":3},"height":{"type":"float32","shape":[2,1],"at":3,"size":8}})", data)));
	CHECK(a.bytes("soil").size() == 3 && a.bytes("soil")[2] == 9);
	CHECK(a.floats("height").size() == 2 && a.floats("height")[0] == 1.5f && a.floats("height")[1] == -2.0f);
	CHECK(a.floats("soil").empty());
	CHECK(!a.has("trees") && a.floats("trees").empty());
}

TEST(damaged_files_are_refused)
{
	Arrays a;
	CHECK(!a.read({}));
	CHECK(!a.read({255, 255, 0, 0, '{'}));
	CHECK(!a.read(file(R"({"height":{"type":"float32","shape":[2],"at":0,"size":8}})", {1, 2, 3, 4})));
	CHECK(!a.read(file(R"({"height":{"type":"float64","shape":[1],"at":0,"size":8}})", std::vector<uint8_t>(8))));
	CHECK(!a.read(file(R"({"height":{"type":"float32")", {})));
	CHECK(!a.has("height"));
	CHECK(a.read(file("{}", {})));
}

TEST(height_follows_the_triangles_and_stays_inside)
{
	std::vector<float> h(65 * 65);
	for (int z = 0; z < 65; ++z) { for (int x = 0; x < 65; ++x) { h[static_cast<size_t>(z * 65 + x)] = static_cast<float>(x) * 2 + static_cast<float>(z); } }
	const HeightField f{h};
	CHECK_NEAR(f.at(0, 0), 0, 1e-6);
	CHECK_NEAR(f.at(6, 10), 3 + 2.5, 1e-4);
	CHECK_NEAR(f.at(256, 256), 128 + 64, 0.01);
	CHECK_NEAR(f.at(-50, 9999), 64, 0.01);
	CHECK_NEAR(HeightField{}.at(3, 3), 0, 0);
}
