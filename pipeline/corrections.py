"""What somebody who knows the place says about one house or one road. It wins over the map and over the rules.

One JSON file for each in pipeline/corrections/, with only the fields that are known (docs/another-town.md, "Correct one house or road"):
    {"building": [79.92301, 6.80142], "kind": "shop", "floors": 3, "roof": "flat", "wall": "#e8d9b0", "note": "seen by the owner on 2026-12-20"}
    {"road": 123456789, "width": 6.5, "surface": "gravel", "name": "Temple Road", "oneway": true, "note": "..."}
`building` is a place inside the house, longitude first; `road` is the number of the way in OpenStreetMap.
"""
import json
import re
from pathlib import Path

import numpy as np

import buildings as bld
import roads as rd
from config import to_local

FOLDER = Path(__file__).resolve().parent / "corrections"
KINDS = dict(house=bld.HOUSE, shop=bld.SHOP, office=bld.OFFICE, warehouse=bld.WAREHOUSE, shed=bld.SHED, temple=bld.TEMPLE, supermarket=bld.SUPERMARKET, school=bld.SCHOOL, fuel=bld.FUEL)
ROOFS = dict(clay_hip=bld.CLAY_HIP, clay_gable=bld.CLAY_GABLE, asbestos=bld.ASBESTOS, metal=bld.METAL, flat=bld.FLAT, unfinished=bld.FLAT_UNFINISHED)
SURFACES = dict(asphalt=rd.ASPHALT, concrete=rd.CONCRETE, gravel=rd.GRAVEL)
FIELDS = {
    "building": {"kind": KINDS.__contains__, "roof": ROOFS.__contains__, "floors": lambda v: type(v) is int and 1 <= v <= 8, "wall": lambda v: re.fullmatch("#[0-9a-fA-F]{6}", v)},
    "road": {"surface": SURFACES.__contains__, "width": lambda v: 1 <= v <= 40, "name": lambda v: isinstance(v, str), "oneway": lambda v: isinstance(v, bool)},
}


def read(folder=FOLDER):
    """All corrections as (file name, "building" or "road", what it is about, the fields). A mistake stops the run, or nobody would notice it."""
    out = []
    for f in sorted(folder.glob("*.json")):
        fields = json.loads(f.read_text())
        fields.pop("note", None)
        about = [k for k in FIELDS if k in fields]
        if len(about) != 1:
            raise ValueError(f'{f.name}: it needs either "building" or "road"')
        which = fields.pop(about[0])
        for key, value in fields.items():
            known = FIELDS[about[0]]
            if key not in known:
                raise ValueError(f"{f.name}: {key} is not one of {', '.join(known)}")
            if not known[key](value):
                raise ValueError(f"{f.name}: {key} cannot be {value}")
        out.append((f.name, about[0], which, fields))
    return out


def houses(found, corrections):
    """Writes what is known into the houses, before the rules choose the rest."""
    for name, _, (lon, lat), fields in (c for c in corrections if c[1] == "building"):
        x, z = (float(v) for v in to_local(lon, lat))
        hit = [b for b in found if np.hypot(b["x"] - x, b["z"] - z) < 120 and any(inside(r, b["angle"], x, z) for r in b["rects"])]
        if len(hit) != 1:
            raise ValueError(f"{name}: {len(hit)} houses at {lon}, {lat}")
        hit[0]["known"] = {**fields, **({"kind": KINDS[fields["kind"]]} if "kind" in fields else {}), **({"roof": ROOFS[fields["roof"]]} if "roof" in fields else {})}


def inside(rect, angle, x, z):
    c, s, x, z = np.cos(angle), np.sin(angle), x - rect[0], z - rect[1]
    return abs(c * x + s * z) <= rect[2] and abs(c * z - s * x) <= rect[3]


def ways(roads, corrections):
    for name, _, number, fields in (c for c in corrections if c[1] == "road"):
        hit = [r for r in roads if r.id == number]
        if not hit:
            raise ValueError(f"{name}: there is no road {number}")
        for r in hit:
            for key, value in fields.items():
                setattr(r, key, SURFACES[value] if key == "surface" else value)
