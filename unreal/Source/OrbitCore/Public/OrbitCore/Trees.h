#pragma once
// Trees and plants: which model stands where in one square of the map, and the grass near the eye.
//
// What is real: where the big trees stand and how high they are (a canopy map from satellites, class B), paddies, water and tree cover.
// Which species a tree is, and everything smaller, is made up here (class D) from what grows in such a place round Piliyandala.
// The models come from pipeline/unreal/trees.py, which also writes trees.json: slots, wind, wear and how light shines through leaves.
//
// How the game draws a tree. A big tree is two parts at the same place: the full model with Range::Middle and its light version with
// Range::Far. Give every mesh of kind Light an InstanceMinDrawDistance equal to the distance where Range::Middle stops: then the one starts
// where the other ends, in near and in far squares. Shrubs, rice and small things have no light version.
#include "OrbitCore/Building.h"
#include "OrbitCore/Chunk.h"
#include "OrbitCore/Parts.h"
#include "OrbitCore/Street.h"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace orbit
{
enum class TreeKind : uint8_t
{
	Tree,                                                     // stops people and vehicles with its trunk
	Light,                                                    // a tree for far away
	Shrub,                                                    // bends when something drives through it
	Pot,
	Grass,                                                    // bends; also what growGrass() gives
	Field,                                                    // rice: a square of 4 m
	Water,                                                    // at 0 is the surface of the water, for Reeds the bottom
	Wall,                                                     // grows on walls and in gutters
	Litter                                                    // lies on the ground
};

// The light versions stand in the order of the trees.
#define ORBIT_TREE_PARTS(X) \
	X(CoconutStraight, Tree) \
	X(CoconutLean, Tree) \
	X(CoconutTall, Tree) \
	X(CoconutYoung, Tree) \
	X(KingCoconut, Tree) \
	X(Areca, Tree) \
	X(ArecaShort, Tree) \
	X(KingPalm, Tree) \
	X(Kitul, Tree) \
	X(Banana, Tree) \
	X(BananaFruit, Tree) \
	X(Bamboo, Tree) \
	X(Jak, Tree) \
	X(JakYoung, Tree) \
	X(Mango, Tree) \
	X(MangoYoung, Tree) \
	X(Breadfruit, Tree) \
	X(Rambutan, Tree) \
	X(Jambu, Tree) \
	X(Papaya, Tree) \
	X(Rubber, Tree) \
	X(Teak, Tree) \
	X(Mahogany, Tree) \
	X(WildTall, Tree) \
	X(Kenda, Tree) \
	X(BoTree, Tree) \
	X(Ficus, Tree) \
	X(RainTree, Tree) \
	X(Flamboyant, Tree) \
	X(Araliya, Tree) \
	X(CoconutStraightFar, Light) \
	X(CoconutLeanFar, Light) \
	X(CoconutTallFar, Light) \
	X(CoconutYoungFar, Light) \
	X(KingCoconutFar, Light) \
	X(ArecaFar, Light) \
	X(ArecaShortFar, Light) \
	X(KingPalmFar, Light) \
	X(KitulFar, Light) \
	X(BananaFar, Light) \
	X(BananaFruitFar, Light) \
	X(BambooFar, Light) \
	X(JakFar, Light) \
	X(JakYoungFar, Light) \
	X(MangoFar, Light) \
	X(MangoYoungFar, Light) \
	X(BreadfruitFar, Light) \
	X(RambutanFar, Light) \
	X(JambuFar, Light) \
	X(PapayaFar, Light) \
	X(RubberFar, Light) \
	X(TeakFar, Light) \
	X(MahoganyFar, Light) \
	X(WildTallFar, Light) \
	X(KendaFar, Light) \
	X(BoTreeFar, Light) \
	X(FicusFar, Light) \
	X(RainTreeFar, Light) \
	X(FlamboyantFar, Light) \
	X(AraliyaFar, Light) \
	X(Hibiscus, Shrub) \
	X(HibiscusHedge, Shrub) \
	X(Croton, Shrub) \
	X(CrotonRed, Shrub) \
	X(Ixora, Shrub) \
	X(CurryLeaf, Shrub) \
	X(Cassava, Shrub) \
	X(WildBush, Shrub) \
	X(Bougainvillea, Shrub) \
	X(Habarala, Shrub) \
	X(FernClump, Shrub) \
	X(GuineaGrass, Shrub) \
	X(PotAnthurium, Pot) \
	X(PotFern, Pot) \
	X(PotCroton, Pot) \
	X(PotPalm, Pot) \
	X(PotSnake, Pot) \
	X(GrassShort, Grass) \
	X(GrassMid, Grass) \
	X(GrassTall, Grass) \
	X(WeedBroad, Grass) \
	X(WeedTall, Grass) \
	X(Mimosa, Grass) \
	X(RiceYoung, Field) \
	X(RiceGreen, Field) \
	X(RiceRipe, Field) \
	X(Lotus, Water) \
	X(LilyPads, Water) \
	X(WaterHyacinth, Water) \
	X(Reeds, Water) \
	X(WallFig, Wall) \
	X(WallFern, Wall) \
	X(LeavesFallen, Litter) \
	X(LeavesJak, Litter) \
	X(FrondFallen, Litter) \
	X(CoconutFallen, Litter) \
	X(Husks, Litter)

enum class TreePart : uint16_t
{
#define X(name, kind) name,
	ORBIT_TREE_PARTS(X)
#undef X
	Count
};

inline constexpr size_t TreeCount = static_cast<size_t>(TreePart::Count);

/** File names, in the order of TreePart. */
inline constexpr std::array<const char*, TreeCount> TreeNames{
#define X(name, kind) #name,
	ORBIT_TREE_PARTS(X)
#undef X
};

inline constexpr std::array<TreeKind, TreeCount> TreeKinds{
#define X(name, kind) TreeKind::kind,
	ORBIT_TREE_PARTS(X)
#undef X
};

constexpr TreeKind kindOf(TreePart p) { return TreeKinds[static_cast<size_t>(p)]; }
constexpr bool hasLight(TreePart p) { return kindOf(p) == TreeKind::Tree; }
/** The light version of a tree. */
constexpr TreePart lightOf(TreePart p) { return static_cast<TreePart>(static_cast<int>(p) + static_cast<int>(TreePart::CoconutStraightFar)); }
constexpr bool bends(TreePart p) { return kindOf(p) == TreeKind::Shrub || kindOf(p) == TreeKind::Grass || kindOf(p) == TreeKind::Field || p == TreePart::Reeds; }

/** The size of a model in metres, measured by trees.py. */
struct TreeShape
{
	float height;                                             // above the ground
	float below;                                              // how deep it goes into the ground
	float trunk;                                              // radius of the trunk; 0 for what has none
	float reach[12];                                          // how far any part below 1/12, 2/12 ... of the height is from the middle
};
extern ORBITCORE_API const TreeShape TreeShapes[TreeCount];

/** The spans after `cz` make it better and may be empty. All places are metres from the corner of the chunk, as in Part. */
struct TreesInput
{
	const Arrays& chunk;
	int cx = 0, cz = 0;                                       // which square, as in the file name
	std::span<const Hedge> hedges;                            // from buildStreet
	std::span<const BuildingInfo::Door> doors;                // from build: nothing grows before them, pots stand beside the main ones
	std::span<const Solid> solids;                            // of houses and the street: nothing grows into them
	std::span<const Part> parts;                              // of houses and the street: plants on wall tops, in gutters and beside drains
};

/** One square with every plant except grass. Colour: a tint round one, for slots with `tint`. Wear: 0 fresh, 1 dry. Extra is not used. */
ORBITCORE_API Placed buildTrees(const TreesInput& in);
/** The same square from far away: the light version of the same trees at the same places. It reads only the chunk. */
ORBITCORE_API Placed buildTreesFar(const TreesInput& in);

/** A tuft of grass or a small weed: 24 bytes. */
struct GrassTuft
{
	Vec3 at;                                                  // metres from the corner of the chunk
	float yaw = 0;
	float size = 1;                                           // along all three axes
	uint8_t part = 0;                                         // a TreePart of kind Grass; all of them fit in a byte
	uint8_t r = 128, g = 128, b = 128;                        // the tint, 128 is one
	Color colour() const { return {static_cast<float>(r) / 128, static_cast<float>(g) / 128, static_cast<float>(b) / 128}; }
};
static_assert(sizeof(GrassTuft) == 24 && TreeCount <= 256);

inline constexpr int GrassTiles = 8;                          // along each side of a chunk
inline constexpr float GrassTile = ChunkSize / GrassTiles;    // 32 m

/**
 * The grass of one tile (0 to 7 east and south), added to `out`, at most about 5,000 tufts. Any first part of what it adds is spread evenly
 * over the tile, so further away the game can draw the first half or the first tenth.
 */
ORBITCORE_API void growGrass(const Arrays& chunk, int cx, int cz, int tileX, int tileZ, std::vector<GrassTuft>& out);
}
