"""Build every file of the world from the raw map data: game/world for the Godot game, or unreal/Content/World with --unreal.

The licence of Unreal Engine does not allow share-alike content in a game made with it. So the Unreal world uses nothing that was
read from the KartaView street photos (CC BY-SA 4.0): no boards, colours, floors or uses from street/readings.json."""
import io
import json
import math
import shutil
import sys
import time
from concurrent.futures import ThreadPoolExecutor

import numpy as np
import shapely
from PIL import Image, ImageDraw
from rasterio.features import rasterize
from rasterio.transform import Affine
from scipy import ndimage as ndi
from scipy.spatial import cKDTree

import boards
import buildings as bld
import cache
import config
import corrections
import inside
import landmarks
import roads as rd
import signs
import street
import terrain as tr
import vegetation as veg
from binfile import write_arrays
from config import GAME, ROOT, to_local
from signs import SignBook

FINE = 0.5                                                  # metres per pixel of the ground control map
FX, FZ = int((tr.NX - 1) * tr.CELL / FINE), int((tr.NZ - 1) * tr.CELL / FINE)
SDF_SCALE = 127 / 4.0                                       # signed distances are stored for +-4 m
UNREAL = "--unreal" in sys.argv
OUT = ROOT / "unreal" / "Content" / "World" if UNREAL else GAME / "world"
if UNREAL:
    cache.FOLDER = config.WORK / "cache_unreal"             # the stages differ, because the houses do

LANDMARKS = [
    ("Piliyandala Clock Tower", 79.92297, 6.80138, "town"), ("Kesbewa Junction", 79.9411, 6.7950, "town"),
    ("Mavittara", 79.9420, 6.8044, "town"), ("Polgasowita", 79.9755, 6.7845, "town"),
    ("Kesbewa Lake", 79.9391, 6.7946, "water"), ("Bolgoda Lake Bridge", 79.9052, 6.7980, "water"),
    ("Weras Ganga, Borupana", 79.8990, 6.8176, "water"), ("KDU Hospital, Werahera", 79.9057, 6.8225, "place"),
    ("Kahathuduwa Interchange", 79.9830, 6.7840, "road"), ("Bokundara", 79.9200, 6.8189, "place"),
    ("Suwarapola", 79.9119, 6.7978, "place"), ("Batakettara", 79.9228, 6.7830, "place"),
    ("Madapatha", 79.9307, 6.7716, "place"), ("Makandana", 79.9438, 6.7776, "place"),
    ("Halpita", 79.9510, 6.7825, "place"), ("Honnanthara", 79.9526, 6.7959, "place"),
    ("Siddamulla", 79.9578, 6.8155, "place"), ("Mattegoda", 79.9747, 6.8121, "place"),
    ("Mattegoda Lake", 79.9696, 6.8158, "water"), ("Olupattawa Lake", 79.9649, 6.8045, "water"),
    ("Miriswatta", 79.9318, 6.7975, "place"), ("Jamburaliya, Wethara", 79.9761, 6.7862, "place"),
]

# What people type when they search the map.
WORSHIP = {"buddhist_place_of_worship": "buddhist temple", "hindu_place_of_worship": "hindu temple",
           "christian_place_of_worship": "church", "muslim_place_of_worship": "mosque"}


def log(msg, t0=[time.time()]):
    print(f"[{time.time() - t0[0]:6.1f}s] {msg}", flush=True)


