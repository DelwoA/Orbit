#pragma once
// The force between a tyre and the road.
#include "OrbitCore/Api.h"
#include "OrbitCore/Math.h"

namespace orbit::vehicle
{
enum class Surface : uint8_t { Asphalt, Concrete, Laterite, Gravel, Grass, Mud, Metal };

struct SurfaceGrip
{
	float grip;                                               // times that of the tyre on dry asphalt
	float stiffness;                                          // loose ground gives way: the best grip comes at a larger slip
	float rolling;                                            // times the rolling drag on asphalt
	float falls;                                              // how much grip is lost once it slides, 1 as on asphalt
};
ORBITCORE_API SurfaceGrip gripOf(Surface surface, float wet);

struct Tyre
{
	float grip = 0.95f;                                       // friction at the load at rest
	float loadLoss = 0.12f;                                   // of the grip when the load doubles
	float along = 22, across = 16;                            // stiffness: force per slip, as a multiple of the load
	float camber = 0;                                         // side force per radian of lean, as a multiple of the load
	float settleAlong = 0.2f, settleAcross = 0.45f;           // metres to roll before the force has built up
	float rolling = 0.012f;
	float squash = 0.018f;                                    // metres it gives under the load at rest
};

struct TyreForce
{
	float along = 0, across = 0;
	float used = 0;                                           // 1 at the most grip, above it slides
};

/** The most force the tyre can give in any direction. */
ORBITCORE_API float mostForce(const Tyre& tyre, const SurfaceGrip& ground, float load, float loadAtRest);

/** `along` is the slip that drives (positive) or brakes, `across` pushes to the right when positive, `lean` is in radians to the right. */
ORBITCORE_API TyreForce tyreForce(const Tyre& tyre, const SurfaceGrip& ground, float load, float loadAtRest, float along, float across, float lean);
}
