# How true the world is

Each fact about the world has a class. The register, `data/work/unreal/register/register.json`, lists every kind of thing with its source, date, licence, class and count. Make it again with `uv run python unreal/register.py` from `pipeline/`. Sources and licences: [data-sources.md](data-sources.md).

| Class | Meaning |
|---|---|
| **A** | Surveyed or official |
| **B** | Open map data |
| **C** | Worked out from B |
| **D** | Invented |

Never show D as if it were A or B. Nothing about the shape or place of things here is class A: we have no survey.

## What is in which class

| Thing | Class | Known errors |
|---|---|---|
| Ground height | C | From a 30 m radar model that saw roofs and tree tops between 2011 and 2015. Its makers say within 4 m for 90 % of points. We took houses and trees off by calculation, so small steps, drains and banks are missing or smooth |
| Where trees stand | C | From a model's reading of satellite pictures. Kind and exact spot are invented |
| Building outlines | B | Most were found by a computer in satellite pictures. Joined houses may be one outline, sheds may count as houses, new houses are missing |
| Building height, roof, front, colour, age | D | Rules by size and road. Overture has almost no heights here |
| Road lines, names in English | B | Small lanes may be missing or a few metres off |
| Road width and surface | C | From the kind of road |
| Road names in Sinhala and Tamil | C | 26 Sinhala names are from the map. We wrote the others from the English spelling, and the Tamil from the Sinhala. Somebody who reads both should check them |
| Rivers and lakes | B | Shore lines move with the season. Water levels are worked out (C) |
| Shop names, 1,384 | B | Listings may be closed, moved or misspelt. Which unit of a building a shop is in is a guess (C) |
| Shop names, 6,559, and 254 empty units | D | |
| Every board's look, hours, stock and lights | D | Also for real shops |
| Road, town and direction boards | C for the place, D for the look | Placed at junctions of the road graph |
| Bus routes on boards | A for number and ends | Lists of 2020; routes may have changed |
| Bus stops, 19, and traffic lights, 20 | B | Many real bus stops are not in the map. It has no lights at the clock tower in Piliyandala either: the five there are known from Delwo. Where each pole stands is worked out |
| Walls, gates, poles, wires, furniture, people, traffic | D | |

## How far off the map is: 22 points

Measured on 2026-12-25. The ruler is Sentinel-2, open satellite pictures of 10 m a dot, which the map was not drawn from. Round each point we laid the map's houses, roads and water over the picture, in a window of 900 m, and looked for the shift at which both agree best. We did it with three pictures (January, March and November 2026) and took the middle answer. Tests with a known shift find it again to about 1 m.

East and north say where the picture lies as seen from the map. "Differ" is the largest distance between the three answers and the middle one. "Agree" is 1 for a perfect match and about 0 for none.

