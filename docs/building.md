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

Some boards show pictures of goods. They come from `data/work/goods`, which is not in the repository: make it first with `goods.py` (see "Shop interiors"),
or step 5 draws those boards without a picture and says so.

To use newer map data, change `OVERTURE_RELEASE` in `config.py`, delete `data/raw` and run all six steps. The play area is set in the same file.

`build_world.py` cuts the area into 960 squares of 256 m. Each square has one file with its ground, roads, buildings, walls, trees, poles and signs. The game
loads the squares around you on separate threads: ground and simple buildings up to 1,500 m away, and full detail within 215 m.

## Real boards and shop fronts

Along the main roads, the boards and buildings follow street photos from [KartaView](https://kartaview.org) (CC BY-SA 4.0). The photos are not in the
repository. `pipeline/street/readings.json` holds what was read from 625 of them, all taken in 2021: where the camera stood, and for each board its place in the picture, its
colours, its words and how sure the reading is; for each building its floors, use and colour. AI models did the reading.

`boards.py` sends a line from each camera through each board to the first building beside the road, and puts the board there. `signs.py` draws it again from
the description. The words of 424 of the 1,326 boards could be read. The others keep their place, shape
and colours, and get general words of their trade. 1,110 boards and 403 of the 1,097 buildings are in the game: some photos were taken past the edge of the
map, and some boards had no free place. Telephone numbers, political boards and pictures of people were left out.

## Shop interiors

The room behind each shop window is one of 16 rendered pictures with depth. The finished files are in `game/assets/rooms`. To make them again:

| Command | What it does |
|---|---|
| `blender -b -P blender/goods.py -- <polyhaven models> <goods> 0 1` | Pictures and light copies of the scanned objects. The two numbers are the part and the number of parts, to share the work between processes |
| `uv run python labels.py` | Packets, posters and advertisements with invented brands |
| `blender -b -P blender/shops.py -- <goods> <shops> all` | The 16 rooms, a few minutes each without a graphics chip |
| `uv run python pack_assets.py new_rooms rooms signs` | Stores the rooms and packs them for the game |

`inside.py` chooses the room that fits a shop's name.

## Models, people and sound

These need [Blender](https://www.blender.org) 5.3 or later.

| Command | What it does |
|---|---|
| `uv run python fetch_polyhaven.py` | Surface textures and trees |
| `uv run python fetch_models.py` | Vehicles and small plants, with their credits |
| `uv run python fetch_people.py` | People, animals and movements (1.5 GB) |
| `uv run python fetch_movements.py` | Recorded fights, climbs and falls |
| `uv run python movements.py` | Puts the recorded movements on the skeleton of the people. `movements.json` says which clip becomes what |
| `uv run python people_textures.py ../data/work/rocketbox` | Skin, hair and clothing colours |
| `blender -b -P blender/vehicles.py -- <models> <output> <previews>` | Vehicles with separate wheels, driver's door and steering wheel |
| `blender -b -P blender/people.py -- <rocketbox> <textures> <output> avatars` | People. Use `anims` for their everyday movements and `animals` for the dog and the cow |
| `blender -b -P blender/trees.py -- <polyhaven> <models> <output>` | Light trees, with flat pictures for the distance |
| `uv run python plates.py` | Number plates with invented numbers |
| `uv run python skies.py` | Cloud pictures |
| `uv run python sounds.py` | Engines, horns, weather, birds and other made sounds |
| `uv run python fetch_voices.py` | Recorded punches and voices (needs `ffmpeg`) |
| `uv run python icon.py` | The app icon |
| `uv run python credits.py` | `CREDITS.md` |

## Light

`game/src/rays` traces light and reflections in compute shaders, because Godot's own ray tracing needs Vulkan and does not run on Macs. It knows the walls,
roofs, garden walls and tree crowns of the 25 squares around you, the 26 nearest vehicles and the 12 nearest people. For half the pixels of a half-size picture, each frame
sends one ray for the light that arrives from walls, ground and sky, and one for what glass, paint and wet roads reflect. The results are smoothed over
several frames. Shapes in it are simple: a tree is a round crown, a vehicle two boxes and a person one box. Wire fences are left out.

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

## Release

`./release.sh` builds the app, signs it as Arno & Co. LLC, sends it to Apple to be checked for malware (notarisation) and packs it as
`build/Orbit-<version>-macOS-arm64.zip`. It unpacks that file, marks it the way a browser does and asks macOS whether it would open. Then it makes the
[small updates](#updates) and tries each one out. It publishes nothing, and ends with the command that does. Without notarisation, macOS blocks the app for everyone who downloads it in a browser, as it did with 0.1.0 and 0.2.0.

Before the first release on a Mac:

1. The certificate "Developer ID Application: Arno & Co. LLC" and its key have to be in the login keychain. Only the Account Holder of the Apple developer team
   can create one. The one in use ends on 23 January 2028; apps signed before that keep working.
2. Create an app-specific password at [account.apple.com](https://account.apple.com) and save it under the name `orbit`. The command asks for the password:

   ```sh
   xcrun notarytool store-credentials orbit --apple-id <email> --team-id FMS4W53T57
   ```

For each release, raise the version in `game/project.godot` and `game/export_presets.cfg`, run `./release.sh`, and publish all the files it names in one go.
Players are offered the new version the next time they start the game. A published file is never replaced, because its SHA-256 is known.

## Updates

The game (`game/src/updates.gd`) only shows an update and asks for it. The work is done by `install.sh`, which `release.sh` puts inside the app:

1. When the game starts, `install.sh --check` asks GitHub for the last releases and takes the newest one that runs on this Mac. A release can have a table,
   `Orbit-<version>-macOS-arm64.json`, that names the chips it does not run on and the oldest macOS; the versions made with Unreal have one.
2. When the player agrees, `install.sh --update` downloads it into the player's data folder. A download that broke off goes on where it stopped.
3. It checks the SHA-256, and that the new app is whole and signed by the same developer as the installed one.
4. It waits until the game has quit, puts the new app in the place of the old one, and opens it if the player chose Restart. If anything goes wrong, the old one stays.
   A version made with Unreal says when it is up; when it ends before that, the old one comes back and that version is not offered again until the player asks. So it is
   only put in place with Restart, when somebody is there to see it start. After quitting without Restart the download stays, and the game offers it again.

A small update, `Orbit-<new>-from-<old>.zip`, holds the new app without its game file, the parts of that file that changed, and a list that says how to put it together
(`pipeline/small_update.py`). `release.sh` makes one from each of the last three versions, and runs the updater inside that older version to see that the result is
exactly the new app. Players of older versions, or with a changed copy, are offered the full download.

An installed version keeps the updater it came with. So these must stay as they are, or older versions can only be updated by hand: the address of the repository, the names
of the files on the releases page, what is in them, the name of the app, and the developer who signs it.

To try an update without publishing it, start the app with `ORBIT_RELEASES` set to the address of a file like GitHub's answer; `release.sh` shows what has to be in it.
