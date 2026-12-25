"""What the menus and the map of the Unreal game need, from the squares that build_world.py --unreal wrote and from the raw map data.

Usage: uv run --with fonttools --with contourpy python unreal/ui.py [sheet map places fonts texts credits]     without a word, all of them

Into unreal/Content/World/ui, which is part of the game as plain files:
  map.bin       houses, water, contour lines and footpaths for the map, sorted by squares of 256 m
  places.json   all places that can be searched, with their names in each known language, kind, source and class
  texts.csv     the words of the menus in Sinhala and Tamil, from unreal/Source/OrbitUi/Texts
  credits.txt   who made what is in the game, for the credits screen
  *.ttf         the fonts, one file for each weight, because Slate cannot use variable fonts
Into data/work/unreal/ui, for unreal/Scripts/content/ui.py:
  sheet.png     the whole map as a picture, for when it is seen from far away
  ground.png    only the land, for when houses and roads are drawn as shapes on it
"""
import csv
import json
import re
import shutil
import sys
import urllib.parse
import urllib.request
from collections import Counter
from pathlib import Path

import numpy as np
import shapely
from PIL import Image, ImageDraw
from scipy import ndimage as ndi
from scipy.spatial import cKDTree

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import buildings as bld
import roads as rd
import terrain as tr
from binfile import write_arrays
from config import RAW, ROOT, WORK, to_local
from land import read
from storefront_words import PLACES as TOWNS
from vehicle_shapes import KINDS as VEHICLES

WORLD = ROOT / "unreal" / "Content" / "World"
OUT = WORLD / "ui"
MADE = WORK / "unreal" / "ui"
SOURCE = ROOT / "unreal" / "Source" / "OrbitUi"
Image.MAX_IMAGE_PIXELS = None

# The colours follow the paper sheets of the Survey Department: red main roads, green paddy, brown contour lines. UiAtlas.cpp has the same ones.
PAPER, TREES, PADDY, WATER = (236, 233, 222), (201, 214, 182), (219, 227, 170), (158, 197, 214)
SHORE, CONTOUR, HOUSE, SHOP = (92, 142, 168), (196, 170, 138), (200, 192, 178), (190, 158, 132)
ROADS = {0: ((178, 170, 152), (246, 243, 234), 1.2), 1: ((186, 179, 164), (255, 255, 252), 4.4), 2: ((170, 160, 142), (255, 253, 244), 6),
         3: ((168, 138, 84), (250, 226, 160), 7.5), 4: ((160, 112, 52), (244, 190, 104), 9), 5: ((140, 54, 34), (222, 108, 74), 11), 6: ((96, 26, 20), (178, 62, 46), 15)}


def squares():
    for cz in range(tr.CZ0, tr.CZ1):
        for cx in range(tr.CX0, tr.CX1):
            yield cx, cz


def polygons(g):
    return [p for p in getattr(g, "geoms", [g]) if p.geom_type == "Polygon" and not p.is_empty]


def lines_of(g):
    return [p for p in getattr(g, "geoms", [g]) if p.geom_type == "LineString" and not p.is_empty]


def load_ground():
    """Heights and what grows, 4 m a dot, put together from all squares; and all houses."""
    nz, nx = 24 * 64, 40 * 64
    height, soil, houses = np.zeros((nz + 1, nx + 1), np.float32), np.zeros((nz, nx, 3), np.uint8), {}
    for cx, cz in squares():
        a = read(WORLD / "chunks" / f"{cx}_{cz}.bin")
        j, i = (cz - tr.CZ0) * 64, (cx - tr.CX0) * 64
        height[j:j + 65, i:i + 65] = a["height"]
        soil[j:j + 64, i:i + 64] = a["soil"]
        rows = []
        if "bld" in a:
            at = 0
            for b in a["bld"]:
                n = int(b[11])
                rows += [(*r, b[3], b[4]) for r in a["rects"][int(b[10]):int(b[10]) + n]]
                at += n
        houses[cx, cz] = rows
    return height, soil, houses


