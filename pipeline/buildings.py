"""Turn building footprints into a few aligned boxes each, and decide what every building is."""
import json
import re

import numpy as np
import pyarrow.parquet as pq
import shapely
from scipy.spatial import cKDTree

from config import RAW, to_local
from terrain import local_geoms

HOUSE, SHOP, OFFICE, WAREHOUSE, SHED, TEMPLE, SUPERMARKET, SCHOOL, FUEL = range(9)
CLAY_HIP, CLAY_GABLE, ASBESTOS, METAL, FLAT, FLAT_UNFINISHED = range(6)

# Overture categories that have no shopfront you would see from the road.
NO_FRONT = {"home_service", "event_or_party_service", "media_service", "building_or_construction_service", "river",
            "social_or_community_service", "campus_building", "technical_service", "corporate_or_business_office",
            "travel_and_transportation", "bus_station", "public_transportation", "park", "historic_site", "lake",
            "buddhist_place_of_worship", "christian_place_of_worship", "religious_organization", "place_of_worship",
            "muslim_place_of_worship", "hindu_place_of_worship", "sport_league", "topographic_location", None}
SCHOOLS = {"place_of_learning", "high_school", "elementary_school", "college_university", "education"}


def u01(*ints):
    """Deterministic pseudo random number in [0, 1) from integers."""
    h = 1469598103
    for i in ints:
        h = ((h ^ (int(i) & 0xFFFFFFFF)) * 16777619) & 0xFFFFFFFF
        h ^= h >> 13
    return ((h * 2654435761) & 0xFFFFFFFF) / 2**32


def split_rects(poly, angle):
    """Cover a footprint with up to four boxes aligned to `angle`. Returns [(cx, cz, half_w, half_d)] in local axes."""
    c, s = np.cos(-angle), np.sin(-angle)
    xy = np.asarray(poly.exterior.coords)[:-1] @ np.array([[c, s], [-s, c]])
    lo, hi = xy.min(0), xy.max(0)
    size = hi - lo
    if poly.area / max(size.prod(), 1e-6) > 0.8 or min(size) < 4:
        return [(*(lo + hi) / 2, *size / 2)]
    turned = shapely.Polygon(xy)

    def cuts(v, a, b):
        v = np.sort(np.r_[a, v, b])
        out = [v[0]]
        for q in v[1:]:
            if q - out[-1] > 1.4:
                out.append(q)
        out[-1] = b
        return np.array(out[:12] if len(out) <= 12 else np.linspace(a, b, 12))

    gx, gz = cuts(xy[:, 0], lo[0], hi[0]), cuts(xy[:, 1], lo[1], hi[1])
    if len(gx) < 2 or len(gz) < 2:
        return [(*(lo + hi) / 2, *size / 2)]
    mx, mz = np.meshgrid((gx[1:] + gx[:-1]) / 2, (gz[1:] + gz[:-1]) / 2)
    free = shapely.contains_xy(turned, mx.ravel(), mz.ravel()).reshape(mx.shape)
    rects, done = [], 0.0
    while free.any() and len(rects) < 4 and done < 0.92 * poly.area:
        best = (0, None)
        for j0 in range(free.shape[0]):
            for i0 in range(free.shape[1]):
                if not free[j0, i0]:
                    continue
                i_max = free.shape[1]
                for j1 in range(j0, free.shape[0]):
                    i1 = i0
                    while i1 < i_max and free[j1, i1]:
                        i1 += 1
                    if i1 == i0:
                        break
                    i_max = i1
                    a = (gx[i1] - gx[i0]) * (gz[j1 + 1] - gz[j0])
                    if a > best[0]:
                        best = (a, (i0, i1, j0, j1 + 1))
        if best[0] < 6:
            break
        i0, i1, j0, j1 = best[1]
        free[j0:j1, i0:i1] = False
        done += best[0]
        rects.append(((gx[i0] + gx[i1]) / 2, (gz[j0] + gz[j1]) / 2, (gx[i1] - gx[i0]) / 2, (gz[j1] - gz[j0]) / 2))
    return rects or [(*(lo + hi) / 2, *size / 2)]


