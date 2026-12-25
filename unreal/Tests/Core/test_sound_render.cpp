// Writes what the models of sound say as .wav files, for pipeline/unreal/sound.py and for looking at spectra. Only runs when it is asked to:
//   ORBIT_SOUND_OUT=<folder> <the test program> sound_render
#include "OrbitCore/SoundVehicle.h"
#include "check.h"
#include "test_sound_help.h"

#include <cstdlib>
#include <fstream>
#include <string>

using namespace orbit;
using namespace orbit::sound;
using vehicle::Kind;
using sound_test::Rate;

namespace
{
void save(const std::string& path, const std::vector<float>& x)
{
	std::ofstream f(path, std::ios::binary);
	const auto number = [&](uint32_t v, int bytes) { for (int i = 0; i < bytes; ++i) { f.put(static_cast<char>(v >> (8 * i))); } };
	const uint32_t size = static_cast<uint32_t>(x.size() * 2), rate = static_cast<uint32_t>(Rate);
	f << "RIFF"; number(36 + size, 4); f << "WAVEfmt "; number(16, 4); number(1, 2); number(1, 2); number(rate, 4); number(rate * 2, 4); number(2, 2); number(16, 2); f << "data"; number(size, 4);
	for (const float v : x) { number(static_cast<uint16_t>(static_cast<int16_t>(std::lround(std::clamp(v, -1.0f, 1.0f) * 32767))), 2); }
}

/** Starts, pulls away through the gears, rolls, and brakes to a stop. */
std::vector<float> run(Kind k, uint32_t look, float inside)
{
	const vehicle::VehicleModel& m = vehicle::model(k);
	Voice voice(k, look, Rate);
	EngineGuess guess;
	std::vector<float> all;
	float v = 0, clock = 0;
	const float most = k == Kind::Bus || k == Kind::Lorry ? 14.0f : 18.0f, pull = k == Kind::Bus || k == Kind::Lorry ? 0.9f : 1.5f;
	for (int i = 0; i < 60 * 40; ++i)
	{
		const float dt = 1 / 60.0f;
		clock += dt;
		const float a = clock < 4 ? 0.0f : clock < 26 ? (v < most ? pull * (1 - 0.5f * v / most) : 0.0f) : clock < 30 ? -0.4f : v > 0 ? -2.2f : 0.0f;
		v = std::max(0.0f, v + a * dt);
		guess.step(m, v, a, clock > 1.2f, dt);
		VoiceInput in;
		in.running = clock > 1.2f; in.cranking = clock > 0.3f && clock < 1.2f;
		in.rpm = guess.rpm; in.load = guess.load; in.speed = in.airspeed = v; in.braking = a < -1 ? 0.5f : 0.0f;
		in.distance = 4; in.behind = 1; in.inside = inside;
		voice.set(in);
		std::vector<float> x(static_cast<size_t>(Rate) / 60);
		voice.render(x);
		all.insert(all.end(), x.begin(), x.end());
	}
	return all;
}
}

TEST(sound_render)
{
	const char* folder = std::getenv("ORBIT_SOUND_OUT");
	if (!folder) { return; }
	const std::string to = std::string(folder) + "/";
	uint32_t old = 1, young = 1;
	while (!isTwoStroke(Kind::Tuktuk, old)) { ++old; }
	while (isTwoStroke(Kind::Tuktuk, young)) { ++young; }
	for (int i = 0; i < static_cast<int>(Kind::Count); ++i) { save(to + "run_" + vehicle::model(static_cast<Kind>(i)).name + ".wav", run(static_cast<Kind>(i), young, 0)); }
	save(to + "run_tuktuk_two_stroke.wav", run(Kind::Tuktuk, old, 0));
	save(to + "run_corolla_inside.wav", run(Kind::CorollaE80, young, 1));

	// Two that pass, a tuk-tuk at 11 and a bus at 14 metres a second, 4 m away.
	for (const Kind k : {Kind::Tuktuk, Kind::Bus})
	{
		Voice voice(k, young, Rate);
		std::vector<float> all;
		const float v = k == Kind::Bus ? 14.0f : 11.0f;
		for (float t = -5; t < 5; t += 1 / 60.0f)
		{
			const float along = v * t, away = std::sqrt(along * along + 16);
			VoiceInput in;
			in.rpm = vehicle::model(k).engine.limit * 0.62f; in.load = 0.5f; in.speed = v; in.distance = away; in.leaving = v * along / away; in.behind = along / away;
			voice.set(in);
			std::vector<float> x(static_cast<size_t>(Rate) / 60);
			voice.render(x);
			for (float& s : x) { s *= std::min(1.0f, 4 / away); }
			all.insert(all.end(), x.begin(), x.end());
		}
		save(to + (k == Kind::Bus ? "pass_bus.wav" : "pass_tuktuk.wav"), all);
	}
	const auto hold = [&](const char* name, Kind k, const VoiceInput& in, float seconds)
	{
		Voice voice(k, young, Rate);
		voice.set(in);
		std::vector<float> x(static_cast<size_t>(seconds * Rate));
		voice.render(x);
		save(to + name + ".wav", x);
	};
	VoiceInput still;
	still.running = false; still.distance = 3;
	VoiceInput in = still;
	in.tune = true; hold("tune", Kind::Tuktuk, in, 14);
	in = still; in.horn = true;
	hold("horn_tuktuk", Kind::Tuktuk, in, 0.8f); hold("horn_car", Kind::Sedan, in, 0.8f); hold("horn_bus", Kind::Bus, in, 1.2f);
	in = still; in.speed = 14; in.slide = 7; hold("skid", Kind::Sedan, in, 2);
	in.surface = vehicle::Surface::Gravel; hold("skid_gravel", Kind::Sedan, in, 2);

	// A small generator behind a shop: the single cylinder at a steady 3000 turns.
	VoiceInput set;
	set.rpm = 3000; set.load = 0.45f; set.distance = 2; set.behind = 0;
	hold("generator", Kind::Pulsar, set, 40);

	// Everything beyond the vehicles that have a voice: thirty of them far away, as one murmur without a middle.
	std::vector<float> far(static_cast<size_t>(Rate) * 64);
	Rng rng(4);
	for (int i = 0; i < 30; ++i)
	{
		const Kind kinds[] = {Kind::Tuktuk, Kind::Tuktuk, Kind::Pulsar, Kind::Bus, Kind::Van, Kind::CorollaE80, Kind::Sedan, Kind::Lorry};
		const Kind k = rng.pick(kinds);
		Voice voice(k, rng.next(), Rate);
		EngineGuess guess;
		const float cycle = rng.range(14, 30), start = rng.range(0, 30), cruise = rng.range(6, 14), gain = rng.range(0.4f, 1.0f);
		float v = cruise * 0.7f;
		for (size_t at = 0; at + 800 <= far.size(); at += 800)
		{
			const float t = std::fmod(static_cast<float>(at) / Rate + start, cycle) / cycle;
			const float a = t < 0.35f ? 1.2f * (1 - v / cruise) : t < 0.8f ? -0.1f : -1.4f;
			v = std::max(1.5f, v + a / 60);
			guess.step(vehicle::model(k), v, a, true, 1 / 60.0f);
			VoiceInput f;
			f.rpm = guess.rpm; f.load = guess.load; f.speed = v; f.distance = 20;
			voice.set(f);
			float x[800];
			voice.render(x);
			for (size_t n = 0; n < 800; ++n) { far[at + n] += x[n] * gain * 0.25f; }
		}
	}
	save(to + "murmur.wav", far);
}