def water_shapes():
    """Lakes and rivers as areas, narrow water as lines with a width."""
    rows, geoms = tr.local_geoms(RAW / "water.parquet", ["subtype", "class"])
    area, areas, lines = shapely.box(tr.X0, tr.Z0, -tr.X0, -tr.Z0), [], []
    for r, g in zip(rows, geoms):
        if r["subtype"] in ("ocean", "physical") or not g.intersects(area):
            continue
        g = g.intersection(area)
        areas += polygons(g)
        lines += [(p, 6.0 if r["subtype"] == "river" else 3.0) for p in lines_of(g)]
    return shapely.union_all(areas), lines


def draw_sheet(height, soil, houses, water, streams, roads):
    k = 1.6                                               # dots per metre while drawing; half of that is kept
    size = (int(-2 * tr.X0 * k), int(-2 * tr.Z0 * k))
    trees = ndi.gaussian_filter(soil[..., 0].astype(np.float32) / 255, 2.2)[..., None]
    paddy = ndi.gaussian_filter(soil[..., 1].astype(np.float32) / 255, 1.2)[..., None]
    land = np.array(PAPER, np.float32) * (1 - trees) + np.array(TREES, np.float32) * trees
    land = land * (1 - paddy) + np.array(PADDY, np.float32) * paddy
    # Light from the north west, very soft, so that hills can be felt.
    gz, gx = np.gradient(ndi.gaussian_filter(height, 3)[:-1, :-1], 4.0)
    land = np.clip(land * (1 + np.clip((gx + gz) * 0.55, -0.08, 0.06))[..., None], 0, 255)
    ground = Image.fromarray(land.astype(np.uint8))
    ground.resize((4096, 2048), Image.BICUBIC).save(MADE / "ground.png")

    im = ground.resize(size, Image.BICUBIC)
    d = ImageDraw.Draw(im)

    def px(a):
        return [tuple(q) for q in (np.asarray(a)[:, :2] - (tr.X0, tr.Z0)) * k]

    for g in polygons(water):
        d.polygon(px(g.exterior.coords), fill=WATER)
        for hole in g.interiors:
            d.polygon(px(hole.coords), fill=TREES)
        for ring in (g.exterior, *g.interiors):
            d.line(px(ring.coords), fill=SHORE, width=2)
    for g, w in streams:
        d.line(px(g.coords), fill=WATER, width=round(w * k), joint="curve")
    for rows in houses.values():
        for x, z, hw, hd, angle, kind in rows:
            d.polygon(px(bld.corners((x, z, hw, hd), angle)), fill=SHOP if kind in (bld.SHOP, bld.SUPERMARKET, bld.FUEL) else HOUSE)
    for shell in (0, 1):
        for r in sorted(roads, key=lambda r: r.rank):
            w = ROADS[r.rank][2] * k * (1.15 if r.rank >= 4 else 1)
            pts = px(rd.smooth_line(r.pts))
            wide = max(round(w + (4 if shell == 0 else 0)), 1)
            d.line(pts, fill=ROADS[r.rank][shell], width=wide, joint="curve")
            for q in (pts[0], pts[-1]):
                d.ellipse([q[0] - wide / 2, q[1] - wide / 2, q[0] + wide / 2, q[1] + wide / 2], fill=ROADS[r.rank][shell])
    im.resize((8192, 4096), Image.LANCZOS).save(MADE / "sheet.png")


class Rows:
    """Lists of points for each square, one after the other, and where each square and each piece starts."""

    def __init__(self):
        self.points, self.pieces, self.squares, self.count = [], [0], [0], 0

    def add(self, pts):
        pts = np.asarray(pts, np.float32)[:, :2]
        self.points.append(pts)
        self.count += len(pts)
        self.pieces.append(self.count)

    def end_square(self):
        self.squares.append(len(self.pieces) - 1)

    def arrays(self, name):
        pts = np.concatenate(self.points) if self.points else np.zeros((0, 2), np.float32)
        return {name + "_p": pts, name + "_l": np.array(self.pieces, np.int32), name + "_s": np.array(self.squares, np.int32)}


