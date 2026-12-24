"""Things along the road: garden walls, gates, power poles, wires, lamps, painted lines and bus stops."""
import json

import numpy as np
import shapely
from scipy.spatial import cKDTree

from buildings import FUEL, HOUSE, SCHOOL, SHOP, SUPERMARKET, TEMPLE, corners, u01
from config import RAW, to_local
from roads import resample, smooth_line

WALL_NONE, WALL_PLASTER, WALL_BLOCK, WALL_GRILLE, WALL_HEDGE, WALL_SHEET, WALL_WIRE = range(7)      # the same order as in game/src/world/street.gd


def side_lines(roads, offset):
    """Both kerb lines of every ground road as (road, side, points, tangents, distance)."""
    for r in roads:
        if r.elevated or not r.drivable:
            continue
        p, t, s = resample(smooth_line(r.pts), 2.0)
        for side in (-1, 1):
            n = np.column_stack([-t[:, 1], t[:, 0]]) * side
            yield r, side, p + n * (r.width / 2 + offset), t, s


def garden_walls(roads, buildings, road_gap, wet_or_field):
    """Walls along the plot frontage of each house, with one gate each, plus the walls between plots.

    road_gap(x, z) is the distance to the nearest road edge (negative on the road).
    """
    owner = np.array([[b["x"], b["z"]] for b in buildings])
    tree = cKDTree(owner)
    boxes = [shapely.Polygon(corners(r, b["angle"], 0.35)) for b in buildings for r in b["rects"]]
    box_tree = shapely.STRtree(boxes)
    walls, gates, plots_done = [], [], set()

    def style(b):
        if b["kind"] in (SHOP, SUPERMARKET, FUEL) or (b["rank"] >= 3 and b["gap"] < 2.5):
            return WALL_NONE
        if b["kind"] in (TEMPLE, SCHOOL):
            return WALL_PLASTER
        r = u01(b["seed"], 21)                 # about as often as on the street photos
        return WALL_PLASTER if r < 0.40 else WALL_BLOCK if r < 0.57 else WALL_GRILLE if r < 0.68 else WALL_SHEET if r < 0.80 else \
            WALL_WIRE if r < 0.88 else (WALL_HEDGE if b["rank"] < 4 else WALL_PLASTER) if r < 0.95 else WALL_NONE

    for road, side, p, t, s in side_lines(roads, 0.75):
        if road.rank == 0:
            continue
        dist, who = tree.query(p)
        clear = road_gap(p[:, 0], p[:, 1]) > 0.45
        dry = ~wet_or_field(p[:, 0], p[:, 1])
        free = clear & dry & (dist < 32)
        start = 0
        for k in range(1, len(p) + 1):
            if k < len(p) and who[k] == who[start] and free[k] == free[start]:
                continue
            a, b = start, k - 1
            start = k
            if not free[a] or b - a < 2:
                continue
            house = buildings[who[a]]
            kind = style(house)
            if kind == WALL_NONE:
                continue
            seg = p[a:b + 1]
            hit = box_tree.query(shapely.LineString(seg), predicate="intersects")
            if len(hit):
                continue
            height = 1.35 + 0.75 * u01(house["seed"], 22)
            mid = int(np.argmin(np.hypot(*(seg - owner[who[a]]).T)))
            n = np.column_stack([-t[a:b + 1, 1], t[a:b + 1, 0]]) * side
            gate = None
            if (who[a], road.id) not in plots_done and len(seg) >= 5:
                plots_done.add((who[a], road.id))
                gate = int(np.clip(mid, 2, len(seg) - 3))
                gates.append((*seg[gate], np.arctan2(t[a + gate, 1], t[a + gate, 0]), 3.6, house["seed"] % 1000, height))
            for q in range(len(seg) - 1):
                if gate is not None and gate - 1 <= q <= gate:
                    ends = (seg[gate - 1], seg[gate]) if q == gate - 1 else (seg[gate], seg[gate + 1])
                    # keep the 0.2 m next to each gate post
                    far, near = (ends[0], ends[1]) if q == gate - 1 else (ends[1], ends[0])
                    d = near - far
                    walls.append((*far, *(far + d * 0.1), kind, height, house["seed"] % 1000))
                else:
                    walls.append((*seg[q], *seg[q + 1], kind, height, house["seed"] % 1000))
            if u01(house["seed"], 23) < 0.75:
                depth = min(max(house["gap"], 4) + 10, 24)
                line = shapely.LineString([seg[0] + n[0] * 0.1, seg[0] + n[0] * depth])
                if not len(box_tree.query(line, predicate="intersects")):
                    c = np.linspace(0.1, depth, 7)
                    mids = seg[0] + n[0] * c[:, None]
                    if (road_gap(mids[:, 0], mids[:, 1]) > 0.4).all() and not wet_or_field(mids[:, 0], mids[:, 1]).any():
                        walls.append((*mids[0], *mids[-1], kind, height, house["seed"] % 1000))
    return np.array(walls, np.float32), np.array(gates, np.float32)


