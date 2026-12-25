#include "OrbitCore/Thrift.h"
#include "check.h"

using orbit::MemoryState;
using orbit::Thrift;

static int run(Thrift& t, float seconds, MemoryState state)
{
	int changes = 0;
	for (float at = 0; at < seconds; at += 1) { changes += t.step(1, state); }
	return changes;
}

TEST(thrift_gives_back_at_once_when_it_is_critical_and_keeps_some)
{
	Thrift t;
	CHECK(t.step(1, MemoryState::Critical) && t.share() < 0.8f);
	run(t, 5, MemoryState::Critical);
	CHECK(t.share() < 0.4f);
	run(t, 600, MemoryState::Critical);
	CHECK(t.share() > 0.3f);
	run(t, 600, MemoryState::Short);                          // a lighter warning takes nothing more away, and gives nothing back
	CHECK(t.share() > 0.3f && t.share() < 0.4f);
}

TEST(thrift_a_lighter_warning_takes_less)
{
	Thrift t;
	run(t, 600, MemoryState::Short);
	CHECK(t.share() > 0.55f && t.share() < 0.65f);
}

TEST(thrift_gets_all_back_but_only_after_a_calm_minute)
{
	Thrift t;
	run(t, 10, MemoryState::Critical);
	CHECK(run(t, 55, MemoryState::Calm) == 0);
	CHECK(run(t, 1, MemoryState::Short) == 0);                // the minute begins again
	CHECK(run(t, 55, MemoryState::Calm) == 0);
	run(t, 300, MemoryState::Calm);
	CHECK(t.share() == 1);
	CHECK(run(t, 300, MemoryState::Calm) == 0);
}
