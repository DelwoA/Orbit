"""The register: for each kind of thing in the world, where it comes from, how old that is, under which licence, how sure it is, and how many there are.

Usage, from pipeline/:
    uv run python unreal/register.py             (counts what is in the map files now)
    uv run python unreal/register.py --points    (also measures 22 points against Sentinel-2 again, about two minutes)

Writes data/work/unreal/register/register.json. What the classes mean and what the measurements say: docs/accuracy.md.
"""
import argparse
import collections
import datetime
import json
import math
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from config import OVERTURE_RELEASE, RAW, WORK, to_local
from storefronts import WORLD, read_chunk

OUT = WORK / "unreal" / "register"
CLASSES = {"A": "surveyed or official", "B": "open map data", "C": "worked out from B", "D": "invented"}
ODBL, OSM = "ODbL-1.0", "© OpenStreetMap contributors"
DEM = "produced using Copernicus WorldDEM-30 © DLR e.V. 2010-2014 and © Airbus Defence and Space GmbH 2014-2018 provided under COPERNICUS by the European Union and ESA; all rights reserved"
OURS = dict(source="made for Orbit", licence="Orbit's own", credit=None)

# GeoNames entries (edited by the Survey Department in 2018) and Wikidata items with the same name as a place of the map. Settlements are areas, so tens of metres mean nothing here.
SAME_NAME = [("Piliyandala Clock Tower", "Wikidata", 79.9228, 6.80111), ("Bokundara", "GeoNames", 79.9202, 6.8155), ("Suwarapola", "GeoNames", 79.9128, 6.7965), ("Batakettara", "GeoNames", 79.9211, 6.7825),
             ("Madapatha", "GeoNames", 79.929, 6.768), ("Makandana", "GeoNames", 79.941, 6.7782), ("Halpita", "GeoNames", 79.9501, 6.7811), ("Honnanthara", "GeoNames", 79.9504, 6.796),
             ("Siddamulla", "GeoNames", 79.9586, 6.8232), ("Mattegoda", "GeoNames", 79.9642, 6.8116), ("Mavittara", "GeoNames", 79.9449, 6.7999), ("Polgasowita", "GeoNames", 79.9657, 6.7865),
             ("Miriswatta", "GeoNames", 79.9325, 6.7955), ("Kesbewa Lake", "GeoNames", 79.9376, 6.7937)]


def counts():
    n = collections.Counter()
    for f in (WORLD / "chunks").glob("*.bin"):
        for k, v in read_chunk(f).items():
            n[k] += len(v)
    return n


