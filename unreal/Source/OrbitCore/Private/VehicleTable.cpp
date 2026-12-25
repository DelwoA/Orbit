#include "OrbitCore/VehicleTable.h"

// Figures of the class each vehicle belongs to, from maker's data sheets where they are common knowledge: mass, power, torque, ratios and tyre
// sizes. Heights of the centre of mass, springs and tyre grip are estimates that give the behaviour such vehicles are known for.
// Masses are with a driver of 75 kg. Where the wheels are comes from the model.

namespace orbit::vehicle
{
namespace
{
Tyre tyreOf(float grip, float across, float squash, float rolling = 0.012f)
{
	Tyre t;
	t.grip = grip;
	t.across = across;
	t.along = across * 1.4f;
	t.squash = squash;
	t.rolling = rolling;
	return t;
}

/** An ordinary car: strut in front, beam or links behind. */
VehicleModel car(const char* name, const char* title, float mass, float height, float inFront, Tyre tyre)
{
	VehicleModel m;
	m.name = name;
	m.title = title;
	m.mass = mass;
	m.centre.y = height;
	Axle a;
	a.tyre = tyre;
	a.weight = inFront;
	a.steers = 1;
	a.frequency = 1.25f; a.bump = 0.22f; a.rebound = 0.42f; a.antiRoll = 0.55f; a.rollCentre = 0.07f;
	a.brakes = 0.80f;                                         // a little more than the tyres can hold
	Axle b = a;
	b.steers = 0;
	b.frequency = 1.4f; b.antiRoll = 0.25f; b.rollCentre = 0.16f;
	b.brakes = 0.33f;
	b.handbrakes = 0.40f;
	m.axles = {a, b};
	return m;
}

void front(VehicleModel& m) { m.axles[0].drives = 1; }
void rear(VehicleModel& m) { m.axles[1].drives = 1; }

VehicleModel tuktuk()
{
	VehicleModel m = car("tuktuk", "Three-wheeler", 420, 0.56f, 0.34f, tyreOf(0.82f, 12, 0.012f, 0.016f));   // a 200 cc four-stroke with three seats
	m.gyration = {0.46f, 0.72f, 0.78f};
	m.dragArea = 1.2f; m.lift = 0;
	m.engine = {1300, 5800, 0.009f, {{{1000, 12.5f}, {2500, 16.0f}, {3500, 17.2f}, {4500, 16.2f}, {5200, 14.2f}, {5900, 11.0f}}}, 1.4f, 0.0006f};
	m.gearbox = {Gears::Manual, 4, {4.60f, 2.55f, 1.62f, 1.06f}, 5.0f, 5.95f, 0.45f, 0.84f, 1.9f};
	m.axles[0].single = true;
	m.axles[0].frequency = 1.7f; m.axles[0].wheelMass = 11; m.axles[0].brakes = 0.22f; m.axles[0].up = 0.07f; m.axles[0].down = 0.06f;
	m.axles[1].frequency = 1.6f; m.axles[1].wheelMass = 12; m.axles[1].brakes = 0.50f; m.axles[1].handbrakes = 0.45f; m.axles[1].antiRoll = 0; m.axles[1].rollCentre = 0.12f;
	m.axles[1].up = 0.07f; m.axles[1].down = 0.06f;
	rear(m);
	m.lock = 0.62f; m.steeringRatio = 1;
	m.water = {0.45f, 0.24f};
	return m;
}

VehicleModel twoWheeler(const char* name, const char* title, float mass, float height, float inFront, Tyre tyre)
{
	VehicleModel m = car(name, title, mass, height, inFront, tyre);
	m.twoWheels = true;
	m.gyration = {0.30f, 0.46f, 0.52f};
	m.dragArea = 0.44f; m.lift = 0;
	for (Axle& a : m.axles)
	{
		a.single = true;
		a.wheelMass = 12; a.frequency = 2.0f; a.bump = 0.25f; a.rebound = 0.5f; a.antiRoll = a.rollCentre = 0;
		a.up = 0.07f; a.down = 0.05f;
		a.antiDive = 0;
		a.tyre.camber = 0.95f; a.tyre.settleAcross = 0.18f; a.tyre.settleAlong = 0.15f;
	}
	m.axles[0].brakes = 0.75f; m.axles[1].brakes = 0.45f; m.axles[1].handbrakes = 0.30f;
	rear(m);
	m.lock = 0.62f; m.steeringRatio = 1;
	m.abs = true;                                             // a rider with a feeling for the brakes, not a machine: a locked front wheel is a fall
	return m;
}

VehicleModel pulsar()
{
	VehicleModel m = twoWheeler("pulsar", "Pulsar motorbike", 200, 0.62f, 0.46f, tyreOf(0.98f, 15, 0.012f, 0.014f));   // 135 cc, 10 kW
	m.engine = {1400, 10000, 0.0036f, {{{1500, 7.2f}, {4000, 9.6f}, {6000, 10.8f}, {7500, 11.4f}, {9000, 10.5f}, {10200, 8.0f}}}, 1.0f, 0.00022f};
	m.gearbox = {Gears::Manual, 5, {2.92f, 1.88f, 1.38f, 1.08f, 0.92f}, 0, 9.9f, 0.22f, 0.88f, 1.9f};
	m.water = {0.62f, 0.25f};
	return m;
}

VehicleModel scooter()
{
	VehicleModel m = twoWheeler("scooter", "Scooter", 185, 0.60f, 0.42f, tyreOf(0.92f, 14, 0.014f, 0.017f));   // 110 cc, 6 kW, belt drive
	m.engine = {1700, 8600, 0.004f, {{{2000, 6.8f}, {4000, 8.4f}, {5500, 8.8f}, {7000, 7.8f}, {8000, 6.6f}, {8800, 5.0f}}}, 0.9f, 0.00022f};
	m.gearbox = {Gears::Cvt, 1, {2.55f, 0.82f}, 0, 9.6f, 0.1f, 0.78f, 1.9f};
	m.water = {0.40f, 0.18f};
	return m;
}

VehicleModel bus()
{
	VehicleModel m = car("bus", "Bus", 8800, 1.18f, 0.36f, tyreOf(0.72f, 8.5f, 0.030f, 0.0085f));      // 118 kW diesel in front, half a load of people
	m.gyration = {1.02f, 3.05f, 3.1f};
	m.dragArea = 4.6f; m.lift = 0;
	m.engine = {600, 2500, 1.1f, {{{600, 380}, {1000, 500}, {1400, 550}, {1800, 540}, {2400, 470}, {2600, 330}}}, 55, 0.05f};
	m.gearbox = {Gears::Manual, 5, {6.90f, 4.02f, 2.35f, 1.50f, 1.0f}, 6.3f, 5.29f, 0.85f, 0.88f, 1.8f};
	m.axles[0].frequency = 1.35f; m.axles[0].wheelMass = 330; m.axles[0].antiRoll = 0.4f; m.axles[0].rollCentre = 0.42f;
	m.axles[1].frequency = 1.5f; m.axles[1].wheelMass = 540; m.axles[1].antiRoll = 0.2f; m.axles[1].rollCentre = 0.60f;
	for (Axle& a : m.axles) { a.up = 0.10f; a.down = 0.10f; a.bump = 0.16f; a.rebound = 0.34f; a.tyre.settleAcross = 0.8f; a.tyre.settleAlong = 0.35f; }
	m.axles[0].brakes = 0.30f; m.axles[1].brakes = 0.37f; m.axles[1].handbrakes = 0.34f;       // air brakes hold less than those of a car
	rear(m);
	m.lock = 0.72f; m.steeringRatio = 22;
	m.water = {1.0f, 0.45f};
	return m;
}

VehicleModel lorry()
{
	VehicleModel m = car("lorry", "Lorry", 3900, 0.98f, 0.40f, tyreOf(0.76f, 9.5f, 0.024f, 0.0095f));   // 75 kW diesel, 2.7 t empty and a small load
	m.gyration = {0.88f, 1.85f, 1.9f};
	m.dragArea = 3.2f; m.lift = 0;
	m.engine = {650, 3000, 0.42f, {{{650, 210}, {1100, 280}, {1500, 300}, {2100, 290}, {2800, 256}, {3100, 170}}}, 32, 0.022f};
	m.gearbox = {Gears::Manual, 5, {5.60f, 3.12f, 1.82f, 1.22f, 0.88f}, 5.4f, 4.55f, 0.55f, 0.88f, 1.8f};
	m.axles[0].frequency = 1.55f; m.axles[0].wheelMass = 130; m.axles[0].antiRoll = 0.35f; m.axles[0].rollCentre = 0.38f;
	m.axles[1].frequency = 1.8f; m.axles[1].wheelMass = 220; m.axles[1].antiRoll = 0.1f; m.axles[1].rollCentre = 0.55f;
	for (Axle& a : m.axles) { a.up = 0.09f; a.down = 0.09f; a.bump = 0.16f; a.rebound = 0.34f; a.tyre.settleAcross = 0.65f; a.tyre.settleAlong = 0.3f; }
	m.axles[0].brakes = 0.36f; m.axles[1].brakes = 0.37f; m.axles[1].handbrakes = 0.34f;
	rear(m);
	m.lock = 0.62f; m.steeringRatio = 22;
	m.water = {0.95f, 0.45f};
	return m;
}

VehicleModel van()
{
	VehicleModel m = car("van", "Buddy van", 930, 0.66f, 0.52f, tyreOf(0.84f, 13, 0.016f, 0.013f));     // 660 cc, 36 kW, engine under the seats
	m.gyration = {0.56f, 1.02f, 1.05f};
	m.dragArea = 0.92f;
	m.engine = {900, 6800, 0.05f, {{{900, 42}, {2500, 57}, {4000, 62}, {5000, 60.5f}, {5800, 59}, {6900, 44}}}, 7, 0.0022f};
	m.gearbox = {Gears::Manual, 5, {3.58f, 2.09f, 1.53f, 1.0f, 0.855f}, 3.7f, 5.125f, 0.38f, 0.88f, 1.9f};
	m.axles[0].frequency = 1.45f; m.axles[1].frequency = 1.6f; m.axles[1].rollCentre = 0.26f;
	for (Axle& a : m.axles) { a.wheelMass = 24; }
	rear(m);
	m.lock = 0.66f; m.steeringRatio = 18;
	m.water = {0.62f, 0.30f};
	return m;
}

VehicleModel corollaE80()
{
	VehicleModel m = car("corolla_e80", "Corolla KE80", 945, 0.53f, 0.60f, tyreOf(0.86f, 14, 0.017f, 0.013f));   // 1.3 litres, 55 kW, front wheel drive
	m.gyration = {0.52f, 1.18f, 1.2f};
	m.dragArea = 0.70f;
	m.engine = {800, 6500, 0.11f, {{{800, 74}, {2500, 95}, {4000, 104}, {5000, 98}, {6000, 87}, {6700, 68}}}, 11, 0.0032f};
	m.gearbox = {Gears::Manual, 5, {3.545f, 1.904f, 1.31f, 0.969f, 0.815f}, 3.25f, 3.72f, 0.35f, 0.91f, 1.9f};
	for (Axle& a : m.axles) { a.wheelMass = 28; }
	front(m);
	m.lock = 0.64f; m.steeringRatio = 19;
	m.water = {0.68f, 0.26f};
	return m;
}

VehicleModel corollaE70()
{
	VehicleModel m = car("corolla_e70", "Corolla DX", 940, 0.55f, 0.55f, tyreOf(0.83f, 13, 0.018f, 0.013f));     // 1.3 litres, 48 kW, live rear axle
	m.gyration = {0.52f, 1.16f, 1.2f};
	m.dragArea = 0.80f;
	m.engine = {750, 6100, 0.12f, {{{750, 72}, {2200, 94}, {3600, 101}, {4600, 95}, {5600, 82}, {6300, 58}}}, 11, 0.0034f};
	m.gearbox = {Gears::Manual, 5, {3.587f, 2.022f, 1.384f, 1.0f, 0.861f}, 3.484f, 4.1f, 0.38f, 0.89f, 1.9f};
	m.axles[0].antiRoll = 0.6f; m.axles[1].antiRoll = 0.05f; m.axles[1].rollCentre = 0.30f; m.axles[1].frequency = 1.5f;
	m.axles[0].wheelMass = 28; m.axles[1].wheelMass = 46;
	rear(m);
	m.lock = 0.66f; m.steeringRatio = 19;
	m.water = {0.72f, 0.26f};
	return m;
}

VehicleModel micra()
{
	VehicleModel m = car("micra", "Micra", 1060, 0.55f, 0.61f, tyreOf(0.96f, 17, 0.017f, 0.0105f));    // 0.9 litres with a turbo, 66 kW
	m.gyration = {0.54f, 1.16f, 1.2f};
	m.dragArea = 0.64f;
	m.engine = {800, 6200, 0.11f, {{{800, 78}, {1700, 128}, {2250, 145}, {4000, 142}, {5400, 117}, {6300, 84}}}, 11, 0.0033f};
	m.gearbox = {Gears::Manual, 5, {3.727f, 1.957f, 1.233f, 0.903f, 0.72f}, 3.55f, 4.21f, 0.32f, 0.92f, 1.9f};
	front(m);
	m.lock = 0.62f; m.steeringRatio = 15; m.abs = m.tractionControl = true;
	m.water = {0.70f, 0.24f};
	return m;
}

VehicleModel tucson()
{
	VehicleModel m = car("tucson", "Tucson", 1590, 0.65f, 0.57f, tyreOf(0.95f, 16, 0.018f, 0.011f));   // 2 litres, 114 kW, six speeds, all wheels
	m.gyration = {0.60f, 1.30f, 1.33f};
	m.dragArea = 0.86f;
	m.engine = {700, 6500, 0.16f, {{{700, 140}, {2000, 174}, {4000, 192}, {5000, 187}, {6200, 175}, {6700, 138}}}, 17, 0.0042f};
	m.gearbox = {Gears::Automatic, 6, {4.212f, 2.637f, 1.80f, 1.386f, 1.0f, 0.772f}, 3.385f, 3.51f, 0.28f, 0.88f, 1.9f};
	m.axles[0].drives = 0.6f; m.axles[1].drives = 0.4f; m.axles[1].locks = 25;
	m.axles[0].antiRoll = 0.8f; m.axles[1].antiRoll = 0.5f;
	for (Axle& a : m.axles) { a.wheelMass = 44; a.up = 0.10f; a.down = 0.10f; }
	m.lock = 0.62f; m.steeringRatio = 15; m.abs = m.tractionControl = true;
	m.water = {0.88f, 0.34f};
	return m;
}

VehicleModel sportage()
{
	VehicleModel m = car("sportage", "Sportage", 1520, 0.64f, 0.59f, tyreOf(0.95f, 16, 0.018f, 0.011f));   // 2 litres, 120 kW, six speeds
	m.gyration = {0.60f, 1.28f, 1.31f};
	m.dragArea = 0.88f;
	m.engine = {700, 6600, 0.16f, {{{700, 140}, {2000, 176}, {4600, 197}, {5400, 193}, {6200, 184}, {6800, 140}}}, 17, 0.0042f};
	m.gearbox = {Gears::Automatic, 6, {4.212f, 2.637f, 1.80f, 1.386f, 1.0f, 0.772f}, 3.385f, 3.55f, 0.28f, 0.88f, 1.9f};
	front(m);
	m.axles[0].antiRoll = 0.8f; m.axles[1].antiRoll = 0.45f;
	for (Axle& a : m.axles) { a.wheelMass = 42; a.up = 0.10f; a.down = 0.10f; }
	m.lock = 0.62f; m.steeringRatio = 15; m.abs = m.tractionControl = true;
	m.water = {0.88f, 0.30f};
	return m;
}

VehicleModel chr()
{
	VehicleModel m = car("chr", "C-HR", 1470, 0.58f, 0.60f, tyreOf(0.97f, 17, 0.017f, 0.0105f));       // 1.2 litres with a turbo, 85 kW, belt drive
	m.gyration = {0.58f, 1.26f, 1.29f};
	m.dragArea = 0.74f;
	m.engine = {750, 5800, 0.13f, {{{750, 105}, {1500, 185}, {4000, 185}, {4700, 170}, {5400, 151}, {6000, 112}}}, 13, 0.0036f};
	m.gearbox = {Gears::Cvt, 1, {2.48f, 0.396f}, 2.60f, 5.70f, 0.1f, 0.86f, 1.9f};
	front(m);
	m.axles[0].antiRoll = 0.7f; m.axles[1].antiRoll = 0.45f;
	for (Axle& a : m.axles) { a.wheelMass = 42; }
	m.lock = 0.62f; m.steeringRatio = 14; m.abs = m.tractionControl = true;
	m.water = {0.80f, 0.27f};
	return m;
}

VehicleModel sedan()
{
	VehicleModel m = car("sedan", "Mazda 3", 1350, 0.51f, 0.60f, tyreOf(1.0f, 18, 0.017f, 0.0105f));   // 2 litres, 88 kW, six speeds
	m.gyration = {0.56f, 1.27f, 1.3f};
	m.dragArea = 0.60f;
	m.engine = {700, 6500, 0.14f, {{{700, 135}, {2000, 190}, {4000, 210}, {5000, 164}, {6000, 140}, {6700, 104}}}, 15, 0.004f};
	m.gearbox = {Gears::Automatic, 6, {3.552f, 2.022f, 1.452f, 1.0f, 0.708f, 0.599f}, 3.893f, 4.10f, 0.25f, 0.90f, 1.9f};
	front(m);
	m.axles[0].frequency = 1.35f; m.axles[1].frequency = 1.5f; m.axles[0].antiRoll = 0.7f; m.axles[1].antiRoll = 0.45f;
	for (Axle& a : m.axles) { a.wheelMass = 38; }
	m.lock = 0.61f; m.steeringRatio = 14; m.abs = m.tractionControl = true;
	m.water = {0.70f, 0.23f};
	return m;
}

constexpr size_t Many = static_cast<size_t>(Kind::Count);

std::array<VehicleModel, Many> all()
{
	std::array<VehicleModel, Many> list{tuktuk(), pulsar(), bus(), lorry(), van(), corollaE80(), corollaE70(), micra(), tucson(), sportage(), chr(), sedan(), scooter()};
	for (size_t i = 0; i < Many; ++i)
	{
		const VehicleShape& s = shape(static_cast<Kind>(i));
		list[i].size = s.size;
		prepare(list[i], s.wheels, s.wheelCount);
	}
	return list;
}
const std::array<VehicleModel, Many>& models() { static const std::array<VehicleModel, Many> list = all(); return list; }
}

const VehicleModel& model(Kind kind) { return models()[static_cast<size_t>(kind)]; }

bool find(std::string_view name, Kind& kind)
{
	for (size_t i = 0; i < Many; ++i) { if (name == models()[i].name) { kind = static_cast<Kind>(i); return true; } }
	return false;
}
}
