#include "OrbitCore/VehicleTyre.h"

namespace orbit::vehicle
{
SurfaceGrip gripOf(Surface surface, float wet)
{
	struct Row { SurfaceGrip dry, wet; };
	static constexpr Row rows[] = {
		{{1.00f, 1.00f, 1.0f, 1.0f}, {0.72f, 0.95f, 1.1f, 1.2f}},   // asphalt
		{{0.95f, 1.00f, 1.0f, 1.0f}, {0.68f, 0.95f, 1.1f, 1.2f}},   // concrete
		{{0.70f, 0.60f, 2.2f, 0.4f}, {0.48f, 0.45f, 3.5f, 0.4f}},   // laterite: packed red earth
		{{0.62f, 0.45f, 2.5f, 0.2f}, {0.58f, 0.45f, 2.8f, 0.2f}},   // gravel
		{{0.55f, 0.45f, 5.0f, 0.4f}, {0.35f, 0.40f, 6.0f, 0.4f}},   // grass
		{{0.42f, 0.30f, 10.f, 0.1f}, {0.30f, 0.25f, 12.f, 0.1f}},   // mud
		{{0.45f, 0.90f, 1.0f, 0.6f}, {0.28f, 0.90f, 1.0f, 0.6f}},   // metal: drain covers, a ramp
	};
	const Row& r = rows[static_cast<size_t>(surface)];
	const float t = clamp01(wet);
	return {lerp(r.dry.grip, r.wet.grip, t), lerp(r.dry.stiffness, r.wet.stiffness, t), lerp(r.dry.rolling, r.wet.rolling, t), lerp(r.dry.falls, r.wet.falls, t)};
}

namespace
{
// The magic formula, sin(C atan(B r - E (B r - atan(B r)))), with a slope of 1 at the start: r is the force without a limit over the most grip.
constexpr float Bend = -0.5f;
constexpr float PeakAt = 2.42f;                               // where it reaches 1 for a shape of 1.4

float curve(float r, float shape)
{
	const float b = r / shape;
	return std::sin(shape * std::atan(b - Bend * (b - std::atan(b))));
}
}

float mostForce(const Tyre& tyre, const SurfaceGrip& ground, float load, float loadAtRest)
{
	return load * tyre.grip * ground.grip * std::max(0.4f, 1 - tyre.loadLoss * (load / loadAtRest - 1));
}

TyreForce tyreForce(const Tyre& tyre, const SurfaceGrip& ground, float load, float loadAtRest, float along, float across, float lean)
{
	if (load <= 0 || loadAtRest <= 0) { return {}; }
	const float relative = load / loadAtRest;
	const float most = mostForce(tyre, ground, load, loadAtRest);
	// The side stiffness grows slower than the load: a wheel pair with uneven loads steers less than one with even loads.
	const float bending = std::sin(2 * std::atan(relative / 1.8f)) / std::sin(2 * std::atan(1 / 1.8f));
	const float x = along * tyre.along * ground.stiffness * load / most;
	const float y = (across * tyre.across * bending * loadAtRest + lean * tyre.camber * load) * ground.stiffness / most;
	const float both = std::sqrt(x * x + y * y);
	if (both < 1e-6f) { return {}; }
	const float force = most * curve(both, 1 + 0.4f * ground.falls);
	return {force * x / both, force * y / both, both / PeakAt};
}
}