def tidy(name):
    name = re.sub(r"\s+", " ", name).strip(" -|,.")
    name = re.sub(r"\s*[-,|(]\s*(Piliyandala|Kesbewa|Sri Lanka|Colombo)\)?\.?$", "", name, flags=re.I)
    return name[:44]


def load_places():
    """Shops and services from Overture (Dec 2026) and OpenStreetMap, without duplicates."""
    out = []
    for e in json.load(open(RAW / "osm_poi.json"))["elements"]:
        t = e["tags"]
        name = t.get("name:en") or t.get("name") or t.get("brand")
        kind = t.get("shop") or t.get("amenity") or t.get("tourism") or t.get("office") or t.get("healthcare")
        if not name or not kind or t.get("amenity") in ("parking", "bus_station", "place_of_worship"):
            continue
        c = e.get("center") or e
        out.append(dict(name=tidy(name), kind=kind, x=0, z=0, lon=c["lon"], lat=c["lat"], conf=1.0, src="osm"))
    t = pq.read_table(RAW / "place.parquet", columns=["names", "basic_category", "confidence", "geometry"])
    pts = shapely.from_wkb(t.column("geometry").to_numpy(zero_copy_only=False))
    for r, p in zip(t.drop(["geometry"]).to_pylist(), pts):
        if r["names"] and r["names"]["primary"] and (r["confidence"] or 0) >= 0.35:
            out.append(dict(name=tidy(r["names"]["primary"]), kind=r["basic_category"], x=0, z=0, lon=p.x, lat=p.y,
                            conf=r["confidence"], src="overture"))
    x, z = to_local([p["lon"] for p in out], [p["lat"] for p in out])
    for p, a, b in zip(out, x, z):
        p["x"], p["z"] = float(a), float(b)
    tree, drop = cKDTree(np.column_stack([x, z])), set()

    def key(n):
        return re.sub(r"[^a-z0-9]", "", n.lower().replace("keels", "keells").replace("cargils", "cargills"))[:9]

    for i, j in sorted(tree.query_pairs(120)):
        if key(out[i]["name"]) == key(out[j]["name"]):
            drop.add(j)
    return [p for i, p in enumerate(out) if i not in drop and len(p["name"]) > 1]


def load(roads, water_polys):
    """Return a list of building dicts in world coordinates."""
    rows, geoms = local_geoms(RAW / "building.parquet", ["id", "num_floors", "class", "subtype", "names"])
    keep = [(r, max(g.geoms, key=lambda q: q.area) if g.geom_type == "MultiPolygon" else g)
            for r, g in zip(rows, geoms) if g.geom_type in ("Polygon", "MultiPolygon")]
    keep = [(r, g) for r, g in keep if 14 < g.area < 12000]
    water = shapely.union_all([p for p in water_polys]) if water_polys else shapely.Point()
    shapely.prepare(water)

    ground = [r for r in roads if not r.elevated]
    corridors = shapely.buffer([r.line for r in ground], [r.width / 2 + 0.7 for r in ground], cap_style="flat")
    corridor_tree = shapely.STRtree(corridors)
    lines = [r for r in ground if r.drivable]
    line_tree = shapely.STRtree([r.line for r in lines])

    env = shapely.oriented_envelope(np.array([g for _, g in keep]))
    out = []
    for k, ((row, g), e) in enumerate(zip(keep, env)):
        if e.geom_type != "Polygon" or water.contains(g.centroid):
            continue
        q = np.asarray(e.exterior.coords)[:3]
        d = q[1] - q[0]
        angle = np.arctan2(d[1], d[0])
        rects = split_rects(g, angle)
        c, s = np.cos(angle), np.sin(angle)
        world = []
        for cx, cz, hw, hd in rects:
            r = fit_beside_roads((c * cx - s * cz, s * cx + c * cz, hw, hd), angle, corridors, corridor_tree)
            if r and r[2] > 1.3 and r[3] > 1.3:
                world.append(r)
        if not world:
            continue
        seed = int(row["id"].replace("-", "")[:8], 16) if re.match(r"^[0-9a-f-]+$", row["id"]) else k * 7919
        cx, cz = world[0][0], world[0][1]
        near = line_tree.query_nearest(shapely.Point(cx, cz), max_distance=90, all_matches=False)
        road = lines[near[0]] if len(near) else None
        side, gap = facing_side(world[0], angle, road)
        out.append(dict(x=cx, z=cz, angle=float(angle), rects=world, seed=seed, floors=row["num_floors"] or 0,
                        cls=row["class"], area=sum(4 * r[2] * r[3] for r in world), side=side, gap=gap,
                        rank=road.rank if road else 0, signs=[], names=[]))
    return out