def paint_roads(roads):
    """Signed distance to the nearest road edge (int8, positive on the road) and surface type, 0.5 m grid."""
    sdf = np.full((FZ, FX), -127, np.int8)
    kind = np.zeros((FZ, FX), np.uint8)
    for r in sorted(roads, key=lambda r: r.rank):
        if r.elevated:
            continue
        pts = rd.smooth_line(r.pts)
        half = r.width / 2
        lo = np.floor((pts.min(0) - half - 5 - (tr.X0, tr.Z0)) / FINE).astype(int)
        hi = np.ceil((pts.max(0) + half + 5 - (tr.X0, tr.Z0)) / FINE).astype(int)
        lo, hi = np.maximum(lo, 0), np.minimum(hi, (FX, FZ))
        if (hi - lo <= 0).any():
            continue
        d = np.full((hi[1] - lo[1], hi[0] - lo[0]), 1e9, np.float32)
        for a, b in zip(pts, pts[1:]):
            s0 = np.floor((np.minimum(a, b) - half - 5 - (tr.X0, tr.Z0)) / FINE).astype(int)
            s1 = np.ceil((np.maximum(a, b) + half + 5 - (tr.X0, tr.Z0)) / FINE).astype(int)
            s0, s1 = np.maximum(s0, lo), np.minimum(s1, hi)
            if (s1 - s0 <= 0).any():
                continue
            x = tr.X0 + (np.arange(s0[0], s1[0]) + 0.5) * FINE - a[0]
            z = tr.Z0 + (np.arange(s0[1], s1[1]) + 0.5)[:, None] * FINE - a[1]
            e = b - a
            u = np.clip((x * e[0] + z * e[1]) / max(e @ e, 1e-6), 0, 1)
            seg = np.hypot(x - u * e[0], z - u * e[1])
            win = d[s0[1] - lo[1]:s1[1] - lo[1], s0[0] - lo[0]:s1[0] - lo[0]]
            np.minimum(win, seg, out=win)
        new = np.clip(half - d, -4, 4)
        win = np.s_[lo[1]:hi[1], lo[0]:hi[0]]
        old = sdf[win].astype(np.float32) / SDF_SCALE
        blend = np.maximum(1.3 - np.abs(new - old), 0) / 1.3 * ((new > -2.5) & (old > -2.5))
        out = np.maximum(new, old) + blend * blend * 1.3 / 4            # rounds the inside corners of junctions
        kind[win] = np.where(new >= old, r.surface, kind[win])
        sdf[win] = np.clip(np.round(out * SDF_SCALE), -127, 127).astype(np.int8)
    return sdf, kind


def paint_yards(buildings, roads, places):
    """Paved ground: shop forecourts, aprons round houses and town pavements (0.5 m grid)."""
    shapes, centre = [], []
    spots = cKDTree(np.array([[p["x"], p["z"]] for p in places]))
    for b in buildings:
        r = b["rects"][0]
        if b["kind"] in (bld.SHOP, bld.SUPERMARKET, bld.OFFICE) and b["gap"] < 20 and len(spots.query_ball_point((b["x"], b["z"]), 130)) >= 9:
            centre += [shapely.Polygon(bld.corners(q, b["angle"])) for q in b["rects"]]
        if b["kind"] in (bld.SHOP, bld.SUPERMARKET, bld.FUEL, bld.OFFICE) and b["gap"] < 26:
            c = np.array(bld.corners(r, b["angle"], 0.6))
            e = {0: (0, 1), 1: (1, 2), 2: (2, 3), 3: (3, 0)}[b["side"]]
            out = c[list(e)].mean(0) - np.array([r[0], r[1]])
            out = out / max(np.hypot(*out), 1e-6) * (b["gap"] + 0.6)
            shapes.append(shapely.Polygon([c[e[0]], c[e[1]], c[e[1]] + out, c[e[0]] + out]))
        for q in b["rects"]:
            shapes.append(shapely.Polygon(bld.corners(q, b["angle"], 0.9)))
    for r in roads:
        if r.rank >= 4 and not r.elevated and not r.cls.endswith("_link"):
            p, _, _ = rd.resample(r.pts, 20)
            busy = np.array([len(q) for q in spots.query_ball_point(p, 160)]) >= 9
            for k in range(len(p) - 1):
                if busy[k] and busy[k + 1]:
                    shapes.append(shapely.LineString(p[k:k + 2]).buffer(r.width / 2 + 2.0, cap_style="flat"))
                    centre.append(shapely.LineString(p[k:k + 2]).buffer(r.width / 2))
    # In a town nobody leaves grass between the shops and the road: close every gap narrower than 16 m.
    shapes.append(shapely.union_all(centre).buffer(8, quad_segs=4).buffer(-7, quad_segs=4))
    tf = Affine(FINE, 0, tr.X0, 0, FINE, tr.Z0)
    return rasterize([(s, 1) for s in shapes if not s.is_empty], out_shape=(FZ, FX), transform=tf, dtype="uint8")