| | Point | Compared | East, m | North, m | **Off, m** | Differ, m | Agree |
|---|---|---|---|---|---|---|---|
| 1 | Piliyandala Clock Tower | houses, roads | +2.0 | -3.1 | 3.7 | 1.1 | 0.58 |
| 2 | Kesbewa Junction | houses, roads | +3.0 | -2.5 | 3.9 | 1.6 | 0.37 |
| 3 | Mavittara | houses, roads | +2.1 | -2.1 | 3.0 | 1.6 | 0.6 |
| 4 | Polgasowita | houses, roads | +1.3 | -3.7 | 3.9 | 1.8 | 0.56 |
| 5 | Kesbewa Lake | houses, roads | +2.2 | -2.5 | 3.4 | 1.4 | 0.41 |
| 6 | Bolgoda Lake Bridge | water | +2.4 | +5.6 | 6.1 | 7.9 | 0.67 |
| 7 | Weras Ganga, Borupana | water | -2.0 | -2.8 | 3.4 | 50.1 | 0.16 |
| 8 | KDU Hospital, Werahera | houses, roads | +1.1 | -3.5 | 3.7 | 1.4 | 0.57 |
| 9 | Kahathuduwa Interchange | houses, roads | +1.6 | -3.9 | 4.2 | 1.5 | 0.64 |
| 10 | Bokundara | houses, roads | +1.1 | -3.4 | 3.5 | 1.6 | 0.61 |
| 11 | Suwarapola | houses, roads | +1.5 | -4.2 | 4.4 | 1.5 | 0.55 |
| 12 | Batakettara | houses, roads | +1.9 | -1.6 | 2.5 | 1.1 | 0.71 |
| 13 | Madapatha | houses, roads | +2.1 | -1.3 | 2.5 | 2.0 | 0.64 |
| 14 | Makandana | houses, roads | +2.2 | -2.1 | 3.0 | 1.4 | 0.67 |
| 15 | Halpita | houses, roads | +1.6 | -1.8 | 2.4 | 1.4 | 0.6 |
| 16 | Honnanthara | houses, roads | +1.4 | -2.2 | 2.6 | 0.8 | 0.5 |
| 17 | Siddamulla | houses, roads | +2.5 | -1.1 | 2.7 | 1.5 | 0.61 |
| 18 | Mattegoda | houses, roads | +2.0 | -3.6 | 4.1 | 1.2 | 0.65 |
| 19 | Mattegoda Lake | houses, roads | +3.4 | -4.2 | 5.4 | 1.4 | 0.56 |
| 20 | Olupattawa Lake | houses, roads | +3.0 | -2.3 | 3.8 | 1.7 | 0.66 |
| 21 | Miriswatta | houses, roads | +2.2 | -1.8 | 2.9 | 1.3 | 0.61 |
| 22 | Jamburaliya, Wethara | houses, roads | +1.5 | -3.6 | 3.9 | 1.7 | 0.54 |

**What this says**

- At the 20 points with a clear answer the map is **2.4 to 5.4 m** off, 3.6 m in the middle. Points 6 and 7 are mostly water, with little to compare, and their three answers differ too much to count.
- The shift is nearly the same everywhere: about 2 m to the east and 2.5 m to the south. Between places the map agrees with itself to within about 2 m.
- Sentinel-2 itself can be off by some metres, so a shift this small may belong to the ruler. **We do not move the map.** Moving it would also part it from OpenStreetMap, where corrections come from.
- This measures the average of a neighbourhood. One house or lane can be further off, and the check says nothing about heights.

**What follows**

- Photos: a phone knows its place to about 5 m in the open, and worse between houses. Together with the map's error that is one or two shop widths. So `photos.py` calls a match sure only when the direction points at one shop, and a person must look.
- A bought survey sheet or a drone picture must be fitted to the map at several points first, or roads and houses will not meet.

### The same names in other lists

A second, weaker check: how far a named place in Orbit lies from the point with that name in two open lists.

| Place | List | Apart, m |
|---|---|---|
| Piliyandala Clock Tower | Wikidata | 41 |
| Bokundara | GeoNames | 376 |
| Suwarapola | GeoNames | 175 |
| Batakettara | GeoNames | 196 |
| Madapatha | GeoNames | 447 |
| Makandana | GeoNames | 296 |
| Halpita | GeoNames | 208 |
| Honnanthara | GeoNames | 245 |
| Siddamulla | GeoNames | 861 |
| Mattegoda | GeoNames | 1161 |
| Mavittara | GeoNames | 623 |
| Polgasowita | GeoNames | 1106 |
| Miriswatta | GeoNames | 274 |
| Kesbewa Lake | GeoNames | 145 |

These points are rounded to 11 m or more, and a village point may stand anywhere in the village, so distances of some hundred metres are normal. The clock tower is the only small object: 41 m apart, from a rounded entry. **Look again** at Siddamulla, Mattegoda and Polgasowita, which are around a kilometre apart. Their markers in `LANDMARKS` (`pipeline/build_world.py`) were put there by hand and may stand in the wrong part of the village. Only the marker and the names on town boards are affected, not the ground.

## What would raise a class

- Photos by the owner make a shop front real: name, colours and board go from D to what was seen, with the day it was seen.
- Sheets of the Survey Department would bring outlines, heights and roads to class A.
