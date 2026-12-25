#pragma once
// How a vehicle drives. The game keeps the rigid body (Unreal's Chaos moves it and resolves crashes); step() reads where that body is
// and gives back the push and the turning push of this physics step. Gravity is not part of the push: the game adds it, as for any body.
//
// Axes of a vehicle, the same for all and the same as in its model: x to the right, y up, the nose at -z. The origin is on the ground
// under the middle of the vehicle. World axes are those of the map (see Math.h). Both are right handed, Unreal is left handed: a place, a
// speed and a push are (x, z, y) * 100, but a spin and a turning push are -(x, z, y), and turning pushes scale by 100 * 100.
#include "OrbitCore/Api.h"
#include "OrbitCore/Math.h"
#include "OrbitCore/VehicleTyre.h"

#include <array>
#include <functional>

namespace orbit::vehicle
{
inline constexpr float Gravity = 9.81f;
inline constexpr int MaxWheels = 4;
inline constexpr int MaxGears = 7;
inline constexpr float RpmToRad = Pi / 30;

/** A turn in space. */
struct Quat
{
	float x = 0, y = 0, z = 0, w = 1;
	constexpr Quat operator*(Quat o) const
	{
		return {w * o.x + x * o.w + y * o.z - z * o.y, w * o.y - x * o.z + y * o.w + z * o.x, w * o.z + x * o.y - y * o.x + z * o.w, w * o.w - x * o.x - y * o.y - z * o.z};
	}
	constexpr Quat back() const { return {-x, -y, -z, w}; }
	constexpr Vec3 turn(Vec3 v) const { const Vec3 q{x, y, z}; const Vec3 t = cross(q, v) * 2; return v + t * w + cross(q, t); }
	static Quat about(Vec3 axis, float angle) { const float s = std::sin(angle / 2); return {axis.x * s, axis.y * s, axis.z * s, std::cos(angle / 2)}; }
};
inline Quat normal(Quat q) { const float k = 1 / std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w); return {q.x * k, q.y * k, q.z * k, q.w * k}; }

/** The rigid body as the physics engine has it at the start of the step. */
struct Body
{
	Vec3 at;                                                  // the centre of mass, metres
	Quat turn;                                                // from the axes of the vehicle to the world
	Vec3 speed;                                               // of the centre of mass
	Vec3 spin;                                                // radians per second, about the axes of the world
};

/** What to apply at the centre of mass for the whole step, in world axes: newtons and newton metres. */
struct Push { Vec3 force, turning; };

/** What a wheel finds under it. */
struct Contact
{
	bool hit = false;
	Vec3 at;                                                  // a point on the surface
	Vec3 normal{0, 1, 0};
	Surface surface = Surface::Asphalt;
	float wet = 0;                                            // 0 dry, 1 wet all over
	float water = 0;                                          // metres of water above the surface
	Vec3 speed;                                               // of the thing that was hit, for example the floor of a ferry or a car roof
};

/** Casts from `from` along `direction` (length 1), at most `reach` metres. The vehicle itself must not count. Called once per wheel and step. */
using Ground = std::function<Contact(Vec3 from, Vec3 direction, float reach)>;

// ---- What a vehicle is -------------------------------------------------------------------------------------------------------------------

struct Axle
{
	bool single = false;                                      // one wheel in the middle
	float weight = 0.5f;                                      // share of the weight it carries at rest: set it for the front, prepare() places the centre of mass and fills in the rear
	float frequency = 1.3f;                                   // of the body on its springs, bounces per second
	float bump = 0.2f, rebound = 0.4f;                        // damping, as a share of critical
	float antiRoll = 0;                                       // stiffness of the bar as a share of the spring
	float rollCentre = 0.08f;                                 // height above the road, metres
	float antiDive = 0.3f;                                    // how much of the dive under braking the links take, 0 to 1
	float up = 0.09f, down = 0.09f;                           // travel from rest to the bump stop and to full droop, metres
	float steers = 0;                                         // share of the steering angle
	float drives = 0;                                         // share of the engine's torque; both axles add up to 1
	float brakes = 0;                                         // the most the foot brake slows the vehicle with this axle, in g
	float handbrakes = 0;
	float locks = 0;                                          // limited slip: newton metres per radian per second between left and right
	float wheelMass = 35;                                     // one wheel with its hub, kg
	Tyre tyre;
};

