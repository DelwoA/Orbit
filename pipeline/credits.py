"""Write CREDITS.md from model_credits.json and the fixed list of data sources."""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
USED = ["tuktuk", "pulsar", "lorry", "bus", "van", "corolla_e80", "corolla_e70", "micra", "tucson", "sportage", "chr", "sedan",
        "coconut_small", "banana", "banyan"]

models = json.loads((ROOT / "pipeline" / "model_credits.json").read_text())
rows = "\n".join(f"| {name} | [{m['title']}]({m['url']}) | {m['author']} | {m['licence']} |" for name in USED for m in [models[name]])
(ROOT / "CREDITS.md").write_text(f"""# Credits

The code in this repository is MIT licensed. The data and artwork below keep their own licences. The app contains
[Godot Engine](https://godotengine.org), which is MIT licensed. Its licence texts and those of the people and the fonts
are in [LICENCES.txt](LICENCES.txt). The other licences are linked below.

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
{rows}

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
""")
