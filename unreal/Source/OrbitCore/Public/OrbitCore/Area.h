#pragma once
// Which part of the earth the map is. The same numbers as in pipeline/config.py; docs/another-town.md says what else goes with them.

namespace orbit::area
{
inline constexpr double North = 6.7965, East = 79.944;     // degrees: the middle of the map, where x and z are 0
inline constexpr float HalfWide = 5120, HalfLong = 3072;   // metres from there to the edges, west to east and north to south
}