def poles_and_wires(roads, buildings, road_gap, ground):
    """Concrete poles down one side of each road, wires between them, and drops to nearby houses."""
    poles, wires = [], []
    houses = np.array([[b["x"], b["z"]] for b in buildings])
    tree = cKDTree(houses)
    order = sorted((r for r in roads if r.drivable and not r.elevated and r.rank >= 1), key=lambda r: -r.rank)
    placed = {}                                             # 14 m grid cell -> pole positions

    def crowded(q):
        i, j = int(q[0] // 14), int(q[1] // 14)
        return any((q[0] - x) ** 2 + (q[1] - z) ** 2 < 196
                   for a in (i - 1, i, i + 1) for b in (j - 1, j, j + 1) for x, z in placed.get((a, b), ()))

    for r in order:
        if r.line.length < 24 and r.rank < 3:
            continue
        side = 1 if u01(r.id, 5) < 0.5 else -1
        spacing = 34 if r.rank >= 3 else 38
        p, t, _ = resample(smooth_line(r.pts), spacing)
        n = np.column_stack([-t[:, 1], t[:, 0]]) * side
        q = p + n * (r.width / 2 + (0.95 if r.rank < 3 else 1.3))
        ok = road_gap(q[:, 0], q[:, 1]) > 0.25
        prev = None
        for k in range(len(q)):
            if not ok[k]:
                prev = None
                continue
            if crowded(q[k]):
                continue
            lamp = 1 if r.rank >= 4 or (r.rank == 3 and k % 2 == 0) or (r.rank < 3 and u01(r.id, k) < 0.35) else 0
            height = 9.2 if r.rank >= 3 else 7.6
            y = float(ground(*q[k]))
            rot = float(np.arctan2(t[k, 1], t[k, 0]))
            idx = len(poles)
            poles.append((q[k, 0], y, q[k, 1], rot, height, lamp, side))
            placed.setdefault((int(q[k, 0] // 14), int(q[k, 1] // 14)), []).append((q[k, 0], q[k, 1]))
            if prev is not None:
                a = poles[prev]
                wires.append((a[0], a[1] + a[4] - 0.5, a[2], q[k, 0], y + height - 0.5, q[k, 1], a[3], rot, 0))
            prev = idx
            drops = 0
            for h in tree.query_ball_point(q[k], 26):
                b = buildings[h]
                if drops >= 3 or u01(b["seed"], 31) > 0.6 or b.get("wired"):
                    continue
                b["wired"], drops = True, drops + 1
                c = corners(b["rects"][0], b["angle"], 0.05)
                e = min(c, key=lambda c: (c[0] - q[k, 0]) ** 2 + (c[1] - q[k, 1]) ** 2)
                wires.append((q[k, 0], y + height - 1.0, q[k, 1], e[0], float(ground(*e)) + 2.9 * b["floors"], e[1],
                              rot, rot, 1))
    return np.array(poles, np.float32), np.array(wires, np.float32)


def strip(p, t, y, half, length_uv, v0=0.0, offset=0.0):
    """A ribbon along points p. Returns vertices (x, y, z, u, v) and triangle indices."""
    n = np.column_stack([-t[:, 1], t[:, 0]])
    left, right = p + n * (offset + half), p + n * (offset - half)
    count = len(p)
    v = np.empty((2 * count, 5), np.float32)
    v[0::2] = np.column_stack([left[:, 0], y(left[:, 0], left[:, 1]), left[:, 1], np.zeros(count), v0 + length_uv])
    v[1::2] = np.column_stack([right[:, 0], y(right[:, 0], right[:, 1]), right[:, 1], np.ones(count), v0 + length_uv])
    a = np.arange(count - 1) * 2
    idx = np.column_stack([a, a + 1, a + 2, a + 1, a + 3, a + 2]).ravel()     # clockwise from above, so it faces up
    return v, idx


def markings(roads, ground):
    """Painted lines as thin ribbons: [(vertices, indices)]."""
    out = []
    junctions = {}
    for r in roads:
        for n in r.nodes:
            junctions[n] = junctions.get(n, 0) + 1
    busy = np.array([p for r in roads for n, p in zip(r.nodes, r.pts) if junctions[n] > 1 and not r.elevated])
    tree = cKDTree(busy)
    for r in roads:
        if r.rank < 3 or r.cls.endswith("_link") and not r.elevated:
            continue
        deck = r.deck
        if deck is None:
            p, t, s = resample(smooth_line(r.pts), 1.5)
            lift = np.zeros(len(p))
        else:
            p, t, s, lift = resample(r.pts, 3.0, deck)

        def y(x, z, lift=lift):
            return ground(x, z) + lift + 0.02

        if len(p) < 4:
            continue
        near = tree.query(p)[0] if deck is None else np.full(len(p), 99.0)
        solid = near > 7.5
        if r.oneway and deck is None:
            add_dashes(out, p, t, s, y, solid, 0.0, 0.06)
        elif deck is None:
            add_dashes(out, p, t, s, y, solid, 0.0, 0.06)
        else:
            add_dashes(out, p, t, s, y, solid, 0.0, 0.07, 6)
        if r.rank >= 5:
            edge = r.width / 2 - (0.35 if deck is None else 1.4)
            for side in (-1, 1):
                add_runs(out, p, t, s, y, solid, side * edge, 0.06)
    for x, z in mapped("crossing"):
        road = min((r for r in roads if r.rank >= 3 and not r.elevated), key=lambda r: r.line.distance(shapely.Point(x, z)))
        if road.line.distance(shapely.Point(x, z)) > 6:
            continue
        d = road.line.project(shapely.Point(x, z))
        a, b = road.line.interpolate(max(d - 1, 0)), road.line.interpolate(d + 1)
        t = np.array([b.x - a.x, b.y - a.y])
        t /= max(np.hypot(*t), 1e-6)
        n = np.array([-t[1], t[0]])
        c = np.array(road.line.interpolate(d).coords[0])
        for o in np.arange(-road.width / 2 + 0.5, road.width / 2 - 0.2, 1.0):
            q = c + n * o + t * np.linspace(-1.7, 1.7, 4)[:, None]
            out.append(strip(q, np.repeat(t[None], 4, 0), lambda x, z: ground(x, z) + 0.022, 0.26, np.linspace(0, 3.4, 4)))
    return out


def mapped(what):
    """Places of one kind of thing on the road, from OpenStreetMap."""
    for e in json.load(open(RAW / "osm_poi.json"))["elements"]:
        if e["tags"].get("highway") == what and "lat" in e:
            x, z = to_local(e["lon"], e["lat"])
            yield float(x), float(z)


def add_runs(out, p, t, s, y, ok, offset, half):
    start = None
    for k in range(len(p) + 1):
        good = k < len(p) and ok[k]
        if good and start is None:
            start = k
        if start is not None and (not good or k - start == 60):
            end = k if not good else k + 1
            if end - start > 2:
                sl = slice(start, end)
                out.append(strip(p[sl], t[sl], y_at(y, sl), half, s[sl] - s[start], offset=offset))
            start = k if good else None


def add_dashes(out, p, t, s, y, ok, offset, half, on=2):
    period = on * 3
    for k in range(0, len(p) - on, period):
        sl = slice(k, k + on + 1)
        if ok[sl].all():
            out.append(strip(p[sl], t[sl], y_at(y, sl), half, s[sl] - s[k], offset=offset))


def y_at(y, sl):
    """Bind the deck lift of a slice of points to the height function."""
    lift = y.__defaults__[0][sl]
    return lambda x, z: y(x, z, lift)


def bus_stops(roads):
    major = [r for r in roads if r.rank >= 3 and not r.elevated]
    tree, out = shapely.STRtree([r.line for r in major]), []
    for e in json.load(open(RAW / "osm_poi.json"))["elements"]:
        if e["tags"].get("highway") != "bus_stop" or "lat" not in e:
            continue
        x, z = (float(v) for v in to_local(e["lon"], e["lat"]))
        i = tree.query_nearest(shapely.Point(x, z), max_distance=40, all_matches=False)
        if not len(i):
            continue
        r = major[i[0]]
        d = r.line.project(shapely.Point(x, z))
        a, b = r.line.interpolate(max(d - 1, 0)), r.line.interpolate(d + 1)
        t = np.array([b.x - a.x, b.y - a.y])
        t /= max(np.hypot(*t), 1e-6)
        n = np.array([-t[1], t[0]])
        c = np.array(r.line.interpolate(d).coords[0])
        side = 1 if (x - c[0]) * n[0] + (z - c[1]) * n[1] >= 0 else -1
        q = c + n * side * (r.width / 2 + 2.1)
        out.append((*q, float(np.arctan2(-n[1] * side, -n[0] * side))))
    return out
