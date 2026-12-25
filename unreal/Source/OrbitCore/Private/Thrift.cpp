#include "OrbitCore/Thrift.h"

#include <algorithm>

namespace orbit
{
bool Thrift::step(float seconds, MemoryState state)
{
	since += seconds;
	calm = state == MemoryState::Calm ? calm + seconds : 0;
	float wish = kept;
	// Down quickly. It takes a moment until the memory is really free, so not all at once.
	if (state == MemoryState::Critical && since >= 2) { wish = std::max(0.35f, kept - 0.25f); }
	else if (state == MemoryState::Short && since >= 5) { wish = std::max(std::min(kept, 0.6f), kept - 0.15f); }
	// Up slowly, or it would go up and down with every program that opens.
	else if (calm >= 60 && since >= 15) { wish = std::min(1.0f, kept + 0.1f); }
	if (wish == kept) { return false; }
	kept = wish;
	since = 0;
	return true;
}
}
