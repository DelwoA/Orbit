# Orbit in Unreal Engine

Orbit moves from Godot to Unreal Engine 5.9. This page says what stays, what is new and how the parts fit. What is done and what is left: [progress](progress/README.md).

## What the audit found

| Part of the Godot game | What happens to it |
|---|---|
| `pipeline/`: 977 km of real roads, 93,483 building footprints, 2,288 places, heights, tree cover | Stays. It is the source of both games. `build_world.py --unreal` writes the Unreal world |
| Boards and house fronts read from KartaView photos | Not used. Unreal's licence (section 6c) does not allow share-alike content in a game, and those readings are CC BY-SA |
| `game/src/world`, 3,500 lines that draw houses, streets and plants from triangles | Written again as rules that place modelled parts |
| `game/src/actors`: player, vehicles, traffic, people | Written again in C++, with real suspension, tyres and engines |
| `game/src/rays`, our own ray tracer | Gone. Lumen does this |
| Menus, map, phone, sound, updates | Written again, same behaviour. The updater keeps working for installed copies |

The Godot game in `game/` stays the public version until the Unreal one does everything it does.

## Folders

| Folder | What is in it |
|---|---|
| `unreal/Source/OrbitCore` | The rules of the world in plain C++20: how a house is put together, how a car drives, how traffic decides. No Unreal types. Tests in `unreal/Tests/Core` |
| `unreal/Source/Orbit` | The game: loads the world round the player, draws it, input, camera, sound, menus |
| `unreal/Source/OrbitEditor` | Makes the map, the land and the materials. Not in the finished game |
| `unreal/Scripts` | Commands to build, test, make the content and take pictures |
| `pipeline/unreal` | Blender and Python scripts that make models, boards and textures for Unreal |
| `data/work/unreal` | What those scripts make. Not in git |
| `unreal/Content` | What Unreal imports and saves. Not in git: `unreal/Scripts/content.sh` makes it again |

## Rules for everyone who works on it

1. **Units.** The map, `OrbitCore` and the models use metres, x to the east, y up, z to the south (the axes of glTF). Unreal is `(x, z, y) * 100`. Only the `Orbit` module converts.
2. **Heavy commands go through `unreal/Scripts/gate.sh`**, one at a time in each of two queues: Unreal (builds, the editor, the game) and Blender. Small clang builds and Python scripts do not need it. The queue also waits until a quarter of the Mac's memory is free.
3. **Same building, same look.** Everything random comes from `orbit::Rng` with a seed from the map, so a house looks the same in every session.
4. **Say what is real.** Each fact about the world has a class: A surveyed or official, B open map data, C worked out from B, D invented. Never show D as if it were A or B.
5. **Licences.** Allowed: CC0, CC BY (with credit), MIT, ODbL map data, Epic content for Unreal (kept out of this public repository). Not allowed: share-alike art or data (CC BY-SA), non-commercial, anything traced or copied from Google. Nothing from `pipeline/street/readings.json` or `game/world/signs`.
6. **No fixed real people.** No faces, number plates or telephone numbers of real people.
7. **Tests.** Each rule in `OrbitCore` has a test that names the mistake it catches. `unreal/Scripts/test_core.sh [part of a name]` runs them in seconds.

8. **Builds use a copy.** `unreal/Scripts/build.sh` copies `unreal/Source` to `data/work/unreal/stage` and compiles it there, without the parts named in `unreal/Scripts/unfinished.txt`. So a half written file of one person does not stop the others. Take a part out of that list when it compiles. `Config`, `Shaders` and `Content` are links: a change to them needs no build. With `ORBIT_COMMIT=HEAD` before `build.sh` and `tour.sh` the source comes from that commit and is compiled in `data/work/unreal/stage-commit`, whatever the others are writing.

## Commands