enum class Gears : uint8_t { Manual, Automatic, Cvt };

struct TorquePoint { float rpm, torque; };

struct Engine
{
	float idle = 800, limit = 6000;                           // rpm
	float inertia = 0.12f;                                    // with the flywheel, kg m2
	std::array<TorquePoint, 6> curve{};                       // full throttle
	float drag = 12, dragPerRpm = 0.004f;                     // engine braking, newton metres
};

struct Gearbox
{
	Gears kind = Gears::Manual;
	int count = 5;
	std::array<float, MaxGears> ratio{};                      // for a CVT the first is the lowest and the second the highest
	float reverse = 3.5f, final = 4;
	float changeTime = 0.35f;                                 // seconds without drive
	float efficiency = 0.9f;
	float clutch = 1.9f;                                      // the most the clutch holds, as a multiple of the engine's strongest torque
};

struct Water
{
	float intake = 0.75f;                                     // height at which water gets into the engine
	float floor = 0.3f;                                       // height of the bottom of the body
};

struct VehicleModel
{
	const char* name = "";                                    // as in the game's files: "tuktuk", "van"
	const char* title = "";                                   // as the player reads it
	bool twoWheels = false;                                   // a rider balances it
	float mass = 1000;                                        // ready to drive, with the driver
	Vec3 centre{0, 0.5f, 0};                                  // of mass: set the height, prepare() works out z
	Vec3 gyration{0.55f, 1.25f, 1.25f};                       // radii about the nose axis, the upright axis and the side axis, metres: roll, yaw, pitch
	float dragArea = 0.7f;                                    // drag coefficient times frontal area, m2
	float lift = 0.05f;                                       // lift coefficient times area, m2; negative presses it down
	Vec3 size{1.7f, 1.4f, 4.2f};
	Engine engine;
	Gearbox gearbox;
	std::array<Axle, 2> axles;                                // front, rear
	float lock = 0.6f;                                        // the most the road wheels turn, radians
	float steeringRatio = 16;                                 // of the steering wheel to the road wheels
	bool abs = false;
	bool tractionControl = false;
	Water water;

	// The rest is worked out by prepare().
	struct Wheel
	{
		Vec3 at;                                              // the hub at rest
		int axle = 0;
		int pair = -1;                                        // the wheel on the other side, or -1
		float side = 0;                                       // -1 left, 1 right, 0 middle
		float radius = 0.3f, width = 0.18f, inertia = 1;
		float load = 0;                                       // at rest, newtons
		float spring = 0, bump = 0, rebound = 0, bar = 0;
		float tyreSpring = 0;
		float brake = 0, handbrake = 0;                       // newton metres
		float slipDamping = 0;
	};
	std::array<Wheel, MaxWheels> wheels;                      // front left, front right, rear left, rear right; a single wheel has one place
	int wheelCount = 0;
	float wheelbase = 2.5f;
	float peakTorque = 100;
	Vec3 inertia;                                             // about x, y and z of the vehicle, kg m2: give these to the physics engine
};

/** Where the wheels of a model are. Works out springs, dampers and loads from it, so the vehicle stands at the height of the model. */
struct WheelPlace { Vec3 at; float radius, width; };
ORBITCORE_API void prepare(VehicleModel& model, const std::array<WheelPlace, MaxWheels>& places, int count);

// ---- How it is driven ---------------------------------------------------------------------------------------------------------------------

