#pragma once
// What the game gives back when the Mac runs short of memory.
#include "OrbitCore/Api.h"

namespace orbit
{
enum class MemoryState { Calm, Short, Critical };

/** The share of its texture memory that the game keeps. Other programs can take several GB at any moment, and a game whose graphics get no memory ends without a word. */
class ORBITCORE_API Thrift
{
public:
	/** Returns true when the share has changed. */
	bool step(float seconds, MemoryState state);
	float share() const { return kept; }

private:
	float kept = 1;
	float since = 1000;                                       // seconds since the last change
	float calm = 0;                                           // seconds without a warning
};
}
