# Credits

The code in this repository is MIT licensed. The data and artwork below keep their own licences. The app contains
[Godot Engine](https://godotengine.org), which is MIT licensed. Its licence texts and those of the people and the fonts
are in [LICENCES.txt](LICENCES.txt). The other licences are linked below.

## The Unreal version

The game in `unreal/` is built with Unreal® Engine. Unreal® is a trademark or registered trademark of Epic Games, Inc. in the United States of America
and elsewhere. Unreal® Engine, Copyright 1998–2026, Epic Games, Inc. All rights reserved. It uses the sources below, with these differences:

- Nothing in it comes from the street photos of KartaView, because their licence does not allow it in an Unreal game.
- Its trees and shrubs are our own models, with surfaces from [Poly Haven](https://polyhaven.com), CC0. The coconut palm, banana and banyan below are only in the Godot version.
- Its sounds have other sources: [the list with each recording](docs/sound.md#whose-recordings-these-are).
- Its boards are drawn with more fonts of [Google Fonts](https://fonts.google.com), listed in `pipeline/unreal/sign_fonts.py`, all under the SIL Open Font License.

## Map data

- Roads and points of interest: © OpenStreetMap contributors, [Open Database License](https://www.openstreetmap.org/copyright).
- Buildings, places, water and land use: [Overture Maps Foundation](https://docs.overturemaps.org/attribution/), release 2026-12-16.0.
  Buildings, water and land use are under the Open Database License and include data from OpenStreetMap contributors, Google Open
  Buildings and Microsoft. Places are under CDLA Permissive 2.0 and include data from Meta, Microsoft and Foursquare.
- The files in `game/world` are made from these sources, so they are offered under the Open Database License 1.0.
- Elevation: Copernicus DEM GLO-30, © DLR e.V. 2010–2014 and © Airbus Defence and Space GmbH 2014–2018, provided under COPERNICUS
  by the European Union and ESA; all rights reserved.
- Tree cover: Meta and World Resources Institute, Global Canopy Height Maps (CC BY 4.0).
- Boards, colours and floors of buildings along the main roads: read from street photos by [KartaView](https://kartaview.org) contributors,
  [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). The descriptions in `pipeline/street/readings.json` and the boards drawn from
  them in `game/world/signs` are offered under the same licence. The photos themselves are not part of the game.

## Models

Changed for this game: merged, simplified, resized, repainted, split into wheels, body, door and steering
wheel, some mirrored for driving on the left. The three-wheeler had its weapons removed
and a canvas hood added.

| File | Model | Author | Licence |
|---|---|---|---|
| tuktuk | [Tuk Tuk](https://sketchfab.com/3d-models/22f4f16b3d30497b827b74c5a2931099) | Hariharan | CC BY 4.0 |
| pulsar | [pulsar 135 ls](https://sketchfab.com/3d-models/36d04d99171e4d59b540c25d8650dbd5) | e-restrepo1114 | CC BY 4.0 |
| lorry | [Truck (old one)](https://sketchfab.com/3d-models/3c15fa1056164a539dbc3332933d52c3) | Alt | CC BY 4.0 |
| bus | [Generic Town Bus](https://sketchfab.com/3d-models/14fe03d792914d51b6c6250b393c44fd) | own.guest | CC BY 4.0 |
| van | [Suzuki Carry Minivan](https://sketchfab.com/3d-models/5c0007c0c6ed4d298b8c80646efa09d2) | ProPolyModels | CC BY 4.0 |
| corolla_e80 | [Toyota Corolla (KE80)](https://sketchfab.com/3d-models/2b30faa611e64177a94a69098d27d1fb) | remtromol | CC BY 4.0 |
| corolla_e70 | [Toyota corolla e70 (1980)](https://sketchfab.com/3d-models/c4d66d21968c41da89114e2300578bc5) | ditovirnantio | CC BY 4.0 |
| micra | [NISSAN MICRA](https://sketchfab.com/3d-models/66aa00a8fd2c44498d1541c399df3673) | Nissan France | CC BY 4.0 |
| tucson | [2015 Hyundai Tucson](https://sketchfab.com/3d-models/7674a3bd168a451daf73fc0a33d39589) | razor24 | CC BY 4.0 |
| sportage | [Kia Sportage (SL 2011-2014)](https://sketchfab.com/3d-models/f15205a444fb42f7a2ebf6765a36026a) | farhad.Guli | CC BY 4.0 |
| chr | [Toyota CHR](https://sketchfab.com/3d-models/312877a5f15e48839c8e7d1476f64850) | Mi-tO | CC BY 4.0 |
| sedan | [Mazda 3 Sedan  (.fbx)](https://sketchfab.com/3d-models/87208c2766804afea1466d9253d8a2f3) | Bandit.545 | CC BY 4.0 |
| scooter (Unreal version) | [Vespa px125](https://sketchfab.com/3d-models/vespa-px125-d8d0022e70d048b4a87f7248655f73bf) | alban | CC BY 4.0 |
| coconut_small | [Coconut Palm](https://sketchfab.com/3d-models/26e787f2ff2e4c0fb004c3b0210805a3) | evolveduk | CC BY 4.0 |
| banana | [Banana Plant](https://sketchfab.com/3d-models/85695b82c7ba4b3497a663616cc3bf25) | evolveduk | CC BY 4.0 |
| banyan | [Chinese Banyan (Ficus Microcarpa)](https://sketchfab.com/3d-models/2a0dbcdf8f5d48f5ad79987c7a8170ce) | Valery.Li | CC BY 4.0 |

- People, the dog and the cow: [Microsoft Rocketbox](https://github.com/microsoft/Microsoft-Rocketbox), MIT licence.
  Skin, hair and clothing colours were changed.
- Surface textures, the other trees, the shrubs, and the scanned objects in the shop rooms and on the advertisements:
  [Poly Haven](https://polyhaven.com), CC0. The rooms are built and rendered by `pipeline/blender/shops.py`.
- Clouds: made from the Poly Haven skies [Kloofendal 48d Partly Cloudy](https://polyhaven.com/a/kloofendal_48d_partly_cloudy_puresky) and
  [Overcast Soil](https://polyhaven.com/a/overcast_soil_puresky), CC0.
- The clock tower, temples, filling stations, buildings, walls and stalls are made by the scripts in `pipeline/` and `game/src/world`.
  Photos on Wikimedia Commons were looked at to get the shape of the Piliyandala clock tower; none of them is part of the game.

## Movements

`pipeline/movements.json` says which clip each recorded fight, climb and fall comes from. They were cut, moved to the skeleton of the people and cleaned up.

- Walking, running, sitting, talking: [Microsoft Rocketbox](https://github.com/microsoft/Microsoft-Rocketbox), MIT licence.
- Punches, kicks, climbing, falling and pulling somebody out of a car, one or more from each of these:
  - The data used in this project was obtained from [mocap.cs.cmu.edu](http://mocap.cs.cmu.edu). The database was created with funding from
    NSF EIA-0196217. The files in BVH form are by Bruce Hahne.
  - [ACCAD Open Motion Project](https://accad.osu.edu/research/motion-lab/mocap-system-and-data), The Ohio State University,
    [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/).
  - [Mesh2Motion](https://mesh2motion.org), CC0.

## Sounds

Engines, horns, weather, birds and most other sounds are made by `pipeline/sounds.py`. Punches and voices are recordings, all CC0, from OpenGameArt:
[37 hits/punches](https://opengameart.org/content/37-hitspunches) by Independent.nu,
[15 vocal male strain/hurt/pain/jump sounds](https://opengameart.org/content/15-vocal-male-strainhurtpainjump-sounds) by qubodup,
[Male Grunt/Yelling sounds](https://opengameart.org/content/male-gruntyelling-sounds) by HaelDB,
[Female Hurt Grunts & Groans](https://opengameart.org/content/female-hurt-grunts-groans) and
[Female Scream 1](https://opengameart.org/content/female-scream-1) by Nocturnal_Vanguard.

## Fonts

The interface uses Stick No Bills, Yaldevi and Noto Sans Sinhala. The shop signs were drawn with these and other fonts listed in
`pipeline/fetch_fonts.py`. All come from [Google Fonts](https://fonts.google.com) under the SIL Open Font License. The licence of the
three fonts in the app is in `game/assets/fonts/LICENCE.txt`.

## Names and trademarks

Shop, brand and vehicle names appear because they are part of the real place. They belong to their owners, who have no connection
with this project and have not endorsed it. The signs are simple redrawings, not official logos. The brands on packets, posters and advertisements are invented.
If you own a shop or a brand and want its board changed or removed, open an issue on GitHub.