def contour_lines(height):
    from contourpy import contour_generator
    smooth = ndi.gaussian_filter(height, 2.5)
    maker = contour_generator(tr.XS, tr.ZS, smooth)
    out = []
    for level in range(5, int(smooth.max()) + 1, 5):
        out += [(level, shapely.LineString(p).simplify(1.2)) for p in maker.lines(level) if len(p) > 12]
    return out


def make_sheet():
    height, soil, houses = load_ground()
    water, streams = water_shapes()
    draw_sheet(height, soil, houses, water, streams, rd.load())
    print("sheet and ground drawn")


def make_map():
    height, _, houses = load_ground()
    water, streams = water_shapes()
    roads = rd.load()
    house, start = [], [0]
    for at in squares():
        house += [(x, z, hw, hd, angle, 1 if kind in (bld.SHOP, bld.SUPERMARKET, bld.FUEL) else 2 if kind == bld.TEMPLE else 3 if kind == bld.SCHOOL else 0)
                  for x, z, hw, hd, angle, kind in houses[at]]
        start.append(len(house))
    lake, shore, stream, contour, path = Rows(), Rows(), Rows(), Rows(), Rows()
    edges = shapely.boundary(water)
    hills = contour_lines(height)
    walks = [shapely.LineString(rd.smooth_line(r.pts)) for r in roads if not r.drivable]
    trees = {name: shapely.STRtree(g) for name, g in (("hills", [g for _, g in hills]), ("walks", walks), ("streams", [g for g, _ in streams]))}
    for cx, cz in squares():
        box = shapely.box(cx * 256, cz * 256, cx * 256 + 256, cz * 256 + 256)
        piece = water.intersection(box)
        for p in polygons(piece):
            for t in shapely.constrained_delaunay_triangles(p).geoms:
                lake.add(t.exterior.coords[:3])
        for g in lines_of(shapely.line_merge(edges.intersection(box)) if edges.intersects(box) else shapely.LineString()):
            shore.add(g.coords)
        for name, source, rows in (("hills", [g for _, g in hills], contour), ("walks", walks, path), ("streams", [g for g, _ in streams], stream)):
            for n in sorted(trees[name].query(box, predicate="intersects")):
                for g in lines_of(shapely.line_merge(source[n].intersection(box)) if source[n].intersection(box).geom_type == "MultiLineString" else source[n].intersection(box)):
                    rows.add(g.coords)
        for rows in (lake, shore, stream, contour, path):
            rows.end_square()
    arrays = dict(house=np.array(house, np.float32), house_s=np.array(start, np.int32))
    for name, rows in (("lake", lake), ("shore", shore), ("stream", stream), ("contour", contour), ("path", path)):
        arrays |= rows.arrays(name)
    write_arrays(OUT / "map.bin", arrays)
    print(f"{len(house)} house parts, {len(lake.pieces) - 1} water triangles, {len(contour.pieces) - 1} contour lines, map.bin {(OUT / 'map.bin').stat().st_size / 1e6:.1f} MB")


# ---- Places ------------------------------------------------------------------------------------------------------------------------------

