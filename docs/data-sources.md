# Where the world comes from

Checked on 25 December 2026 on the pages of each source. The area is 10.2 by 6.1 km around Piliyandala and Kesbewa. This is our reading of the terms, not legal advice.

**Uses:** in Orbit now. **Could:** allowed, not used. **Must not:** the terms do not allow it in this game.

## The two rules that decide most

1. **Unreal's licence** (section 6c) forbids combining the engine with content whose licence would put the engine under other terms. It names Creative Commons Attribution-ShareAlike. So nothing under CC BY-SA goes into the Unreal game. [Unreal EULA](https://www.unrealengine.com/eula/unreal)
2. **A game is a commercial product**, even when it is free to download today. So nothing under a non-commercial licence goes in.

### ODbL is share-alike too: what Orbit does

The Open Database License covers a *database*, not what is drawn from it. OpenStreetMap calls the second a [Produced Work](https://osmfoundation.org/wiki/Licence/Community_Guidelines/Produced_Work_-_Guideline): it may have any licence, but the changed database behind it must be offered under the ODbL. So Orbit must:

- keep map data in files of its own (`unreal/Content/World`), apart from code and art, and never mix CC BY-SA or bought data into them;
- offer those map files, or the scripts that make them, under the ODbL to anybody who gets the game. The public repository does this now;
- never ship them only in an encrypted form (ODbL 4.7): offer an open copy as well;
- show "© OpenStreetMap contributors" with a link to openstreetmap.org/copyright on the credits page and on the in-game map.

Before a paid release, ask a lawyer to confirm this reading together with section 6c.

## Map data

| Source | Here | Detail and date | Licence | Commercial | Share-alike | Cost | Orbit |
|---|---|---|---|---|---|---|---|
| [OpenStreetMap](https://www.openstreetmap.org/copyright) | Roads good; 20,553 building outlines; 719 mapped points; 26 roads with a Sinhala name, none with a Tamil one | Drawn from imagery, a few metres; read 2026-12-23 | ODbL 1.0 | Yes | Database only | Free | **Uses** |
| [Overpass API](https://overpass-api.de/) | A way to ask OpenStreetMap | Minutes old | ODbL 1.0 | Yes, within its usage policy | Database only | Free | **Uses** (`fetch_osm.py`) |
| [Geofabrik](https://download.geofabrik.de/asia/sri-lanka.html) | All of Sri Lanka, 145 MB | Daily; newest file of 24 December 2026 | ODbL 1.0 | Yes | Database only | Free | **Could**; Overpass is enough |
| [Overture, buildings](https://docs.overturemaps.org/guides/buildings/) | 96,704 outlines: Google Open Buildings 59,998, OpenStreetMap 20,553, Microsoft 16,153 | Release 2026-12-16.0; almost no heights | ODbL 1.0 | Yes | Database only | Free | **Uses** |
| [Overture, places](https://docs.overturemaps.org/guides/places/) | 2,875 rows, nearly all from Meta; many wrong or closed | Release 2026-12-16.0; often tens of metres off | CDLA Permissive 2.0; Foursquare rows Apache 2.0 | Yes | No | Free | **Uses** |
| Overture, roads, water, land use | From OpenStreetMap | Release 2026-12-16.0 | ODbL 1.0 | Yes | Database only | Free | **Uses** |
| [Google Open Buildings](https://sites.research.google/gr/open-buildings/) | Same outlines as inside Overture | Version 3 | CC BY 4.0 or ODbL | Yes | No, under CC BY | Free | **Uses**, through Overture. Open data, not Google Maps |
| [GeoNames](https://www.geonames.org/export/) | Village points, many edited by the Survey Department in 2018 | About 11 m rounding; daily file | CC BY 4.0 | Yes | No | Free | **Uses** to check only |
| [Wikidata](https://www.wikidata.org/wiki/Wikidata:Licensing) | A few points | Rounded, mixed origin | CC0 | Yes | No | Free | **Uses** to check only |
| [data.gov.lk](https://data.gov.lk) | Statistics by district; nothing at street level found | Mixed | Stated for each set; read it each time | Depends | Depends | Free | **Could**; nothing useful found |
| [Survey Department](https://survey.gov.lk/sdweb/home.php) | 1:10,000 data for 80 % of the country, 1:2,000 for Colombo and suburbs, some lidar and drone surveys | The best there is; age differs by sheet | Its own; all rights reserved | Only with a written agreement | No | Paid; ask for a price | **Could**, if bought. The one way to class A |

## Height and trees

| Source | Here | Detail and date | Licence | Commercial | Share-alike | Cost | Orbit |
|---|---|---|---|---|---|---|---|
| [Copernicus DEM GLO-30](https://dataspace.copernicus.eu/explore-data/data-collections/copernicus-contributing-missions/collections-description/COP-DEM) | All | 30 m a dot; height within 4 m, place within 6 m (90 %); measured 2011 to 2015; sees roofs and tree tops | Its own free licence | Yes, with the exact credit line | No | Free | **Uses** |
| NASA: SRTM, NASADEM | All | 30 m a dot; February 2000 | Public; [CC0 for NASA's own data](https://www.earthdata.nasa.gov/engage/open-data-services-software-policies/data-use-guidance) | Yes | No | Free, with an account | **Could**; older and rougher |
| [OpenTopography](https://opentopography.org/usageterms) | No lidar or other point cloud here (its catalogue gives none); passes on the two above | As above | As the data set | As the data set | As the data set | Free with a key | **Could**; adds nothing |
| [Meta and WRI canopy height](https://registry.opendata.aws/dataforgood-fb-forests/) | All | 1.2 m a dot; a model's reading of Maxar pictures | CC BY 4.0 | Yes | No | Free | **Uses** |

## Pictures

| Source | Here | Detail and date | Licence | Commercial | Share-alike | Cost | Orbit |
|---|---|---|---|---|---|---|---|
| [Sentinel-2](https://sentinels.copernicus.eu/documents/247904/690755/Sentinel_Data_Legal_Notice) | All, about every 5 days | 10 m a dot; newest clear one 20 November 2026 | Free and open | Yes, with credit | No | Free | **Uses** to measure the map; nothing of it is in the game |
| [OpenAerialMap](https://openaerialmap.org/about/) | Three Vantor satellite pictures touch the area | 0.3 m a dot; January and November 2025 | The site says CC BY 4.0 for all, but **these three say CC BY-NC 4.0** | **No** | No | Free | **Must not** |
| [Wikimedia Commons](https://commons.wikimedia.org/wiki/Commons:Reusing_content_outside_Wikimedia) | The 100 nearest pictures hold two of the town: clock tower and main market, both of 2013. Nine of a temple are CC BY 3.0 | One by one | Each file its own; most CC BY-SA | CC0 and CC BY only | Most are | Free | CC BY-SA: **must not**. CC BY: **could**; none useful |
| [Mapillary](https://www.mapillary.com/terms) | Coverage not checked: it needs an account | Street level | CC BY-SA | Yes | **Yes** | Free | **Must not** |
| [KartaView](https://kartaview.org/terms) | Some main roads | Street level, mixed years | CC BY-SA 4.0 | Yes | **Yes** | Free | **Must not** in Unreal. The Godot game uses it |
| Paid satellite, for example [UP42](https://up42.com/pricing) or [Planet](https://www.planet.com/pricing/) | All | About 0.3 to 3 m a dot | A contract | Read the contract: many allow internal use only, not pictures in a product | No | UP42 archive from €6.80 a km²; Planet from $1,100 a year | **Could**, after asking for game rights in writing |
| Paid aerial or street survey, photogrammetry | None found ready made | Centimetres | A contract | If the contract says so | No | By quotation | **Could** |
| Own drone | Nothing yet | Centimetres | The owner's | Yes | No | Drone, insurance, permits | **Could**. The [Civil Aviation Authority](https://www.caa.lk/en/drones) and the Ministry of Defence must approve first; Ratmalana airport is next door |
| Photos and videos taken by the owner | Nothing yet | Best for shop fronts | The owner's | Yes | No | Free | **Could**: see [your own photos](storefronts.md#your-own-photos) |
| Photogrammetry sets, for example Poly Haven | Not of this place; general objects and surfaces | Very high | CC0 | Yes | No | Free | **Uses** for goods and surfaces |

## Google Maps Platform

**Orbit must not take anything from it.** Section 3.2.3 of the [terms](https://cloud.google.com/maps-platform/terms) (26 August 2026) forbids to export, store or copy the content outside the services, to copy business names and addresses, to trace roads or buildings, to make 3D models or terrain from it, and to use it for training a model. The [Map Tiles policies](https://developers.google.com/maps/documentation/tile/policies) add: no offline use, no image analysis, no taking of map data.

| Service | In the game | While we work |
|---|---|---|
| [Maps URLs](https://developers.google.com/maps/documentation/urls/get-started) (plain links) | A link that opens Google Maps in the browser is allowed; Orbit has none | Yes: open a place and look. No key, no cost. Do not copy, trace, measure or note down names from it |
| [Maps Embed API](https://developers.google.com/maps/documentation/embed/get-started) | No: it is for web pages | Not needed |
| Maps JavaScript API, Places, Elevation | No | No: storing or building from the answers is forbidden |
| Street View | No | Looking through a link only. No screenshots in the repository, no reading of boards into our data |
| Photorealistic 3D Tiles, Map Tiles API | No: they would have to be streamed live with a key, a bill and Google's marks, and could not be mixed into a world of our own or used offline | No |
| Cesium for Unreal | The plugin is open (Apache 2.0), but [Cesium ion](https://cesium.com/legal/terms-of-service/) has terms and plans of its own, and Google's tiles keep Google's rules there | Not needed: Orbit makes its own ground |

## What would help most

1. Photos by the owner of the 220 shop units within 150 m of the clock tower. Free, and they make those fronts real.
2. The 1:2,000 or 1:10,000 sheets of the Survey Department for the town centre, with written permission for a game.
3. New names and outlines in OpenStreetMap, from local knowledge. They reach Orbit with the next build. Never copy them there from Google.
