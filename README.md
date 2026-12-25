# Orbit

An open world game set in the real streets south of Colombo, Sri Lanka: Piliyandala, Mavittara, Kesbewa and Polgasowita.
Walk anywhere, get into any vehicle on the road, drive it, and fast travel to any place on the map. It runs on Macs with Apple Silicon.

![The Piliyandala clock tower at sunset](docs/images/clock-tower.jpg)

| | |
|---|---|
| ![Driving down the Colombo-Horana Road after sunset](docs/images/night-drive.jpg) | ![Sunset over Kesbewa Lake](docs/images/kesbewa-lake.jpg) |
| ![Rain in Piliyandala](docs/images/rain.jpg) | ![On foot in Polgasowita](docs/images/polgasowita.jpg) |
| ![A lane in Mavittara](docs/images/mavittara.jpg) | ![A shop in Piliyandala](docs/images/shops.jpg) |
| ![The map with fast travel](docs/images/map.jpg) | ![Taking a scooter while its rider runs](docs/images/taking.jpg) |

## What is in it

- **The real map.** 10 by 6 km, with 4,777 roads, 93,000 building outlines, lakes, paddy fields, hills and trees where they really are. They come from Overture Maps
  (December 2026), OpenStreetMap and satellite elevation and tree data. [How true each part is](docs/accuracy.md), with the distance to satellite pictures at 22 places.
- **Built with Unreal Engine 5.9.** Light bounces between walls and streets, glass and wet roads reflect what is around them, and houses are put together from modelled
  windows, grills, shutters, tiles and gutters.
- **Shops you can walk into**, with 16 kinds of furnished rooms, customers and opening hours. Their boards are in Sinhala, Tamil and English. 1,384 shops have their real names
  from open map data; the rest are invented, and so is what every board looks like.
- **13 vehicles you can take**, among them three-wheelers, a scooter, a Pulsar motorbike, buses, lorries and old Corollas, each with its own suspension, tyres and gearbox.
  Somebody sits at the wheel: you open the door, pull them out and get in. Some of them come back at you. Traffic keeps left, stops at red lights and brakes for you.
- **Fights.** Punches, kicks and a guard, with recorded movements. People fight back, run, or fall and get up again.
- **Climbing.** Over garden walls, on to cars and roofs, and hand over hand up the side of a house.
- **People, dogs and cows**, day and night, rain and thunder. You can swim, and an engine that goes under water stops.
- **A map** with search over about 2,000 places, routes along real roads, and a button that opens the real place in Google Maps or Street View in your browser.
- **Three saved games**, a photo mode, gamepads, and menus in English, Sinhala and Tamil. Nobody who speaks Sinhala or Tamil has checked the translations yet.

## Play

Download the zip from the [releases page](https://github.com/DelwoA/Orbit/releases), open it, and move Orbit.app to your Applications folder. Apple checks
every version from 0.2.1 on for malware, so it opens like any other app: the first time, macOS only asks whether you want to open an app from the internet.

From 0.2.2 on, Orbit updates itself. When it starts, it asks GitHub whether there is a newer version, and sends nothing else. If there is one, the title screen
and the pause menu (Esc) offer it. It downloads while you play, usually only what changed, and is there the next time you start. Versions before 0.2.2 cannot do
this: install the newest one over them once.

You can also install it from Terminal. The same line updates any older version:

```sh
curl -fsSL https://raw.githubusercontent.com/DelwoA/Orbit/main/install.sh | bash
```

If you rarely use Terminal, your Mac may say "Possible malware, Paste blocked", as it does for most commands copied from a website. Choose Paste Anyway if you
trust this project; [install.sh](install.sh) is short, so you can read it first.

You need a Mac with an M2 or newer, 16 GB of memory and macOS 15 or later. The app is about 1.7 GB to download. On a MacBook Pro M3 Pro at nearly full screen it shows about
37 pictures a second with the Medium graphics it starts with, and 60 with Low ([all numbers](docs/performance.md)). It was not tried on any other Mac.

On a Mac with an M1, take [version 0.2.4](https://github.com/DelwoA/Orbit/releases/tag/v0.2.4), the last one made with Godot. It has the same map with simpler graphics.

| Key | Gamepad | On foot | In a vehicle |
|---|---|---|---|
| W A S D | Left stick | Walk | Accelerate, brake, reverse, steer |
| Shift | L3 | Run | |
| Option | | Stroll | |
| Space | A | Jump, or climb what is in front of you | Handbrake |
| Left click | X | Punch | |
| Q | B | Kick | |
| Right click | L1 | Guard | |
| F | Y | Take the vehicle | Get out, or jump out while it moves |
| H, L | Up, down | | Horn, lights |
| R | X | | Put the vehicle back on its wheels |
| C, mouse wheel | R1 | Camera | Camera |
| M | View | Map and fast travel | Map and fast travel |
| T, Y | | Change the weather, an hour later | The same |
| P | | Photo mode | Photo mode |
| Esc | Menu | Pause, options, saved games | Pause, options, saved games |

Gamepads are set up, but nobody has tested them yet.

## Build it

You need Unreal Engine 5.9, Blender, Xcode and [uv](https://docs.astral.sh/uv/), and about 100 GB of free disk space besides Unreal itself. The content is not in this repository, because
Epic's licence does not allow it and the files are large. Scripts make it from open sources:

```sh
unreal/Scripts/content.sh             # makes the map, the models, the boards and the sounds. Hours
unreal/Scripts/build.sh               # compiles the editor version
unreal/Scripts/test_core.sh           # tests the rules of the game, without Unreal
```

[docs/unreal.md](docs/unreal.md) explains how the game is put together, [docs/unreal-release.md](docs/unreal-release.md) how to make the app, and
[docs/another-town.md](docs/another-town.md) how to correct a house or make another town. [docs/storefronts.md](docs/storefronts.md) says how to change a shop or use your own photos.

## What it does not do

- There are no missions, police or money. Houses are closed, and so are about half of the shops.
- House and shop fronts are made up from each building's outline, size and use. They do not look like the real ones.
- A place that opened, closed or moved after December 2026, or that nobody mapped, is wrong or missing.

[The full list of what is missing](docs/still-missing.md).

## Licence

The code is under the [MIT licence](LICENSE). The map data, inside the app and in `game/world`, is under the Open Database License 1.0, because it is made from
OpenStreetMap and Overture Maps data. The boards in `game/world/signs` and the readings in `pipeline/street` come from KartaView photos and are under CC BY-SA 4.0; only the
Godot version uses them. Models, textures and fonts keep their own licences, listed in [CREDITS.md](CREDITS.md), with the full texts in [LICENCES.txt](LICENCES.txt).
Orbit uses Unreal® Engine, which belongs to Epic Games.
Shop and vehicle names belong to their owners, who have no connection with this project.