# Word for the kind of place: the filter it belongs to, and which kinds in the map data mean it. The words are in Texts/kinds.csv.
KINDS = {
    "restaurant": ("food", "restaurant seafood food_and_drink"), "eatery": ("food", "casual_eatery food_service fast_food fast_food_restaurant smoothie_juice_bar"),
    "cafe": ("food", "cafe coffee_shop"), "bakery": ("food", "bakery pastry"), "bar": ("food", "bar pub alcohol"),
    "supermarket": ("shop", "supermarket superstore mall department_store warehouse_club_store shopping_mall"),
    "grocery": ("shop", "food_and_beverage_store convenience convenience_store grocery butcher"),
    "hardware": ("shop", "hardware_home_and_garden_store hardware doityourself bathroom_furnishing"),
    "clothes": ("shop", "fashion_and_apparel_store clothes baby_goods"), "electronics": ("shop", "electronics_store electronics mobile_phone telecommunication computer hifi lighting"),
    "books": ("shop", "books_music_and_video_store books stationery office_supply_store"), "furniture": ("shop", "furniture interior_decoration"),
    "parts": ("shop", "vehicle_parts_store car_parts tyres"), "vehicles": ("shop", "auto_dealer vehicle_dealer"),
    "shop": ("shop", "shopping cosmetics personal_care_and_beauty_store specialty_store flowers_and_gifts_store gift general toys_and_games_store second_hand_store "
                     "discount_store sporting_goods_store arts_crafts_and_hobby_store musical_instrument_and_pro_audio_store video_games wholesale wholesaler animal_and_pet_store pet"),
    "pharmacy": ("health", "pharmacy_and_drug_store pharmacy"),
    "hospital": ("health", "hospital emergency_or_urgent_care_facility"),
    "clinic": ("health", "clinic doctors primary_care_or_general_clinic outpatient_care_facility health_care medical_service diagnostics_imaging_or_lab_service dental_clinic vision_or_eye_care_clinic "
                         "optician complementary_and_alternative_medicine physical_medicine_and_rehabilitation wellness_service"),
    "vet": ("health", "veterinary animal_or_pet_service"),
    "bank": ("bank", "bank bank_or_credit_union"), "atm": ("bank", "atm"), "finance": ("bank", "financial_service financial insurance"),
    "temple": ("faith", "buddhist temple"), "church": ("faith", "church"), "mosque": ("faith", "mosque"), "kovil": ("faith", "hindu temple"),
    "faith": ("faith", "religious_organization"),
    "school": ("school", "school high_school elementary_school middle_school education educational_institution place_of_learning"),
    "preschool": ("school", "preschool kindergarten"), "university": ("school", "college_university university college campus_building research_institute"),
    "classes": ("school", "specialty_school music_school tutoring_service educational_service"), "library": ("school", "library"),
    "fuel": ("fuel", "fuel gas gas_station fueling_station"),
    "bus": ("bus", "bus_stop"), "station": ("bus", "bus_station public_transit_facility_or_service"),
    "garage": ("", "automotive_service vehicle_service car_repair car_wash vehicle_inspection"), "salon": ("", "personal_or_beauty_service hairdresser beauty"),
    "printing": ("", "printing_service"), "travel": ("", "travel_service travel_agency travel_and_transportation taxi_or_ride_share_service"),
    "gym": ("", "gym sport_or_fitness_facility"), "builder": ("", "building_or_construction_service architect home_service"),
    "hotel": ("", "hotel bed_and_breakfast private_lodging lodging resort guest_house"), "hall": ("", "event_venue event_or_party_service community_centre music_venue performing_arts_venue"),
    "cinema": ("", "movie_theater theatre"), "factory": ("", "manufacturer industrial_facility_or_service supplier_or_distributor"),
    "government": ("", "government_office government community_and_government townhall"), "police": ("", "police"), "post": ("", "post_office"),
    "park": ("", "park playground nature_reserve beach amusement_park"), "sport": ("", "sport_court stadium_arena sport_league sport_or_recreation_club sports_and_recreation"),
    "water": ("", "lake river aquarium public_fountain"), "monument": ("", "monument historic_site museum arts_and_entertainment"),
    "service": ("", "professional_service media_service technical_service design_service graphic_design laundry_service rental_service real_estate_service "
                    "corporate_or_business_office company social_or_community_service social_facility senior_living_facility family_service youth_organization storage_facility "
                    "b2b_service b2b_office_and_professional_service b2b_transportation_and_storage_service b2b_industrial_and_machine_service "
                    "b2b_energy_and_utility_service b2b_science_and_technology_service agricultural_service shipping_or_delivery_service it"),
}
KIND_OF = {k: word for word, (_, kinds) in KINDS.items() for k in (["buddhist temple"] if word == "temple" else ["hindu temple"] if word == "kovil" else kinds.split())}


