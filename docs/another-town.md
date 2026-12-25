# Another town, and corrections by hand

## Correct one house or road

The map does not know how many floors a house has or what colour it is; the rules make that up. When you know better, write a small file in `pipeline/corrections/`, with any name that ends in `.json` and only the fields you know:

```json
{"building": [79.92301, 6.80142], "kind": "shop", "floors": 3, "roof": "flat", "wall": "#e8d9b0", "note": "seen by the owner on 2026-12-20"}
```

```json
{"road": 123456789, "width": 6.5, "surface": "gravel", "name": "Temple Road", "oneway": false}
```

- `building` is a place inside the house, longitude first. In the game, click the house on the map and choose "The real place in Google Maps": the address of the page holds both numbers, latitude first.
- `kind`: house, shop, office, warehouse, shed, temple, supermarket, school or fuel. `roof`: clay_hip, clay_gable, asbestos, metal, flat or unfinished. `floors`: 1 to 8. `wall`: the colour of the plaster.
- `road` is the number of the way in OpenStreetMap: right-click the road on openstreetmap.org, "Query features". `surface`: asphalt, concrete or gravel. `width` in metres, 1 to 40. A wrong road or name is better corrected in OpenStreetMap itself; then everybody has it.

Then run from `pipeline/`:

```sh
uv run python build_world.py --unreal
```

This makes the map files again in about two minutes. Models, textures and the land stay as they are. A wrong field, a road that does not exist or a place in the garden stops the run and says which file it is. A house that becomes a shop also needs `unreal/storefronts.py` and `unreal/sign_pages.py`, because it gets boards.

Only write down what you have seen yourself or what an open source says. Do not read it off Google Maps or Street View: their terms forbid that, and the two buttons on the map are there to look, not to copy.

A single shop is corrected in [`pipeline/unreal/storefronts.d`](storefronts.md#change-one-shop-by-hand).

## Another town

The scripts take any place on earth, but some words and numbers belong to this area. In this order:

1. **The area.** Set `WEST`, `EAST`, `SOUTH` and `NORTH` in `pipeline/config.py`. Everything is measured in metres from the middle. The map stretches a little towards its edges: 3 cm in a kilometre at 50 km from the middle, next to nothing in one town.
2. **The size.** The land is cut into squares of 256 m. `CX0`, `CX1`, `CZ0` and `CZ1` in `pipeline/terrain.py` say which ones there are, counted from the middle: 40 by 24 now. `COLS` and `ROWS` in `pipeline/unreal/land.py` have to agree. Then the level has to be made again.
3. **The same numbers for the game.** `unreal/Source/OrbitCore/Public/OrbitCore/Area.h` (the middle and the size) and the two shaders that hold the size, `Surface.ush` (`LandCorner`, `LandSize`) and `Ground.ush` (`At + float2(5120, 3072)`).
4. **Delete `data/raw`** and fetch again: `fetch_overture.py`, `fetch_osm.py`, `fetch_rasters.py`.
5. **Places by name.** `LANDMARKS` in `build_world.py` (what one travels to), the clock tower in `build_world.py`, `landmarks.py` and `unreal/street.py`, `KNOWN_LIGHTS` in `roads.py`, `PLACES` in `unreal/storefront_words.py` (Sinhala and Tamil names of towns), `ROUTES` in `unreal/sign_roads.py` (bus routes) and the start of a new game in `UiMenus.cpp`.
6. **What grows and how one builds.** `TreesTable.cpp` lists the plants for the wet zone near the coast. A town in the hills or in the dry north needs other ones, and other roofs: `decide` in `buildings.py`.
7. **Make everything:** `unreal/Scripts/content.sh`. The first run takes hours.
8. **Check it:** `unreal/Scripts/test_core.sh` reads the real map too, and `pipeline/unreal/register.py` measures how far places are from other open sources.

A second area beside this one works better as a larger area than as a second map: the squares are loaded around the player, so a larger map costs disk space and time to make, not speed. The land is the exception. It is one piece that is always loaded, 7.6 million heights now, and would have to be split first.
