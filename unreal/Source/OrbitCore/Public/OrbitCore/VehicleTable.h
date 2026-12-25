#pragma once
// The vehicles of the game: how each one drives, and where the parts of its model are.
#include "OrbitCore/Vehicle.h"

#include <span>
#include <string_view>

namespace orbit::vehicle
{
/** In the order of the lists below. The scooter only has figures for driving: there is no model of it yet. */
enum class Kind : uint8_t { Tuktuk, Pulsar, Bus, Lorry, Van, CorollaE80, CorollaE70, Micra, Tucson, Sportage, Chr, Sedan, Scooter, Count };

ORBITCORE_API const VehicleModel& model(Kind kind);
/** By the name of its files. False when there is no such vehicle. */
ORBITCORE_API bool find(std::string_view name, Kind& kind);

/** One lamp: where it is, which way it shines (1 forwards, -1 backwards), and what it is. */
enum class LampUse : uint8_t { Front, Brake, Turn, Reverse };
struct Lamp { LampUse use; Vec3 at; float ways; };

/** Measured on the model by pipeline/unreal/vehicles.py; Private/VehicleShapes.cpp is made from vehicles.json, do not edit it by hand. */
struct VehicleShape
{
	const char* name;
	Vec3 size;                                                // width, height, length
	int wheelCount;
	std::array<WheelPlace, MaxWheels> wheels;                 // the hubs, in the order of VehicleModel
	Vec3 driver;                                              // the hips of the driver
	std::span<const Vec3> passengers;                         // hips
	Vec3 exhaust;
	std::span<const Lamp> lamps;
	bool plateInFront;                                        // a motorbike has only the one at the back
	Vec3 frontPlate, backPlate;
};
ORBITCORE_API const VehicleShape& shape(Kind kind);
}