def plain(name):
    """Letters from the mathematical alphabets, which some shops use to look bold, as normal letters. Words cut off by the pipeline stay cut off."""
    import unicodedata
    return "".join(unicodedata.normalize("NFKC", c) if 0x1D400 <= ord(c) <= 0x1D7FF else c for c in name).strip()


def make_places():
    world = json.loads((WORLD / "world.json").read_text())
    osm = json.loads((RAW / "osm_poi.json").read_text())["elements"]
    source = {(p["name"], round(p["x"], 1), round(p["z"], 1)): p for p in bld.load_places()}

    def spot(e):
        c = e.get("center") or e
        return [float(v) for v in to_local(c["lon"], c["lat"])]

    named = [e for e in osm if e["tags"].get("name:si") or e["tags"].get("name:ta")]
    near = cKDTree([spot(e) for e in named])
    out, unknown = [], Counter()
    for p in world["places"]:
        known = source.get((p["name"], p["x"], p["z"]))
        word = KIND_OF.get(p["kind"], "")
        if not word and p["kind"]:
            unknown[p["kind"]] += 1
        row = dict(name=plain(p["name"]), kind=word, group=KINDS[word][0] if word else "", x=p["x"], z=p["z"],
                   source="osm" if known and known["src"] == "osm" else "overture", sure=round(known["conf"], 2) if known else 0)
        far, n = near.query((p["x"], p["z"]))
        t = named[n]["tags"]
        if far < 25 and p["name"][:8].lower() in (t.get("name", "") + "|" + t.get("name:en", "")).lower():
            row |= {k: t["name:" + k] for k in ("si", "ta") if t.get("name:" + k)}
        out.append(row)
    print(f"{len(out)} places, {sum('si' in p for p in out)} with a Sinhala name of their own, kinds without a word: {dict(unknown)}")

    for e in osm:                                         # stops are no places in world.json
        t = e["tags"]
        if t.get("highway") != "bus_stop" and t.get("amenity") != "bus_station":
            continue
        x, z = spot(e)
        if abs(x) < -tr.X0 and abs(z) < -tr.Z0:
            word = "station" if t.get("amenity") else "bus"
            row = dict(name=t.get("name:en") or t.get("name") or "", kind=word, group="bus", x=round(x, 1), z=round(z, 1), source="osm", sure=1)
            out.append(row | {k: t["name:" + k] for k in ("si", "ta") if t.get("name:" + k)})

    # The names of towns in Sinhala and Tamil come from the list for the boards; no person has checked them yet.
    towns = []
    for p in world["landmarks"]:
        base = p["name"].split(",")[0]
        word = next((t for t in TOWNS if base.startswith(t) or base.endswith(t)), "")
        exact = base == word
        extra = {"Piliyandala Clock Tower": ("පිළියන්දල ඔරලෝසු කණුව", "பிலியந்தலை மணிக்கூட்டுக் கோபுரம்"), "Kesbewa Junction": ("කැස්බෑව හන්දිය", "கெஸ்பேவ சந்தி"),
                 "Kesbewa Lake": ("කැස්බෑව වැව", "கெஸ்பேவ குளம்"), "Mattegoda Lake": ("මත්තේගොඩ වැව", "மத்தேகொட குளம்")}.get(base)
        si, ta = extra or (TOWNS[word] if exact else ("", ""))
        towns.append(dict(name=p["name"], si=si, ta=ta))
    streets = {}
    for e in json.loads((RAW / "osm_roads.json").read_text())["elements"]:
        t = e.get("tags", {})
        name = t.get("name:en") or t.get("name")
        if name and (t.get("name:si") or t.get("name:ta")):
            streets[name] = dict(si=t.get("name:si", ""), ta=t.get("name:ta", ""))
    (OUT / "places.json").write_text(json.dumps(dict(places=out, towns=towns, streets=streets), ensure_ascii=False, separators=(",", ":")))
    print(f"{len(out)} rows with bus stops, groups {dict(Counter(p['group'] for p in out))}")