def corners(rect, angle, grow=0.0):
    cx, cz, hw, hd = rect
    c, s = np.cos(angle), np.sin(angle)
    hw, hd = hw + grow, hd + grow
    return [(cx + c * a * hw - s * b * hd, cz + s * a * hw + c * b * hd) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]


def fit_beside_roads(rect, angle, corridors, tree):
    """Trim the sides of a box that stick into a road. Returns None when little would be left."""
    start = rect[2] * rect[3]
    for _ in range(14):
        box = shapely.Polygon(corners(rect, angle))
        hits = [i for i in tree.query(box, predicate="intersects")]
        if not hits:
            return rect
        overlap = shapely.union_all([corridors[i] for i in hits]).intersection(box)
        if overlap.area < 0.15:
            return rect
        p = overlap.centroid
        dx, dz = p.x - rect[0], p.y - rect[1]
        c, s = np.cos(angle), np.sin(angle)
        u, v = (dx * c + dz * s) / rect[2], (-dx * s + dz * c) / rect[3]
        cx, cz, hw, hd = rect
        if abs(u) > abs(v):                     # move the wall on the road side inwards by half a metre
            hw -= 0.3
            cx, cz = cx - np.sign(u) * c * 0.3, cz - np.sign(u) * s * 0.3
        else:
            hd -= 0.3
            cx, cz = cx + np.sign(v) * s * 0.3, cz - np.sign(v) * c * 0.3
        rect = (cx, cz, hw, hd)
        if hw < 1.4 or hd < 1.4 or hw * hd < 0.4 * start:
            return None
    return None


# Outward normals of box sides 0..3 in local axes: -z, +x, +z, -x.
SIDES = [(0, -1), (1, 0), (0, 1), (-1, 0)]


def facing_side(rect, angle, road):
    """Which side of the box looks at the road, and how far away the kerb is."""
    if road is None:
        return 0, 99.0
    p = shapely.Point(rect[0], rect[1])
    q = road.line.interpolate(road.line.project(p))
    dx, dz = q.x - p.x, q.y - p.y
    c, s = np.cos(angle), np.sin(angle)
    u, v = dx * c + dz * s, -dx * s + dz * c
    score = [(-v) / rect[3], u / rect[2], v / rect[3], (-u) / rect[2]]
    side = int(np.argmax(score))
    gap = (abs(v) - rect[3] if side in (0, 2) else abs(u) - rect[2]) - road.width / 2
    return side, float(max(gap, 0))