def deck_mesh(roads, ground, road_gap):
    """Expressway viaduct: driving surface, parapets, underside and piers, as (vertices, indices, normals)."""
    top_v, top_i, body_v, body_i = [], [], [], []

    def add(vs, idx, v, i):
        idx.append(i + sum(len(q) for q in vs))
        vs.append(v)

    for r in roads:
        if not r.elevated:
            continue
        p, t, s, lift = rd.resample(r.pts, 6.0, r.deck)
        y = ndi.gaussian_filter1d(ground(p[:, 0], p[:, 1]), 3, mode="nearest") * np.minimum(lift / 4, 1) + \
            ground(p[:, 0], p[:, 1]) * (1 - np.minimum(lift / 4, 1)) + lift + 0.04
        n = np.column_stack([-t[:, 1], t[:, 0]])
        half = r.width / 2
        # Profile from the left parapet to the right one, then back along the underside.
        prof = [(-half, 0.0), (half, 0.0)]
        body = [(half - 0.02, 0.0), (half - 0.06, 0.85), (half + 0.22, 0.85), (half + 0.3, -0.35), (half - 1.8, -1.25),
                (-half + 1.8, -1.25), (-half - 0.3, -0.35), (-half - 0.22, 0.85), (-half + 0.06, 0.85), (-half + 0.02, 0.0)]
        for shape, vs, idx in ((prof, top_v, top_i), (body, body_v, body_i)):
            m, run = len(shape), 0.0
            for q, (a, b) in enumerate(zip(shape, shape[1:])):
                w = np.hypot(b[0] - a[0], b[1] - a[1])
                pa, pb = p + n * a[0], p + n * b[0]
                low = np.minimum(lift, 1.25)
                ya, yb = y + np.maximum(a[1], -low), y + np.maximum(b[1], -low)
                v = np.empty((2 * len(p), 5), np.float32)
                v[0::2] = np.column_stack([pa[:, 0], ya, pa[:, 1], np.full(len(p), run), s])
                v[1::2] = np.column_stack([pb[:, 0], yb, pb[:, 1], np.full(len(p), run + w), s])
                k = np.arange(len(p) - 1) * 2
                add(vs, idx, v, np.column_stack([k, k + 2, k + 1, k + 1, k + 2, k + 3]).ravel())
                run += w
        for k in range(3, len(p) - 3, 5):
            if lift[k] < 3 or road_gap(*p[k]) < 1.5:
                continue
            c, sn = t[k], n[k]
            base, top = float(ground(*p[k])) - 1.0, y[k] - 1.2
            box = np.array([p[k] + c * a * 0.7 + sn * b * 1.5 for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))])
            for q in range(4):
                a, b = box[q], box[(q + 1) % 4]
                w = np.hypot(*(b - a))
                v = np.array([[a[0], base, a[1], 0, 0], [b[0], base, b[1], w, 0], [b[0], top, b[1], w, top - base],
                              [a[0], top, a[1], 0, top - base]], np.float32)
                add(body_v, body_i, v, np.array([0, 1, 2, 0, 2, 3]))
    return (np.vstack(top_v), np.concatenate(top_i)), (np.vstack(body_v), np.concatenate(body_i))


def split_mesh(v, i):
    """Cut a triangle mesh into chunks by triangle centre."""
    tri = i.reshape(-1, 3)
    c = v[tri][:, :, [0, 2]].mean(1)
    key = np.floor(c / 256).astype(int)
    out = {}
    order = np.lexsort((key[:, 1], key[:, 0]))
    tri, key = tri[order], key[order]
    edge = np.r_[0, np.nonzero((np.diff(key, axis=0) != 0).any(1))[0] + 1, len(tri)]
    for a, b in zip(edge, edge[1:]):
        used, inv = np.unique(tri[a:b], return_inverse=True)
        out[tuple(key[a])] = (v[used].astype(np.float32), inv.ravel().astype(np.int32))
    return out