# ---- Fonts and words ---------------------------------------------------------------------------------------------------------------------

FONTS = {"Title": ("sticknobills/StickNoBills[wght].ttf", 700), "Heavy": ("sticknobills/StickNoBills[wght].ttf", 800), "Text": ("yaldevi/Yaldevi[wght].ttf", 500),
         "Strong": ("yaldevi/Yaldevi[wght].ttf", 650), "Tamil": ("notosanstamil/NotoSansTamil[wdth,wght].ttf", 500),
         "TamilStrong": ("notosanstamil/NotoSansTamil[wdth,wght].ttf", 700)}


def mend_sinhala(font):
    """Both Sinhala fonts join the long o (\u0ddd) to the sign of the short one, so that a word loses its hook. The right sign is in the font."""
    for lookup in font["GSUB"].table.LookupList.Lookup:
        for table in lookup.SubTable:
            table = getattr(table, "ExtSubTable", table)
            for ligature in getattr(table, "ligatures", {}).get("sinMatraAa", []):
                if ligature.Component == ["sinVirama"]:
                    ligature.LigGlyph = "sinMatraAa.virama"


def make_fonts():
    from fontTools.ttLib import TTFont
    from fontTools.varLib.instancer import instantiateVariableFont
    folder = MADE / "fonts"
    folder.mkdir(exist_ok=True)
    for name, (path, weight) in FONTS.items():
        file = folder / path.split("/")[1]
        for source, to in ((path, file), (path.split("/")[0] + "/OFL.txt", folder / (path.split("/")[0] + "_OFL.txt"))):
            if not to.exists():
                url = "https://raw.githubusercontent.com/google/fonts/main/ofl/" + urllib.parse.quote(source)
                to.write_bytes(urllib.request.urlopen(url, timeout=60).read())
        font = TTFont(file)
        if "sinMatraAa.virama" in font.getGlyphOrder():
            mend_sinhala(font)
        axes = {a.axisTag for a in font["fvar"].axes}
        instantiateVariableFont(font, {"wght": weight} | ({"wdth": 100} if "wdth" in axes else {}), inplace=True)
        font.save(OUT / f"{name}.ttf")
    print(f"{len(FONTS)} fonts, {sum((OUT / f'{n}.ttf').stat().st_size for n in FONTS) / 1e6:.1f} MB")


CALL = re.compile(r'(?:LOCTEXT|TXT)\(\s*"((?:[^"\\]|\\.)*)"\s*,\s*"((?:[^"\\]|\\.)*)"\s*\)')


def make_texts():
    """Checks that each English text of the code has its line, then copies the table. A missing line is a mistake; an unchecked one is only counted."""
    code = {}
    for f in sorted(SOURCE.rglob("*.cpp")) + sorted(SOURCE.rglob("*.h")):
        for key, english in CALL.findall(f.read_text()):
            english = english.replace('\\"', '"').replace("\\n", "\n").replace("\\u00B0", "\u00b0")
            if code.setdefault(key, english) != english:
                raise SystemExit(f"{f.name}: the key {key} has two English texts")
    rows = {}
    for f in sorted((SOURCE / "Texts").glob("*.csv")):
        for row in csv.DictReader(f.open(encoding="utf-8", newline="")):
            if row["key"] in rows:
                raise SystemExit(f"{row['key']} is twice in the tables")
            rows[row["key"]] = row
    for key in ["kind_" + word for word in KINDS] + ["vehicle_" + name for name in VEHICLES]:
        code.setdefault(key, rows.get(key, {}).get("english", "?"))
    wrong = [f"{k}: no line in Texts" for k in code if k not in rows] + [f"{k}: the English text in Texts is another one" for k in code if k in rows and rows[k]["english"] != code[k]]
    old = [k for k in rows if k not in code]
    for line in wrong + [f"{k}: not used any more" for k in old]:
        print(line)
    with (OUT / "texts.csv").open("w", encoding="utf-8", newline="") as f:
        w = csv.writer(f)
        w.writerow(["key", "english", "sinhala", "tamil"])
        w.writerows([[k, r["english"], r["sinhala"], r["tamil"]] for k, r in rows.items() if k in code])
    unchecked = sum(r["checked"].strip() == "" for r in rows.values())
    print(f"{len(code)} texts, {unchecked} not checked by a person yet")
    if wrong:
        raise SystemExit(1)


