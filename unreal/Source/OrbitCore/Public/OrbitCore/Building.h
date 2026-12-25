#pragma once
// From a record of the map to a house, a shop or a school: which modelled parts stand where.
//
// What is real: the outline, the place and mostly the height (map data, class B). How a building looks is made up here
// (class D) from its kind, its road, its size and its seed, and is the same in every session.
#include "OrbitCore/Api.h"
#include "OrbitCore/Kit.h"
#include "OrbitCore/Parts.h"

#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace orbit
{
/** Height of the land above the sea at x, z metres from the corner of the chunk. Places outside the chunk must give a number too. */
using HeightFn = std::function<float(float x, float z)>;

enum class BuildingKind : uint8_t { House, Shop, Office, Warehouse, Shed, Temple, Supermarket, School, Fuel };
enum class BuildingRoof : uint8_t { ClayHip, ClayGable, Asbestos, Metal, Flat, Unfinished };

/** One row of `bld` in a chunk file. */
struct ORBITCORE_API Building
{
	static constexpr size_t Columns = 19;

	Vec3 at;                                                  // world metres; y is the highest ground below it
	float angle = 0;
	BuildingKind kind = BuildingKind::House;
	BuildingRoof roof = BuildingRoof::ClayHip;
	int floors = 1;                                           // 1 to 8
	int front = 0;                                            // the side that faces the road: 0 is -z, 1 +x, 2 +z, 3 -x of the building's own axes
	float gap = 60;                                           // metres from there to the edge of the road
	uint32_t seed = 0;
	int firstRect = 0, rectCount = 0, firstSign = 0, signCount = 0;
	float slope = 0;                                          // highest minus lowest ground
	int rank = 0;                                             // of the road: 1 a lane, 5 a main road
	uint32_t fronts = 0;                                      // a bit for each further side that faces a road
	int wall = 0;                                             // 0xRRGGBB and one more, when somebody who knows the house gave its colour (pipeline/corrections.py)

	/** Odd numbers are put right: an unknown kind becomes a house, a missing height the ground floor. */
	static Building read(std::span<const float> row);
};

/** What others need to know about a building. All places are metres from the corner of the chunk, y above the sea. */
struct BuildingInfo
{
	/** A stretch of a shop front where something flat can be glued on: a fixed sheet of glass, or a closed shutter. Metres to the right of `foot`, and out of the wall. */
	struct Sheet { float from = 0, to = 0, out = 0; bool glass = false; };
	/** One shop: a stretch of a front with its own board. */
	struct Shop
	{
		Vec3 foot;                                            // middle of the threshold
		float yaw = 0;                                        // +z looks at the street, as in Part
		float width = 0;
		float room = 0;                                       // free ground before it, up to the edge of the road
		int32_t sign = -1;                                    // a row of signs.json, or -1
		int inside = -1;                                      // index in `rooms` when one can walk in
		std::vector<Sheet> sheets;
	};
	/** A flat place for a picture: `at` is the middle of its lower edge, just in front of the frame. */
	struct Board
	{
		enum class Kind : uint8_t { Front, Upper, Blade, Roof, Prices };
		Vec3 at;
		float yaw = 0;
		float width = 0, height = 0;
		int32_t sign = -1;                                    // -1: any advertisement
		Kind kind = Kind::Front;
		bool lit = false;
	};
	/** The inside of a shop that is empty and waits for goods. */
	struct Room
	{
		Vec3 at;                                              // middle of the floor
		Vec3 half;                                            // x along the street, y half the height, z half the depth
		float yaw = 0;
		int32_t sign = -1;
	};
	/** A pane that can be lit at night. */
	struct Light
	{
		enum class Kind : uint8_t { Home, Shop, Office, School, Lamp };
		Vec3 at;                                              // its middle
		float yaw = 0;
		float width = 0, height = 0;
		Kind kind = Kind::Home;
		float seed = 0;                                       // the same number as in the Part, 0 to 1
	};
	struct Door { Vec3 at; float yaw = 0; bool main = false; };
	/** The way into a shop, which is open or shut by the hour. Neither of its two parts is in `Placed::parts`. */
	struct Gate
	{
		Part open, shut;
		bool glass = false;                                   // then the open one stays behind the shutter
		Solid solid;                                          // stands there while it is shut
		int shop = -1;                                        // index in `shops`
	};

	std::vector<Shop> shops;
	std::vector<Board> boards;
	std::vector<Room> rooms;
	std::vector<Light> lights;
	std::vector<Door> doors;
	std::vector<Gate> gates;
	std::vector<Vec3> service;                                // where the electricity wire from the pole arrives
};

/** Something flat on a shop front, such as letters on a window: where it hangs, and how much smaller it is than wished. */
struct Glued { float along, scale, out; };
/** The nearest place to `along` where a picture of this width sticks, or nothing. Letters need glass; paper also sticks on a shutter. */
ORBITCORE_API std::optional<Glued> glue(const BuildingInfo::Shop& shop, float along, float width, bool needsGlass);

/** Far: walls, roofs and rows of windows only, at most 12 parts, no solids and no info. */
enum class BuildingDetail : uint8_t { Full, Far };

/** Adds the parts, the solids and the info of one building to what is there already. `corner` is the corner of the chunk in world metres. */
ORBITCORE_API void build(const Building& building, std::span<const float> rects, std::span<const int32_t> signs, Vec3 corner, const HeightFn& ground,
	BuildingDetail detail, Placed& out, BuildingInfo& info);
}
