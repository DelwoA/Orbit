// Made by pipeline/unreal/vehicle_shapes.py from data/work/unreal/vehicles/vehicles.json. Do not edit.
#include "OrbitCore/VehicleTable.h"

namespace orbit::vehicle
{
namespace
{
constexpr Vec3 tuktukSeats[] = {{-0.32f, 0.62f, 0.62f}, {0, 0.62f, 0.62f}, {0.32f, 0.62f, 0.62f}};
constexpr Lamp tuktukLamps[] = {{LampUse::Brake, {-0.3847f, 0.5696f, 1.348f}, -1}, {LampUse::Brake, {0.3847f, 0.5696f, 1.348f}, -1}, {LampUse::Front, {-0.44f, 0.8f, -1.1f}, 1}, {LampUse::Front, {0.44f, 0.8f, -1.1f}, 1}, {LampUse::Turn, {-0.44f, 1.02f, -1.08f}, 1}, {LampUse::Turn, {0.44f, 1.02f, -1.08f}, 1}, {LampUse::Turn, {-0.56f, 0.58f, 1.3f}, -1}, {LampUse::Turn, {0.56f, 0.58f, 1.3f}, -1}};
constexpr Vec3 pulsarSeats[] = {{0, 0.82f, 0.68f}};
constexpr Lamp pulsarLamps[] = {{LampUse::Brake, {0, 0.9283f, 0.9309f}, -1}, {LampUse::Turn, {0, 0.8507f, -0.4924f}, 1}, {LampUse::Turn, {0, 0.8507f, -0.4924f}, 1}, {LampUse::Turn, {0, 0.8885f, 0.8147f}, -1}, {LampUse::Turn, {0, 0.8885f, 0.8147f}, -1}, {LampUse::Front, {0, 0.7828f, -0.5966f}, 1}};
constexpr Vec3 busSeats[] = {{-0.78f, 1.3328f, -2.95f}, {-0.35f, 1.3328f, -2.95f}, {0.35f, 1.3328f, -2.95f}, {0.78f, 1.3328f, -2.95f}, {-0.78f, 1.2656f, -2.35f}, {-0.35f, 1.2656f, -2.35f}, {0.35f, 1.2656f, -2.35f}, {0.78f, 1.2656f, -2.35f}, {-0.78f, 1.0976f, -1.8f}, {-0.35f, 1.0976f, -1.8f}, {0.35f, 1.0976f, -1.8f}, {0.78f, 1.0976f, -1.8f}, {-0.78f, 1.0976f, -1.07f}, {-0.35f, 1.0976f, -1.07f}, {0.35f, 1.0976f, -1.07f}, {0.78f, 1.0976f, -1.07f}, {-0.78f, 1.0976f, -0.39f}, {-0.35f, 1.0976f, -0.39f}, {0.35f, 1.0976f, -0.39f}, {0.78f, 1.0976f, -0.39f}, {-0.78f, 1.0976f, 0.34f}, {-0.35f, 1.0976f, 0.34f}, {0.35f, 1.0976f, 0.34f}, {0.78f, 1.0976f, 0.34f}, {-0.78f, 1.2656f, 1.05f}, {-0.35f, 1.2656f, 1.05f}, {0.35f, 1.2656f, 1.05f}, {0.78f, 1.2656f, 1.05f}, {-0.78f, 1.5456f, 1.72f}, {-0.35f, 1.5456f, 1.72f}, {0.35f, 1.5456f, 1.72f}, {0.78f, 1.5456f, 1.72f}, {-0.78f, 1.5456f, 2.41f}, {-0.35f, 1.5456f, 2.41f}, {0.35f, 1.5456f, 2.41f}, {0.78f, 1.5456f, 2.41f}};
constexpr Lamp busLamps[] = {{LampUse::Front, {-0.7f, 0.8142f, -5.0567f}, 1}, {LampUse::Front, {0.7f, 0.8142f, -5.0567f}, 1}, {LampUse::Brake, {-0.7319f, 1.1749f, 5.1354f}, -1}, {LampUse::Brake, {0.7304f, 1.1749f, 5.1354f}, -1}, {LampUse::Turn, {-0.97f, 1.1053f, -5.0784f}, 1}, {LampUse::Turn, {0.9684f, 1.1053f, -5.0784f}, 1}, {LampUse::Turn, {-0.7319f, 1.2685f, 5.1354f}, -1}, {LampUse::Turn, {0.7304f, 1.2685f, 5.1354f}, -1}, {LampUse::Reverse, {-0.7319f, 1.081f, 5.1354f}, -1}, {LampUse::Reverse, {0.7304f, 1.081f, 5.1354f}, -1}};
constexpr Vec3 lorrySeats[] = {{-0.5304f, 1.118f, -1.78f}, {0, 1.118f, -1.74f}};
constexpr Lamp lorryLamps[] = {{LampUse::Front, {-0.7683f, 0.688f, -2.8333f}, 1}, {LampUse::Front, {0.7683f, 0.688f, -2.8333f}, 1}, {LampUse::Brake, {-0.7f, 0.7207f, 2.79f}, -1}, {LampUse::Brake, {0.7f, 0.7207f, 2.79f}, -1}, {LampUse::Turn, {-1.0492f, 0.7223f, -2.8314f}, 1}, {LampUse::Turn, {1.0402f, 0.7223f, -2.8314f}, 1}, {LampUse::Turn, {-0.9251f, 0.7207f, 2.79f}, -1}, {LampUse::Turn, {0.9251f, 0.7207f, 2.79f}, -1}, {LampUse::Reverse, {-0.475f, 0.7207f, 2.79f}, -1}, {LampUse::Reverse, {0.475f, 0.7207f, 2.79f}, -1}};
constexpr Vec3 vanSeats[] = {{-0.36f, 0.88f, -0.84f}, {-0.36f, 0.91f, 0.11f}, {0, 0.91f, 0.11f}, {0.36f, 0.91f, 0.11f}, {-0.36f, 0.92f, 1}, {0, 0.92f, 1}, {0.36f, 0.92f, 1}};
constexpr Lamp vanLamps[] = {{LampUse::Front, {-0.4566f, 0.9121f, -1.5645f}, 1}, {LampUse::Front, {0.498f, 0.9121f, -1.5551f}, 1}, {LampUse::Brake, {-0.6396f, 0.9197f, 1.538f}, -1}, {LampUse::Brake, {0.6335f, 0.9197f, 1.5455f}, -1}, {LampUse::Reverse, {-0.6f, 0.72f, 1.55f}, -1}, {LampUse::Reverse, {0.6f, 0.72f, 1.55f}, -1}, {LampUse::Turn, {-0.6f, 0.95f, 1.55f}, -1}, {LampUse::Turn, {0.6f, 0.95f, 1.55f}, -1}};
constexpr Vec3 corollae80Seats[] = {{-0.33f, 0.5341f, -0.05f}, {-0.36f, 0.5668f, 0.75f}, {0, 0.5668f, 0.75f}, {0.36f, 0.5668f, 0.75f}};
constexpr Lamp corollae80Lamps[] = {{LampUse::Brake, {-0.5418f, 0.7885f, 1.9934f}, -1}, {LampUse::Brake, {0.5418f, 0.7885f, 1.9934f}, -1}, {LampUse::Turn, {-0.6998f, 0.6436f, -1.8984f}, 1}, {LampUse::Turn, {0.6997f, 0.6436f, -1.8984f}, 1}, {LampUse::Turn, {-0.5703f, 0.6607f, 1.9934f}, -1}, {LampUse::Turn, {0.5703f, 0.6607f, 1.9934f}, -1}, {LampUse::Front, {-0.5f, 0.64f, -1.97f}, 1}, {LampUse::Front, {0.5f, 0.64f, -1.97f}, 1}, {LampUse::Reverse, {-0.45f, 0.66f, 2}, -1}, {LampUse::Reverse, {0.45f, 0.66f, 2}, -1}};
constexpr Vec3 corollae70Seats[] = {{-0.37f, 0.52f, -0.07f}, {-0.36f, 0.55f, 0.73f}, {0, 0.55f, 0.73f}, {0.36f, 0.55f, 0.73f}};
constexpr Lamp corollae70Lamps[] = {{LampUse::Front, {-0.5657f, 0.6302f, -2.1012f}, 1}, {LampUse::Front, {0.5569f, 0.6302f, -2.1012f}, 1}, {LampUse::Brake, {-0.58f, 0.7252f, 1.9667f}, -1}, {LampUse::Brake, {0.5568f, 0.7252f, 1.9667f}, -1}, {LampUse::Turn, {-0.62f, 0.45f, -2.1f}, 1}, {LampUse::Turn, {0.62f, 0.45f, -2.1f}, 1}, {LampUse::Turn, {-0.7f, 0.72f, 2}, -1}, {LampUse::Turn, {0.7f, 0.72f, 2}, -1}, {LampUse::Reverse, {-0.45f, 0.72f, 2}, -1}, {LampUse::Reverse, {0.45f, 0.72f, 2}, -1}};
constexpr Vec3 micraSeats[] = {{-0.36f, 0.56f, 0}, {-0.36f, 0.59f, 0.8f}, {0, 0.59f, 0.8f}, {0.36f, 0.59f, 0.8f}};
constexpr Lamp micraLamps[] = {{LampUse::Front, {-0.601f, 0.6882f, -1.8666f}, 1}, {LampUse::Front, {0.6013f, 0.6881f, -1.8666f}, 1}, {LampUse::Brake, {-0.6759f, 0.9526f, 1.8383f}, -1}, {LampUse::Brake, {0.6759f, 0.9526f, 1.8383f}, -1}, {LampUse::Turn, {-0.4864f, 0.7257f, -1.7767f}, 1}, {LampUse::Turn, {0.4864f, 0.7257f, -1.7767f}, 1}, {LampUse::Turn, {-0.72f, 0.95f, 1.85f}, -1}, {LampUse::Turn, {0.72f, 0.95f, 1.85f}, -1}, {LampUse::Reverse, {-0.6f, 0.95f, 1.9f}, -1}, {LampUse::Reverse, {0.6f, 0.95f, 1.9f}, -1}};
constexpr Vec3 tucsonSeats[] = {{-0.42f, 0.66f, -0.05f}, {-0.36f, 0.69f, 0.8f}, {0, 0.69f, 0.8f}, {0.36f, 0.69f, 0.8f}};
constexpr Lamp tucsonLamps[] = {{LampUse::Front, {-0.7488f, 0.8989f, -1.7895f}, 1}, {LampUse::Front, {0.7488f, 0.8989f, -1.7895f}, 1}, {LampUse::Brake, {-0.6734f, 0.9786f, 2.1912f}, -1}, {LampUse::Brake, {0.6734f, 0.9786f, 2.1912f}, -1}, {LampUse::Turn, {-0.5152f, 0.8609f, -2.0321f}, 1}, {LampUse::Turn, {0.5152f, 0.861f, -2.0321f}, 1}, {LampUse::Reverse, {-0.6f, 0.85f, 2.15f}, -1}, {LampUse::Reverse, {0.6f, 0.85f, 2.15f}, -1}, {LampUse::Turn, {-0.75f, 0.95f, 2.1f}, -1}, {LampUse::Turn, {0.75f, 0.95f, 2.1f}, -1}};
constexpr Vec3 sportageSeats[] = {{-0.37f, 0.69f, 0.12f}, {-0.36f, 0.72f, 0.89f}, {0, 0.72f, 0.89f}, {0.36f, 0.72f, 0.89f}};
constexpr Lamp sportageLamps[] = {{LampUse::Front, {-0.5874f, 0.7396f, -2.0686f}, 1}, {LampUse::Front, {0.5915f, 0.7396f, -2.0686f}, 1}, {LampUse::Brake, {-0.6466f, 0.9881f, 2.1599f}, -1}, {LampUse::Brake, {0.6506f, 0.988f, 2.1599f}, -1}, {LampUse::Turn, {-0.72f, 0.9f, -2.05f}, 1}, {LampUse::Turn, {0.72f, 0.9f, -2.05f}, 1}, {LampUse::Turn, {-0.72f, 1, 2.1f}, -1}, {LampUse::Turn, {0.72f, 1, 2.1f}, -1}, {LampUse::Reverse, {-0.62f, 1, 2.1f}, -1}, {LampUse::Reverse, {0.62f, 1, 2.1f}, -1}};
constexpr Vec3 chrSeats[] = {{-0.37f, 0.68f, 0.04f}, {-0.36f, 0.71f, 0.84f}, {0, 0.71f, 0.84f}, {0.36f, 0.71f, 0.84f}};
constexpr Lamp chrLamps[] = {{LampUse::Brake, {-0.659f, 1.0554f, 2.08f}, -1}, {LampUse::Brake, {0.659f, 1.0554f, 2.08f}, -1}, {LampUse::Turn, {-0.7514f, 0.9775f, -1.6195f}, 1}, {LampUse::Turn, {0.7514f, 0.9775f, -1.6195f}, 1}, {LampUse::Turn, {-0.6143f, 1.147f, 2.0285f}, -1}, {LampUse::Turn, {0.6143f, 1.147f, 2.0285f}, -1}, {LampUse::Front, {-0.68f, 0.85f, -2}, 1}, {LampUse::Front, {0.68f, 0.85f, -2}, 1}, {LampUse::Reverse, {-0.62f, 0.55f, 2.05f}, -1}, {LampUse::Reverse, {0.62f, 0.55f, 2.05f}, -1}};
constexpr Vec3 sedanSeats[] = {{-0.36f, 0.47f, 0.02f}, {-0.36f, 0.5f, 0.82f}, {0, 0.5f, 0.82f}, {0.36f, 0.5f, 0.82f}};
constexpr Lamp sedanLamps[] = {{LampUse::Brake, {-0.5741f, 0.8597f, 2.0665f}, -1}, {LampUse::Brake, {0.5741f, 0.8597f, 2.0665f}, -1}, {LampUse::Front, {-0.66f, 0.68f, -2}, 1}, {LampUse::Front, {0.66f, 0.68f, -2}, 1}, {LampUse::Turn, {-0.72f, 0.66f, -1.95f}, 1}, {LampUse::Turn, {0.72f, 0.66f, -1.95f}, 1}, {LampUse::Turn, {-0.75f, 0.85f, 2.05f}, -1}, {LampUse::Turn, {0.75f, 0.85f, 2.05f}, -1}, {LampUse::Reverse, {-0.6f, 0.8f, 2.1f}, -1}, {LampUse::Reverse, {0.6f, 0.8f, 2.1f}, -1}};
constexpr Vec3 scooterSeats[] = {{0, 0.82f, 0.5f}};
constexpr Lamp scooterLamps[] = {{LampUse::Brake, {0, 0.6095f, 0.83f}, -1}, {LampUse::Turn, {-0.0164f, 0.6448f, -0.5254f}, 1}, {LampUse::Turn, {-0.0164f, 0.6448f, -0.5254f}, 1}, {LampUse::Turn, {0.0121f, 0.4189f, 0.8374f}, -1}, {LampUse::Turn, {0.0121f, 0.4189f, 0.8374f}, -1}, {LampUse::Front, {0, 1.0311f, -0.5138f}, 1}};

const VehicleShape Shapes[] = {
	{"tuktuk", {1.22f, 1.729f, 2.7f}, 3, {{{{0, 0.2174f, -1.1232f}, 0.2174f, 0.105f}, {{-0.6487f, 0.2174f, 0.9077f}, 0.2174f, 0.105f}, {{0.6487f, 0.2174f, 0.9077f}, 0.2174f, 0.105f}}},
		{0, 0.5f, -0.33f}, tuktukSeats, {-0.3f, 0.22f, 1.22f}, tuktukLamps, true, {0, 1.05f, -1.1429f}, {0, 0.56f, 1.3133f}},
	{"pulsar", {0.394f, 1.065f, 1.917f}, 2, {{{{0, 0.3113f, -0.6887f}, 0.3113f, 0.09f}, {{0, 0.3114f, 0.6319f}, 0.3114f, 0.11f}}},
		{0, 0.76f, 0.4f}, pulsarSeats, {0.17f, 0.44f, 0.78f}, pulsarLamps, false, {}, {0, 0.66f, 0.925f}},
	{"bus", {2.154f, 2.882f, 10.422f}, 4, {{{{-0.8665f, 0.4527f, -2.7781f}, 0.4527f, 0.255f}, {{0.8665f, 0.4527f, -2.7781f}, 0.4527f, 0.255f}, {{-0.7849f, 0.4523f, 2.0412f}, 0.4523f, 0.508f}, {{0.7849f, 0.4523f, 2.0412f}, 0.4523f, 0.508f}}},
		{0.67f, 1.176f, -3.92f}, busSeats, {0.4512f, 0.4368f, 5.1221f}, busLamps, true, {0, 0.4256f, -5.1648f}, {0, 0.7728f, 5.1012f}},
	{"lorry", {2.187f, 3.024f, 5.9f}, 4, {{{{-1.0264f, 0.3637f, -1.7079f}, 0.3637f, 0.185f}, {{1.0264f, 0.3637f, -1.7079f}, 0.3637f, 0.185f}, {{-1.0297f, 0.3598f, 1.224f}, 0.3598f, 0.381f}, {{1.0297f, 0.3598f, 1.224f}, 0.3598f, 0.381f}}},
		{0.5304f, 1.118f, -1.78f}, lorrySeats, {0.5151f, 0.3612f, 2.85f}, lorryLamps, true, {0, 0.4902f, -2.918f}, {0, 0.5332f, 2.6332f}},
	{"van", {1.365f, 1.851f, 3.256f}, 4, {{{{-0.6056f, 0.2922f, -0.9051f}, 0.2922f, 0.15f}, {{0.6037f, 0.2922f, -0.9051f}, 0.2922f, 0.15f}, {{-0.6114f, 0.2922f, 0.915f}, 0.2922f, 0.15f}, {{0.6114f, 0.2922f, 0.915f}, 0.2922f, 0.15f}}},
		{0.36f, 0.88f, -0.84f}, vanSeats, {0.314f, 0.29f, 1.5402f}, vanLamps, true, {0, 0.47f, -1.5691f}, {0, 0.9f, 1.5215f}},
	{"corolla_e80", {1.576f, 1.382f, 4.18f}, 4, {{{{-0.7176f, 0.293f, -1.2725f}, 0.293f, 0.165f}, {{0.7176f, 0.293f, -1.2725f}, 0.293f, 0.165f}, {{-0.7176f, 0.293f, 1.1558f}, 0.293f, 0.165f}, {{0.7176f, 0.293f, 1.1558f}, 0.293f, 0.165f}}},
		{0.33f, 0.5341f, -0.05f}, corollae80Seats, {0.367f, 0.2943f, 1.9901f}, corollae80Lamps, true, {0, 0.4687f, -2.099f}, {0, 0.6758f, 1.9762f}},
	{"corolla_e70", {1.674f, 1.418f, 4.23f}, 4, {{{{-0.7415f, 0.3237f, -1.4083f}, 0.3237f, 0.17f}, {{0.7415f, 0.3237f, -1.4083f}, 0.3237f, 0.17f}, {{-0.7415f, 0.3237f, 1.0391f}, 0.3237f, 0.17f}, {{0.7415f, 0.3237f, 1.0391f}, 0.3237f, 0.17f}}},
		{0.37f, 0.52f, -0.07f}, corollae70Seats, {0.3791f, 0.27f, 2.015f}, corollae70Lamps, true, {0, 0.45f, -2.1105f}, {0, 0.69f, 1.9509f}},
	{"micra", {1.71f, 1.71f, 4}, 4, {{{{-0.7633f, 0.3204f, -1.1717f}, 0.3204f, 0.205f}, {{0.7633f, 0.3204f, -1.1717f}, 0.3204f, 0.205f}, {{-0.7633f, 0.3204f, 1.3475f}, 0.3204f, 0.205f}, {{0.7633f, 0.3204f, 1.3475f}, 0.3204f, 0.205f}}},
		{0.36f, 0.56f, 0}, micraSeats, {0.3946f, 0.26f, 1.9001f}, micraLamps, true, {0, 0.45f, -2.01f}, {0, 0.83f, 1.9489f}},
	{"tucson", {1.788f, 1.642f, 4.481f}, 4, {{{{-0.7815f, 0.353f, -1.2698f}, 0.353f, 0.235f}, {{0.7815f, 0.353f, -1.2698f}, 0.353f, 0.235f}, {{-0.7815f, 0.353f, 1.3727f}, 0.353f, 0.235f}, {{0.7815f, 0.353f, 1.3727f}, 0.353f, 0.235f}}},
		{0.42f, 0.66f, -0.05f}, tucsonSeats, {0.4076f, 0.3f, 2.1407f}, tucsonLamps, true, {0, 0.44f, -2.25f}, {0, 0.73f, 2.2184f}},
	{"sportage", {1.797f, 1.772f, 4.44f}, 4, {{{{-0.8055f, 0.3392f, -1.3161f}, 0.3392f, 0.225f}, {{0.8055f, 0.3392f, -1.3161f}, 0.3392f, 0.225f}, {{-0.8055f, 0.3392f, 1.3692f}, 0.3392f, 0.225f}, {{0.8055f, 0.3392f, 1.3692f}, 0.3392f, 0.225f}}},
		{0.37f, 0.69f, 0.12f}, sportageSeats, {0.4176f, 0.29f, 2.12f}, sportageLamps, true, {0, 0.47f, -2.23f}, {0, 0.68f, 2.1888f}},
	{"chr", {1.792f, 1.587f, 4.39f}, 4, {{{{-0.791f, 0.3566f, -1.2555f}, 0.3566f, 0.225f}, {{0.791f, 0.3566f, -1.2555f}, 0.3566f, 0.225f}, {{-0.791f, 0.3566f, 1.3965f}, 0.3566f, 0.225f}, {{0.791f, 0.3566f, 1.3965f}, 0.3566f, 0.225f}}},
		{0.37f, 0.68f, 0.04f}, chrSeats, {0.4107f, 0.27f, 2.0953f}, chrLamps, true, {0, 0.46f, -2.1794f}, {0, 0.96f, 2.1164f}},
	{"sedan", {1.674f, 1.399f, 4.401f}, 4, {{{{-0.7423f, 0.3198f, -1.3261f}, 0.3198f, 0.205f}, {{0.7423f, 0.3198f, -1.3261f}, 0.3198f, 0.205f}, {{-0.7423f, 0.3198f, 1.2379f}, 0.3198f, 0.205f}, {{0.7423f, 0.3198f, 1.2379f}, 0.3198f, 0.205f}}},
		{0.36f, 0.47f, 0.02f}, sedanSeats, {0.3845f, 0.26f, 2.1009f}, sedanLamps, true, {0, 0.33f, -2.1796f}, {0, 0.53f, 2.1948f}},
	{"scooter", {0.535f, 1.035f, 1.595f}, 2, {{{{0, 0.216f, -0.736f}, 0.216f, 0.09f}, {{0, 0.216f, 0.565f}, 0.216f, 0.09f}}},
		{0, 0.78f, 0.2f}, scooterSeats, {0.15f, 0.2f, 0.62f}, scooterLamps, false, {}, {0, 0.45f, 0.8523f}},
};
static_assert(std::size(Shapes) == static_cast<size_t>(Kind::Count));
}

const VehicleShape& shape(Kind kind) { return Shapes[static_cast<size_t>(kind)]; }
}
