#pragma once
// Shared by the Building*.cpp files: the tools with which one building is put together.
//
// Everything is laid out on faces. A face is one outer wall seen from outside: u runs along it from left to right, y goes up
// from the ground floor, z comes out of the wall towards the viewer.
#include "OrbitCore/Building.h"

#include <array>
#include <optional>

namespace orbit::building
{
constexpr float Skin = 0.22f;                                 // thickness of a wall that has real openings
constexpr float UnderRoof = -1;                               // `extra` of a part in a room whose material also stands outside: rain does not reach it
constexpr float BodyGap = 0.26f;                              // how far the solid inside stands back behind it

struct Frame
{
	Vec3 at;
	float yaw = 0;
	Vec2 along, out;                                          // in x and z

	Frame() = default;
	Frame(Vec3 at_, float yaw_) : at(at_), yaw(yaw_), along(turned(yaw_)), out{-std::sin(yaw_), std::cos(yaw_)} {}
	Vec3 point(float u, float y, float z) const { return {at.x + along.x * u + out.x * z, at.y + y, at.z + along.y * u + out.y * z}; }
};

/** One box of the footprint, in the building's own axes. */
struct Box
{
	float x = 0, z = 0, hx = 1, hz = 1;
	int levels = 1;
	float top = 3;                                            // of its walls, above the ground floor
};

struct Face : Frame
{
	int box = 0, side = 0;
	float wide = 0, deep = 0;                                 // deep: the size of the box behind it
};

struct Range1 { float from, to; };

enum class Shade : uint8_t { None, Ledge, Long, Hood, Tile };
enum class Upper : uint8_t { Windows, Strip, Panels, Arches, Gallery, Balcony, Board, Rough };

struct Style
{
	Kit wall = Kit::Wall, side = Kit::Wall;
	Color paint, sidePaint, trim, frame, iron, door, tiles, base;
	float wear = 0.4f;
	bool timber = true;                                       // timber windows, or aluminium
	bool bands = false;                                       // raised plaster round windows
	int grill = -1;                                           // 0 to 4, or none
	Shade shade = Shade::Ledge;
	Kit column = Kit::ColumnSquare;
	Kit rail = Kit::RailSteel;                                // the long one; the short one is next in the list
	bool oldTiles = false;
	bool gutters = false;
	Upper upper = Upper::Windows;
	float storey = 3.05f, first = 3.05f;                      // heights of the upper floors and of the ground floor
};

struct Opening
{
	float u0 = 0, u1 = 0, y0 = 0, y1 = 0;
	Kit part = Kit::WindowTimber2;
	bool door = false;
	bool open = false;                                        // one can walk through
	std::optional<Color> colour{};                            // instead of that of the frames
};

struct Maker
{
	Building b;
	const HeightFn& ground;
	Placed& out;
	BuildingInfo& info;
	std::span<const int32_t> signs;
	bool far = false;
	size_t firstPart = 0;

	Frame home;                                               // the building's own axes, at the level of the ground floor
	std::array<Box, 8> boxes;
	int count = 0;
	float low = 0;                                            // lowest ground, seen from the ground floor (negative)
	Style s;
	struct Taken { int box, side; Opening o; };
	std::array<bool, 8> ridgeAlongX{};
	std::vector<Taken> taken;                                 // openings so far, so that pipes and boxes stay clear of them
	Rng looks, walls, roofs, things;                          // one stream for each part of the work, so that a change in one leaves the others alone

	Maker(const Building& building, const HeightFn& ground_, Placed& out_, BuildingInfo& info_);

