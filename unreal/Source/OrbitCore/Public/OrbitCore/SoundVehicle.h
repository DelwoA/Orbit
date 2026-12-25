#pragma once
// What a vehicle sounds like, made sample by sample. Nothing here is a recording: each explosion pushes gas through a pipe and a silencer,
// each suction stroke pulls air through a filter box, and tyres, horns and brakes have models of their own. So nothing steps or loops.
//
// The game keeps one Voice for each vehicle that can be heard. It fills a VoiceInput from the state of the vehicle once a frame and calls
// render() on the audio thread; everything in between is smoothed here.
#include "OrbitCore/Api.h"
#include "OrbitCore/VehicleTable.h"

#include <memory>
#include <span>

namespace orbit::sound
{
/** What the listener hears a vehicle do now. */
struct VoiceInput
{
	float rpm = 0;                                            // of the engine, 0 when it stands
	float load = 0;                                           // -1 (the engine brakes) to 1
	bool running = true;
	bool cranking = false;                                    // the starter turns
	bool reverse = false;
	float speed = 0;                                          // metres per second over the ground
	float slide = 0;                                          // metres per second the worst tyre slides
	float grounded = 1;                                       // share of the wheels on the ground
	vehicle::Surface surface = vehicle::Surface::Asphalt;
	float wet = 0;                                            // 0 to 1
	float braking = 0;                                        // 0 to 1, how hard
	bool horn = false;                                        // for as long as the button is down
	bool tune = false;                                        // the loudspeaker of the bread three-wheeler

	// Where the listener is.
	float distance = 5;                                       // metres
	float leaving = 0;                                        // metres per second: how fast the distance grows
	float behind = 0;                                         // -1 before the vehicle, 1 behind it: the exhaust and the intake are at different ends
	float inside = 0;                                         // 0 outside, 1 in the cabin with the windows up
	float airspeed = 0;                                       // of the listener who rides along: wind at the ears
};

/** One vehicle. Not safe for two threads at once. */
class ORBITCORE_API Voice
{
public:
	/** `look` tells vehicles of one kind apart: how evenly the engine runs, the pitch of the horn, and whether a three-wheeler is an old two-stroke. */
	Voice(vehicle::Kind kind, uint32_t look, float samplesPerSecond);
	~Voice();
	Voice(Voice&&) noexcept;
	Voice& operator=(Voice&&) noexcept;

	/** What to go towards from now on. */
	void set(const VoiceInput& input);
	/** The next samples, one channel. Within -1 to 1. */
	void render(std::span<float> out);

private:
	struct Made;
	std::unique_ptr<Made> made;
};

/** Whether this three-wheeler is one of the old two-strokes: about one in six still is. */
ORBITCORE_API bool isTwoStroke(vehicle::Kind kind, uint32_t look);

/** The engine of a vehicle that the traffic moves: the traffic knows only speed and acceleration. */
struct ORBITCORE_API EngineGuess
{
	int gear = 1;
	float rpm = 0;
	float load = 0;
	float changing = 0;                                       // seconds left of a change of gears

	/** `turning`: the engine runs. */
	void step(const vehicle::VehicleModel& model, float speed, float acceleration, bool turning, float dt);
};

/** How hard a vehicle hit something: 0 for anything brakes can do, 1 for a bad crash. Speeds are metres per second, over one frame. */
ORBITCORE_API float crashOf(Vec3 before, Vec3 after, float dt);
}