def classify(buildings, places, sign_id, generic_sign):
    """Attach real shops to buildings, then settle type, floors, roof and unit signs."""
    xy = np.array([[b["x"], b["z"]] for b in buildings])
    tree = cKDTree(xy)
    shops = [p for p in places if p["kind"] not in NO_FRONT]
    density = cKDTree(np.array([[p["x"], p["z"]] for p in shops]))
    for p in sorted(shops, key=lambda p: -p["conf"]):
        best, score = None, 1e9
        for i in tree.query_ball_point([p["x"], p["z"]], 45):
            b = buildings[i]
            r = b["rects"][0]
            half = max(r[2], r[3])
            d = max(np.hypot(b["x"] - p["x"], b["z"] - p["z"]) - half, 0)
            d += min(b["gap"], 30) * 0.8 + 9 * max(len(b["names"]) - capacity(b) + 1, 0) - 3 * b["rank"]
            if d < score:
                best, score = b, d
        if best is not None and len(best["names"]) < capacity(best):
            best["names"].append(p)
    for b in buildings:
        known = {plain(name) for *_, name in b.get("boards", []) if name}      # read from a photo, so the same shop is not named twice
        b["names"] = [p for p in b["names"] if not any(k and (k in plain(p["name"]) or plain(p["name"]) in k) for k in known)]
        near = len(density.query_ball_point([b["x"], b["z"]], 130))
        decide(b, near, sign_id, generic_sign)


def plain(name):
    return re.sub(r"[\W_]", "", name.lower())


def other_fronts(buildings, roads):
    """Shops have fronts on every side that looks onto a road. Sets b["fronts"]: one bit for each such side besides the main one."""
    ways = [r for r in roads if r.drivable and not r.elevated]
    lines = shapely.STRtree([r.line for r in ways])
    owner = [i for i, b in enumerate(buildings) for _ in b["rects"]]
    boxes = shapely.STRtree([shapely.Polygon(corners(r, b["angle"])) for b in buildings for r in b["rects"]])
    for i, b in enumerate(buildings):
        b["fronts"] = 0
        if b["kind"] not in (SHOP, OFFICE, SUPERMARKET):
            continue
        x, z, hw, hd = b["rects"][0]
        c, s = np.cos(b["angle"]), np.sin(b["angle"])
        for side, (u, v) in enumerate(SIDES):
            half, reach = (hw, hd) if side % 2 == 0 else (hd, hw)
            if side == b["side"] or half < 1.5:
                continue
            out = np.array([c * u - s * v, s * u + c * v])
            foot = np.array([x, z]) + out * (reach + 0.3)
            look = shapely.LineString([foot, foot + out * 20])
            met = [k for k in lines.query(look, predicate="intersects")
                   if shapely.Point(foot).distance(ways[k].line.intersection(look)) < 13 + ways[k].width / 2]
            if met and not any(owner[k] != i for k in boxes.query(shapely.LineString([foot, foot + out * 5]), predicate="intersects")):
                b["fronts"] |= 1 << side


def frontage(b):
    r = b["rects"][0]
    return 2 * (r[2] if b["side"] in (0, 2) else r[3])


def capacity(b):
    return int(np.clip(round(frontage(b) / 4.6), 1, 7))


SEEN_ROOFS = {"flat": (FLAT, FLAT_UNFINISHED), "clay_tiles": (CLAY_HIP, CLAY_GABLE), "asbestos": (ASBESTOS, ASBESTOS), "metal": (METAL, METAL),
              "unfinished": (FLAT_UNFINISHED, FLAT_UNFINISHED)}


