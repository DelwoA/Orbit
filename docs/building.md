# How the world is made

`pipeline/` turns open map data into the files under `game/world` and `game/assets`. The results are in the repository, so you need this only to change
the world or to bring the map up to date.

Run every command from `pipeline/`. On a Mac, text shaping for Sinhala signs also needs `brew install fribidi` and
`export DYLD_FALLBACK_LIBRARY_PATH=/opt/homebrew/lib`.

## The map

| Step | Command | What it does |
|---|---|---|
| 1 | `uv run python fetch_overture.py` | Buildings, places, water and land use from Overture Maps |
| 2 | `uv run python fetch_osm.py` | Roads and places from OpenStreetMap |
| 3 | `uv run python fetch_rasters.py` | Elevation and tree height |
| 4 | `uv run python fetch_fonts.py` | Fonts for the signs |
| 5 | `uv run python build_world.py` | Everything in `game/world`, in about 75 seconds |
| 6 | `uv run python pack_assets.py` | Texture sheets and trees |

To use newer map data, change `OVERTURE_RELEASE` in `config.py`, delete `data/raw` and run all six steps. The play area is set in the same file.

`build_world.py` cuts the area into 960 squares of 256 m. Each square has one file with its ground, roads, buildings, walls, trees, poles and signs. The game
loads the squares around you on separate threads: ground and simple buildings up to 1,500 m away, and full detail within 215 m.

## Models, people and sound

These need [Blender](https://www.blender.org) 5.3 or later.

| Command | What it does |
|---|---|
| `uv run python fetch_polyhaven.py` | Surface textures and trees |
| `uv run python fetch_models.py` | Vehicles and small plants, with their credits |
| `uv run python fetch_people.py` | People, animals and movements (1.5 GB) |
| `uv run python fetch_movements.py` | Recorded fights, climbs and falls |
| `uv run python movements.py` | Puts all movements on the skeleton of the people. `movements.json` says which clip becomes what |
| `uv run python people_textures.py ../data/work/rocketbox` | Skin, hair and clothing colours |
| `blender -b -P blender/vehicles.py -- <models> <output> <previews>` | Vehicles with separate wheels, driver's door and steering wheel |
| `blender -b -P blender/people.py -- <rocketbox> <textures> <output> avatars` | People. Use `animals` for the dog and the cow |
| `blender -b -P blender/trees.py -- <polyhaven> <models> <output>` | Light trees, with flat pictures for the distance |
| `uv run python skies.py` | Cloud pictures |
| `uv run python sounds.py` | Engines, horns, weather, birds and other made sounds |
| `uv run python fetch_voices.py` | Recorded punches and voices (needs `ffmpeg`) |
| `uv run python icon.py` | The app icon |
| `uv run python credits.py` | `CREDITS.md` |

## Pictures and timings

The game can visit a list of places, press keys, take pictures and print frame times. The format is described at the top of
[`game/src/tour.gd`](../game/src/tour.gd).

```sh
godot --path game --resolution 1600x1000 -- --tour=/path/to/tour.json --out=/path/to/folder
```

`game/tests/acts.tscn` draws one movement as a row of small pictures, such as taking a bus from its driver or climbing a wall. `cabins.tscn` draws the
driver in each vehicle, and `clips.tscn` the recorded movements. The usage is at the top of each script.

```sh
godot --path game res://tests/acts.tscn -- /path/to/picture.png steal bus
```
