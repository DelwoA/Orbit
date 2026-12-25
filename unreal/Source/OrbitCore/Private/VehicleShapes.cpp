// Made by pipeline/unreal/vehicle_shapes.py from data/work/unreal/vehicles/vehicles.json. Do not edit.
#include "OrbitCore/VehicleTable.h"

namespace orbit::vehicle
{
namespace
{
constexpr Lamp tuktukLamps[] = {{LampUse::Front, {0, 0.6f, -1.8f}, 1}};
constexpr Lamp pulsarLamps[] = {{LampUse::Front, {0, 0.6f, -1.8f}, 1}};
constexpr Lamp busLamps[] = {{LampUse::Front, {0, 0.6f, -1.8f}, 1}};
constexpr Lamp lorryLamps[] = {{LampUse::Front, {0, 0.6f, -1.8f}, 1}};
constexpr Lamp vanLamps[] = {{LampUse::Front, {0, 0.6f, -1.8f}, 1}};
constexpr Lamp corollae80Lamps[] = {{LampUse::Front, {0, 0.6f, -1.8f}, 1}};
constexpr Lamp corollae70Lamps[] = {{LampUse::Front, {0, 0.6f, -1.8f}, 1}};
constexpr Lamp micraLamps[] = {{LampUse::Front, {0, 0.6f, -1.8f}, 1}};
constexpr Lamp tucsonLamps[] = {{LampUse::Front, {0, 0.6f, -1.8f}, 1}};
constexpr Lamp sportageLamps[] = {{LampUse::Front, {0, 0.6f, -1.8f}, 1}};
constexpr Lamp chrLamps[] = {{LampUse::Front, {0, 0.6f, -1.8f}, 1}};
constexpr Lamp sedanLamps[] = {{LampUse::Front, {0, 0.6f, -1.8f}, 1}};
constexpr Vec3 scooterSeats[] = {{0, 0.82f, 0.5f}};
constexpr Lamp scooterLamps[] = {{LampUse::Front, {0, 0.98f, -0.62f}, 1}, {LampUse::Brake, {0, 0.68f, 0.88f}, -1}};

const VehicleShape Shapes[] = {
	{"tuktuk", {1.272f, 1.7403f, 2.7f}, 3, {{{{0, 0.2174f, -1.1232f}, 0.2229f, 0.19f}, {{-0.6058f, 0.2174f, 0.9077f}, 0.2174f, 0.19f}, {{0.6058f, 0.2174f, 0.9077f}, 0.2174f, 0.19f}}},
		{0.35f, 0.6f, 0}, {}, {0.3f, 0.3f, 1.8f}, tuktukLamps, false, {}, {0, 0.6f, 2}},
	{"pulsar", {0.9074f, 1.2869f, 2}, 2, {{{{0, 0.3113f, -0.6887f}, 0.3113f, 0.12f}, {{0, 0.3115f, 0.6319f}, 0.3114f, 0.12f}}},
		{0.35f, 0.6f, 0}, {}, {0.3f, 0.3f, 1.8f}, pulsarLamps, false, {}, {0, 0.6f, 2}},
	{"bus", {2.3192f, 2.5734f, 10.4f}, 4, {{{{-0.8665f, 0.4615f, -2.7781f}, 0.4615f, 0.3f}, {{0.8665f, 0.4615f, -2.7781f}, 0.4615f, 0.3f}, {{-0.7849f, 0.4612f, 2.0412f}, 0.4612f, 0.3f}, {{0.7849f, 0.4612f, 2.0412f}, 0.4612f, 0.3f}}},
		{0.35f, 0.6f, 0}, {}, {0.3f, 0.3f, 1.8f}, busLamps, false, {}, {0, 0.6f, 2}},
	{"lorry", {2.8311f, 3.5168f, 5.9f}, 4, {{{{-1.2137f, 0.4229f, -1.7079f}, 0.4229f, 0.3f}, {{1.2137f, 0.4229f, -1.7079f}, 0.4229f, 0.3f}, {{-1.2137f, 0.4183f, 1.224f}, 0.4183f, 0.3f}, {{1.2137f, 0.4183f, 1.224f}, 0.4183f, 0.3f}}},
		{0.35f, 0.6f, 0}, {}, {0.3f, 0.3f, 1.8f}, lorryLamps, false, {}, {0, 0.6f, 2}},
	{"van", {1.4735f, 1.8509f, 3.2804f}, 4, {{{{-0.5817f, 0.2946f, -0.9051f}, 0.2946f, 0.19f}, {{0.5817f, 0.2946f, -0.9051f}, 0.2946f, 0.19f}, {{-0.5898f, 0.295f, 0.915f}, 0.295f, 0.19f}, {{0.5898f, 0.2946f, 0.915f}, 0.2946f, 0.19f}}},
		{0.35f, 0.6f, 0}, {}, {0.3f, 0.3f, 1.8f}, vanLamps, false, {}, {0, 0.6f, 2}},
	{"corolla_e80", {1.5236f, 1.3819f, 4.18f}, 4, {{{{-0.6901f, 0.293f, -1.2725f}, 0.293f, 0.19f}, {{0.6901f, 0.293f, -1.2725f}, 0.293f, 0.19f}, {{-0.6901f, 0.293f, 1.1558f}, 0.293f, 0.19f}, {{0.6901f, 0.293f, 1.1558f}, 0.293f, 0.19f}}},
		{0.35f, 0.6f, 0}, {}, {0.3f, 0.3f, 1.8f}, corollae80Lamps, false, {}, {0, 0.6f, 2}},
	{"corolla_e70", {1.6375f, 1.4175f, 4.23f}, 4, {{{{-0.7226f, 0.3237f, -1.4083f}, 0.3237f, 0.19f}, {{0.7226f, 0.3237f, -1.4083f}, 0.3237f, 0.19f}, {{-0.7226f, 0.3237f, 1.0391f}, 0.3237f, 0.19f}, {{0.7226f, 0.3237f, 1.0391f}, 0.3237f, 0.19f}}},
		{0.35f, 0.6f, 0}, {}, {0.3f, 0.3f, 1.8f}, corollae70Lamps, false, {}, {0, 0.6f, 2}},
	{"micra", {1.652f, 1.7102f, 3.9998f}, 4, {{{{-0.7421f, 0.3204f, -1.1717f}, 0.3204f, 0.19f}, {{0.7421f, 0.3204f, -1.1717f}, 0.3204f, 0.19f}, {{-0.7421f, 0.3204f, 1.3475f}, 0.3204f, 0.19f}, {{0.7421f, 0.3204f, 1.3475f}, 0.3204f, 0.19f}}},
		{0.35f, 0.6f, 0}, {}, {0.3f, 0.3f, 1.8f}, micraLamps, false, {}, {0, 0.6f, 2}},
	{"tucson", {1.7212f, 1.6415f, 4.48f}, 4, {{{{-0.7625f, 0.353f, -1.2698f}, 0.353f, 0.19f}, {{0.7625f, 0.353f, -1.2698f}, 0.353f, 0.19f}, {{-0.7625f, 0.353f, 1.3727f}, 0.353f, 0.19f}, {{0.7625f, 0.353f, 1.3727f}, 0.353f, 0.19f}}},
		{0.35f, 0.6f, 0}, {}, {0.3f, 0.3f, 1.8f}, tucsonLamps, false, {}, {0, 0.6f, 2}},
	{"sportage", {1.8836f, 1.7723f, 4.44f}, 4, {{{{-0.7821f, 0.3392f, -1.3161f}, 0.3392f, 0.19f}, {{0.7821f, 0.3392f, -1.3161f}, 0.3392f, 0.19f}, {{-0.7821f, 0.3392f, 1.3692f}, 0.3392f, 0.19f}, {{0.7821f, 0.3392f, 1.3692f}, 0.3392f, 0.19f}}},
		{0.35f, 0.6f, 0}, {}, {0.3f, 0.3f, 1.8f}, sportageLamps, false, {}, {0, 0.6f, 2}},
	{"chr", {1.7372f, 1.5864f, 4.39f}, 4, {{{{-0.781f, 0.3566f, -1.2555f}, 0.3566f, 0.19f}, {{0.781f, 0.3566f, -1.2555f}, 0.3566f, 0.19f}, {{-0.781f, 0.3566f, 1.3965f}, 0.3566f, 0.19f}, {{0.781f, 0.3566f, 1.3965f}, 0.3566f, 0.19f}}},
		{0.35f, 0.6f, 0}, {}, {0.3f, 0.3f, 1.8f}, chrLamps, false, {}, {0, 0.6f, 2}},
	{"sedan", {1.6056f, 1.3955f, 4.4f}, 4, {{{{-0.7311f, 0.3198f, -1.3261f}, 0.3198f, 0.19f}, {{0.7311f, 0.3198f, -1.3261f}, 0.3198f, 0.19f}, {{-0.7311f, 0.3198f, 1.2379f}, 0.3198f, 0.19f}, {{0.7311f, 0.3198f, 1.2379f}, 0.3198f, 0.19f}}},
		{0.35f, 0.6f, 0}, {}, {0.3f, 0.3f, 1.8f}, sedanLamps, false, {}, {0, 0.6f, 2}},
	{"scooter", {0.68f, 1.16f, 1.81f}, 2, {{{{0, 0.215f, -0.62f}, 0.215f, 0.09f}, {{0, 0.215f, 0.63f}, 0.215f, 0.09f}}},
		{0, 0.78f, 0.18f}, scooterSeats, {0.16f, 0.3f, 0.8f}, scooterLamps, false, {}, {0, 0.52f, 0.9f}},
};
static_assert(std::size(Shapes) == static_cast<size_t>(Kind::Count));
}

const VehicleShape& shape(Kind kind) { return Shapes[static_cast<size_t>(kind)]; }
}