def decide(b, near, sign_id, generic_sign):
    seed, area, kinds = b["seed"], b["area"], {p["kind"] for p in b["names"]}
    roll = u01(seed, 1)
    on_road = b["gap"] < (15 if near >= 10 else 11) and b["rank"] >= 3
    if b["cls"] in ("temple", "church", "mosque"):
        b["kind"] = TEMPLE
    elif "fuel" in kinds or "gas_station" in kinds:
        b["kind"] = FUEL
    elif kinds & {"supermarket", "grocery_store"} and area > 130:
        b["kind"] = SUPERMARKET
    elif kinds & SCHOOLS and area > 180:
        b["kind"] = SCHOOL
    elif b["names"]:
        b["kind"] = SHOP
    elif area < 34:
        b["kind"] = SHED if not on_road or roll < 0.4 else SHOP
    elif b["cls"] in ("industrial", "warehouse") or area > 900:
        b["kind"] = WAREHOUSE if roll < 0.75 else OFFICE
    elif on_road and roll < min(0.25 + near * 0.035 + (0.2 if b["rank"] >= 5 else 0), 0.93):
        b["kind"] = SHOP
    elif area > 330 and near > 8 and roll < 0.6:
        b["kind"] = OFFICE
    else:
        b["kind"] = HOUSE
    seen, boards = b.get("seen"), b.get("boards", [])
    if seen:                                   # someone drove past with a camera, which settles it
        if seen["kind"] != HOUSE or not (b["names"] or boards):
            b["kind"] = seen["kind"] if b["kind"] not in (FUEL, SUPERMARKET) else b["kind"]
        b["floors"] = max(seen["floors"], b["floors"] if not b["floors"] or b["kind"] in (SCHOOL, OFFICE) else 0)
    if boards and b["kind"] in (HOUSE, SHED):
        b["kind"] = SHOP
    known = b.get("known", {})                 # corrections.py
    b["kind"], b["floors"] = known.get("kind", b["kind"]), known.get("floors", b["floors"])
    kind, r2, r3 = b["kind"], u01(seed, 2), u01(seed, 3)
    if not b["floors"]:
        if kind == SHOP:
            b["floors"] = 1 + (r2 < 0.45 + near * 0.012) + (r2 < 0.12 + near * 0.008) + (r2 < near * 0.003)
        elif kind == OFFICE:
            b["floors"] = 2 + int(r2 * 3)
        elif kind == SCHOOL:
            b["floors"] = 2 + (r2 < 0.4)
        elif kind == HOUSE:
            b["floors"] = 1 + (r2 < 0.42 and area > 62) + (r2 < 0.03 and area > 90)
        else:
            b["floors"] = 1
    b["floors"] = int(min(b["floors"], 9))
    if kind == HOUSE:
        b["roof"] = (CLAY_HIP if r3 < 0.34 else CLAY_GABLE if r3 < 0.5 else ASBESTOS if r3 < 0.76 else FLAT if r3 < 0.9
                     else FLAT_UNFINISHED) if area > 45 else (ASBESTOS if r3 < 0.6 else METAL)
    elif kind in (SHOP, OFFICE):
        b["roof"] = (FLAT if r3 < 0.45 else FLAT_UNFINISHED if r3 < 0.75 else ASBESTOS if r3 < 0.92 else CLAY_GABLE) \
            if b["floors"] > 1 else (ASBESTOS if r3 < 0.4 else METAL if r3 < 0.6 else FLAT if r3 < 0.85 else CLAY_GABLE)
    elif kind == SCHOOL:
        b["roof"] = CLAY_GABLE if r3 < 0.5 else ASBESTOS
    elif kind == TEMPLE:
        b["roof"] = CLAY_HIP
    elif kind == SUPERMARKET:
        b["roof"] = FLAT
    else:
        b["roof"] = METAL if r3 < 0.6 else ASBESTOS
    if seen and seen["roof"] in SEEN_ROOFS and kind != TEMPLE:
        b["roof"] = FLAT_UNFINISHED if seen["unfinished"] else SEEN_ROOFS[seen["roof"]][int(r3 * 2)]
    b["roof"] = known.get("roof", b["roof"])
    if kind in (SHOP, SUPERMARKET, FUEL, SCHOOL, OFFICE):
        units = 1 if kind in (SUPERMARKET, FUEL, SCHOOL) else capacity(b)
        out = SIDES[b["side"]]
        c, s = np.cos(b["angle"]), np.sin(b["angle"])
        right = np.array([c * out[1] + s * out[0], s * out[1] - c * out[0]])       # from left to right for someone in front of it
        boards = sorted(boards, key=lambda q: right @ (q[0], q[1]))
        names = sorted(b["names"], key=lambda p: -p["conf"])[:max(units - len(boards), 0)]
        b["signs"] = [q[2] for q in boards] + [sign_id(p) for p in names]
        while kind == SHOP and len(b["signs"]) < units:
            b["signs"].append(generic_sign(u01(seed, 9, len(b["signs"]))))