struct Controls
{
	float throttle = 0, brake = 0;                            // 0 to 1
	float steer = 0;                                          // -1 left to 1 right
	float clutch = 0;                                         // the pedal, 1 is pressed; only used with ownClutch
	float lean = 0;                                           // two wheels: the rider leans further left (-1) or right (1) than the bend needs
	bool handbrake = false;
	bool reverse = false;                                     // goes into reverse once it stands; gears changed by the vehicle
	bool ignition = true;                                     // off stops the engine, on starts it
	bool byHand = false;                                      // the player changes gears
	bool ownClutch = false;                                   // and works the clutch too: then the engine can stall
	int shift = 0;                                            // by hand: 1 up, -1 down, for one step
	bool keys = true;                                         // steering from keys: the lock gets smaller with speed and the wheel turns at a human rate
};

/** One pedal axis as on a keyboard: forward drives, back brakes and then reverses. */
ORBITCORE_API void pedals(Controls& controls, float forward, float speed);

/** What a crash can do to it. The game sets these. */
struct WheelDamage
{
	bool lost = false, flat = false;
	float bend = 0;                                           // radians the wheel points off its line
	float buckle = 0;                                         // metres it is out of round
};
struct Damage
{
	float power = 1;                                          // 0 to 1
	bool engineDead = false;
	std::array<WheelDamage, MaxWheels> wheels;
};

struct WheelState
{
	float travel = 0, travelSpeed = 0;                        // up from its place at rest, metres
	float steer = 0;                                          // radians, right is positive
	float spin = 0, turned = 0;                               // radians per second forwards, and the angle to show
	float along = 0, across = 0;                              // slip of the tyre as it has built up
	float load = 0;                                           // newtons on the road
	Vec2 force;                                               // of the tyre: along, across
	float slip = 0;                                           // 0 rolls, 1 is the most grip, above 1 it slides
	float slide = 0;                                          // metres per second the rubber slides, for sound, smoke and marks
	bool onGround = false;
	Surface surface = Surface::Asphalt;
	Vec3 at;                                                  // where it touches
	float release = 0;                                        // of ABS, 0 to 1
};

/** Things that happened in the last step, for sound and pictures. */
struct Events
{
	bool gearChanged = false, stalled = false, started = false, bumpStop = false, flooded = false, fell = false, footDown = false;
};

struct VehicleState
{
	std::array<WheelState, MaxWheels> wheels;
	Damage damage;
	Events events;
	bool running = true;                                      // the engine
	bool drowned = false;                                     // water got in: it starts again only after dry()
	bool fallen = false;                                      // two wheels: lies on its side until the game picks it up with raise()
	float engine = 0;                                         // radians per second
	float load = 0;                                           // how hard the engine works, -1 (braking) to 1
	int gear = 1;                                             // -1 reverse, 0 neutral
	float ratio = 0;                                          // of the CVT
	float steer = 0;                                          // radians at the road wheels
	float speed = 0;                                          // along the nose, metres per second
	float lean = 0;                                           // two wheels: radians, right is positive
	float steeringWheel = 0;                                  // radians, right is positive

	// Memory of the driver, the gearbox and the water.
	float demand = 0, changing = 0, sinceChange = 1, starting = 0, wetEngine = 0, wantedLean = 0, cut = 0;
	bool foot = false;
	std::array<float, 2> axleSide{};
	float pull = 0;
	std::array<bool, MaxWheels> atStop{};

	float rpm() const { return engine / RpmToRad; }
};

/** A vehicle that stands or rolls at `speed`, with the engine running and the right gear in. */
ORBITCORE_API VehicleState ready(const VehicleModel& model, float speed = 0);

ORBITCORE_API void step(const VehicleModel& model, VehicleState& state, const Body& body, const Controls& controls, const Ground& ground, float dt, Push& out);

/** A crash changed the speed of a two-wheeler by this much in one blow: the rider may fall. */
ORBITCORE_API void knock(const VehicleModel& model, VehicleState& state, Vec3 change);
ORBITCORE_API void raise(VehicleState& state);
ORBITCORE_API void dry(VehicleState& state);

/** Full throttle torque at some engine speed. */
ORBITCORE_API float torqueAt(const Engine& engine, float rpm);

/** Angle of one wheel when the middle of the axle is steered by `steer`: the inner wheel turns more. */
ORBITCORE_API float ackermann(float steer, float wheelbase, float side);
}
