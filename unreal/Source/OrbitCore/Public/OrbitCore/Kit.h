#pragma once
// The modelled parts that houses and shops are made of. pipeline/unreal/kit.py models them and says there what each looks like.
// The second column says what Part::extra means; it is empty where the number is not used.
#include "OrbitCore/Api.h"
#include "OrbitCore/Math.h"

namespace orbit
{
#define ORBIT_KIT_PARTS(X) \
	/* Boxes one metre on each side, x and z about the middle, y from 0 up: they get their size from the rules. */ \
	X(Wall, "0 where rain runs down from the top edge, 1 where a roof keeps the top dry") \
	X(WallCement, "0 where rain runs down from the top edge, 1 where a roof keeps the top dry") \
	X(WallBlock, "0 where rain runs down from the top edge, 1 where a roof keeps the top dry") \
	X(WallBrick, "0 where rain runs down from the top edge, 1 where a roof keeps the top dry") \
	X(InnerWall, "") \
	X(Trim, "") \
	X(Concrete, "") \
	X(RoofDeck, "") \
	X(Floor, "") \
	X(FloorTile, "") \
	X(Panel, "") \
	X(Timber, "") \
	X(Steel, "") \
	X(Glass, "") \
	X(Dark, "") \
	/* The triangle of a wall below a gable roof: 1 long, z from -1 to 1, 1 high. */ \
	X(Gable, "0 where rain runs down from the top edge, 1 where a roof keeps the top dry") \
	X(GableCement, "0 where rain runs down from the top edge, 1 where a roof keeps the top dry") \
	X(GableBlock, "0 where rain runs down from the top edge, 1 where a roof keeps the top dry") \
	/* Profiles 1 long, to be made longer along x. */ \
	X(Band, "") \
	X(Coping, "") \
	X(Cornice, "") \
	X(Ledge, "") \
	X(Hood, "") \
	X(Step, "") \
	X(Steps3, "") \
	X(Steps6, "") \
	X(Sill, "") \
	/* Fixed lengths that may be stretched by about a quarter. */ \
	X(Gutter, "") \
	X(Cables, "") \
	/* Columns, 2.7 high. */ \
	X(ColumnSquare, "") \
	X(ColumnRound, "") \
	X(ColumnTurned, "") \
	X(ColumnPlain, "") \
	X(PillarStub, "") \
	X(SteelPost, "") \
	/* Windows: origin in the middle of the foot of the opening, back at z = 0. */ \
	X(WindowTimber1, "the room behind the glass: 0 home, 1 shop, 2 office, 3 class room, 4 stairs") \
	X(WindowTimber2, "the room behind the glass: 0 home, 1 shop, 2 office, 3 class room, 4 stairs") \
	X(WindowTimber3, "the room behind the glass: 0 home, 1 shop, 2 office, 3 class room, 4 stairs") \
	X(WindowTimber4, "the room behind the glass: 0 home, 1 shop, 2 office, 3 class room, 4 stairs") \
	X(WindowTimber2Open, "the room behind the glass: 0 home, 1 shop, 2 office, 3 class room, 4 stairs") \
	X(WindowTimber3Open, "the room behind the glass: 0 home, 1 shop, 2 office, 3 class room, 4 stairs") \
	X(WindowAlu1, "the room behind the glass: 0 home, 1 shop, 2 office, 3 class room, 4 stairs") \
	X(WindowAlu2, "the room behind the glass: 0 home, 1 shop, 2 office, 3 class room, 4 stairs") \
	X(WindowAlu3, "the room behind the glass: 0 home, 1 shop, 2 office, 3 class room, 4 stairs") \
	X(WindowAlu4, "the room behind the glass: 0 home, 1 shop, 2 office, 3 class room, 4 stairs") \
	X(WindowArch, "the room behind the glass: 0 home, 1 shop, 2 office, 3 class room, 4 stairs") \
	X(WindowLouvre, "the room behind the glass: 0 home, 1 shop, 2 office, 3 class room, 4 stairs") \
	X(WindowTopHung, "the room behind the glass: 0 home, 1 shop, 2 office, 3 class room, 4 stairs") \
	X(WindowStrip, "the room behind the glass: 0 home, 1 shop, 2 office, 3 class room, 4 stairs") \
	X(WindowTall, "the room behind the glass: 0 home, 1 shop, 2 office, 3 class room, 4 stairs") \
	X(VentBlocks, "") \
	X(VentWall, "") \
	X(Surround1, "") \
	X(Surround2, "") \
	X(Surround3, "") \
	X(Surround4, "") \
	X(SurroundSmall, "") \
	X(SurroundDoor, "") \
	X(SurroundDouble, "") \
	X(GrillBars2, "") \
	X(GrillBars3, "") \
	X(GrillSquares2, "") \
	X(GrillSquares3, "") \
	X(GrillDiamonds2, "") \
	X(GrillDiamonds3, "") \
	X(GrillWaves2, "") \
	X(GrillWaves3, "") \
	X(GrillSun2, "") \
	X(GrillSun3, "") \
	X(HoodTile2, "") \
	X(HoodTile3, "") \
	/* Doors, 2.2 high. */ \
	X(DoorPanel, "the room behind the glass: 0 home, 1 shop, 2 office, 3 class room, 4 stairs") \
	X(DoorDouble, "the room behind the glass: 0 home, 1 shop, 2 office, 3 class room, 4 stairs") \
	X(DoorGlazed, "the room behind the glass: 0 home, 1 shop, 2 office, 3 class room, 4 stairs") \
	X(DoorSteel, "the room behind the glass: 0 home, 1 shop, 2 office, 3 class room, 4 stairs") \
	X(DoorSheet, "the room behind the glass: 0 home, 1 shop, 2 office, 3 class room, 4 stairs") \
	/* Shop fronts, 3.0 by 2.6, and those of a supermarket, 4.0 by 3.2. */ \
	X(ShutterClosed, "") \
	X(ShutterHalf, "") \
	X(ShutterOpen, "") \
	X(FoldingClosed, "") \
	X(FoldingOpen, "") \
	X(ShopGlass, "the room behind the glass: 0 home, 1 shop, 2 office, 3 class room, 4 stairs") \
	X(ShopGlassOpen, "the room behind the glass: 0 home, 1 shop, 2 office, 3 class room, 4 stairs") \
	X(SuperGlass, "the room behind the glass: 0 home, 1 shop, 2 office, 3 class room, 4 stairs") \
	X(SuperDoor, "the room behind the glass: 0 home, 1 shop, 2 office, 3 class room, 4 stairs") \
	/* Railings 2.0 long, or 1.0 with an S. */ \
	X(RailSteel, "") \
	X(RailSteelS, "") \
	X(RailCurls, "") \
	X(RailCurlsS, "") \
	X(RailBaluster, "") \
	X(RailBalusterS, "") \
	X(RailGlass, "") \
	X(RailGlassS, "") \
	X(RailPipe, "") \
	X(RailPipeS, "") \
	X(RailBlock, "") \
	X(RailBlockS, "") \
	/* Stairs of 3.1 that climb towards +x, and round the origin. */ \
	X(StairStraight, "") \
	X(StairSpiral, "") \
	/* Roofs of clay tiles; Old has the small half round ones. */ \
	X(TileHip0, "") \
	X(TileLong0, "") \
	X(TileShort0, "") \
	X(TileVerge0, "") \
	X(TileHip1, "") \
	X(TileLong1, "") \
	X(TileShort1, "") \
	X(TileVerge1, "") \
	X(TileHip2, "") \
	X(TileLong2, "") \
	X(TileShort2, "") \
	X(TileVerge2, "") \
	X(TileHip3, "") \
	X(TileLong3, "") \
	X(TileShort3, "") \
	X(TileVerge3, "") \
	X(TileHip4, "") \
	X(TileLong4, "") \
	X(TileShort4, "") \
	X(TileVerge4, "") \
	X(TileHip5, "") \
	X(TileLong5, "") \
	X(TileShort5, "") \
	X(TileVerge5, "") \
	X(TileHip6, "") \
	X(TileLong6, "") \
	X(TileShort6, "") \
	X(TileVerge6, "") \
	X(OldHip0, "") \
	X(OldLong0, "") \
	X(OldShort0, "") \
	X(OldVerge0, "") \
	X(OldHip1, "") \
	X(OldLong1, "") \
	X(OldShort1, "") \
	X(OldVerge1, "") \
	X(OldHip2, "") \
	X(OldLong2, "") \
	X(OldShort2, "") \
	X(OldVerge2, "") \
	X(OldHip3, "") \
	X(OldLong3, "") \
	X(OldShort3, "") \
	X(OldVerge3, "") \
	/* Roofs of sheets. */ \
	X(CementLong0, "") \
	X(CementShort0, "") \
	X(CementVerge0, "") \
	X(CementLong1, "") \
	X(CementShort1, "") \
	X(CementVerge1, "") \
	X(CementLong2, "") \
	X(CementShort2, "") \
	X(CementVerge2, "") \
	X(CementLong3, "") \
	X(CementShort3, "") \
	X(CementVerge3, "") \
	X(MetalLong0, "") \
	X(MetalShort0, "") \
	X(MetalVerge0, "") \
	X(MetalLong1, "") \
	X(MetalShort1, "") \
	X(MetalVerge1, "") \
	X(MetalLong2, "") \
	X(MetalShort2, "") \
	X(MetalVerge2, "") \
	X(MetalLong3, "") \
	X(MetalShort3, "") \
	X(MetalVerge3, "") \
	X(MetalLong4, "") \
	X(MetalShort4, "") \
	X(MetalVerge4, "") \
	X(IronLong0, "") \
	X(IronShort0, "") \
	X(IronVerge0, "") \
	X(IronLong1, "") \
	X(IronShort1, "") \
	X(IronVerge1, "") \
	X(IronLong2, "") \
	X(IronShort2, "") \
	X(IronVerge2, "") \
	/* Roofs of verandahs, 2.15 long. */ \
	X(LeanTile, "") \
	X(LeanCement, "") \
	X(LeanMetal, "") \
	/* On roofs. */ \
	X(TankLarge, "") \
	X(TankSmall, "") \
	X(StandConcrete, "") \
	X(StandSteel, "") \
	X(SolarPanels, "") \
	X(Dish, "") \
	X(Antenna, "") \
	X(LightningRod, "") \
	X(RoofFrame, "") \
	/* On walls. */ \
	X(AcUnit, "") \
	X(Meter, "") \
	X(ExhaustFan, "") \
	X(Downpipe, "") \
	X(DownpipeHead, "") \
	X(WastePipe, "") \
	X(WallLamp, "1 when it gives light at night") \
	X(TubeLight, "1 when it gives light at night") \
	X(CeilingFan, "") \
	X(AwningSheet, "") \
	X(AwningCanvas, "") \
	X(AwningGlass, "") \
	/* Frames for boards. */ \
	X(SignBox, "1 when it gives light at night") \
	X(SignLit, "1 when it gives light at night") \
	X(SignBlade, "1 when it gives light at night") \
	X(SignRoof, "1 when it gives light at night") \
	/* Temple, school, filling station, warehouse. */ \
	X(Dagoba, "") \
	X(BoWall, "") \
	X(TempleColumn, "") \
	X(TempleFinial, "") \
	X(TempleArch, "") \
	X(SchoolMesh, "") \
	X(FuelCanopy, "") \
	X(FuelColumn, "") \
	X(FuelPump, "") \
	X(FuelPrices, "") \
	X(WarehouseDoor, "") \
	X(SheetWall, "") \
	X(IronWall, "") \
	X(PlankWall, "") \
	X(RoofVent, "") \
	/* Only for buildings far away. */ \
	X(FarWindows2, "") \
	X(FarWindows4, "") \
	X(FarShops, "")

#define X(name, extra) name,
enum class Kit : uint16_t { ORBIT_KIT_PARTS(X) Count };
#undef X
inline constexpr int KitCount = static_cast<int>(Kit::Count);

/** The lowest and highest corner of a model at size 1, in metres. */
struct KitBounds { Vec3 lo, hi; };

extern ORBITCORE_API const char* const KitNames[KitCount];       // the names of the files
extern ORBITCORE_API const char* const KitExtra[KitCount];
extern ORBITCORE_API const KitBounds KitSizes[KitCount];
}