| Command, from `unreal/` | What it does |
|---|---|
| `Scripts/build.sh` | compiles the editor version; `Scripts/build.sh Orbit Shipping` the finished game |
| `Scripts/test_core.sh [part of a name]` | tests of the rules, without Unreal |
| `Scripts/content.sh [step]` | makes everything in `Content` from the map and the models |
| `uv run python build_world.py --unreal`, from `pipeline/` | makes only the map again, for example after a [correction by hand](another-town.md) |
| `Scripts/python.sh parts.py kit Window` | makes some of the content again, here the windows of the houses |
| `Scripts/tour.sh Tests/Tours/piliyandala.json <folder> [-measure=3]` | starts the game, goes to each stop, saves pictures and frame times |
| `Scripts/tour.sh Tests/Tours/fleet.json <folder>` | a drive that acts: takes each vehicle, drives it, waits at the traffic lights, looks for animals. It writes `checks.txt` with "ok" or "WRONG". The words such drives know stand in `OrbitBodyDo.cpp` |
| `uv run python unreal/inside_test.py`, from `pipeline/` | looks whether the goods of the shops are the right way round and their print can be read |

## The map in Unreal

The area is 10,240 by 6,144 m, cut into 40 by 24 squares of 256 m. The origin is the middle, at 6.7965 N 79.9440 E, in a transverse Mercator projection on that point, so distances are true to about 1 part in a million.

- **Land:** one Unreal landscape for the whole area, always loaded, with real heights. Its material reads for each square how far the next road edge is, the kind of surface, yards, tree cover, paddy and bare soil.
- **Everything else** is made while you move: a worker thread reads the file of a square, `OrbitCore` turns it into a list of parts, and the game thread shows them as instances of modelled parts. A house is about 40 parts. This keeps the download small and lets one shop be changed without touching the others.
- **Plants:** big trees stand where the satellite map of tree crowns has them, and the rules add more where it sees a roof of leaves that no single tree of the table explains. Species and garden plants are made up from what grows round Piliyandala. Grass is not part of a square: it grows in tiles of 32 m round the camera (`OrbitGrass`).
- **Shops one can walk into:** about half of all shops. `Inside.h` furnishes the room by the kind of shop that belongs to its board: shelves, counters and goods, 16 kinds, all invented (class D). The place of the room decides what stands where, so it is the same shop in every session.
- **Opening hours:** each shop has its own, some close on Sundays and on full moon days (`Hours.h`). A square draws the open front or the shutter for each way in (`AOrbitSquare::SetGates`). Within 40 m of the player nothing changes unless the time jumps, so nobody is locked in.
- **Paddy fields:** the rice and the ground under it are made in two places, by the plant rules and by the shader of the land. Both read one rule for where a field is wet, green or ripe (`Shaders/Plots.ush`), and a test holds them together.
- **Rain:** 6,000 streaks and 3,000 splashes round the camera, moved by the graphics card (`OrbitRain`). A small map of heights, made by looking down from the sky, keeps them from under roofs.
- **Beyond the map:** a ring of tree tops, roofs and sea out to the horizon (`OrbitBeyond`). It is class D apart from the line of the coast. The player stops at a wall nobody sees, 100 m inside the edge. The roads and the traffic go on to the edge, and a belt of trees stands behind it.
- **Light:** Lumen for bounced light and reflections, virtual shadow maps, a real sky with sun and moon by date and time. `OrbitSky` writes the weather (wet, rain, wind) into one set of numbers that all materials read.

### Parts

A part is a model of its own with the origin where it is put. `OrbitCore` says which part goes where:

- a transform: position, turn, and a size for each axis (never slanted);
- a colour (linear), how worn it is (0 to 1), a random number (0 to 1), and one more number that depends on the part;
- how far away it is still drawn: far (always), middle (about 250 m) or near (about 70 m).

Models are glTF files (`.glb`), one for each part, in `data/work/unreal/<set>/<Name>.glb`. +z is the side that looks at the street, x runs along the wall, y is up. Material slots have plain names (`paint`, `glass`, `clay_tile`); a file `<set>.json` beside them lists the parts, their slots and which scanned surface each slot uses. The importer makes the Unreal materials from that list.
