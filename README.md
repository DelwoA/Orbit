# Orbit

An open world game set in the real streets south of Colombo, Sri Lanka: Piliyandala, Mavittara, Kesbewa and Polgasowita.
Walk anywhere, get into any vehicle on the road, drive it, and fast travel to any place on the map. It runs on Macs with Apple Silicon.

![The Piliyandala clock tower at sunset](docs/images/clock-tower.jpg)

| | |
|---|---|
| ![Driving down the Colombo-Horana Road after sunset](docs/images/night-drive.jpg) | ![Sunset over Kesbewa Lake](docs/images/kesbewa-lake.jpg) |
| ![Rain in Piliyandala](docs/images/rain.jpg) | ![On foot in Polgasowita](docs/images/polgasowita.jpg) |
| ![A lane in Mavittara](docs/images/mavittara.jpg) | ![Shops with their real boards in Piliyandala](docs/images/shops.jpg) |
| ![The map with fast travel](docs/images/map.jpg) | |

## What is in it

- **The real map.** 10 by 6 km, with 4,777 roads, the buildings, lakes, paddy fields, hills and trees where they really are. They come from
  Overture Maps (December 2026), OpenStreetMap and satellite elevation and tree data.
- **Real boards.** Along the main roads, about 1,110 shop boards, banners and billboards hang where street photos from 2021 show them, in their own colours. A
  third of them also have their real words. About 400 buildings have the colour, floors and front of the real ones. Everywhere else, shops carry the names in the
  December 2026 map data. You can search almost 2,000 places on the map and go there.
- **Traced light.** Light bounces between walls and streets, and glass, paint and wet roads reflect what is around them (every setting except Fast).
- **Shops you can look into**, with 16 kinds of furnished rooms behind the glass, customers, and motorbikes and three-wheelers parked in front.
- **12 vehicles you can take**, among them three-wheelers, a Pulsar motorbike, buses, lorries and old Corollas. Somebody sits at the wheel of each one: you open the
  door, pull them out and get in. Some of them come back at you. Traffic keeps left, stops at red lights and brakes for you.
- **Fights.** Punches, kicks and a guard, with recorded movements. People fight back, run, or fall and get up again.
- **Climbing.** Over garden walls, on to cars and roofs, and hand over hand up the side of a house.
- **People, dogs and cows**, a bread van that plays its tune, day and night, rain and thunder. You can swim, and an engine that goes under water stops.

## Play

Download the zip from the [releases page](https://github.com/DelwoA/Orbit/releases), open it, and move Orbit.app to your Applications folder. Apple checks
every version from 0.2.1 on for malware, so it opens like any other app: the first time, macOS only asks whether you want to open an app from the internet.

From 0.2.2 on, Orbit updates itself. When it starts, it asks GitHub whether there is a newer version, and sends nothing else. If there is one, press U on the
title screen or choose Update in the pause menu (Esc). It downloads while you play, usually only what changed, and is there the next time you start.
Check for updates in the pause menu looks again. Versions before 0.2.2 cannot do this: install the newest one over them once.

You can also install it from Terminal. The same line updates any older version:

```sh
curl -fsSL https://raw.githubusercontent.com/DelwoA/Orbit/main/install.sh | bash
```

If you rarely use Terminal, your Mac may say "Possible malware, Paste blocked", as it does for most commands copied from a website. Choose Paste Anyway if you
trust this project; [install.sh](install.sh) is short, so you can read it first.

You need a Mac with Apple Silicon and macOS 14 or later. It was made and tested on one machine, an M3 Pro with 18 GB of memory, where High runs at
about 50 to 70 frames per second. On other Macs, start with Fast or Balanced (press Esc for the options).

The first start prepares the graphics and can take a few minutes. After that it takes about 15 seconds.

| Key | On foot | In a vehicle |
|---|---|---|
| W A S D or arrows | Walk | Accelerate, brake, reverse, steer |
| Shift | Sprint | |
| Alt | Stroll | |
| Space | Jump, or climb what is in front of you | Handbrake |
| Left click | Punch | |
| Q | Kick | |
| Right click | Guard | |
| F or E | Take the vehicle | Get out, or jump out while it moves |
| H | | Horn |
| R | | Put the vehicle back on its wheels |
| C, mouse wheel | Camera | Camera |
| M | Map and fast travel | Map and fast travel |
| T, Y | Change the weather, move the clock on | The same |
| P | Save a photo | Save a photo |
| Esc | Pause, options and updates | Pause, options and updates |

Gamepads are set up too, but nobody has tested them yet.

## Build it

You need [Godot 4.8](https://godotengine.org) and [uv](https://docs.astral.sh/uv/), and about 5 GB of free disk space.

```sh
cd pipeline
uv run python pack_assets.py          # packs the textures, about 20 seconds
cd ..
godot --path game --import            # compresses them for the graphics chip, 5 to 15 minutes the first time
godot --path game                     # play
```

To make the Mac app, install the export templates in Godot (Editor, Manage Export Templates) and run:

```sh
mkdir -p build
godot --path game --export-release "macOS" ../build/Orbit.app
```

An app you build yourself is signed for your own Mac only. The ones on the releases page, from 0.2.1 on, are signed by Arno & Co. LLC and notarised
by Apple, see [docs/building.md](docs/building.md#release).

[docs/building.md](docs/building.md) explains how the world is made from the map data and how to make it again.

## Test it

```sh
godot --headless --fixed-fps 60 --path game res://tests/run.tscn              # everything
godot --headless --fixed-fps 60 --path game res://tests/run.tscn -- water     # tests with "water" in the name
godot --headless --fixed-fps 60 --path game res://tests/moves.tscn            # walking, fights, climbing and taking vehicles, in a few seconds
godot --headless --path game res://tests/updates.tscn                         # what the game shows of an update, in a few seconds
bash tests/install.sh                                                         # the installer and the updater, with a small stand-in for the app
```

## What it does not do

- You cannot go inside buildings, and there are no missions, police or money.
- Away from the photographed main roads, house and shop fronts are generated from each building's outline, size and use.
- Boards are drawn again from a description, so letters and pictures differ from the real ones. Two thirds could not be read, mostly because the photos were taken at dusk: these
  have the right place, shape and colours, but general words such as "Book Shop". The photos are from 2021, so some shops have changed since.
- A place that opened, closed or moved after December 2026, or that nobody mapped, is wrong or missing.

## Licence

The code is under the [MIT licence](LICENSE). The files in `game/world` are under the Open Database License 1.0, because they are made from OpenStreetMap
and Overture Maps data. The boards in `game/world/signs` and the readings in `pipeline/street` come from KartaView photos and are under CC BY-SA 4.0. Models, textures and fonts keep their own licences, listed in
[CREDITS.md](CREDITS.md), with the full texts in [LICENCES.txt](LICENCES.txt). Shop and vehicle names belong to their
owners, who have no connection with this project.