# ---- Credits -----------------------------------------------------------------------------------------------------------------------------

CREDITS = """# Orbit
Made by the Orbit project. The code is open source under the MIT licence.

# The place
Roads and places: \u00a9 OpenStreetMap contributors, Open Database License. openstreetmap.org/copyright
Buildings, places, water and land use: Overture Maps Foundation, with data from OpenStreetMap contributors, Google Open Buildings, Microsoft, Meta and Foursquare. Open Database License and CDLA Permissive 2.0. docs.overturemaps.org/attribution
Heights: Copernicus DEM GLO-30, \u00a9 DLR e.V. 2010\u20132014 and \u00a9 Airbus Defence and Space GmbH 2014\u20132018, provided under COPERNICUS by the European Union and ESA; all rights reserved.
Trees: Meta and World Resources Institute, Global Canopy Height Maps, CC BY 4.0.
The names of shops and brands belong to their owners, who have no connection with this game. What the map does not know is invented and has no real name on it.

# Engine
Orbit uses Unreal\u00ae Engine. Unreal\u00ae is a trademark or registered trademark of Epic Games, Inc. in the United States of America and elsewhere. Unreal\u00ae Engine, Copyright 1998 \u2013 2026, Epic Games, Inc. All rights reserved.

# People and movements
People: Microsoft Rocketbox, MIT licence. Skin, hair and clothes were changed.
Some movements come from mocap.cs.cmu.edu. The database was created with funding from NSF EIA-0196217. BVH files by Bruce Hahne.
Others: ACCAD Open Motion Project, The Ohio State University, CC BY 3.0, and Mesh2Motion, CC0.

# Surfaces and plants
Poly Haven, CC0. polyhaven.com

# Letters
Stick No Bills and Yaldevi by Mooniak, Noto Sans Sinhala and Noto Sans Tamil by Google. SIL Open Font License 1.1, openfontlicense.org

# Licences
CC BY 3.0: creativecommons.org/licenses/by/3.0
CC BY 4.0: creativecommons.org/licenses/by/4.0
CC0: creativecommons.org/publicdomain/zero/1.0
Open Database License: opendatacommons.org/licenses/odbl/1-0
"""


def make_credits():
    """The fixed part above, and every vehicle and recording with its maker, from the lists that the pipelines keep."""
    out = [CREDITS.strip(), "", "# Vehicles"]
    vehicles = json.loads((WORK / "unreal" / "vehicles" / "vehicles.json").read_text())["vehicles"]
    out += [re.sub(r"\s+", " ", v["credit"].replace("https://", "")) for v in vehicles.values()]
    sounds = WORK / "unreal" / "sound" / "credits.json"
    if sounds.exists():
        rows = json.loads(sounds.read_text())
        rows = rows if isinstance(rows, list) else list(rows.values())
        out += ["", "# Recordings", *dict.fromkeys(f"{r['title']} by {r['author']}, {r['licence']}, {r['address'].replace('https://', '')}" for r in rows if r["licence"] != "CC0 1.0")]
        out += ["Other recordings are in the public domain (CC0)."]
    text = "\n".join(out) + "\n"
    if "SA " in text or "-SA" in text:
        raise SystemExit("A share-alike licence is not allowed in the Unreal game")
    (OUT / "credits.txt").write_text(text, encoding="utf-8")
    print(f"credits: {len(vehicles)} vehicles, {len(text.splitlines())} lines")


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    MADE.mkdir(parents=True, exist_ok=True)
    steps = dict(sheet=make_sheet, map=make_map, places=make_places, fonts=make_fonts, texts=make_texts, credits=make_credits)
    for name in sys.argv[1:] or steps:
        steps[name]()