def by_chunk(rows, x=0, z=2):
    rows = np.asarray(rows, np.float32)
    if not len(rows):
        return {}
    key = np.floor(rows[:, [x, z]] / 256).astype(int)
    order = np.lexsort((key[:, 1], key[:, 0]))
    rows, key = rows[order], key[order]
    edge = np.r_[0, np.nonzero((np.diff(key, axis=0) != 0).any(1))[0] + 1, len(rows)]
    return {tuple(key[a]): rows[a:b] for a, b in zip(edge, edge[1:])}


def write_graph(roads, ground):
    """The road network for traffic and for the way on the map. Returns a row for every traffic light, and the names of the roads."""
    nodes, edges = rd.traffic_graph(roads, ground)
    lights, light_rows = rd.traffic_lights(edges, list(street.mapped("traffic_signals")), () if UNREAL else rd.SEEN_LIGHTS)
    starts = np.cumsum([0] + [len(e["pts"]) for e in edges])
    names = sorted({e["name"] for e in edges})
    where = {n: k for k, n in enumerate(names)}
    write_arrays(OUT / "graph.bin", dict(
        nodes=nodes.astype(np.float32), pts=np.vstack([e["pts"] for e in edges]).astype(np.float32),
        edges=np.array([[e["a"], e["b"], starts[k], len(e["pts"]), e["rank"], e["oneway"], where[e["name"]], e["elevated"]]
                        for k, e in enumerate(edges)], np.int32),
        shape=np.array([[e["width"], e["speed"]] for e in edges], np.float32), lights=lights))
    log(f"{len(nodes)} junctions, {len(edges)} road links")
    return light_rows, names


def draw_map(roads, buildings, water, paddy, chm, path, size=6144):
    """The in-game map, about 1.7 m per pixel."""
    k = size / (-2 * tr.X0)
    dims = (size, int(-2 * tr.Z0 * k))
    green = np.asarray(Image.fromarray((ndi.uniform_filter((chm > 2).astype(np.float32), 25) * 255).astype(np.uint8))
                       .resize(dims, Image.BILINEAR), np.float32)[..., None] / 255
    field = np.asarray(Image.fromarray((paddy * 255).astype(np.uint8)).resize(dims, Image.BILINEAR), np.float32)[..., None] / 255
    base = np.array([226, 224, 212], np.float32) * (1 - green * 0.75) + np.array([158, 190, 138], np.float32) * green * 0.75
    base = base * (1 - field * 0.7) + np.array([196, 214, 150], np.float32) * field * 0.7
    im = Image.fromarray(base.astype(np.uint8))
    d = ImageDraw.Draw(im)

    def px(a):
        return [tuple(q) for q in (np.asarray(a) - (tr.X0, tr.Z0)) * k]

    for g in water:
        for q in getattr(g, "geoms", [g]):
            if q.geom_type == "Polygon":
                d.polygon(px(q.exterior.coords), fill="#8fb9d4")
                for hole in q.interiors:
                    d.polygon(px(hole.coords), fill="#d6ddc6")
    for b in buildings:
        color = "#d9b48a" if b["kind"] in (bld.SHOP, bld.SUPERMARKET, bld.FUEL) else "#c9c5b8"
        for r in b["rects"]:
            d.polygon(px(bld.corners(r, b["angle"])), fill=color)
    style = {0: ("#c9bfa6", "#efe9d8", 1.4), 1: ("#b9b4a6", "#ffffff", 5.2), 2: ("#aaa493", "#ffffff", 7), 3: ("#a89a6a", "#fff3b8", 9),
             4: ("#b08a3c", "#ffd978", 11), 5: ("#b0762c", "#ffc24d", 13), 6: ("#a5512f", "#f08a5d", 15)}
    for shell in (0, 1):
        for r in sorted(roads, key=lambda r: r.rank):
            w = style[r.rank][2] * (0.75 if r.oneway and r.rank == 5 else 1) * k
            pts = px(rd.smooth_line(r.pts))
            wide = max(int(round(w + (3 if shell == 0 else 0))), 1)
            d.line(pts, fill=style[r.rank][shell], width=wide, joint="curve")
            if wide > 3:
                for q in (pts[0], pts[-1]):
                    d.ellipse([q[0] - wide / 2, q[1] - wide / 2, q[0] + wide / 2, q[1] + wide / 2], fill=style[r.rank][shell])
    im.save(path, quality=88)
    log(f"map {dims}")


