// The ground draws far fields by a shader, the rules plant the rice near by. Both must see the same plots.
#include "TreesSite.h"
#include "check.h"

#include <math.h>

using uint = unsigned int;
#include "../../Shaders/Plots.ush"

TEST(trees_far_fields_are_those_with_the_rice)
{
	int other = 0, seen[5] = {};
	orbit::Rng r(3);
	constexpr int Places = 20000;
	for (int i = 0; i < Places; ++i)
	{
		const orbit::Vec2 at{r.range(-5120, 5120), r.range(-3072, 3072)};
		const orbit::trees::Plot rule = orbit::trees::plotAt(at);
		const FOrbitPlot drawn = OrbitPlotAt(at.x, at.y);
		// Two floats may round to both sides of a bund.
		if (std::abs(rule.inside.x - drawn.InsideX) > 0.02f || std::abs(rule.inside.y - drawn.InsideY) > 0.02f) { ++other; continue; }
		++seen[drawn.Stage];
		CHECK(static_cast<int>(rule.stage) == drawn.Stage);
	}
	CHECK(other < Places / 1000);
	for (const int n : seen) { CHECK(n > Places / 100); }
}