	// ---------------------------------------------------------------- tools
	Part& put(Kit id, const Frame& f, Vec3 at, Vec3 size, Color colour, Range range, float extra = 0, float turn = 0);
	/** A unit box or prism stretched from one corner to the other. */
	Part& box(Kit id, const Frame& f, Vec3 lo, Vec3 hi, Color colour, Range range, float extra = 0);
	void solid(const Frame& f, Vec3 lo, Vec3 hi);
	/** Repeats a part of `long_` metres from u0 to u1, stretched a little to fit. */
	void run(Kit id, const Frame& f, float u0, float u1, float y, float z, float long_, Color colour, Range range, float extra = 0, float sizeY = 1, float sizeZ = 1);
	Face face(int box, int side) const;
	float land(const Frame& f, float u, float z) const;       // height of the ground there above the ground floor
	/** The stretches of a face that no other box of the building covers at this height. */
	std::vector<Range1> freeOf(const Face& f, float y) const;
	bool isFree(const std::vector<Range1>& list, float u0, float u1) const;
	bool isClear(const Face& f, float u0, float u1, float y0, float y1) const;
	bool isRoad(const Face& f) const;                         // the front, or a further front of the main box
	bool full() const { return far && out.parts.size() - firstPart >= 11; }      // one roof more has two parts

	// ---------------------------------------------------------------- walls (BuildingWalls.cpp)
	/** A wall of Skin thickness with real holes. dry: a roof keeps rain off its top. */
	void skin(const Face& f, float y0, float y1, const std::vector<Opening>& holes, Kit wall, Color colour, float dry, float u0 = 0, float u1 = -1);
	/** What stands in a hole, or on a solid wall when `set` is false. */
	void window(const Face& f, const Opening& o, bool set, BuildingInfo::Light::Kind room);
	/** Notes where something can be glued on this part of a shop front; `foot` is the middle of the shop. */
	static void sheets(BuildingInfo::Shop& shop, const Opening& o, float foot);
	void shade(const Face& f, const Opening& o);
	std::vector<Opening> layout(const Face& f, int level, float y0, bool set, bool door, float doorNear);
	void wallWithWindows(const Face& f, int level, float y0, float y1, bool set, bool door, float doorNear);
	void stepsDown(const Face& f, float u, float wide, float z);
	void rails(const Frame& f, float u0, float u1, float y, float z);
	void fittings(const Face& f, float top);
	void porch(const Face& f, float doorAt);
	/** open: -1 no railing on the left end, 1 none on the right end. */
	void balcony(const Face& f, float u0, float u1, float y, float deep, int open = 0);
	void outsideStairs(const Face& f, float u0, float u1, float deep, bool left);
	void ramp(const Face& f, float u, float wide);
	void lamp(const Face& f, float u, float y);

	// ---------------------------------------------------------------- roofs (BuildingRoofs.cpp)
	void roofOver(int box);
	void pitched(int box);
	void flat(int box, bool unfinished);
	void roofThings(int box, float y);
	/** One roof with its ridge along the x axis of the frame, which stands in the middle at the top of the walls. */
	enum class End : uint8_t { Hip, Verge, Joined };
	float ridge(const Frame& f, float halfLong, float halfDeep, End left, End right, float leftMore, float rightMore, bool gable);
	float overhang() const;                                   // how far the eaves stand out

	// ---------------------------------------------------------------- whole buildings
	void house();                                             // Building.cpp
	void shops();                                             // BuildingShops.cpp
	void office();
	void school();                                            // BuildingOthers.cpp
	void warehouse();
	void shed();
	void temple();
	void fuel();
	void distant();                                           // Building.cpp

	void upperFloor(const Face& f, int level, float y0, float y1, Upper look);
	/** The floors above the ground floor of a shop or an office, with their solids. */
	void upperFloors();
	/** The other boxes of a shop or an office: plain walls. */
	void wings();
	void groundOfShops(const Face& f, int units, bool market, bool enter);
	float apron(const Face& f);
	float body(int box, float y0, float y1, const std::array<float, 4>& inset);
	void board(const Face& f, float u0, float u1, float y0, float y1, float z, int32_t sign, BuildingInfo::Board::Kind kind, bool lit);
	void blade(const Face& f, float u, float y);
	void plinth();
	bool isDagoba() const { return b.kind == BuildingKind::Temple && boxes[0].hx > 3 && std::abs(boxes[0].hx - boxes[0].hz) < 1.6f; }
};

/** A colour as one sees it on a screen, to linear light. */
Color paint(float r, float g, float b);
inline Kit next(Kit k, int n) { return static_cast<Kit>(static_cast<int>(k) + n); }
inline const KitBounds& sizeOf(Kit k) { return KitSizes[static_cast<size_t>(k)]; }
}