def features(n, world, fronts, signs):
    """One entry for each kind of thing. `exact` says which part of it the class is about."""
    real = [f for f in fronts.values() if "source" in f]
    by_licence = collections.Counter(f["source"]["licence"] for f in real)
    overture = f"Overture Maps {OVERTURE_RELEASE}"
    osm_day = json.loads((RAW / "osm_roads.json").read_text())["osm3s"]["timestamp_osm_base"][:10]
    street = collections.Counter(b["why"] for b in signs["streets"])
    named = [r for r in world["roads"] if r]
    row = lambda kind, cls, exact, count, **more: dict(kind=kind, count=count, exact=exact, **{"class": cls}, **more)
    return [
        row("ground height", "C", "heights of the bare ground, from a radar model of the surface with trees and roofs taken off", None, source="Copernicus DEM GLO-30", date="2011 to 2015", licence="Copernicus WorldDEM-30 licence", credit=DEM),
        row("tree cover height", "C", "a model's reading of satellite pictures", None, source="Meta and WRI canopy height", date="released 2024, source pictures © 2016 Maxar", licence="CC BY 4.0", credit="High Resolution Canopy Height Maps by WRI and Meta, source imagery © 2016 Maxar"),
        row("building outlines", "B", "place, turn and size of the outline", n["bld"], source=f"{overture}: Google Open Buildings, OpenStreetMap, Microsoft", date=OVERTURE_RELEASE[:10], licence=ODBL, credit=f"{OSM}, Overture Maps Foundation, Google, Microsoft"),
        row("building heights, roofs and fronts", "D", "floors follow rules for size and road", n["bld"], date=None, **OURS),
        row("road centre lines", "B", "line, kind and one-way", None, source=f"{overture} (OpenStreetMap)", date=OVERTURE_RELEASE[:10], licence=ODBL, credit=OSM),
        row("road widths and surfaces", "C", "from the kind of road, measured only where the map says a width", None, date=None, **OURS),
        row("road names in English", "B", "as in the map", len(named), source="OpenStreetMap, Overpass API", date=osm_day, licence=ODBL, credit=OSM),
        row("road names in Sinhala and Tamil", "C", "26 from the map, the others written from the English name", sum(b.startswith("road/") and signs["boards"][b]["h"] > 0.4 for b in signs["boards"]), date=None, **OURS),
        row("water", "B", "shore lines; levels are worked out", None, source=f"{overture} (OpenStreetMap)", date=OVERTURE_RELEASE[:10], licence=ODBL, credit=OSM),
        row("searchable places", "B", "name, kind and point", len(world["places"]), source=f"{overture} (Meta, Microsoft, Foursquare) and OpenStreetMap", date=OVERTURE_RELEASE[:10], licence="CDLA-Permissive-2.0, Apache-2.0, ODbL-1.0", credit=f"Overture Maps Foundation, {OSM}"),
        row("shop names, real", "B", "the name; the unit in the building is class C", len(real), source="as each entry of storefronts.json says", date="see entry", licence=", ".join(f"{k} ({v})" for k, v in by_licence.most_common()), credit=f"Overture Maps Foundation, {OSM}"),
        row("shop names, invented", "D", "no real business of the data has the name", sum("source" not in f and "vacant" not in f for f in fronts.values()), date=None, **OURS),
        row("empty shops", "D", None, sum("vacant" in f for f in fronts.values()), date=None, **OURS),
        row("look of boards, opening hours, light, stock", "D", "also for real shops", len(fronts), date=None, **OURS),
        row("telephone numbers", "D", "073 and 079 were never given out; no Colombo number starts with 0", sum("phone" in f["board"] for f in fronts.values()), date=None, **OURS),
        row("number plates", "D", "layout of real plates, in series starting with X, Y or Z", sum(k.startswith("plate/") for k in signs["boards"]) // 2, date=None, **OURS),
        row("bus routes on boards", "A", "number and both ends; the look is class D", sum(k.startswith("bus/") for k in signs["boards"]), source="published route lists (National Transport Statistics, Western Province 2020)", date="2020", licence="facts", credit=None),
        *(row(f"{why} boards beside the road", "C", "place worked out from junctions; no survey says a board stands there", c, date=None, **OURS) for why, c in sorted(street.items())),
        row("trees and shrubs", "C", "where tree cover is, how high; kind and exact spot are class D", n["trees"], date=None, **OURS),
        row("walls", "D", None, n["walls"], date=None, **OURS), row("gates", "D", None, n["gates"], date=None, **OURS), row("power poles", "D", "placed by rule along the roads", n["poles"], date=None, **OURS),
        row("bus stops", "B", "point", n["stops"], source="OpenStreetMap, Overpass API", date=osm_day, licence=ODBL, credit=OSM), row("traffic lights", "B", "point", n["lights"], source="OpenStreetMap, Overpass API", date=osm_day, licence=ODBL, credit=OSM),
        row("people, traffic and vehicles", "D", None, None, date=None, **OURS)]


def problems(rows):
    """What a reader of the register must never meet: a class we do not have, or something taken from elsewhere without its date, licence or credit."""
    out = []
    for r in rows:
        if r["class"] not in CLASSES:
            out.append(f"{r['kind']}: class {r['class']}")
        if r["source"] != OURS["source"] and not (r["date"] and r["licence"]):
            out.append(f"{r['kind']}: no date or licence")
        if r["licence"] and re.search(r"BY-SA|BY-NC|Google Maps", r["licence"]):
            out.append(f"{r['kind']}: {r['licence']} is not allowed in Orbit")
        if r["source"] == OURS["source"] and r["class"] in "AB":
            out.append(f"{r['kind']}: our own work is never class {r['class']}")
    return out


def same_name(world):
    where = {m["name"].split(",")[0]: m for m in world["landmarks"]}
    rows = []
    for name, source, lon, lat in SAME_NAME:
        x, z = (float(v) for v in to_local(lon, lat))
        rows.append(dict(name=name, source=source, off=round(math.hypot(where[name]["x"] - x, where[name]["z"] - z))))
    return rows


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--points", action="store_true")
    a = p.parse_args()
    world = json.loads((WORLD / "world.json").read_text())
    signs = WORK / "unreal" / "signs"
    rows = features(counts(), world, json.loads((signs / "storefronts.json").read_text())["storefronts"], json.loads((signs / "signs.json").read_text()))
    if bad := problems(rows):
        raise SystemExit("The register is wrong:\n" + "\n".join(bad))
    OUT.mkdir(parents=True, exist_ok=True)
    path = OUT / "register.json"
    points = json.loads(path.read_text()).get("points") if path.exists() else None
    if a.points or not points:
        import register_points
        points = dict(day=datetime.date.today().isoformat(), ruler="Contains modified Copernicus Sentinel data 2026", pictures=register_points.PICTURES,
                      rows=register_points.measure([(m["name"], m["x"], m["z"]) for m in world["landmarks"]]))
    path.write_text(json.dumps(dict(format=1, made=datetime.date.today().isoformat(), classes=CLASSES, features=rows, points=points, same_name=same_name(world)), ensure_ascii=False, indent=1))
    for r in rows:
        print(f"{r['class']}  {r['count'] if r['count'] is not None else '':>8}  {r['kind']}: {r['source']}, {r['date']}, {r['licence']}")
    print(same_name(world))


if __name__ == "__main__":
    main()
