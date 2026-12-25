#pragma once
// What somebody stands on. No types of Unreal in here: Tests/Core/test_people_floor.cpp tries it on the real shop fronts of the map.

namespace OrbitPeopleFloor
{
/** What a line straight down finds. Heights in metres. */
struct FDown
{
	bool bHit = false;
	bool bInside = false;                        // it began in something solid
	float Y = 0;
	float Up = 1;                                // y of the normal
};

/** How far above the land a line may begin. A step or a pavement is below the first; landings of shops on a slope are higher. */
inline constexpr float Starts[] = {0.55f, 1.0f, 1.45f, 1.9f, 2.05f};
inline constexpr float Below = 0.6f, Side = 0.3f, Flat = 0.6f;

/**
 * The rules only know the height of the land. The floor is the lowest place above it with nothing solid round the shins: while a line begins inside
 * something, the next one begins higher. What is high and narrow is a wall that somebody brushes against, not a floor.
 * Under(dx, dz, From, To) looks straight down beside the person. False: nothing to stand on was found, so the land it is.
 */
template <typename TUnder>
bool Find(float Land, const TUnder& Under, FDown& Out)
{
	for (const float Start : Starts)
	{
		Out = Under(0.0f, 0.0f, Land + Start, Land - Below);
		if (Out.bInside) { continue; }
		if (!Out.bHit || Out.Up < Flat) { return false; }
		if (Start == Starts[0]) { return true; }
		const float Least = Out.Y - Starts[0];
		const auto Goes = [&](float X, float Z) { const FDown D = Under(X, Z, Out.Y + 0.3f, Least); return D.bInside || D.bHit; };
		return (Goes(Side, 0) || Goes(-Side, 0)) && (Goes(0, Side) || Goes(0, -Side));
	}
	return false;
}
}