def main():
    only_check = "--check" in sys.argv
    OUT.mkdir(parents=True, exist_ok=True)
    base, by_hand = [config, rd, corrections], corrections.read()
    roads = rd.load()
    corrections.ways(roads, by_hand)

    def stage(name, modules, build, files=()):
        return cache.stage(name, modules, build, [*files, *corrections.FOLDER.glob("*.json")])

    log(f"{len(roads)} roads, {sum(r.line.length for r in roads) / 1000:.0f} km")
    sdf, kind = stage("roads", base + [sys.modules[__name__]], lambda: paint_roads(roads))
    log("roads painted")

    def road_gap(x, z):
        i = np.clip(((np.asarray(x) - tr.X0) / FINE).astype(int), 0, FX - 1)
        j = np.clip(((np.asarray(z) - tr.Z0) / FINE).astype(int), 0, FZ - 1)
        return -sdf[j, i].astype(np.float32) / SDF_SCALE

    gx, gz = np.meshgrid(tr.XS, tr.ZS)
    gap = road_gap(gx, gz)
    height, level, paddy, water = stage("terrain", base + [tr], lambda: tr.build(np.clip((3.4 - gap) / 2.0, 0, 1)))
    log(f"terrain {height.min():.1f} to {height.max():.1f} m, water cells {np.isfinite(level).sum()}")

    def ground(x, z):
        return tr.sample(height, x, z)

    if "--only-graph" in sys.argv:                          # after a change to the network alone
        write_graph(roads, ground)
        return

    def wet_or_field(x, z):
        i = np.clip(((np.asarray(x) - tr.X0) / tr.CELL).round().astype(int), 0, tr.NX - 1)
        j = np.clip(((np.asarray(z) - tr.Z0) / tr.CELL).round().astype(int), 0, tr.NZ - 1)
        return np.isfinite(level[j, i]) | (paddy[j, i] > 0)

    def settle():
        found, shops, signbook = bld.load(roads, water), bld.load_places(), SignBook()
        corrections.houses(found, by_hand)
        if UNREAL:
            bld.classify(found, shops, signbook.place, signbook.generic)
            bld.other_fronts(found, roads)
            return found, shops, signbook, []
        if not (config.WORK / "goods").exists():
            log("data/work/goods is missing: boards that show goods get no picture (see docs/building.md)")
        seen = boards.fix_buildings(roads, found)
        standing, over_shops = boards.place(roads, found, signbook.real)
        log(f"from photos: {seen} buildings, {over_shops} boards over shops, {len(standing)} other boards")
        bld.classify(found, shops, signbook.place, signbook.generic)
        bld.other_fronts(found, roads)
        return found, shops, signbook, standing

    houses, places, book, standing = stage("buildings", base + [tr, bld, signs, boards, inside], settle, [boards.READINGS])
    tower = [float(v) for v in to_local(79.9229672, 6.8013784)]
    houses = [b for b in houses if math.hypot(b["x"] - tower[0], b["z"] - tower[1]) > 6]        # the clock tower is a landmark, not a house
    kinds = np.bincount([b["kind"] for b in houses], minlength=9)
    log(f"{len(houses)} buildings, kinds {kinds.tolist()}, {len(places)} places, {len(book.entries)} signs")
    named = [p for b in houses for p in b["names"]]
    log(f"{len(named)} real businesses placed on buildings")

    after_houses = base + [tr, bld, signs, boards, inside, street]
    walls, gates = stage("walls", after_houses, lambda: street.garden_walls(roads, houses, road_gap, wet_or_field))
    walls = np.column_stack([walls[:, 0], ground(walls[:, 0], walls[:, 1]), walls[:, 1], walls[:, 2],
                             ground(walls[:, 2], walls[:, 3]), walls[:, 3], walls[:, 4:]])
    gates = np.column_stack([gates[:, 0], ground(gates[:, 0], gates[:, 1]), gates[:, 1], gates[:, 2:]])
    poles, wires = stage("poles", after_houses, lambda: street.poles_and_wires(roads, houses, road_gap, ground))
    log(f"{len(walls)} wall pieces, {len(gates)} gates, {len(poles)} poles, {len(wires)} wires")
    paint = stage("paint", after_houses, lambda: street.markings(roads, ground))
    stops = [(x, float(ground(x, z)), z, rot) for x, z, rot in street.bus_stops(roads)]
    log(f"{len(paint)} painted strips, {len(stops)} bus stops")

    chm = stage("canopy", [config, tr], veg.canopy_on_grid)
    occupied = np.zeros(chm.shape, np.uint8)
    boxes = [shapely.Polygon(bld.corners(r, b["angle"], 0.2)) for b in houses for r in b["rects"]]
    rasterize([(s, 1) for s in boxes], out=occupied, transform=Affine(1, 0, tr.X0, 0, 1, tr.Z0))
    free = np.minimum(ndi.distance_transform_edt(occupied == 0).astype(np.float32), 4)
    free = np.minimum(free, -(sdf[::2, ::2].astype(np.float32)) / SDF_SCALE)
    lv = ndi.zoom(np.isfinite(level[:-1, :-1]).astype(np.uint8), 4, order=0).astype(bool)
    free[lv] = -1
    plots = np.array([[b["x"], b["z"], max(b["rects"][0][2:])] for b in houses if b["kind"] in (bld.HOUSE, bld.SHED, bld.TEMPLE, bld.SCHOOL)])
    trees = veg.place(chm, free, paddy, ground, plots, np.random.default_rng(7))
    open_ground = (occupied == 0) & (sdf[::2, ::2] < -20) & ~lv
    marks = landmarks.sites(open_ground, houses, places, tower, ground)
    trees = landmarks.clear_trees(trees, marks)
    log(f"{len(trees)} trees and shrubs {np.bincount(trees[:, 5].astype(int)).tolist()}, landmarks {np.bincount(marks[:, 0].astype(int)).tolist()}")

    if only_check:
        return
    yards = paint_yards(houses, roads, [p for p in places if p["kind"] not in bld.NO_FRONT])
    log("yards painted")
    (deck_v, deck_i), (body_v, body_i) = deck_mesh(roads, ground, road_gap)
    at = np.cumsum([0] + [len(v) for v, _ in paint])
    lines = split_mesh(np.vstack([v for v, _ in paint]), np.concatenate([i + a for (_, i), a in zip(paint, at)]))
    decks, bodies = split_mesh(deck_v, deck_i), split_mesh(body_v, body_i)
    hung = cKDTree(poles[:, [0, 2]])

    def off_the_road(x, z, facing, wide):
        """The nearest place where a board of this width stands on open ground beside the road, or None when there is none within 14 m."""
        side = np.array([math.cos(facing), math.sin(facing)]) * wide / 2
        turn = np.radians(np.arange(0, 360, 15))
        for far in np.arange(0, 14, 0.5):
            x_, z_ = x + np.cos(turn) * far, z + np.sin(turn) * far
            ends = [(x_ + side[0] * k, z_ + side[1] * k) for k in (-1, 0, 1)]
            good = np.all([(road_gap(a, b) > 0.5) & (occupied[((b - tr.Z0)).astype(int).clip(0, occupied.shape[0] - 1),
                                                              ((a - tr.X0)).astype(int).clip(0, occupied.shape[1] - 1)] == 0) for a, b in ends], axis=0)
            if good.any():
                k = int(np.argmax(good))
                return x_[k], z_[k]
        return None

    rows = []
    for x, z, *rest in standing:                            # small boards beside the road hang on the power poles
        far, k = hung.query((x, z))
        if rest[-2] == boards.POLE and far < 9:
            x, z = poles[k, 0] + math.sin(rest[1]) * 0.24, poles[k, 2] - math.cos(rest[1]) * 0.24
            rest[-2] = boards.ON_WALL
        elif rest[-2] in (boards.POSTS, boards.POLE, boards.STANDEE, boards.TOTEM):
            spot = off_the_road(x, z, rest[1], rest[2])
            if spot is None:
                continue
            x, z = spot
        rows.append((x, float(ground(x, z)), z, *rest))
    standing = rows
    if standing:                                            # no trunk through a board
        trees = trees[cKDTree([(r[0], r[2]) for r in standing]).query(trees[:, [0, 2]])[0] > 1.6]
    trees_c, walls_c, gates_c, poles_c, wires_c, stops_c, boards_c = map(by_chunk, (trees, walls, gates, poles, wires, stops, standing))
    marks_c = by_chunk(marks, 1, 3)
    light_rows, names = write_graph(roads, ground)
    lights_c = by_chunk(light_rows)
    log(f"{len(light_rows)} traffic lights")
    log("meshes split")

    def look(b):
        """The colour somebody gave a building, or that it has on the photos, plus one; and how its front looks on them. Zero where nobody knows."""
        if "wall" in b.get("known", {}):
            return int(b["known"]["wall"][1:], 16) + 1, 0
        seen = b.get("seen")
        if not seen:
            return 0, 0
        paint = int(seen["wall"][1:], 16) + 1 if isinstance(seen["wall"], str) and len(seen["wall"]) == 7 else 0
        return paint, boards.FRONTS.index(seen["front"]) + 1 if seen["front"] in boards.FRONTS else 0

    b_rows, rect_rows, sign_rows = {}, {}, {}
    for b in houses:
        key = (int(np.floor(b["x"] / 256)), int(np.floor(b["z"] / 256)))
        rows, rects, sg = b_rows.setdefault(key, []), rect_rows.setdefault(key, []), sign_rows.setdefault(key, [])
        c = np.array([q for r in b["rects"] for q in bld.corners(r, b["angle"])])
        y = ground(c[:, 0], c[:, 1])
        rows.append((b["x"], y.max(), b["z"], b["angle"], b["kind"], b["roof"], b["floors"], b["side"], min(b["gap"], 60),
                     b["seed"] % 65521, len(rects), len(b["rects"]), len(sg), len(b["signs"]), y.max() - y.min(), b["rank"], *look(b), b["fronts"]))
        rects += b["rects"]
        sg += b["signs"]

    cover = ndi.uniform_filter((chm > 1.8).astype(np.float32), 9)[2::4, 2::4]
    dirt = ndi.uniform_filter(occupied.astype(np.float32), 15)[2::4, 2::4]
    # Beside the old ones, which change places with them at the end: a game that is running never finds half a map.
    chunks, new, old = OUT / "chunks", OUT / "chunks_new", OUT / "chunks_old"
    for folder in (new, old):
        shutil.rmtree(folder, ignore_errors=True)
    new.mkdir()

    def write_chunk(at):
        cx, cz = at
        i, j = (cx - tr.CX0) * 64, (cz - tr.CZ0) * 64
        px, pz = (cx - tr.CX0) * 512, (cz - tr.CZ0) * 512
        pad = 10
        z0, z1, x0, x1 = max(pz - pad, 0), min(pz + 512 + pad, FZ), max(px - pad, 0), min(px + 512 + pad, FX)
        yard = yards[z0:z1, x0:x1].astype(bool)
        inside = ndi.distance_transform_edt(yard) if yard.any() else np.zeros(yard.shape)
        outside = ndi.distance_transform_edt(~yard) if yard.any() else np.full(yard.shape, 99)
        ys = np.clip((inside - outside) * FINE * SDF_SCALE, -127, 127)[pz - z0:pz - z0 + 512, px - x0:px - x0 + 512]
        ctrl = np.dstack([sdf[pz:pz + 512, px:px + 512].astype(np.int16) + 128, kind[pz:pz + 512, px:px + 512] * 100,
                          ys + 128]).astype(np.uint8)
        if UNREAL:                                          # Unreal has no WebP; the file is deflated anyway
            packed = ctrl
        else:
            buf = io.BytesIO()
            Image.fromarray(ctrl).save(buf, "WEBP", lossless=True, quality=60, method=3)
            packed = np.frombuffer(buf.getvalue(), np.uint8)
        soil = np.dstack([cover[j:j + 64, i:i + 64] * 255, paddy[j:j + 64, i:i + 64] * 255,
                          np.minimum(dirt[j:j + 64, i:i + 64] * 2, 1) * 255]).astype(np.uint8)
        key = (cx, cz)
        arrays = dict(height=height[j:j + 65, i:i + 65], ctrl=packed, soil=soil)
        lv = level[j:j + 65, i:i + 65]
        if (np.isfinite(lv) & (height[j:j + 65, i:i + 65] < lv + 0.5)).any():
            arrays["water"] = np.where(np.isfinite(lv), lv, -999).astype(np.float32)
        if key in b_rows:
            arrays["bld"] = np.array(b_rows[key], np.float32)
            arrays["rects"] = np.array(rect_rows[key], np.float32)
            arrays["signs"] = np.array(sign_rows[key], np.int32)
        for name, table in (("trees", trees_c), ("walls", walls_c), ("gates", gates_c), ("poles", poles_c),
                            ("wires", wires_c), ("stops", stops_c), ("marks", marks_c), ("boards", boards_c), ("lights", lights_c)):
            if key in table:
                arrays[name] = table[key]
        for name, table in (("line", lines), ("deck", decks), ("body", bodies)):
            if key in table:
                arrays[name + "_v"], arrays[name + "_i"] = table[key]
        f = new / f"{cx}_{cz}.bin"
        write_arrays(f, arrays)
        return f.stat().st_size

    every = [(cx, cz) for cz in range(tr.CZ0, tr.CZ1) for cx in range(tr.CX0, tr.CX1)]
    with ThreadPoolExecutor(5) as pool:                     # deflate and WebP release the interpreter lock
        total = sum(pool.map(write_chunk, every))
    if chunks.exists():
        chunks.rename(old)
    new.rename(chunks)
    shutil.rmtree(old, ignore_errors=True)
    log(f"chunks {total / 1e6:.0f} MB")

    small = height[::4, ::4]
    write_arrays(OUT / "far.bin", dict(height=small.astype(np.float32), canopy=ndi.uniform_filter(chm, 17)[8::16, 8::16],
                                       water=np.where(np.isfinite(level), level, -999)[::4, ::4].astype(np.float32)))

    drivable = [r for r in roads if r.drivable and not r.elevated]
    tree = shapely.STRtree([r.line for r in drivable])
    spots = []
    for name, lon, lat, group in LANDMARKS:
        x, z = (float(v) for v in to_local(lon, lat))
        r = drivable[tree.query_nearest(shapely.Point(x, z), all_matches=False)[0]]
        d = r.line.project(shapely.Point(x, z))
        a, b = r.line.interpolate(max(d - 2, 0)), r.line.interpolate(d + 2)
        q = r.line.interpolate(d)
        spots.append(dict(name=name, group=group, x=q.x, z=q.y, y=float(ground(q.x, q.y)), heading=float(np.arctan2(b.y - a.y, b.x - a.x))))
    # The downloads reach a little past the map, so leave out what nobody can go to.
    shops = sorted((dict(name=p["name"], kind=WORSHIP.get(p["kind"], p["kind"] or ""), x=round(p["x"], 1), z=round(p["z"], 1)) for p in places
                    if tr.CX0 * 256 < p["x"] < tr.CX1 * 256 and tr.CZ0 * 256 < p["z"] < tr.CZ1 * 256), key=lambda p: p["name"].lower())
    json.dump(dict(chunk=256, x0=tr.CX0, x1=tr.CX1, z0=tr.CZ0, z1=tr.CZ1, landmarks=spots, roads=names,
                   clock_tower=tower, places=shops),
              open(OUT / "world.json", "w"), ensure_ascii=False, separators=(",", ":"))
    log(f"{len(shops)} searchable places")
    draw_map(roads, houses, water, paddy, chm, OUT / "map.jpg")
    landmarks.clock_face(OUT / "clock_face.png" if UNREAL else GAME / "assets" / "clock_face.png")
    log(f"{book.save(OUT)} signs drawn")


if __name__ == "__main__":
    main()
