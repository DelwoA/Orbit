"""The modelled parts of houses and shops for Unreal.

Run from pipeline/:  uv run python unreal/kit.py [words]     only parts whose name holds one of the words are modelled again

Writes data/work/unreal/kit/<Name>.glb for every name in Kit.h, kit.json, and Kit.cpp with the size of each model.
The models are written straight from numbers. Blender only draws the pictures (kit_preview.py).

Axes: metres, x along the wall, y up, +z towards the street. Slots marked "world" are mapped by the material in metres
by the direction of the face; the UVs of all others are in metres. Slots marked "vertex" also use the vertex colour.
"""
import json
import re
import struct
import sys
import urllib.request
import zlib
from concurrent.futures import ProcessPoolExecutor
from contextlib import contextmanager
from pathlib import Path

import numpy as np
import shapely
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "data" / "work" / "unreal" / "kit"
CORE = ROOT / "unreal" / "Source" / "OrbitCore"
OLD_TEXTURES, NEW_TEXTURES = ROOT / "game" / "assets" / "textures", ROOT / "data" / "work" / "unreal" / "textures"
FETCH = "rusty_metal_sheet brick_wall_006 grey_tiles rust_coarse_01 red_plaster_weathered wood_table_001 green_metal_rust weathered_brown_planks scuffed_cement".split()

# slot: texture, metres per repeat, mapped in the world, tinted by the instance, own colour, roughness, metalness, vertex colour
SLOTS = {
    "paint": ("plastered_wall_04", 3.2, True, True, None, 0.85, 0, False),
    "paint_inner": ("white_plaster_02", 2.5, True, True, None, 0.8, 0, False),
    "trim": ("plastered_wall_04", 2.6, True, True, None, 0.8, 0, False),
    "cement": ("grey_plaster_02", 2.0, True, True, None, 0.9, 0, False),
    "block": ("concrete_block_wall", 2.0, True, True, None, 0.92, 0, False),
    "brick": ("brick_wall_006", 2.0, True, True, None, 0.92, 0, False),
    "concrete": ("dirty_concrete", 3.0, True, True, None, 0.9, 0, False),
    "roof_deck": ("concrete_floor_worn_001", 3.0, True, True, None, 0.92, 0, False),
    "floor_cement": ("scuffed_cement", 1.6, True, True, None, 0.45, 0, False),
    "floor_tile": ("grey_tiles", 2.2, True, True, None, 0.25, 0, False),
    "panel": (None, 1, True, True, None, 0.32, 0, False),
    "timber": ("wood_table_001", 1.5, False, True, None, 0.55, 0, True),
    "planks": ("weathered_brown_planks", 1.8, True, True, None, 0.9, 0, False),
    "rafter": ("weathered_brown_planks", 1.8, False, False, (0.13, 0.085, 0.055), 0.9, 0, True),
    "fascia": ("plastered_wall_04", 2.6, False, False, (0.52, 0.49, 0.44), 0.75, 0, True),
    "white": ("plastered_wall_04", 2.6, False, False, (0.62, 0.61, 0.57), 0.8, 0, True),
    "clay": ("red_plaster_weathered", 1.3, False, True, None, 0.88, 0, True),
    "mortar": ("grey_plaster_02", 1.0, False, False, (0.30, 0.28, 0.25), 0.95, 0, True),
    "asbestos": ("worn_mossy_plasterwall", 1.8, False, True, None, 0.93, 0, True),
    "sheet": ("green_metal_rust", 1.6, False, True, None, 0.5, 0, True),
    "iron": ("rusty_metal_sheet", 1.7, False, True, None, 0.75, 0.3, True),
    "steel": ("green_metal_rust", 1.0, False, True, None, 0.5, 0, True),
    "steel_grey": ("green_metal_rust", 1.0, False, False, (0.33, 0.34, 0.34), 0.5, 0.3, True),
    "rust": ("rust_coarse_01", 1.0, False, False, (0.16, 0.065, 0.03), 0.9, 0.2, True),
    "alu": (None, 1, False, True, None, 0.4, 0, True),
    "plastic": (None, 1, False, True, None, 0.42, 0, True),
    "pvc": (None, 1, False, False, (0.42, 0.43, 0.42), 0.5, 0, True),
    "cream": (None, 1, False, False, (0.62, 0.60, 0.53), 0.45, 0, True),
    "dark": (None, 1, False, False, (0.018, 0.018, 0.02), 0.7, 0, False),
    "cable": (None, 1, False, False, (0.02, 0.02, 0.02), 0.6, 0, False),
    "canvas": (None, 1, False, True, None, 0.9, 0, True),
    "solar": (None, 1, False, False, (0.012, 0.018, 0.045), 0.12, 0, True),
    "gold": (None, 1, False, False, (0.75, 0.48, 0.12), 0.3, 1, False),
    "lamp": (None, 1, False, False, (0.85, 0.87, 0.85), 0.3, 0, False),
    "glass": (None, 1, False, False, (0.8, 0.86, 0.84), 0.03, 0, False),
    "window_glass": (None, 1, False, False, (0.04, 0.05, 0.05), 0.05, 0, False),
    "sign_blank": (None, 1, False, True, None, 0.6, 0, False),
}
SPECIAL = {"glass": "clear glass", "window_glass": "glass with a room drawn behind it; UV in metres from the lower left corner of the opening",
           "lamp": "gives light at night"}
GRAIN = {"timber", "rafter"}                      # wood: the grain runs along the piece


# ---------------------------------------------------------------- the mesh

def turn(rx=0.0, ry=0.0, rz=0.0):
    cx, sx, cy, sy, cz, sz = *np.cos((rx,)), *np.sin((rx,)), *np.cos((ry,)), *np.sin((ry,)), *np.cos((rz,)), *np.sin((rz,))
    x = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]])
    y = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
    z = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]])
    return y @ x @ z


def unit(a):
    return a / np.maximum(np.linalg.norm(a, axis=-1, keepdims=True), 1e-12)


def box_topology():
    at = lambda c, a: c * 3 + a
    corner = lambda x, y, z: x * 4 + y * 2 + z
    f = []
    for a in range(3):
        b, c = (a + 1) % 3, (a + 2) % 3
        for s in (0, 1):
            q = []
            for u, v in ((0, 0), (1, 0), (1, 1), (0, 1)):
                k = [0, 0, 0]
                k[a], k[b], k[c] = s, u, v
                q.append(at(corner(*k), a))
            f += [(q[0], q[1], q[2]), (q[0], q[2], q[3])]
        for u in (0, 1):
            for v in (0, 1):
                k = [0, 0, 0]
                k[b], k[c] = u, v
                lo = corner(*k)
                k[a] = 1
                hi = corner(*k)
                f += [(at(lo, b), at(hi, b), at(hi, c)), (at(lo, b), at(hi, c), at(lo, c))]
    return np.array(f), np.array([(i * 3, i * 3 + 1, i * 3 + 2) for i in range(8)])


BOX_FACES, BOX_CORNERS = box_topology()


class Mesh:
    def __init__(self, name):
        self.rng = np.random.default_rng(zlib.crc32(name.encode()))
        self.slots, self.place = {}, [(np.eye(3), np.zeros(3))]

    @contextmanager
    def at(self, x=0.0, y=0.0, z=0.0, rx=0.0, ry=0.0, rz=0.0):
        r, t = self.place[-1]
        self.place.append((r @ turn(rx, ry, rz), t + r @ np.array([x, y, z], float)))
        yield self
        self.place.pop()

    def add(self, slot, v, f, n=None, uv=None, c=1.0):
        """Triangles are turned to agree with the normals, so callers need not think about their order."""
        v, f = np.asarray(v, float), np.asarray(f, int).reshape(-1, 3)
        if not len(f):
            return
        if n is None:
            v = v[f].reshape(-1, 3)
            n = np.repeat(unit(np.cross(v[1::3] - v[::3], v[2::3] - v[::3])), 3, 0)
            c = np.asarray(c, float)
            c = c[f].reshape(-1, *c.shape[1:]) if c.ndim and len(c) != 3 else c
            uv = None if uv is None else np.asarray(uv)[f].reshape(-1, 2)
            f = np.arange(len(v)).reshape(-1, 3)
        n = np.asarray(n, float)
        g = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]])
        back = (g * n[f].sum(1)).sum(1) < 0
        f = np.where(back[:, None], f[:, ::-1], f)
        if uv is None:
            uv = flat_uv(v, n)
        c = np.asarray(c, float)
        if c.ndim == 0:
            c = np.full((len(v), 3), float(c))
        elif c.ndim == 1:
            c = np.repeat(c[:, None], 3, 1) if len(c) == len(v) else np.tile(c, (len(v), 1))
        r, t = self.place[-1]
        assert slot in SLOTS, slot
        self.slots.setdefault(slot, []).append((v @ r.T + t, f, unit(n @ r.T), np.asarray(uv, float), c))

    # ------------------------------------------------------------ simple shapes

    def box(self, slot, x0, y0, z0, x1, y1, z1, b=0.004, c=1.0):
        """A box with rounded edges of width b; its faces stay flat because the corner normals are those of the faces."""
        lo, hi = np.minimum((x0, y0, z0), (x1, y1, z1)), np.maximum((x0, y0, z0), (x1, y1, z1))
        b = min(b, *(hi - lo) * 0.45)
        s = np.array([(x, y, z) for x in (0, 1) for y in (0, 1) for z in (0, 1)])
        full = lo + s * (hi - lo)
        v = np.repeat(full - (s * 2 - 1) * b, 3, 0)
        n = np.zeros((24, 3))
        for a in range(3):
            v[a::3, a] = full[:, a]
            n[a::3, a] = s[:, a] * 2 - 1
        if b <= 0:
            v = np.repeat(full, 3, 0)
        uv = None
        if slot in GRAIN:
            long = int(np.argmax(hi - lo))
            across = v.copy()
            across[:, long] = 0
            uv = np.stack([across.sum(1) + self.rng.uniform(0, 9), v[:, long] + self.rng.uniform(0, 9)], 1)
            c = c * self.rng.uniform(0.82, 1.1)
        # A box with sharp edges needs only its six faces: the first four faces of each axis block.
        f = np.concatenate([BOX_FACES[i * 12:i * 12 + 4] for i in range(3)]) if b <= 0 else np.concatenate([BOX_FACES, BOX_CORNERS])
        self.add(slot, v, f, n, uv, c)

    def bar(self, slot, p, q, w, d=None, b=0.002, c=1.0, up=(0, 0, 1)):
        """A straight bar of w by d from p to q; w is measured across `up`."""
        p, q, d = np.asarray(p, float), np.asarray(q, float), d or w
        run = q - p
        y = unit(run)
        x = np.cross(y, up)
        x = unit(x) if np.linalg.norm(x) > 1e-6 else np.array([1.0, 0, 0])
        r, t = self.place[-1]
        self.place.append((r @ np.stack([x, y, np.cross(x, y)], 1), t + r @ p))
        self.box(slot, -w / 2, 0, -d / 2, w / 2, np.linalg.norm(run), d / 2, b, c)
        self.place.pop()

    def sweep(self, slot, path, ring, smooth=True, closed=False, c=1.0, caps=True):
        """A ring (points across the path) drawn along a path."""
        p, ring = np.asarray(path, float), np.asarray(ring, float)
        d = unit(np.gradient(p, axis=0)) if not closed else unit(np.roll(p, -1, 0) - np.roll(p, 1, 0))
        up = np.array([0, 0, 1.0]) if abs(d[0][2]) < 0.9 else np.array([1.0, 0, 0])
        frames = []
        for k in range(len(p)):
            x = unit(np.cross(d[k], up))
            up = unit(np.cross(x, d[k]))
            frames.append((x, up))
        k_ = len(ring)
        rn = unit(np.roll(ring, -1, 0) - np.roll(ring, 1, 0))
        rn = np.stack([rn[:, 1], -rn[:, 0]], 1)
        rn *= np.sign((rn * (ring - ring.mean(0))).sum(1, keepdims=True)) + (np.abs((rn * (ring - ring.mean(0))).sum(1, keepdims=True)) < 1e-9)
        X, U = np.array([f[0] for f in frames]), np.array([f[1] for f in frames])
        v = p[:, None] + ring[None, :, :1] * X[:, None] + ring[None, :, 1:] * U[:, None]
        n = rn[None, :, :1] * X[:, None] + rn[None, :, 1:] * U[:, None]
        rows = len(p) if closed else len(p) - 1
        i, j = np.meshgrid(np.arange(rows), np.arange(k_), indexing="ij")
        a, b_ = i * k_ + j, i * k_ + (j + 1) % k_
        i2 = (i + 1) % len(p)
        e, g = i2 * k_ + (j + 1) % k_, i2 * k_ + j
        f = np.concatenate([np.stack([a, b_, e], -1).reshape(-1, 3), np.stack([a, e, g], -1).reshape(-1, 3)])
        run = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))])
        around = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(ring, axis=0), axis=1))])
        uv = np.stack(np.broadcast_arrays(around[None, :], run[:, None]), -1).reshape(-1, 2)
        if smooth:
            self.add(slot, v.reshape(-1, 3), f, n.reshape(-1, 3), uv, c)
        else:
            self.add(slot, v.reshape(-1, 3), f, None, uv, c)
        if caps and not closed:
            for row, s in ((0, -1), (len(p) - 1, 1)):
                fan = [(0, k, k + 1) for k in range(1, k_ - 1)]
                self.add(slot, v[row], fan, np.tile(d[row] * s, (k_, 1)), None, c)

    def tube(self, slot, path, r, n=8, closed=False, c=1.0):
        a = np.arange(n) * 2 * np.pi / n
        self.sweep(slot, path, np.stack([np.cos(a), np.sin(a)], 1) * r, True, closed, c)

    def lathe(self, slot, profile, n=24, c=1.0, hard=35):
        """Turns (radius, height) points about the y axis. Corners sharper than `hard` degrees stay sharp."""
        for q, qn in smooth_runs(np.asarray(profile, float), hard):
            a = np.linspace(0, 2 * np.pi, n + 1)
            ca, sa = np.cos(a), np.sin(a)
            v = np.stack([q[:, None, 0] * ca, np.repeat(q[:, 1:], n + 1, 1), q[:, None, 0] * sa], -1)
            nn = np.stack([qn[:, None, 0] * ca, np.repeat(qn[:, 1:], n + 1, 1), qn[:, None, 0] * sa], -1)
            run = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(q, axis=0), axis=1))])
            uv = np.stack(np.broadcast_arrays(a[None, :] * max(q[:, 0].max(), 0.01), run[:, None]), -1)
            self.grid(slot, v, nn, uv, c)

    def grid(self, slot, v, n, uv=None, c=1.0):
        rows, cols = v.shape[:2]
        i, j = np.meshgrid(np.arange(rows - 1), np.arange(cols - 1), indexing="ij")
        a = i * cols + j
        f = np.concatenate([np.stack([a, a + 1, a + cols + 1], -1).reshape(-1, 3), np.stack([a, a + cols + 1, a + cols], -1).reshape(-1, 3)])
        area = np.linalg.norm(np.cross(v.reshape(-1, 3)[f[:, 1]] - v.reshape(-1, 3)[f[:, 0]], v.reshape(-1, 3)[f[:, 2]] - v.reshape(-1, 3)[f[:, 0]]), axis=1)
        c = np.asarray(c, float)
        self.add(slot, v.reshape(-1, 3), f[area > 1e-10], n.reshape(-1, 3), None if uv is None else uv.reshape(-1, 2),
                 c.reshape(-1, 3) if c.ndim == 3 else c.reshape(-1) if c.ndim == 2 else c)

    def extrude(self, slot, profile, x0, x1, c=1.0, hard=35, cuts=1):
        """A closed (z, y) outline drawn along x."""
        q = np.asarray(profile, float)
        ring = shapely.Polygon(q)
        for pts, nn in smooth_runs(np.vstack([q, q[:1]]), hard, ring):
            xs = np.linspace(x0, x1, cuts + 1)
            v = np.stack([np.broadcast_to(xs, (len(pts), len(xs))), np.repeat(pts[:, 1:], len(xs), 1), np.repeat(pts[:, :1], len(xs), 1)], -1)
            n = np.stack([np.zeros((len(pts), len(xs))), np.repeat(nn[:, 1:], len(xs), 1), np.repeat(nn[:, :1], len(xs), 1)], -1)
            self.grid(slot, v, n, None, c)
        for x, s in ((x0, -1), (x1, 1)):
            for tri in shapely.constrained_delaunay_triangles(ring).geoms:
                t = np.asarray(tri.exterior.coords)[:3]
                self.add(slot, np.stack([np.full(3, x), t[:, 1], t[:, 0]], 1), [(0, 1, 2)], np.tile([s, 0.0, 0], (3, 1)), None, c)

    def plate(self, slot, shape, z0, z1, c=1.0, back=True, hard=35):
        """A flat outline in x and y, with holes, cut out of a sheet from z0 to z1."""
        for g in getattr(shape, "geoms", [shape]):
            for tri in shapely.constrained_delaunay_triangles(g).geoms:
                t = np.asarray(tri.exterior.coords)[:3]
                for z, s in ((z1, 1), (z0, -1)) if back else ((z1, 1),):
                    self.add(slot, np.column_stack([t, np.full(3, z)]), [(0, 1, 2)], np.tile([0, 0, float(s)], (3, 1)), None, c)
            for ring in (g.exterior, *g.interiors):
                q = np.asarray(ring.coords)
                for pts, nn in smooth_runs(q, hard, g):
                    v = np.stack([np.column_stack([pts, np.full(len(pts), z)]) for z in (z0, z1)], 1)
                    self.grid(slot, v, np.repeat(np.column_stack([nn, np.zeros(len(nn))])[:, None], 2, 1), None, c)

    def pane(self, slot, x0, y0, x1, y1, z, tilt=0.004, u0=0.0, v0=0.0):
        """Glass. No two panes are quite in line, which is what makes the reflections of a real window break."""
        a, b = self.rng.normal(0, tilt, 2)
        n = unit(np.array([a, b, 1.0]))
        v = np.array([(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)])
        self.add(slot, v, [(0, 1, 2), (0, 2, 3)], np.tile(n, (4, 1)), v[:, :2] - (u0, v0))


def flat_uv(v, n):
    a = np.abs(n).argmax(1)
    return np.where((a == 0)[:, None], v[:, [2, 1]], np.where((a == 1)[:, None], v[:, [0, 2]], v[:, [0, 1]]))


def smooth_runs(q, hard, inside=None):
    """Cuts a line of points at its sharp corners. Gives for each run its points and their normals, which look away from the axis or shape."""
    d = unit(np.diff(q, axis=0))
    nn = np.stack([d[:, 1], -d[:, 0]], 1)
    if inside is not None:
        area = 0.5 * np.sum(q[:-1, 0] * q[1:, 1] - q[1:, 0] * q[:-1, 1])
        hole = bool(getattr(inside, "interiors", None)) and any(shapely.LinearRing(q).equals(r) for r in inside.interiors)
        if (area < 0) != hole:
            nn = -nn
    elif np.sum(nn[:, 0] * np.linalg.norm(np.diff(q, axis=0), axis=1)) < 0:
        nn = -nn
    breaks = [0] + [k for k in range(1, len(d)) if np.dot(d[k - 1], d[k]) < np.cos(np.radians(hard))] + [len(d)]
    for a, b in zip(breaks[:-1], breaks[1:]):
        m = np.vstack([nn[a:a + 1], unit(nn[a:b - 1] + nn[a + 1:b]), nn[b - 1:b]]) if b - a > 1 else np.repeat(nn[a:a + 1], 2, 0)
        yield q[a:b + 1], m


def clip(v, f, n, uv, c, normal, offset):
    """Keeps the side of a plane where dot(v, normal) <= offset."""
    d = v @ np.asarray(normal, float) - offset
    out = d[f] > 1e-9
    keep, cross = f[~out.any(1)], f[out.any(1) & ~out.all(1)]
    every = np.hstack([v, n, uv, c])
    more, tris = [], []
    for t in cross:
        poly = []
        for i in range(3):
            a, b = t[i], t[(i + 1) % 3]
            if d[a] <= 1e-9:
                poly.append(every[a])
            if (d[a] > 1e-9) != (d[b] > 1e-9):
                poly.append(every[a] + (every[b] - every[a]) * (d[a] / (d[a] - d[b])))
        k = len(v) + len(more)
        more += poly
        tris += [(k, k + i, k + i + 1) for i in range(1, len(poly) - 1)]
    if more:
        every = np.vstack([every, more])
        keep = np.vstack([keep, tris]) if tris else keep
    used, back = np.unique(keep, return_inverse=True)
    e = every[used]
    return e[:, :3], back.reshape(-1, 3), unit(e[:, 3:6]), e[:, 6:8], e[:, 8:]


PARTS = {}


def part(*names):
    def keep(fn):
        for k, n in enumerate(names):
            PARTS[n] = (fn, k)
        return fn
    return keep


def sized(prefix, sizes):
    return [f"{prefix}{k}" for k in range(len(sizes))]


# ---------------------------------------------------------------- walls, slabs and long profiles (these get their size from the rules)

BOXES = dict(Wall="paint", WallCement="cement", WallBlock="block", WallBrick="brick", InnerWall="paint_inner", Trim="trim", Concrete="concrete",
             RoofDeck="roof_deck", Floor="floor_cement", FloorTile="floor_tile", Panel="panel", Timber="timber", Steel="steel", Glass="glass", Dark="dark")
GABLES = dict(Gable="paint", GableCement="cement", GableBlock="block")


def unit_box(m, slot):
    m.box(slot, -0.5, 0, -0.5, 0.5, 1, 0.5, 0)


def unit_gable(m, slot):
    m.extrude(slot, [(-1, 0), (1, 0), (0, 1)], -0.5, 0.5)


for _n, _s in BOXES.items():
    PARTS[_n] = (lambda m, k, s=_s: unit_box(m, s), 0)
for _n, _s in GABLES.items():
    PARTS[_n] = (lambda m, k, s=_s: unit_gable(m, s), 0)


@part("Band")
def band(m, _):
    m.extrude("trim", [(0, -0.06), (0.045, -0.05), (0.06, -0.035), (0.06, 0.03), (0.045, 0.05), (0, 0.075)], -0.5, 0.5)


@part("Coping")
def coping(m, _):
    m.extrude("trim", [(-0.105, 0), (-0.12, 0.012), (-0.12, 0.045), (0, 0.075), (0.12, 0.045), (0.12, 0.0), (0.105, 0.0), (0.10, 0.012), (0.085, 0.0)], -0.5, 0.5)


@part("Cornice")
def cornice(m, _):
    a = np.linspace(0, np.pi / 2, 7)
    cove = [(0.06 + 0.11 * (1 - np.cos(t)), -0.19 + 0.11 * np.sin(t)) for t in a]
    m.extrude("trim", [(0, -0.25), (0.05, -0.25), (0.06, -0.24), *cove, (0.2, -0.075), (0.22, -0.06), (0.22, -0.005), (0.21, 0.0), (0, 0.02)], -0.5, 0.5)


@part("Ledge")
def ledge(m, _):
    """The concrete sunshade over windows: falls a little to the outside, with a groove below that lets the rain drip off."""
    m.extrude("trim", [(0, 0), (0.50, 0), (0.505, 0.012), (0.52, 0.012), (0.525, 0), (0.55, 0), (0.555, 0.008), (0.555, 0.055), (0.545, 0.065), (0, 0.095)], -0.5, 0.5)


@part("Hood")
def hood(m, _):
    """A deep plain box round the head of a window, as on houses since about 2005."""
    m.box("trim", -0.5, 0, 0, 0.5, 0.12, 0.42, 0)


@part("Step")
def step(m, _):
    m.extrude("floor_cement", [(0, -0.9), (0.31, -0.9), (0.31, -0.03), (0.322, -0.022), (0.322, -0.006), (0.314, 0), (0, 0)], -0.5, 0.5)


@part("Steps3", "Steps6")
def steps(m, k):
    n = (3, 6)[k]
    for i in range(n):
        m.box("floor_cement", -0.5, -2.2, i * 0.3, 0.5, -0.16 * (i + 1), (i + 1) * 0.3 + 0.012, 0)


@part("Gutter")
def gutter(m, _):
    a = np.linspace(0, np.pi, 11)
    outer = [(0.06 - 0.06 * np.cos(t), -0.075 * np.sin(t)) for t in a]
    inner = [(0.06 + 0.055 * np.cos(t), -0.070 * np.sin(t)) for t in a]
    m.extrude("pvc", outer + inner, -1, 1)
    for x in (-0.66, 0, 0.66):
        m.sweep("steel_grey", [(x, 0.03, 0.0)] + [(x, -0.080 * np.sin(t), 0.06 - 0.066 * np.cos(t)) for t in a], [(-0.01, -0.0015), (0.01, -0.0015), (0.01, 0.0015), (-0.01, 0.0015)], False)


@part("Cables")
def cables(m, _):
    """Telephone and power cables along a shop front, clipped here and there and slack in between."""
    for k in range(5):
        y0, z = -0.05 * k + m.rng.normal(0, 0.02), 0.012 + 0.006 * (k % 3)
        xs = np.linspace(-1.5, 1.5, 25)
        y = y0 - (0.015 + 0.05 * m.rng.random()) * np.abs(np.sin(xs * np.pi / 1.0 + m.rng.uniform(0, 0.4))) + 0.02 * np.sin(xs * 2.1 + k)
        m.tube("cable", np.column_stack([xs, y, np.full(25, z)]), m.rng.uniform(0.004, 0.009), 5)
    with m.at(0.9, -0.12, 0):
        m.box("cream", -0.05, -0.05, 0, 0.05, 0.05, 0.05)


# ---------------------------------------------------------------- columns

@part("ColumnSquare")
def column_square(m, _):
    h = 2.7
    m.box("trim", -0.115, 0, -0.115, 0.115, h, 0.115, 0.006)
    m.box("trim", -0.15, 0, -0.15, 0.15, 0.32, 0.15, 0.01)
    m.box("trim", -0.135, 0.32, -0.135, 0.135, 0.36, 0.135, 0.01)
    m.box("trim", -0.135, h - 0.20, -0.135, 0.135, h - 0.16, 0.135, 0.01)
    m.box("trim", -0.15, h - 0.10, -0.15, 0.15, h, 0.15, 0.01)


@part("ColumnRound")
def column_round(m, _):
    h, t = 2.7, np.linspace(-np.pi / 2, np.pi / 2, 7)
    ring = lambda y, r: [(0.13 + r * np.cos(a), y + r * np.sin(a)) for a in t]
    m.box("trim", -0.18, 0, -0.18, 0.18, 0.12, 0.18, 0.008)
    m.lathe("trim", [(0.17, 0.12), *ring(0.16, 0.04), (0.135, 0.21), (0.135, 0.9), (0.115, h - 0.3), *[(x - 0.015, y) for x, y in ring(h - 0.26, 0.022)], (0.115, h - 0.2), (0.16, h - 0.1)], 28)
    m.box("trim", -0.175, h - 0.1, -0.175, 0.175, h, 0.175, 0.008)


@part("ColumnTurned")
def column_turned(m, _):
    """The cast column with a bulb that builders' yards sell for verandahs."""
    h = 2.7
    m.box("trim", -0.15, 0, -0.15, 0.15, 0.55, 0.15, 0.012)
    y = np.linspace(0, 1, 26)
    r = 0.085 + 0.055 * np.exp(-((y - 0.18) / 0.12) ** 2) + 0.012 * np.sin(y * np.pi)
    m.lathe("trim", [(0.13, 0.55), (0.14, 0.58), (0.13, 0.61), (0.09, 0.64), *zip(r, 0.66 + y * (h - 1.0)), (0.12, h - 0.31), (0.13, h - 0.28), (0.12, h - 0.25), (0.10, h - 0.23), (0.15, h - 0.12)], 24)
    m.box("trim", -0.165, h - 0.12, -0.165, 0.165, h, 0.165, 0.01)


@part("ColumnPlain")
def column_plain(m, _):
    m.box("trim", -0.125, 0, -0.125, 0.125, 2.7, 0.125, 0.012)


def rebar(m, x, z, y0, y1):
    lean = m.rng.normal(0, 0.05, 2)
    n = 9
    t = np.linspace(0, 1, n)
    hook = m.rng.random() < 0.3
    path = np.column_stack([x + lean[0] * t ** 2, y0 + (y1 - y0) * t, z + lean[1] * t ** 2])
    if hook:
        a = np.linspace(0.3, np.pi, 6)
        path = np.vstack([path, path[-1] + np.column_stack([0.05 * (1 - np.cos(a)), 0.05 * np.sin(a), 0 * a])])
    m.tube("rust", path, 0.008, 6)


@part("PillarStub")
def pillar_stub(m, _):
    """A column of the next floor that was started: rough concrete and bars that wait."""
    h, r = 0.55, m.rng
    m.box("concrete", -0.115, 0, -0.115, 0.115, h, 0.115, 0.01)
    m.box("concrete", -0.09, h - 0.01, -0.085, 0.08, h + 0.03, 0.09, 0.015)
    for x in (-0.08, 0.08):
        for z in (-0.08, 0.08):
            rebar(m, x, z, h, h + r.uniform(0.7, 1.15))
    for y in (h + 0.18, h + 0.42):
        m.tube("rust", [(-0.09, y, -0.09), (0.09, y + 0.01, -0.09), (0.09, y, 0.09), (-0.09, y + 0.01, 0.09)], 0.004, 5, True)


@part("SteelPost")
def steel_post(m, _):
    m.box("steel", -0.04, 0, -0.04, 0.04, 2.4, 0.04, 0.004)
    m.box("steel", -0.1, 0, -0.1, 0.1, 0.012, 0.1, 0.002)
    for x in (-0.07, 0.07):
        for z in (-0.07, 0.07):
            with m.at(x, 0.012, z):
                m.lathe("rust", [(0.014, 0), (0.014, 0.012), (0.007, 0.012), (0.007, 0.03), (0, 0.03)], 6)


# ---------------------------------------------------------------- windows. Their back is at z = 0; origin in the middle of the foot of the opening.

WIN = 1.35                                        # height of an ordinary window


def frame(m, slot, x0, y0, x1, y1, w, z0, z1, b=0.004):
    m.box(slot, x0, y0, z0, x0 + w, y1, z1, b)
    m.box(slot, x1 - w, y0, z0, x1, y1, z1, b)
    m.box(slot, x0 + w, y0, z0, x1 - w, y0 + w, z1, b)
    m.box(slot, x0 + w, y1 - w, z0, x1 - w, y1, z1, b)


def sash(m, slot, x0, y0, x1, y1, z, bars=0, w=0.055, d=0.034, glass="window_glass", u0=0.0, v0=0.0):
    frame(m, slot, x0, y0, x1, y1, w, z, z + d)
    for k in range(bars):
        y = y0 + (y1 - y0) * (k + 1) / (bars + 1)
        m.box(slot, x0 + w, y - 0.012, z + 0.004, x1 - w, y + 0.012, z + d - 0.004, 0.003)
    for k in range(bars + 1):
        m.pane(glass, x0 + w * 0.9, y0 + (y1 - y0) * k / (bars + 1), x1 - w * 0.9, y0 + (y1 - y0) * (k + 1) / (bars + 1), z + d * 0.45, 0.004, u0, v0)


def timber_window(m, wide, leaves, opened=()):
    h, w2 = WIN, wide / 2
    frame(m, "timber", -w2, 0, w2, h, 0.06, 0, 0.07)
    fan = h - 0.37
    m.box("timber", -w2 + 0.06, fan, 0, w2 - 0.06, fan + 0.05, 0.066)
    step_ = (wide - 0.12) / leaves
    for k in range(leaves):
        x0 = -w2 + 0.06 + step_ * k
        if k:
            m.box("timber", x0 - 0.0225, 0.06, 0, x0 + 0.0225, h - 0.06, 0.064)
        a, b = x0 + (0.0225 if k else 0), x0 + step_ - (0.0225 if k < leaves - 1 else 0)
        sash(m, "timber", a + 0.002, fan + 0.052, b - 0.002, h - 0.062, 0.018, 0, 0.04, 0.03, u0=-w2)
        if k in opened:                           # swings outwards; the room behind stays visible in the opening
            m.pane("window_glass", a, 0.06, b, fan, 0.012, 0.0, -w2)
            left = k % 2 == 0
            with m.at(a if left else b, 0, 0.06, ry=-np.radians(m.rng.uniform(55, 80)) if left else np.radians(m.rng.uniform(55, 80))):
                s = 1 if left else -1
                x = sorted((0, s * (b - a)))
                sash(m, "timber", x[0], 0.064, x[1], fan - 0.003, 0, 1, glass="glass")
        else:
            sash(m, "timber", a + 0.002, 0.063, b - 0.002, fan - 0.003, 0.026, 1, u0=-w2)
            m.box("steel_grey", (a + b) / 2 - 0.008, 0.10, 0.06, (a + b) / 2 + 0.008, 0.2, 0.072, 0.003)
    if opened:                                    # iron bars stay in the frame when the leaves are open
        for y in np.arange(0.16, fan - 0.05, 0.115):
            m.tube("steel_grey", [(-w2 + 0.05, y, 0.03), (w2 - 0.05, y, 0.03)], 0.006, 6)


@part("WindowTimber1", "WindowTimber2", "WindowTimber3", "WindowTimber4", "WindowTimber2Open", "WindowTimber3Open")
def windows_timber(m, k):
    leaves, opened = [(1, ()), (2, ()), (3, ()), (4, ()), (2, (0, 1)), (3, (0,))][k]
    timber_window(m, leaves * 0.6, leaves, opened)


@part("WindowAlu1", "WindowAlu2", "WindowAlu3", "WindowAlu4")
def windows_alu(m, k):
    n, h = k + 1, WIN
    w2 = n * 0.3
    frame(m, "alu", -w2, 0, w2, h, 0.045, 0, 0.075, 0.002)
    m.box("alu", -w2 + 0.045, 0.045, 0, w2 - 0.045, 0.06, 0.075, 0.002)
    step_ = (2 * w2 - 0.09) / n
    for j in range(n):
        a = -w2 + 0.045 + step_ * j
        z = 0.012 if j % 2 else 0.040
        sash(m, "alu", a - (0.02 if j else 0), 0.06, a + step_ + (0.02 if j < n - 1 else 0), h - 0.045, z, 0, 0.042, 0.024, u0=-w2)
    if n > 1:
        m.box("dark", -w2 + 0.045 + step_ - 0.028, h * 0.45, 0.064, -w2 + 0.045 + step_ - 0.012, h * 0.45 + 0.11, 0.07, 0.002)


@part("WindowArch")
def window_arch(m, _):
    """1.2 wide, 1.75 high, with its own plaster band, because the wall behind it is solid."""
    r, spring = 0.6, 1.15
    a = np.linspace(0, np.pi, 25)
    arch = lambda q: shapely.Polygon([(-q, 0), (q, 0), *[(q * np.cos(t), spring + q * np.sin(t)) for t in a]])
    m.plate("white", shapely.Polygon([(-0.72, 0), (0.72, 0), *[(0.72 * np.cos(t), spring + 0.72 * np.sin(t)) for t in a]]).difference(arch(r)), 0, 0.095)
    m.box("white", -0.8, -0.07, 0, 0.8, 0, 0.14, 0.008)
    m.box("white", -0.07, spring + 0.6, 0, 0.07, spring + 0.8, 0.12, 0.01)
    m.plate("timber", arch(r).difference(shapely.box(-r + 0.05, 0.05, -0.022, spring - 0.025).union(shapely.box(0.022, 0.05, r - 0.05, spring - 0.025))
                                         .union(arch(r - 0.05).intersection(shapely.box(-1, spring + 0.025, 1, 3)))), 0, 0.055)
    for t in np.radians((36, 72, 108, 144)):
        m.bar("timber", (0.13 * np.cos(t), spring + 0.02 + 0.13 * np.sin(t), 0.03), (0.56 * np.cos(t), spring + 0.56 * np.sin(t), 0.03), 0.022, 0.03)
    b = np.linspace(0, np.pi, 11)
    m.sweep("timber", [(0.14 * np.cos(t), spring + 0.02 + 0.14 * np.sin(t), 0.03) for t in b], [(-0.012, -0.015), (0.012, -0.015), (0.012, 0.015), (-0.012, 0.015)], False)
    for s in (-1, 1):
        x = sorted((s * 0.025, s * 0.548))
        sash(m, "timber", x[0], 0.053, x[1], spring - 0.028, 0.02, 2, 0.05, 0.03, u0=-r)
    fan = arch(0.56).intersection(shapely.box(-1, spring + 0.02, 1, 3))
    for tri in shapely.constrained_delaunay_triangles(fan).geoms:
        t = np.asarray(tri.exterior.coords)[:3]
        m.add("window_glass", np.column_stack([t, np.full(3, 0.025)]), [(0, 1, 2)], np.tile([0, 0, 1.0], (3, 1)), t + (r, 0))


@part("WindowLouvre")
def window_louvre(m, _):
    """Glass blades of a bathroom window, 0.6 by 0.6."""
    frame(m, "alu", -0.3, 0, 0.3, 0.6, 0.035, 0, 0.06, 0.002)
    m.box("dark", -0.27, 0.03, 0, 0.27, 0.57, 0.004, 0)
    for y in np.arange(0.075, 0.54, 0.088):
        with m.at(0, y, 0.032, rx=-np.radians(m.rng.uniform(38, 52))):
            m.box("glass", -0.262, -0.05, -0.0025, 0.262, 0.05, 0.0025, 0.001)


@part("WindowTopHung")
def window_top(m, _):
    """0.9 by 0.5, high up in a wall; one leaf stands open at the bottom."""
    frame(m, "alu", -0.45, 0, 0.45, 0.5, 0.04, 0, 0.06, 0.002)
    m.box("alu", -0.02, 0.04, 0, 0.02, 0.46, 0.06, 0.002)
    m.pane("window_glass", -0.42, 0.03, 0.42, 0.47, 0.008, 0.0, -0.45)
    sash(m, "alu", -0.41, 0.04, -0.02, 0.46, 0.03, 0, 0.035, 0.024, u0=-0.45)
    with m.at(0.215, 0.46, 0.05, rx=-0.32):
        sash(m, "alu", -0.195, -0.42, 0.195, 0, 0, 0, 0.035, 0.024, glass="glass")


@part("WindowStrip")
def window_strip(m, _):
    """One bay of an office front, 1.2 by 1.8; bays stand side by side."""
    frame(m, "alu", -0.6, 0, 0.6, 1.8, 0.028, 0, 0.09, 0.002)
    m.box("alu", -0.572, 1.24, 0, 0.572, 1.285, 0.085, 0.002)
    m.pane("window_glass", -0.58, 0.02, 0.58, 1.25, 0.04, 0.006, -0.6)
    sash(m, "alu", -0.57, 1.285, 0.57, 1.772, 0.045, 0, 0.04, 0.03, u0=-0.6)


@part("WindowTall")
def window_tall(m, _):
    """Glass blocks of a staircase, 0.6 by 2.4."""
    for i in range(3):
        for j in range(12):
            x, y = -0.3 + 0.2 * i, 0.2 * j
            m.box("white", x, y, 0, x + 0.2, y + 0.2, 0.03, 0)
            m.box("window_glass", x + 0.008, y + 0.008, 0.02, x + 0.192, y + 0.192, 0.05, 0.018)


@part("VentBlocks", "VentWall")
def vent_blocks(m, k):
    """Cast cement ventilation blocks 0.3 by 0.3, three in a row or a whole screen of 1.5 by 2.4."""
    cols, rows, x0 = ((3, 1, -0.45), (5, 8, -0.75))[k]
    m.box("dark", x0, 0, 0, -x0, rows * 0.3, 0.004, 0)
    for i in range(cols):
        for j in range(rows):
            cx, cy = x0 + 0.15 + 0.3 * i, 0.15 + 0.3 * j
            outer = shapely.box(cx - 0.15, cy - 0.15, cx + 0.15, cy + 0.15)
            hole = shapely.box(cx - 0.125, cy - 0.125, cx + 0.125, cy + 0.125)
            petals = [shapely.Point(cx + dx * 0.1, cy + dy * 0.1).buffer(0.088, 6) for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))]
            cross = shapely.union_all([p.boundary.buffer(0.011, 3) for p in petals])
            m.plate("trim", outer.difference(hole).union(cross.intersection(outer)), 0.0, 0.07 + m.rng.uniform(-0.002, 0.002), m.rng.uniform(0.85, 1.05), back=False)


@part("Surround1", "Surround2", "Surround3", "Surround4", "SurroundSmall", "SurroundDoor", "SurroundDouble")
def surround(m, k):
    """The raised plaster band round an opening, with a sill. It hides where a frame meets a solid wall."""
    w2, h = [(0.3, WIN), (0.6, WIN), (0.9, WIN), (1.2, WIN), (0.3, 0.6), (0.5, 2.2), (0.7, 2.2)][k]
    door = k >= 5
    e, z = 0.10, 0.088
    m.box("trim", -w2 - e, 0, 0, -w2, h, z, 0.008)
    m.box("trim", w2, 0, 0, w2 + e, h, z, 0.008)
    m.box("trim", -w2 - e, h, 0, w2 + e, h + e, z, 0.008)
    if not door:
        with m.at(0, 0, 0, rx=0.05):
            m.box("trim", -w2 - e - 0.03, -0.075, -0.01, w2 + e + 0.03, 0, 0.15, 0.01)


@part("Sill")
def sill(m, _):
    """Under a window that is set into the wall."""
    m.extrude("trim", [(-0.14, 0), (-0.14, -0.05), (0.03, -0.05), (0.045, -0.045), (0.06, -0.05), (0.07, -0.045), (0.07, -0.012), (0.06, -0.004)], -0.5, 0.5)


def square_bar(m, p, q, w=0.012, slot="steel"):
    m.bar(slot, p, q, w, w, 0.001)


def grill(m, kind, wide):
    """Iron in front of a window, from z = 0.078 to 0.09."""
    h, w2, z = WIN, wide / 2, 0.084
    a, b, lo, hi = -w2 + 0.03, w2 - 0.03, 0.03, h - 0.03
    for p, q in (((a, lo), (b, lo)), ((a, hi), (b, hi)), ((a, lo), (a, hi)), ((b, lo), (b, hi))):
        m.bar("steel", (*p, z), (*q, z), 0.02, 0.006, 0.001)
    if kind == 0:                                 # plain rods
        for y in np.arange(lo + 0.115, hi - 0.03, 0.115):
            m.tube("steel", [(a, y, z), (b, y, z)], 0.006, 6)
        for k in range(1, round(wide / 0.6)):
            m.bar("steel", (a + (b - a) * k / round(wide / 0.6), lo, z), (a + (b - a) * k / round(wide / 0.6), hi, z), 0.02, 0.006, 0.001)
    elif kind == 1:                               # squares in squares
        nx, ny = round(wide / 0.3), 4
        for i in range(nx + 1):
            x = a + (b - a) * i / nx
            square_bar(m, (x, lo, z), (x, hi, z))
        for j in range(ny + 1):
            y = lo + (hi - lo) * j / ny
            square_bar(m, (a, y, z), (b, y, z))
        for i in range(nx):
            for j in range(ny):
                cx, cy = a + (b - a) * (i + 0.5) / nx, lo + (hi - lo) * (j + 0.5) / ny
                s = 0.065
                m.sweep("steel", [(cx - s, cy, z), (cx, cy - s, z), (cx + s, cy, z), (cx, cy + s, z)], [(-0.005, -0.005), (0.005, -0.005), (0.005, 0.005), (-0.005, 0.005)], False, True)
    elif kind == 2:                               # diamonds
        n = round(wide / 0.2)
        dx = (b - a) / n
        clip_to = shapely.box(a, lo, b, hi)
        for i in range(-14, n + 14):
            for s in (-1, 1):
                x = a + dx * i
                g = shapely.LineString([(x, lo), (x + s * 14 * dx, lo + 14 * dx * 1.35)]).intersection(clip_to)
                if g.length > 0.03:
                    p, q = g.coords[0], g.coords[-1]
                    square_bar(m, (*p, z + s * 0.004), (*q, z + s * 0.004), 0.009)
    elif kind == 3:                               # waves between uprights
        n = round(wide / 0.15)
        y = np.linspace(lo, hi, 41)
        for i in range(n + 1):
            x = a + (b - a) * i / n
            if i % 2 == 0:
                square_bar(m, (x, lo, z), (x, hi, z))
            else:
                for s in (-1, 1):
                    m.tube("steel", np.column_stack([x + s * 0.062 * np.sin((y - lo) / (hi - lo) * 3 * np.pi), y, np.full(41, z)]), 0.005, 6)
    else:                                         # a rising sun, a favourite of the 1970s and 80s
        cx = 0.0
        clip_to = shapely.box(a, lo, b, hi)
        for t in np.radians(np.arange(9, 180, 18)):
            g = shapely.LineString([(cx + 0.2 * np.cos(t), lo + 0.2 * np.sin(t)), (cx + 4 * np.cos(t), lo + 4 * np.sin(t))]).intersection(clip_to)
            square_bar(m, (*g.coords[0], z), (*g.coords[-1], z), 0.01)
        for r in (0.2, 0.55, 0.95):
            g = shapely.LineString([(cx + r * np.cos(t), lo + r * np.sin(t)) for t in np.linspace(0, np.pi, 33)]).intersection(clip_to)
            for line in getattr(g, "geoms", [g]):
                if line.length > 0.05:
                    m.tube("steel", np.column_stack([np.asarray(line.coords), np.full(len(line.coords), z + 0.006)]), 0.006, 6)


GRILLS = ("GrillBars", "GrillSquares", "GrillDiamonds", "GrillWaves", "GrillSun")


@part(*[f"{g}{n}" for g in GRILLS for n in (2, 3)])
def grills(m, k):
    grill(m, k // 2, (1.2, 1.8)[k % 2])


def clay_row(m, wide, p0, p1, cols=None):
    """Clay tiles on one small slope from p0 (top, z y) to p1 (foot)."""
    run = np.hypot(p1[0] - p0[0], p1[1] - p0[1])
    pitch = np.arctan2(p0[1] - p1[1], p1[0] - p0[0])
    with m.at(0, p0[1], p0[0]):
        lay_tiles(m, "calicut", pitch, 0.0, run, -wide / 2, wide / 2, cols or round(wide / 0.215))


@part("HoodTile2", "HoodTile3")
def hood_tile(m, k):
    """A small tiled roof on timber brackets over a window. Origin at the wall, at the height of its foot."""
    wide = (1.7, 2.3)[k]
    clay_row(m, wide, (0.0, 0.34), (0.62, 0.05))
    for x in np.linspace(-wide / 2 + 0.12, wide / 2 - 0.12, 2 + k):
        m.bar("rafter", (x, 0.27, 0), (x, 0.0, 0.58), 0.05, 0.07)
        m.bar("rafter", (x, -0.22, 0.0), (x, 0.07, 0.42), 0.05, 0.05)
        m.box("rafter", x - 0.025, -0.26, 0, x + 0.025, 0.3, 0.05)
    m.box("rafter", -wide / 2, -0.015, 0.53, wide / 2, 0.045, 0.57)
    m.extrude("mortar", [(0, 0.3), (0.07, 0.36), (0.02, 0.44), (0, 0.45)], -wide / 2, wide / 2)


# ---------------------------------------------------------------- doors: 2.2 high, back at z = 0

def panel_leaf(m, slot, x0, y0, x1, y1, z, d, rows):
    """A framed and panelled leaf. rows: heights of the panels from the foot, as shares."""
    w = 0.10
    m.box(slot, x0, y0, z, x0 + w, y1, z + d)
    m.box(slot, x1 - w, y0, z, x1, y1, z + d)
    y, total = y0, y1 - y0 - 0.1 * (len(rows) + 1)
    for r in (*rows, None):
        m.box(slot, x0 + w, y, z, x1 - w, y + 0.1, z + d)
        if r is None:
            break
        a, b = y + 0.1, y + 0.1 + total * r
        m.box(slot, x0 + w - 0.005, a - 0.005, z + 0.006, x1 - w + 0.005, b + 0.005, z + d - 0.016)
        m.box(slot, x0 + w + 0.035, a + 0.035, z + 0.006, x1 - w - 0.035, b - 0.035, z + d - 0.003, 0.012)
        y = b


@part("DoorPanel")
def door_panel(m, _):
    frame_door(m, "timber", 0.5)
    panel_leaf(m, "timber", -0.435, 0.01, 0.435, 2.13, 0.015, 0.042, (0.22, 0.40, 0.38))
    m.box("gold", 0.32, 0.98, 0.057, 0.37, 1.16, 0.063, 0.003)
    m.tube("gold", [(0.345, 1.06, 0.06), (0.345, 1.06, 0.10), (0.25, 1.06, 0.105)], 0.009, 8)


def frame_door(m, slot, w2, h=2.2):
    m.box(slot, -w2, 0, 0, -w2 + 0.065, h, 0.075)
    m.box(slot, w2 - 0.065, 0, 0, w2, h, 0.075)
    m.box(slot, -w2 + 0.065, h - 0.07, 0, w2 - 0.065, h, 0.075)


@part("DoorDouble")
def door_double(m, _):
    """Two carved leaves with a fanlight, 1.4 wide: the main door of a family house."""
    frame_door(m, "timber", 0.7)
    m.box("timber", -0.64, 1.80, 0, 0.64, 1.86, 0.07)
    for s in (-1, 1):
        x = sorted((s * 0.002, s * 0.633))
        panel_leaf(m, "timber", x[0], 0.01, x[1], 1.80, 0.015, 0.042, (0.26, 0.26, 0.48))
        with m.at(s * 0.318, 1.33, 0.052):
            for a in np.arange(8) * np.pi / 4:
                m.tube("timber", [(0.02 * np.cos(a), 0.02 * np.sin(a), 0), (0.10 * np.cos(a), 0.16 * np.sin(a), 0.003)], 0.009, 6)
        m.tube("gold", [(s * 0.05, 0.95, 0.055), (s * 0.05, 0.96, 0.10), (s * 0.05, 1.18, 0.10), (s * 0.05, 1.19, 0.055)], 0.01, 8)
    for k in range(4):
        x = -0.635 + 1.27 * k / 4
        m.pane("window_glass", x, 1.86, x + 1.27 / 4, 2.13, 0.03, 0.004, -0.7)
        if k:
            m.box("timber", x - 0.012, 1.86, 0.01, x + 0.012, 2.13, 0.055, 0.003)


@part("DoorGlazed")
def door_glazed(m, _):
    """Aluminium and glass, for balconies and offices, 1.0 wide."""
    frame_door(m, "alu", 0.5)
    sash(m, "alu", -0.433, 0.01, 0.433, 2.127, 0.02, 0, 0.075, 0.036, u0=-0.5)
    m.box("alu", -0.36, 0.78, 0.022, 0.36, 0.88, 0.054, 0.003)
    m.tube("steel_grey", [(-0.39, 0.95, 0.05), (-0.39, 0.95, 0.1), (-0.39, 1.25, 0.1), (-0.39, 1.25, 0.05)], 0.009, 8)


@part("DoorSteel")
def door_steel(m, _):
    frame_door(m, "steel", 0.5)
    m.box("steel", -0.435, 0.01, 0.01, 0.435, 2.13, 0.045)
    for y0, y1 in ((0.12, 0.72), (0.82, 1.42), (1.52, 2.02)):
        for x in np.arange(-0.34, 0.36, 0.085):
            m.box("steel", x - 0.022, y0, 0.04, x + 0.022, y1, 0.053, 0.008)
    m.box("steel_grey", -0.40, 1.0, 0.045, -0.33, 1.1, 0.075, 0.004)
    m.tube("steel_grey", [(-0.42, 1.18, 0.062), (-0.2, 1.18, 0.062)], 0.01, 8)


@part("DoorSheet")
def door_sheet(m, _):
    """The door of a shed: a sheet of iron nailed to battens, 0.9 by 1.95."""
    corrugated(m, "iron", "small", -0.42, 0.42, 1.88, 0.02, cuts=1, upright=True)
    for y in (0.25, 0.95, 1.7):
        m.box("rafter", -0.44, y, 0.0, 0.44, y + 0.07, 0.02)
    m.box("rafter", -0.46, 0, 0, -0.40, 1.95, 0.05)
    m.box("rafter", 0.40, 0, 0, 0.46, 1.95, 0.05)
    m.box("steel_grey", 0.26, 0.98, 0.045, 0.40, 1.02, 0.055, 0.002)
    m.box("gold", 0.31, 0.90, 0.045, 0.35, 0.97, 0.065, 0.006)


# ---------------------------------------------------------------- shop fronts: 3.0 wide, 2.6 high, in an opening; z = 0 is the face of the wall

SHOP_W, SHOP_H = 3.0, 2.6


def slats(m, y0, y1, z):
    """The curtain of a roller shutter, a little dented."""
    pitch, n = 0.078, 0
    xs = np.linspace(-SHOP_W / 2 + 0.05, SHOP_W / 2 - 0.05, 17)
    count = round((y1 - y0) / pitch)
    p = (y1 - y0) / count
    r = m.rng
    big = sum(r.uniform(-0.006, 0.006) * np.exp(-((xs[None] - r.uniform(-1.3, 1.3)) / 0.3) ** 2 - ((np.arange(count + 1)[:, None] * p - r.uniform(0, 1.2)) / 0.3) ** 2) for _ in range(7))
    t = np.linspace(0, 1, 6)
    bulge = 0.013 * np.sin(np.pi * t) ** 0.7
    slope_ = np.gradient(bulge, t * p)
    for k in range(count):
        y = y0 + p * (k + t)
        dent = big[k] * (1 - t[:, None]) + big[k + 1] * t[:, None]
        v = np.stack([np.broadcast_to(xs, (6, 17)), np.repeat(y[:, None], 17, 1), z + bulge[:, None] + dent], -1)
        nn = unit(np.stack([np.zeros((6, 17)), np.repeat(-slope_[:, None], 17, 1), np.ones((6, 17))], -1))
        m.grid("steel", v, nn, None, r.uniform(0.93, 1.03))


def shutter(m, foot):
    z = -0.16
    for s in (-1, 1):
        x = sorted((s * (SHOP_W / 2 - 0.075), s * SHOP_W / 2))
        m.box("steel", x[0], 0, z - 0.02, x[1], SHOP_H, z + 0.05, 0.003)
    m.box("steel", -SHOP_W / 2, SHOP_H - 0.27, z - 0.22, SHOP_W / 2, SHOP_H, z + 0.06, 0.012)
    if foot < SHOP_H - 0.5:
        slats(m, foot + 0.09, SHOP_H - 0.26, z)
    m.box("steel", -SHOP_W / 2 + 0.05, foot, z - 0.012, SHOP_W / 2 - 0.05, foot + 0.09, z + 0.022, 0.004)
    for x in (-0.9, 0.9):
        m.box("steel_grey", x - 0.05, foot + 0.02, z + 0.02, x + 0.05, foot + 0.05, z + 0.045, 0.004)
    if foot < 1:
        m.box("gold", -0.03, foot + 0.02, z + 0.02, 0.03, foot + 0.10, z + 0.05, 0.006)


@part("ShutterClosed", "ShutterHalf", "ShutterOpen")
def shutters(m, k):
    shutter(m, (0.0, 1.25, SHOP_H - 0.34)[k])


def plank_leaf(m, x0, x1, y1, z):
    n = max(2, round((x1 - x0) / 0.14))
    for k in range(n):
        a, b = x0 + (x1 - x0) * k / n, x0 + (x1 - x0) * (k + 1) / n
        m.box("timber", a + 0.001, 0.015, z, b - 0.001, y1, z + 0.028 + m.rng.uniform(-0.002, 0.002), 0.004)
    for y in (0.3, 1.15, 2.0):
        m.box("timber", x0 + 0.02, y, z - 0.03, x1 - 0.02, y + 0.09, z, 0.004)


@part("FoldingClosed", "FoldingOpen")
def folding(m, k):
    """The old kind of shop front: boarded leaves on hinges."""
    z, top = -0.14, SHOP_H - 0.30
    for x in (-SHOP_W / 2, SHOP_W / 2 - 0.09):
        m.box("timber", x, 0, z - 0.06, x + 0.09, SHOP_H, z + 0.05)
    m.box("timber", -SHOP_W / 2 + 0.09, top, z - 0.06, SHOP_W / 2 - 0.09, top + 0.08, z + 0.05)
    for j in range(9):                            # slats above, for air
        x = -1.38 + j * 0.31
        with m.at(x + 0.14, top + 0.19, z):
            m.box("timber", -0.012, -0.11, -0.02, 0.012, 0.11, 0.02)
    m.box("timber", -SHOP_W / 2 + 0.09, SHOP_H - 0.05, z - 0.04, SHOP_W / 2 - 0.09, SHOP_H, z + 0.04)
    m.box("dark", -1.4, top + 0.08, z - 0.05, 1.4, SHOP_H - 0.05, z - 0.045, 0)
    leaf = (SHOP_W - 0.18) / 6
    if k == 0:
        for j in range(6):
            a = -SHOP_W / 2 + 0.09 + leaf * j
            plank_leaf(m, a + 0.003, a + leaf - 0.003, top - 0.005, z)
        m.box("steel_grey", -0.3, 1.05, z + 0.03, 0.3, 1.09, z + 0.042, 0.002)
        m.box("gold", -0.03, 0.96, z + 0.032, 0.03, 1.05, z + 0.055, 0.006)
    else:
        for s in (-1, 1):
            for j in range(3):
                with m.at(s * (SHOP_W / 2 - 0.10 - 0.045 * j), 0, z + 0.03, ry=-np.pi / 2 + s * 0.05 * (j - 1)):
                    plank_leaf(m, 0.0, leaf - 0.01, top - 0.005, 0)


@part("ShopGlass", "ShopGlassOpen")
def shop_glass(m, k):
    """Big panes and a glass door. Open: clear glass with the door standing ajar, for shops one can enter."""
    glass, z, h = ("window_glass", "glass")[k], -0.14, SHOP_H
    frame(m, "alu", -1.5, 0, 1.5, h, 0.05, z - 0.045, z + 0.045, 0.002)
    m.box("alu", -1.45, 2.12, z - 0.04, 1.45, 2.17, z + 0.04, 0.002)
    door0, door1 = -0.48, 0.48
    for x in (door0 - 0.05, door1):
        m.box("alu", x, 0.05 if not k else 0.0, z - 0.04, x + 0.05, 2.12, z + 0.04, 0.002)
    for a, b in ((-1.45, door0 - 0.05), (door1 + 0.05, 1.45)):
        m.box("alu", a, 0.05, z - 0.03, b, 0.13, z + 0.03, 0.002)
        m.pane(glass, a, 0.13, b, 2.12, z, 0.003, -1.5)
    for a, b in ((-1.45, -0.5), (-0.5, 0.5), (0.5, 1.45)):
        m.pane(glass, a, 2.17, b, h - 0.05, z, 0.004, -1.5)
        m.box("alu", b - 0.012, 2.17, z - 0.03, b + 0.012, h - 0.05, z + 0.03, 0.002)
    with m.at(door0 + 0.01, 0.0, z, ry=np.radians(74) * k):
        sash(m, "alu", 0, 0.012, 0.94, 2.10, -0.018, 0, 0.06, 0.036, glass, -1.02)
        m.box("alu", 0.06, 0.012, -0.016, 0.88, 0.16, 0.016, 0.003)
        for s in (-1, 1):
            m.tube("steel_grey", [(0.86, 0.95, 0), (0.86, 0.95, s * 0.06), (0.86, 1.35, s * 0.06), (0.86, 1.35, 0)], 0.011, 8)


@part("SuperGlass", "SuperDoor")
def super_front(m, k):
    """A bay of a supermarket, 4.0 wide and 3.2 high; the door bay stands open."""
    z, h, w2 = -0.14, 3.2, 2.0
    frame(m, "alu", -w2, 0, w2, h, 0.06, z - 0.06, z + 0.05, 0.003) if not k else None
    if k:
        m.box("alu", -w2, 0, z - 0.06, -w2 + 0.06, h, z + 0.05, 0.003)
        m.box("alu", w2 - 0.06, 0, z - 0.06, w2, h, z + 0.05, 0.003)
        m.box("alu", -w2, h - 0.06, z - 0.06, w2, h, z + 0.05, 0.003)
    m.box("alu", -w2 + 0.06, 2.3, z - (0.12 if k else 0.05), w2 - 0.06, 2.3 + (0.2 if k else 0.06), z + (0.1 if k else 0.045), 0.004)
    top = 2.5 if k else 2.36
    for j in range(3):
        a = -w2 + 0.06 + (2 * w2 - 0.12) * j / 3
        b = a + (2 * w2 - 0.12) / 3
        m.pane("glass", a, top, b, h - 0.06, z, 0.004, -w2)
        if j:
            m.box("alu", a - 0.02, top, z - 0.04, a + 0.02, h - 0.06, z + 0.04, 0.002)
        if not k:
            m.pane("glass", a, 0.06, b, 2.3, z, 0.003, -w2)
            if j:
                m.box("alu", a - 0.02, 0.06, z - 0.04, a + 0.02, 2.3, z + 0.04, 0.002)
    if k:
        for s in (-1, 1):
            x = sorted((s * (w2 - 0.06), s * 1.0))
            m.pane("glass", x[0], 0.0, x[1], 2.3, z, 0.003, -w2)
            y = sorted((s * 0.86, s * 1.86))
            sash(m, "alu", y[0], 0.01, y[1], 2.29, z - 0.07, 0, 0.05, 0.03, "glass", -w2)


# ---------------------------------------------------------------- railings: 1.0 high, 2.0 long, or 1.0 long with S. Origin on the edge of the slab.

def rail(m, kind, long):
    a, b = -long / 2, long / 2
    if kind in ("Steel", "Curls"):
        m.bar("steel", (a, 0.985, 0), (b, 0.985, 0), 0.03, 0.05)
        m.bar("steel", (a, 0.10, 0), (b, 0.10, 0), 0.02, 0.03)
        n = round(long / 0.115)
        for k in range(n):
            x = a + long * (k + 0.5) / n
            post = k % 9 == 0
            m.box("steel", x - (0.016 if post else 0.007), 0 if post else 0.10, -(0.016 if post else 0.007), x + (0.016 if post else 0.007), 0.975, 0.016 if post else 0.007, 0.001)
            if kind == "Curls" and k % 2:
                t = np.linspace(0, 2 * np.pi, 13)[:-1]
                m.tube("steel", np.column_stack([x + 0.05 * np.cos(t), 0.55 + 0.11 * np.sin(t), 0.012 + 0 * t]), 0.005, 5, True)
                m.tube("steel", np.column_stack([x + 0.045 * np.cos(t), 0.80 + 0.045 * np.sin(t), 0.012 + 0 * t]), 0.005, 5, True)
        if kind == "Curls":
            m.bar("steel", (a, 0.87, 0), (b, 0.87, 0), 0.012, 0.02)
    elif kind == "Baluster":
        m.extrude("trim", [(-0.09, 0.86), (0.09, 0.86), (0.105, 0.88), (0.105, 0.94), (0.08, 0.97), (-0.08, 0.97), (-0.105, 0.94), (-0.105, 0.88)], a, b)
        m.box("trim", a, 0, -0.085, b, 0.10, 0.085, 0)
        n = round(long / 0.2)
        for k in range(n):
            with m.at(a + long * (k + 0.5) / n, 0.10, 0):
                m.box("trim", -0.055, 0, -0.055, 0.055, 0.05, 0.055, 0.004)
                m.box("trim", -0.05, 0.71, -0.05, 0.05, 0.76, 0.05, 0.004)
                y = np.linspace(0, 1, 15)
                r = 0.028 + 0.034 * np.exp(-((y - 0.28) / 0.17) ** 2) + 0.018 * np.exp(-((y - 0.95) / 0.06) ** 2)
                m.lathe("trim", list(zip(r, 0.05 + y * 0.66)), 12, m.rng.uniform(0.92, 1.04))
    elif kind == "Glass":
        n = round(long)
        for k in range(n):
            x0, x1 = a + long * k / n, a + long * (k + 1) / n
            m.box("glass", x0 + 0.02, 0.08, -0.006, x1 - 0.02, 0.92, 0.006, 0.002)
            for x in (x0 + 0.2, x1 - 0.2):
                m.box("steel_grey", x - 0.025, 0, -0.022, x + 0.025, 0.15, 0.022, 0.004)
        m.tube("steel_grey", [(a, 0.97, 0), (b, 0.97, 0)], 0.022, 12)
        m.box("steel_grey", a + 0.0, 0, -0.02, a + 0.04, 0.96, 0.02)
    elif kind == "Pipe":
        for y in (0.98, 0.72, 0.46, 0.2):
            m.tube("steel", [(a, y, 0), (b, y, 0)], 0.024 if y > 0.9 else 0.016, 10)
        for k in range(round(long)):
            x = a + long * (k + 0.5) / round(long)
            m.tube("steel", [(x, 0, 0), (x, 0.98, 0)], 0.024, 10)
    else:                                         # a wall of cast blocks with a coping
        n = round(long / 0.25)
        for k in range(n):
            for j in range(3):
                cx, cy = a + long * (k + 0.5) / n, 0.205 + 0.25 * j
                outer = shapely.box(cx - 0.125, cy - 0.125, cx + 0.125, cy + 0.125)
                hole = shapely.Point(cx, cy).buffer(0.095, 6).difference(shapely.box(cx - 0.012, cy - 0.2, cx + 0.012, cy + 0.2).union(shapely.box(cx - 0.2, cy - 0.012, cx + 0.2, cy + 0.012)))
                m.plate("trim", outer.difference(hole), -0.04, 0.04, m.rng.uniform(0.9, 1.04))
        m.box("trim", a, 0, -0.06, b, 0.08, 0.06, 0)
        m.extrude("trim", [(-0.075, 0.83), (0.075, 0.83), (0.075, 0.9), (0, 0.92), (-0.075, 0.9)], a, b)


RAILS = ("Steel", "Curls", "Baluster", "Glass", "Pipe", "Block")


@part(*[f"Rail{r}{s}" for r in RAILS for s in ("", "S")])
def rails(m, k):
    rail(m, RAILS[k // 2], (2.0, 1.0)[k % 2])


# ---------------------------------------------------------------- stairs: climb towards +x from x = 0

@part("StairStraight")
def stair(m, _):
    """3.1 up, 4.32 long, 1.0 wide, with a landing of one metre at the head."""
    n, rise, going, w2 = 18, 3.1, 0.24, 0.5
    pts = [(0, 0)]
    for k in range(n):
        pts += [(going * k, rise * (k + 1) / n), (going * (k + 1), rise * (k + 1) / n)]
    pts += [(going * n, rise - 0.30), (0.30, 0.0)]
    m.plate("concrete", shapely.Polygon(pts).buffer(0), -w2, w2)
    m.box("concrete", going * n, rise - 0.15, -w2, going * n + 1.0, rise, w2)
    slope_ = rise / (going * n)
    for z in (-w2 + 0.04, w2 - 0.04):
        line = [(0.1, 1.0, z), (going * n, 0.92 + rise, z), (going * n + 0.96, 0.92 + rise, z)]
        m.tube("steel", line, 0.02, 8)
        for k in range(1, n, 3):
            x = going * (k + 0.5)
            m.tube("steel", [(x, rise * (k + 1) / n, z), (x, 0.95 + slope_ * x + 0.02, z)], 0.011, 6)
        for x in (going * n + 0.3, going * n + 0.92):
            m.tube("steel", [(x, rise, z), (x, rise + 0.92, z)], 0.011, 6)


@part("StairSpiral")
def stair_spiral(m, _):
    """A steel spiral stair, 3.1 up and 1.6 across, round x = z = 0."""
    n, rise = 15, 3.1
    m.tube("steel", [(0, 0, 0), (0, rise + 1.0, 0)], 0.05, 14)
    a = np.linspace(0, 1.5 * np.pi, n + 1)
    for k in range(n):
        y = rise * (k + 1) / n
        w = (a[1] - a[0]) * 0.55
        tread = shapely.Polygon([(0.04 * np.cos(-w), 0.04 * np.sin(-w)), (0.8 * np.cos(-w), 0.8 * np.sin(-w)), (0.8, 0), (0.8 * np.cos(w), 0.8 * np.sin(w)), (0.04 * np.cos(w), 0.04 * np.sin(w))])
        with m.at(0, y, 0, ry=-a[k]):
            with m.at(rx=-np.pi / 2):
                m.plate("steel", tread, -0.006, 0)
            m.box("steel", 0.04, -0.045, -0.004, 0.8, -0.006, 0.004)
            m.tube("steel", [(0.78, 0, 0), (0.78, 0.95, 0)], 0.009, 6)
    m.tube("steel", [(0.78 * np.cos(t), rise * (t / a[-1]) + rise / n + 0.95, 0.78 * np.sin(t)) for t in np.linspace(0, a[-1], 40)], 0.02, 8)


# ---------------------------------------------------------------- roofs
# x runs along the ridge. y = 0 and z = +-half is the top of the wall. Origin in the middle below the ridge.
# Hip: from the start of the hip at x = 0 outwards. Verge: what stands out over a gable wall, from x = 0 outwards.

TILE_HALF = (2.0, 2.5, 3.1, 3.85, 4.8, 6.0, 7.4)
OLD_HALF = (2.0, 2.6, 3.4, 4.4)
SHEET_HALF = (2.0, 3.0, 4.5, 6.7)
METAL_HALF = (2.0, 3.0, 4.5, 6.7, 10.0)
IRON_HALF = (1.3, 2.0, 3.1)
PITCH = dict(calicut=25, old=28, cement=13, metal=9, iron=12)
OVER = dict(calicut=0.62, old=0.6, cement=0.5, metal=0.5, iron=0.32)      # how far the eaves stand out
LONG, SHORT, VERGE = 4.3, 1.075, 0.42
RAFTER = 0.13                                     # from the top of the wall to the underside of the tiles

TILES = {
    "calicut": dict(wide=0.215, row=0.325, slot="clay",        # share of the width, height
                    line=[(0, 0.013), (0.05, 0.026), (0.10, 0.026), (0.15, 0.010), (0.22, 0.005), (0.44, 0.005), (0.50, 0.017), (0.55, 0.017), (0.61, 0.005), (0.84, 0.005), (0.90, 0.010), (1.0, 0.013)]),
    "old": dict(wide=0.19, row=0.20, slot="clay",
                line=[(0, 0.004), (0.10, 0.030), (0.22, 0.046), (0.34, 0.050), (0.46, 0.046), (0.58, 0.030), (0.68, 0.004), (0.76, -0.008), (0.84, -0.011), (0.92, -0.008), (1.0, 0.004)]),
}


def slope_point(half, pitch, x, s, h):
    """On the front slope: s metres down from the ridge, h above the plane of the tiles."""
    top = half * np.tan(pitch) + RAFTER / np.cos(pitch)
    return np.stack(np.broadcast_arrays(x, top - s * np.sin(pitch) + h * np.cos(pitch), s * np.cos(pitch) + h * np.sin(pitch)), -1)


def lay_tiles(m, kind, pitch, half, run, x0, x1, cols, cuts=()):
    """Rows of real tiles from the ridge (or a wall) down over `run` metres. cuts: planes (normal, offset) that trim them."""
    t = TILES[kind]
    r = m.rng
    line = np.array(t["line"])
    w, rows = (x1 - x0) / cols, max(1, round(run / t["row"]))
    gauge = run / rows
    k_ = len(line)
    slope_ = np.gradient(line[:, 1], line[:, 0] * w)
    top = half * np.tan(pitch) + RAFTER / np.cos(pitch) if half else 0.0
    cp, sp = np.cos(pitch), np.sin(pitch)
    V, F, N, UV, C = [], [], [], [], []
    moss = np.kron(r.random((rows // 3 + 2, cols // 3 + 2)), np.ones((3, 3)))
    for i in range(rows):
        for j in range(cols):
            if r.random() < 0.004:
                slip = r.uniform(0.03, 0.09)
            else:
                slip = 0.0
            s0, s1 = gauge * i - 0.03, gauge * (i + 1) + 0.045 + slip + r.normal(0, 0.003)
            rise, skew, lean = 0.024 + r.normal(0, 0.0022), r.normal(0, 0.0035), r.normal(0, 0.006)
            x = x0 + w * (j + line[:, 0]) + 0.0
            along = np.array([s0, s1 - 0.012, s1, s1 + 0.001])
            lift = np.array([0.0, rise, rise - 0.004, rise - 0.020])
            xx = x[None] + skew * ((along - s0) / gauge)[:, None]
            hh = line[None, :, 1] + lift[:, None] + lean * (line[None, :, 0] - 0.5) * w
            ss = np.repeat(along[:, None], k_, 1)
            v = np.stack([xx, top - ss * sp + hh * cp, ss * cp + hh * sp], -1)
            a = np.array([0.075, 0.12, 0.9, 1.0])
            nx = np.repeat(-slope_[None], 4, 0) * np.array([1, 1, 0.8, 0.2])[:, None]
            nh = np.repeat(np.array([1, 1, 0.75, 0.1])[:, None], k_, 1)
            ns = np.repeat(a[:, None] * np.array([1, 1, 1, 1])[:, None], k_, 1)
            n = unit(np.stack([nx, -ns * sp + nh * cp, ns * cp + nh * sp], -1))
            tone = np.clip(r.normal(1.0, 0.13), 0.55, 1.35) * (0.72 + 0.4 * moss[i, j])
            hue = np.array([tone, tone * r.uniform(0.90, 1.06), tone * r.uniform(0.86, 1.10)])
            if r.random() < 0.05:
                hue *= (1.45, 1.35, 1.2)          # a new tile among the old ones
            shade = np.array([0.55, 1.0, 0.92, 0.5])       # dirt sits under the lap of the tile above
            c = np.repeat((shade[:, None, None] * hue), k_, 1)
            o = r.uniform(0, 5, 2)
            base = len(V) * 4 * k_
            V.append(v.reshape(-1, 3)), N.append(n.reshape(-1, 3)), C.append(c.reshape(-1, 3))
            UV.append(np.stack([np.repeat(line[None, :, 0] * w, 4, 0) + o[0], ss - s0 + o[1]], -1).reshape(-1, 2))
            q = (np.arange(3)[:, None] * k_ + np.arange(k_ - 1)[None]).ravel() + base
            F.append(np.concatenate([np.stack([q, q + 1, q + k_ + 1], 1), np.stack([q, q + k_ + 1, q + k_], 1)]))
    v, f, n, uv, c = np.vstack(V), np.vstack(F), np.vstack(N), np.vstack(UV), np.vstack(C)
    for normal, offset in cuts:
        v, f, n, uv, c = clip(v, f, n, uv, c, normal, offset)
    m.add(t["slot"], v, f, n, uv, c)


def ridge_tiles(m, p, q, start=0.0):
    """Half round tiles in mortar along a ridge or a hip."""
    p, q = np.asarray(p, float), np.asarray(q, float)
    d = q - p
    long = np.linalg.norm(d)
    y = d / long
    side = unit(np.cross(y, (0, 1, 0)))
    up = np.cross(side, y)
    r, t = m.place[-1]
    m.place.append((r @ np.stack([side, up, -y], 1), t + r @ p))
    n = max(1, round(long / 0.36))
    step_ = long / n
    a = np.linspace(-1.75, 1.75, 11)
    for k in range(n):
        s0, s1 = -k * step_ + 0.03, -(k + 1) * step_
        r0, r1 = 0.098, 0.118 + m.rng.normal(0, 0.002)
        ring = lambda rr, z, inner=0.0: np.stack([(rr - inner) * np.sin(a), (rr - inner) * np.cos(a) - 0.035, np.full(11, z)], 1)
        v = np.stack([ring(r0, s0), ring(r1, s1 + 0.01), ring(r1 - 0.002, s1), ring(r1, s1, 0.016)])
        nn = np.stack([np.sin(a), np.cos(a), 0 * a], 1)
        n4 = np.stack([nn, nn, unit(nn + (0, 0, -1)), np.tile((0, 0, -1.0), (11, 1))])
        tone = m.rng.uniform(0.7, 1.1)
        uv = np.stack(np.broadcast_arrays((a * 0.1)[None], np.array([0, step_, step_ + 0.005, step_ + 0.02])[:, None] + m.rng.uniform(0, 4)), -1)
        m.grid("clay", v, n4, uv, tone)
    xs = np.linspace(start, -long, max(2, 2 * n))
    wob = m.rng.normal(0, 0.006, (len(xs), 2))
    for s in (-1, 1):
        ring = [(s * 0.075, 0.03), (s * 0.128, 0.0), (s * 0.150, -0.045), (s * 0.05, -0.06)]
        v = np.array([[(x_ + w[0] * s, y_ + w[1], z) for x_, y_ in ring] for z, w in zip(xs, wob)])
        n_ = np.tile(unit(np.array([(s * 0.3, 1, 0), (s * 1, 0.8, 0), (s * 1, 0.2, 0), (s * 0.2, -1, 0)])), (len(xs), 1, 1))
        m.grid("mortar", v, n_, None, m.rng.uniform(0.75, 1.1, len(xs))[:, None].repeat(4, 1))
    m.place.pop()


def eaves(m, half, pitch, over, x0, x1, tails=0.6, full=False):
    """What one sees from below: the ends of the rafters, the battens and the fascia board."""
    end = (half + over) / np.cos(pitch)
    start = 0.05 if full else (half - 0.12) / np.cos(pitch)
    at = lambda s, h: slope_point(half, pitch, 0.0, s, h)
    n = max(1, round((x1 - x0) / tails))
    for k in range(n):
        x = x0 + (x1 - x0) * (k + 0.5) / n
        a, b = at(start, -0.075), at(end - 0.045, -0.075)
        m.bar("rafter", (x, *a[1:]), (x, *b[1:]), 0.05, 0.095, up=(1, 0, 0))
    p = at(end - 0.02, -0.02)
    m.box("fascia", x0, p[1] - 0.20, p[2] - 0.022, x1, p[1], p[2] + 0.003, 0.003)
    for s in np.arange(start + 0.12, end - 0.05, 0.32):
        q = at(s, -0.016)
        m.box("rafter", x0, q[1] - 0.012, q[2] - 0.022, x1, q[1] + 0.012, q[2] + 0.022, 0)


def underside(m, half, pitch, over, corners, tone=0.4):
    """A dark skin right below the tiles, so that no light comes through from under the eaves."""
    v = np.array([slope_point(half, pitch, x, s, -0.006) for x, s in corners])
    f = [(0, k, k + 1) for k in range(1, len(v) - 1)]
    m.add("clay", v, f, np.tile((0, -np.cos(pitch), -np.sin(pitch)), (len(v), 1)), None, tone)


def tile_kind(old):
    k = "old" if old else "calicut"
    return k, np.radians(PITCH[k]), OVER[k], OLD_HALF if old else TILE_HALF


def tile_span(m, old, size, long):
    kind, pitch, over, halves = tile_kind(old)
    half = halves[size]
    cols = round(long / TILES[kind]["wide"])
    run = (half + over) / np.cos(pitch)
    for back in (0, 1):
        with m.at(ry=np.pi * back):
            lay_tiles(m, kind, pitch, half, run, -long / 2, long / 2, cols)
            underside(m, half, pitch, over, [(-long / 2, 0), (long / 2, 0), (long / 2, run), (-long / 2, run)])
            eaves(m, half, pitch, over, -long / 2, long / 2)
    top = slope_point(half, pitch, 0.0, 0.0, 0.035)[1]
    ridge_tiles(m, (-long / 2, top, 0), (long / 2, top, 0))


def tile_hip(m, old, size):
    kind, pitch, over, halves = tile_kind(old)
    half = halves[size]
    e = half + over
    run, cols = e / np.cos(pitch), int(np.ceil(e / TILES[kind]["wide"]))
    w = TILES[kind]["wide"]
    with m.at():                                  # the front slope, x from 0 to e, cut where x = z
        lay_tiles(m, kind, pitch, half, run, 0, cols * w, cols, [((1, 0, -1), 0.0)])
        underside(m, half, pitch, over, [(0, 0), (e, run), (0, run)])
        eaves(m, half, pitch, over, 0, half)
        long_board(m, half, pitch, over, half, e)
    with m.at(ry=np.pi):                          # the back slope
        lay_tiles(m, kind, pitch, half, run, -cols * w, 0, cols, [((-1, 0, -1), 0.0)])
        underside(m, half, pitch, over, [(0, 0), (0, run), (-e, run)])
        eaves(m, half, pitch, over, -half, 0)
        long_board(m, half, pitch, over, -e, -half)
    with m.at(ry=np.pi / 2):                      # the end
        lay_tiles(m, kind, pitch, half, run, -cols * w, cols * w, 2 * cols, [((1, 0, -1), 0.0), ((-1, 0, -1), 0.0)])
        underside(m, half, pitch, over, [(0, 0), (e, run), (-e, run)])
        eaves(m, half, pitch, over, -half, half)
        long_board(m, half, pitch, over, half, e)
        long_board(m, half, pitch, over, -e, -half)
    top, low = slope_point(half, pitch, 0.0, 0.0, 0.035)[1], slope_point(half, pitch, 0.0, run, 0.030)[1]
    for s in (-1, 1):
        ridge_tiles(m, (0, top, 0), (e + 0.02, low, s * (e + 0.02)))


def long_board(m, half, pitch, over, x0, x1):
    """The fascia goes on to the corner, where no rafters are."""
    p = slope_point(half, pitch, 0.0, (half + over) / np.cos(pitch) - 0.02, -0.02)
    m.box("fascia", x0, p[1] - 0.20, p[2] - 0.022, x1, p[1], p[2] + 0.003, 0.003)


def tile_verge(m, old, size):
    kind, pitch, over, halves = tile_kind(old)
    half = halves[size]
    run = (half + over) / np.cos(pitch)
    for back in (0, 1):
        x0, x1 = (0, VERGE) if not back else (-VERGE, 0)
        with m.at(ry=np.pi * back):
            lay_tiles(m, kind, pitch, half, run, x0, x1, 2)
            underside(m, half, pitch, over, [(x0, 0), (x1, 0), (x1, run), (x0, run)])
            eaves(m, half, pitch, over, x0, x1)
            verge_board(m, half, pitch, run, x1 if not back else x0)
            edge = x1 if not back else x0
            a, b = slope_point(half, pitch, edge, 0.0, 0.03), slope_point(half, pitch, edge, run, 0.045)
            ridge_tiles(m, a, b)
    top = slope_point(half, pitch, 0.0, 0.0, 0.035)[1]
    ridge_tiles(m, (0, top, 0), (VERGE + 0.06, top, 0))


def verge_board(m, half, pitch, run, x):
    p, q = slope_point(half, pitch, x, 0.0, -0.10), slope_point(half, pitch, x, run - 0.02, -0.10)
    m.bar("fascia", p, q, 0.19, 0.026, up=(1, 0, 0))


@part(*[n for k in range(7) for n in (f"TileHip{k}", f"TileLong{k}", f"TileShort{k}", f"TileVerge{k}")])
def tile_roofs(m, k):
    size, what = k // 4, k % 4
    (lambda: tile_hip(m, False, size), lambda: tile_span(m, False, size, LONG), lambda: tile_span(m, False, size, SHORT), lambda: tile_verge(m, False, size))[what]()


@part(*[n for k in range(4) for n in (f"OldHip{k}", f"OldLong{k}", f"OldShort{k}", f"OldVerge{k}")])
def old_roofs(m, k):
    size, what = k // 4, k % 4
    (lambda: tile_hip(m, True, size), lambda: tile_span(m, True, size, LONG), lambda: tile_span(m, True, size, SHORT), lambda: tile_verge(m, True, size))[what]()


WAVES = {"cement": (0.146, 0.024, 10), "small": (0.076, 0.009, 8), "box": (0.2, 0.028, 0)}


def wave_line(kind, x0, x1):
    """Points and heights across a corrugated sheet, with the slope for the normals."""
    pitch, high, per = WAVES[kind]
    n = max(1, round((x1 - x0) / pitch))
    p = (x1 - x0) / n
    if per:
        x = np.linspace(x0, x1, n * per + 1)
        a = (x - x0) / p * 2 * np.pi
        return x, high * (1 - np.cos(a)) / 2 * 2, high * np.sin(a) * 2 * np.pi / p
    one = np.array([(0.0, 0), (0.56, 0), (0.58, 0.03), (0.68, 0.97), (0.70, 1), (0.88, 1), (0.90, 0.97), (0.98, 0.03)])
    x = np.concatenate([x0 + p * (k + one[:, 0]) for k in range(n)] + [[x1]])
    h = np.concatenate([one[:, 1] * high] * n + [[0.0]])
    return x, h, np.gradient(h, x)


def corrugated(m, slot, kind, x0, x1, run, lift=0.0, half=None, pitch=0.0, over=0.0, sheet_long=2.45, cuts=1, upright=False, wide=1.02):
    """Sheets laid from the foot upwards, each lapping over the next. upright: on a wall, from y = 0 to run."""
    x, h, d = wave_line(kind, x0, x1)
    count = 1 if upright else max(1, int(np.ceil(run / sheet_long)))
    each = run / count
    r = m.rng
    sheets = np.floor((x - x0) / wide + 1e-6).astype(int)
    for k in range(count):
        s0, s1 = each * k - (0.14 if k else 0), each * (k + 1)
        tone = r.normal(1.0, 0.09, sheets.max() + 1).clip(0.7, 1.3)[sheets]
        shift = (sheets % 2) * 0.003 + r.normal(0, 0.0015, sheets.max() + 1)[sheets]
        s = np.linspace(s0, s1, 2 + cuts)
        up = lift + 0.006 * (s - s0) / each + (0.0 if upright else 0.004)
        dent = r.normal(0, 0.002, (len(s), sheets.max() + 1))[:, sheets]
        hh = h[None] + up[:, None] + shift[None] + dent
        xx, ss = np.broadcast_to(x, hh.shape), np.repeat(s[:, None], len(x), 1)
        for side, off in ((1, 0.0), (-1, -0.005)):
            if upright:
                v = np.stack([xx, ss, hh + off], -1)
                n = unit(np.stack([np.broadcast_to(-d, hh.shape) * side, 0 * hh, np.full(hh.shape, float(side))], -1))
            else:
                v = slope_point(half, pitch, xx, ss, hh + off)
                n = unit(np.stack([np.broadcast_to(-d, hh.shape) * side, np.full(hh.shape, side * np.cos(pitch)), np.full(hh.shape, side * np.sin(pitch))], -1))
            m.grid(slot, v, n, np.stack([xx + 3.3 * k, ss], -1), np.repeat((tone * (1.0 if side > 0 else 0.6))[None], len(s), 0))
        if upright:
            continue
        a, b = slope_point(half, pitch, x, np.full(len(x), s1), hh[-1]), slope_point(half, pitch, x, np.full(len(x), s1), hh[-1] - 0.007)
        m.grid(slot, np.stack([a, b]), np.tile(unit(np.array((0, -np.sin(pitch), np.cos(pitch)))), (2, len(x), 1)), None, 0.7)
        crest = np.arange(x0 + WAVES[kind][0] * (0.5 if WAVES[kind][2] else 0.79), x1, WAVES[kind][0] * 3)
        for px in crest:                          # roofing bolts with washers
            with m.at(*slope_point(half, pitch, px, s1 - 0.09, WAVES[kind][1] * (2 if WAVES[kind][2] else 1) + lift + 0.008), rx=pitch):
                m.lathe("rust", [(0.016, 0), (0.014, 0.004), (0.006, 0.005), (0.006, 0.02), (0, 0.021)], 6)


SHEETS = {"Cement": ("asbestos", "cement", "cement", SHEET_HALF), "Metal": ("sheet", "box", "metal", METAL_HALF), "Iron": ("iron", "small", "iron", IRON_HALF)}


def sheet_span(m, what, size, long, verge=False):
    slot, wave, key, halves = SHEETS[what]
    half, pitch, over = halves[size], np.radians(PITCH[key]), OVER[key]
    run = (half + over) / np.cos(pitch)
    x0, x1 = (0, long) if verge else (-long / 2, long / 2)
    for back in (0, 1):
        a, b = (x0, x1) if not back else (-x1, -x0)
        with m.at(ry=np.pi * back):
            corrugated(m, slot, wave, a, b, run, 0.0, half, pitch, over, 2.45 if what != "Metal" else 6.0)
            for s in np.arange(run - 0.12, half * 0.4 if verge else (half - 0.3) / np.cos(pitch), -0.9):     # purlins
                q = slope_point(half, pitch, 0.0, s, -0.035)
                m.box("rafter" if what != "Metal" else "steel_grey", a, q[1] - 0.035, q[2] - 0.025, b, q[1] + 0.03, q[2] + 0.025, 0.002)
            if not verge:
                n = max(1, round(long / 1.4))
                for k in range(n):
                    x = a + (b - a) * (k + 0.5) / n
                    p, q = slope_point(half, pitch, x, (half - 0.15) / np.cos(pitch), -0.10), slope_point(half, pitch, x, run - 0.1, -0.10)
                    m.bar("rafter" if what != "Metal" else "steel_grey", p, q, 0.05, 0.075, up=(1, 0, 0))
            if verge and what != "Iron":
                edge = b if not back else a
                p, q = slope_point(half, pitch, edge, 0.0, -0.05), slope_point(half, pitch, edge, run, -0.05)
                m.bar("fascia", p, q, 0.17, 0.024, up=(1, 0, 0))
            # the ridge cover: a wing on each side of a roll
            h = WAVES[wave][1] * (2 if WAVES[wave][2] else 1) + 0.012
            for k in range(max(1, round((b - a) / 1.1))):
                n = max(1, round((b - a) / 1.1))
                c0, c1 = a + (b - a) * k / n - 0.02, a + (b - a) * (k + 1) / n + 0.02
                e = 0.003 * (k % 2)
                v = np.array([slope_point(half, pitch, x_, s, h + e + hh) for s, hh in ((-0.02, 0.012), (0.05, 0.004), (0.26, 0.0), (0.262, -0.012)) for x_ in (max(c0, a), min(c1, b))]).reshape(4, 2, 3)
                nn = np.array([(0, 1.0, 0.1), (0, 0.97, 0.25), (0, 0.97, 0.25), (0, -0.2, 1)])
                m.grid(slot, v, np.repeat(unit(nn)[:, None], 2, 1), None, m.rng.uniform(0.8, 1.05))
    top = slope_point(half, pitch, 0.0, 0.0, WAVES[wave][1] * (2 if WAVES[wave][2] else 1) + 0.012)[1]
    m.tube(slot, [(x0, top, 0), (x1, top, 0)], 0.045, 10, c=0.9)


def add_sheet_roofs(what):
    halves = SHEETS[what][3]
    for k in range(len(halves)):
        PARTS[f"{what}Long{k}"] = (lambda m, _, s=k: sheet_span(m, what, s, LONG), 0)
        PARTS[f"{what}Short{k}"] = (lambda m, _, s=k: sheet_span(m, what, s, SHORT), 0)
        PARTS[f"{what}Verge{k}"] = (lambda m, _, s=k: sheet_span(m, what, s, 0.3, True), 0)


for _w in SHEETS:
    add_sheet_roofs(_w)

LEAN = 2.2                                        # depth of a lean-to from the wall to its beam


@part("LeanTile", "LeanCement", "LeanMetal")
def lean(m, k):
    """The roof of a verandah, 2.15 long: y = 0 at the beam (z = 2.2); it rises to the wall (z = 0)."""
    kind = ("calicut", "cement", "metal")[k]
    pitch, over, long = np.radians((19, 12, 9)[k]), (0.45, 0.4, 0.4)[k], 2.15
    run = (LEAN + over) / np.cos(pitch)
    a, b = -long / 2, long / 2
    if k == 0:
        lay_tiles(m, "calicut", pitch, LEAN, run, a, b, 10)
        underside(m, LEAN, pitch, over, [(a, 0), (b, 0), (b, run), (a, run)])
    else:
        corrugated(m, ("asbestos", "sheet")[k - 1], ("cement", "box")[k - 1], a, b, run, 0.0, LEAN, pitch, over)
    eaves(m, LEAN, pitch, over, a, b, 0.7, True)
    top = slope_point(LEAN, pitch, 0.0, 0.0, 0.0)[1]
    m.extrude("mortar", [(0, top - 0.02), (0.11, top - 0.01), (0.09, top + 0.05), (0.02, top + 0.11), (0, top + 0.12)], a, b)


# ---------------------------------------------------------------- on the roof

@part("TankLarge", "TankSmall")
def tank(m, k):
    """A plastic water tank of 1000 or 500 litres."""
    r, h = ((0.54, 1.10), (0.42, 0.90))[k]
    p = [(0, 0), (r - 0.02, 0), (r, 0.03)]
    n = 6
    for j in range(n):
        y0, y1 = 0.03 + (h - 0.03) * j / n, 0.03 + (h - 0.03) * (j + 1) / n
        p += [(r, y0 + 0.01), (r, y1 - 0.045), (r - 0.018, y1 - 0.030), (r - 0.018, y1 - 0.012)]
    a = np.linspace(0, 1, 7)
    p += [(r, h)] + [(r - (r - 0.24) * t, h + 0.17 * np.sin(t * np.pi / 2)) for t in a] + [(0.24, h + 0.20), (0.265, h + 0.205), (0.265, h + 0.245), (0.24, h + 0.26), (0, h + 0.275)]
    m.lathe("plastic", p, 40)
    for t in np.arange(8) * np.pi / 4:
        m.bar("plastic", (0.27 * np.cos(t), h + 0.155, 0.27 * np.sin(t)), ((r - 0.05) * np.cos(t), h + 0.05, (r - 0.05) * np.sin(t)), 0.04, 0.03)
    m.tube("pvc", [(0.1, 0.12, r - 0.02), (0.1, 0.12, r + 0.09), (0.1, -0.3, r + 0.10)], 0.021, 8)
    m.tube("pvc", [(-0.15, h - 0.08, r - 0.02), (-0.15, h - 0.08, r + 0.07), (-0.15, -0.3, r + 0.08)], 0.016, 8)
    m.tube("steel_grey", [(0.1, 0.12, r + 0.04), (0.1, 0.19, r + 0.04)], 0.012, 6)


@part("StandConcrete")
def stand_concrete(m, _):
    for x in (-0.52, 0.52):
        for z in (-0.52, 0.52):
            m.box("concrete", x - 0.1, 0, z - 0.1, x + 0.1, 1.3, z + 0.1, 0.008)
    m.box("concrete", -0.72, 1.3, -0.72, 0.72, 1.42, 0.72, 0.01)


@part("StandSteel")
def stand_steel(m, _):
    """A tower of angle iron 2.6 high with a ladder."""
    c, h = 0.55, 2.6
    for x in (-c, c):
        for z in (-c, c):
            m.box("steel", x - 0.03, 0, z - 0.004, x + 0.03, h, z + 0.004, 0.001)
            m.box("steel", x - 0.004, 0, z - 0.03, x + 0.004, h, z + 0.03, 0.001)
    for y in (0.85, 1.7, h):
        for s in (-c, c):
            m.bar("steel", (-c, y, s), (c, y, s), 0.05, 0.006)
            m.bar("steel", (s, y, -c), (s, y, c), 0.05, 0.006, up=(1, 0, 0))
    for y in (0.0, 0.85, 1.7):
        for s in (-c, c):
            m.bar("steel", (-c, y, s), (c, y + 0.85, s), 0.035, 0.005)
            m.bar("steel", (s, y, c), (s, y + 0.85, -c), 0.035, 0.005, up=(1, 0, 0))
    m.box("steel", -0.66, h, -0.66, 0.66, h + 0.03, 0.66, 0.003)
    for x in (-0.18, 0.18):
        m.box("steel", x - 0.015, 0, c + 0.05, x + 0.015, h + 0.1, c + 0.07, 0.002)
    for y in np.arange(0.3, h, 0.3):
        m.tube("steel", [(-0.18, y, c + 0.06), (0.18, y, c + 0.06)], 0.01, 6)


@part("SolarPanels")
def solar(m, _):
    """Six panels on rails, 3.4 by 3.5, tilted 8 degrees towards +z. Lies on a roof."""
    with m.at(0, 0.16, 0, rx=np.radians(8)):
        for i in range(3):
            for j in range(2):
                x, z = -1.72 + 1.15 * i, -1.76 + 1.77 * j
                m.box("steel_grey", x, 0, z, x + 1.13, 0.035, z + 1.75, 0.002)
                m.box("solar", x + 0.02, 0.03, z + 0.02, x + 1.11, 0.0375, z + 1.73, 0)
                for a in range(1, 6):
                    m.box("steel_grey", x + 0.02 + 1.09 * a / 6 - 0.0015, 0.037, z + 0.02, x + 0.02 + 1.09 * a / 6 + 0.0015, 0.0382, z + 1.73, 0, 0.5)
                for a in range(1, 10):
                    m.box("steel_grey", x + 0.02, 0.037, z + 0.02 + 1.71 * a / 10 - 0.0015, x + 1.11, 0.0382, z + 0.02 + 1.71 * a / 10 + 0.0015, 0, 0.5)
        for z in (-1.3, -0.4, 0.45, 1.35):
            m.box("steel_grey", -1.8, -0.05, z - 0.02, 1.8, 0, z + 0.02, 0.002)
    for x in (-1.5, 0, 1.5):
        for z in (-1.3, 1.35):
            m.box("steel_grey", x - 0.02, -0.05, z - 0.02, x + 0.02, 0.14 - z * 0.14, z + 0.02, 0.002)


@part("Dish")
def dish(m, _):
    """A small satellite dish on a bent tube. Origin at the wall or the foot of its tube; it looks to +z and up."""
    m.tube("steel_grey", [(0, 0, 0), (0, 0.02, 0.18), (0, 0.10, 0.24), (0, 0.42, 0.24)], 0.02, 10)
    m.box("steel_grey", -0.06, -0.06, 0, 0.06, 0.06, 0.008)
    with m.at(0, 0.42, 0.27, rx=np.radians(-62)):
        r = np.linspace(0, 0.36, 9)
        prof = [(x, 0.62 * x * x) for x in r]
        m.lathe("cream", prof + [(0.368, 0.62 * 0.36 ** 2 + 0.004), (0.36, 0.62 * 0.36 ** 2 - 0.004)] + [(x, 0.62 * x * x - 0.004) for x in r[::-1]], 32)
        m.tube("steel_grey", [(0, 0.0, 0.34), (0, 0.20, 0.36), (0, 0.44, 0.2)], 0.010, 8)
        with m.at(0, 0.44, 0.2, rx=0.5):
            m.box("cream", -0.03, -0.05, -0.05, 0.03, 0.05, 0.05, 0.01)


@part("Antenna")
def antenna(m, _):
    """A television aerial on a pole of 2.6 m."""
    m.tube("steel_grey", [(0, 0, 0), (0.02, 2.6, 0)], 0.017, 8)
    for y, long, n, wide in ((2.45, 1.5, 9, 0.62), (1.95, 1.0, 5, 1.0)):
        m.box("steel_grey", -long / 2, y - 0.012, -0.012, long / 2, y + 0.012, 0.012, 0.001)
        for k in range(n):
            x, w = -long / 2 + long * (k + 0.5) / n, wide * (1 - 0.05 * k) / 2
            m.tube("steel_grey", [(x, y + 0.015, -w), (x, y + 0.015, w)], 0.005, 6)


@part("LightningRod")
def lightning(m, _):
    m.tube("steel_grey", [(0, 0, 0), (0, 3.0, 0)], 0.022, 8)
    m.lathe("gold", [(0.012, 3.0), (0.010, 3.3), (0.0, 3.55)], 8)
    for a in np.arange(3) * 2 * np.pi / 3:
        m.tube("cable", [(0, 2.2, 0), (1.0 * np.cos(a), 0, 1.0 * np.sin(a))], 0.004, 5)


@part("RoofFrame")
def roof_frame(m, _):
    """One bay (3.0 along x) of the steelwork that carries a light roof over a flat one: 2.3 to the eaves, 6.0 deep."""
    for z in (-3.0, 3.0):
        m.box("steel", -0.04, 0, z - 0.04, 0.04, 2.3, z + 0.04, 0.003)
        m.box("steel", -0.1, 0, z - 0.1, 0.1, 0.01, z + 0.1, 0.001)
        m.box("steel", -1.5, 2.22, z - 0.025, 1.5, 2.3, z + 0.025, 0.002)
    m.box("steel", -0.025, 2.22, -3.0, 0.025, 2.3, 3.0, 0.002)
    for s in (-1, 1):
        m.bar("steel", (0, 2.3, s * 3.0), (0, 2.85, 0), 0.05, 0.05)
        m.bar("steel", (0, 2.28, s * 1.5), (0, 2.58, s * 1.5), 0.035, 0.035)
    m.bar("steel", (0, 2.28, 0), (0, 2.85, 0), 0.035, 0.035)


# ---------------------------------------------------------------- on the wall: origin on the face of the wall

@part("AcUnit")
def ac_unit(m, _):
    """The outdoor half of an air conditioner on two brackets, with its lagged pipes. Origin at the brackets."""
    for x in (-0.28, 0.28):
        m.box("steel_grey", x - 0.018, -0.035, 0, x + 0.018, 0, 0.46, 0.002)
        m.bar("steel_grey", (x, -0.33, 0.01), (x, -0.03, 0.38), 0.03, 0.005, up=(1, 0, 0))
    x0, x1, y0, y1, z0, z1 = -0.40, 0.40, 0.03, 0.57, 0.12, 0.42
    m.box("cream", x0, y0, z0, x1, y1, z1, 0.012)
    m.box("cream", x0 - 0.004, y1 - 0.02, z0 - 0.004, x1 + 0.004, y1 + 0.012, z1 + 0.004, 0.006, 0.95)
    with m.at(-0.12, 0.30, z1):
        with m.at(rx=np.pi / 2):
            m.lathe("dark", [(0.225, -0.002), (0.225, 0.002), (0, 0.002)], 32)
            m.lathe("cream", [(0.235, 0.0), (0.24, 0.012), (0.23, 0.02), (0.222, 0.004)], 32)
        for a in np.arange(3) * 2 * np.pi / 3 + 0.3:
            m.bar("cream", (0.03 * np.cos(a), 0.03 * np.sin(a), 0.005), (0.20 * np.cos(a), 0.20 * np.sin(a), 0.005), 0.085, 0.003, 0.001, 0.35)
        t = np.linspace(0, 2 * np.pi, 29)[:-1]
        for r in np.arange(0.035, 0.23, 0.026):
            m.tube("cream", np.column_stack([r * np.cos(t), r * np.sin(t), 0.018 + 0 * t]), 0.0025, 4, True, 0.9)
        for a in np.arange(6) * np.pi / 3:
            m.tube("cream", [(0, 0, 0.02), (0.23 * np.cos(a), 0.23 * np.sin(a), 0.02)], 0.003, 4, c=0.9)
    for y in np.arange(y0 + 0.08, y1 - 0.06, 0.028):
        m.box("dark", 0.19, y, z1 - 0.002, 0.36, y + 0.008, z1 + 0.001, 0)
    m.tube("cream", [(0.41, 0.13, 0.26), (0.48, 0.12, 0.25), (0.50, 0.25, 0.16), (0.50, 0.62, 0.05), (0.50, 0.95, 0.035), (0.50, 1.02, -0.05)], 0.028, 8, c=0.85)
    m.tube("pvc", [(0.40, 0.05, 0.2), (0.46, 0.0, 0.06), (0.46, -0.9, 0.03)], 0.010, 6)


@part("Meter")
def meter(m, _):
    """The electricity meter in its box with the pipe up to the service bracket, 2.2 above the origin, where the wire arrives."""
    m.box("cream", -0.13, 0, 0, 0.13, 0.36, 0.11, 0.012, 0.75)
    m.box("glass", -0.085, 0.14, 0.108, 0.085, 0.30, 0.114, 0.004)
    m.box("dark", -0.07, 0.15, 0.104, 0.07, 0.29, 0.109, 0)
    m.box("cream", -0.16, -0.32, 0, 0.0, -0.08, 0.075, 0.008)
    m.box("dark", -0.12, -0.24, 0.07, -0.04, -0.17, 0.085, 0.004)
    m.tube("pvc", [(0.05, 0.36, 0.03), (0.05, 2.1, 0.03), (0.05, 2.2, 0.06), (0.05, 2.2, 0.12), (0.05, 2.12, 0.14)], 0.013, 8)
    m.tube("pvc", [(-0.08, 0, 0.03), (-0.08, -0.08, 0.03)], 0.013, 8)
    m.bar("rust", (0.16, 2.18, 0), (0.16, 2.18, 0.28), 0.03, 0.03)
    m.bar("rust", (0.16, 1.95, 0), (0.16, 2.17, 0.22), 0.022, 0.006, up=(1, 0, 0))
    with m.at(0.16, 2.2, 0.25):
        m.lathe("cream", [(0.012, 0), (0.03, 0.01), (0.033, 0.03), (0.02, 0.04), (0.033, 0.05), (0.028, 0.075), (0, 0.08)], 14)
    m.tube("cable", [(0.05, 2.12, 0.14), (0.07, 2.06, 0.20), (0.12, 2.12, 0.25), (0.16, 2.24, 0.26)], 0.006, 6)


@part("ExhaustFan")
def exhaust(m, _):
    m.box("cream", -0.16, 0, 0, 0.16, 0.32, 0.03, 0.005)
    for k in range(6):
        with m.at(0, 0.05 + k * 0.044, 0.035, rx=0.7):
            m.box("cream", -0.14, -0.022, -0.0015, 0.14, 0.022, 0.0015, 0.001, 0.9)
    m.box("dark", -0.14, 0.02, 0.029, 0.14, 0.30, 0.031, 0)
    m.add("rafter", [(-0.1, 0, 0.002), (0.1, 0, 0.002), (0.16, -0.9, 0.002), (-0.13, -0.8, 0.002)], [(0, 1, 2), (0, 2, 3)], np.tile((0, 0, 1.0), (4, 1)), None, 0.5)


@part("Downpipe")
def downpipe(m, _):
    """2.7 long, from the ground up. Made longer or shorter; the clips move with it."""
    m.tube("pvc", [(0, 0.04, 0.10), (0, 0.12, 0.06), (0, 2.7, 0.06)], 0.04, 12)
    for y in (0.5, 1.45, 2.4):
        m.box("steel_grey", -0.055, y, 0, 0.055, y + 0.03, 0.105, 0.003)


@part("DownpipeHead")
def downpipe_head(m, _):
    """From the gutter back to the wall: 0.6 deep. Origin at the wall where the pipe begins."""
    m.tube("pvc", [(0, 0, 0.06), (0, 0.10, 0.06), (0, 0.16, 0.10), (0, 0.32, 0.56), (0, 0.36, 0.60), (0, 0.44, 0.60)], 0.04, 12)


@part("WastePipe")
def waste_pipe(m, _):
    """The grey pipes of a bathroom on an outer wall, one storey of 3.1 high."""
    m.tube("pvc", [(0, 0, 0.075), (0, 3.1, 0.075)], 0.055, 14)
    m.tube("pvc", [(0, 0.55, 0.075), (0.14, 0.72, 0.075), (0.24, 0.76, 0.04), (0.24, 0.76, -0.02)], 0.045, 12)
    m.tube("pvc", [(0.36, 0.0, 0.035), (0.36, 3.1, 0.035)], 0.026, 10)
    m.tube("pvc", [(0.36, 1.1, 0.035), (0.55, 1.12, 0.035), (0.62, 1.12, -0.01)], 0.02, 8)
    for y in (0.3, 1.8, 2.9):
        m.box("steel_grey", -0.07, y, 0, 0.07, y + 0.025, 0.135, 0.003)
    for y in (0.5, 2.0):
        with m.at(0, y, 0.075):
            m.lathe("pvc", [(0.056, 0), (0.064, 0.005), (0.064, 0.075), (0.056, 0.08)], 14)


@part("WallLamp")
def wall_lamp(m, _):
    m.box("cream", -0.05, -0.06, 0, 0.05, 0.06, 0.03, 0.005)
    m.tube("steel_grey", [(0, 0, 0.03), (0, 0.03, 0.10), (0, 0.0, 0.14)], 0.010, 8)
    with m.at(0, -0.15, 0.14):
        m.lathe("lamp", [(0, 0), (0.035, 0.02), (0.045, 0.06), (0.035, 0.10), (0.015, 0.125)], 14)
        m.lathe("steel_grey", [(0.02, 0.12), (0.05, 0.118), (0.02, 0.15)], 14)


@part("TubeLight")
def tube_light(m, _):
    """A batten with a lamp, 1.2 long, under a ceiling: origin on the ceiling, it hangs down."""
    m.box("cream", -0.6, -0.035, -0.03, 0.6, 0, 0.03, 0.004)
    m.tube("lamp", [(-0.57, -0.055, 0), (0.57, -0.055, 0)], 0.014, 10)
    for x in (-0.585, 0.585):
        m.box("cream", x - 0.015, -0.075, -0.02, x + 0.015, -0.03, 0.02, 0.003)


@part("CeilingFan")
def ceiling_fan(m, _):
    m.tube("cream", [(0, 0, 0), (0, -0.30, 0)], 0.012, 8)
    m.lathe("cream", [(0, -0.42), (0.09, -0.415), (0.11, -0.37), (0.09, -0.32), (0.02, -0.30), (0.02, -0.25)], 24)
    for a in np.arange(3) * 2 * np.pi / 3:
        with m.at(0, -0.37, 0, ry=a):
            with m.at(rx=0.16):
                m.box("cream", 0.10, -0.002, -0.06, 0.62, 0.002, 0.06, 0.001, 0.9)


# ---------------------------------------------------------------- awnings and frames for boards

@part("AwningSheet")
def awning_sheet(m, _):
    """Corrugated sheet on brackets, 3.0 long, 1.35 out; origin at the wall, at its top."""
    pitch = np.radians(14)
    r = 1.35 / np.cos(pitch)
    x, h, d = wave_line("small", -1.5, 1.5)
    s = np.linspace(0, r, 4)
    hh = h[None] + m.rng.normal(0, 0.003, (4, 1))
    for side, off in ((1, 0), (-1, -0.004)):
        v = np.stack([np.broadcast_to(x, hh.shape), -s[:, None] * np.sin(pitch) + (hh + off) * np.cos(pitch), s[:, None] * np.cos(pitch) + (hh + off) * np.sin(pitch)], -1)
        n = unit(np.stack([np.broadcast_to(-d, hh.shape) * side, np.full(hh.shape, side * np.cos(pitch)), np.full(hh.shape, side * np.sin(pitch))], -1))
        m.grid("sheet", v, n, None, 1.0 if side > 0 else 0.55)
    for q in (-1.4, 0, 1.4):
        m.bar("steel_grey", (q, -0.03, 0), (q, -0.03 - 1.3 * np.tan(pitch), 1.3), 0.03, 0.03, up=(1, 0, 0))
        m.bar("steel_grey", (q, -0.55, 0), (q, -0.03 - 1.0 * np.tan(pitch), 1.0), 0.025, 0.025, up=(1, 0, 0))
        m.box("steel_grey", q - 0.02, -0.6, 0, q + 0.02, 0, 0.02, 0.002)
    for z in (0.45, 1.28):
        m.box("steel_grey", -1.5, -0.03 - z * np.tan(pitch), z - 0.015, 1.5, -0.0 - z * np.tan(pitch), z + 0.015, 0.002)


@part("AwningCanvas")
def awning_canvas(m, _):
    """A striped blind on two arms, 3.0 long; the instance colour is that of the stripes."""
    n = 15
    for k in range(n):
        x0, x1 = -1.5 + 3.0 * k / n, -1.5 + 3.0 * (k + 1) / n
        slot, z = "canvas" if k % 2 else "white", np.linspace(0.05, 1.4, 7)
        y = -0.1 - 0.55 * (z / 1.4) - 0.03 * np.sin(np.pi * (z - 0.05) / 1.35)
        for side in (1, -1):
            v = np.array([[(x, b - 0.002 * (side < 0), a) for x in (x0, x1)] for a, b in zip(z, y)])
            m.grid(slot, v, np.tile(unit(np.array((0, 0.93 * side, 0.36 * side))), (7, 2, 1)), None, 1.0 if side > 0 else 0.6)
        hem = shapely.Polygon([(x0, -0.65), (x1, -0.65), (x1, -0.80), *[(x0 + (x1 - x0) * (0.5 + 0.5 * np.cos(t)), -0.80 - 0.05 * np.sin(t)) for t in np.linspace(0, np.pi, 7)], (x0, -0.80)]).buffer(0)
        with m.at(0, 0, 1.40):
            m.plate(slot, hem, -0.001, 0.001)
    m.tube("steel_grey", [(-1.5, -0.65, 1.40), (1.5, -0.65, 1.40)], 0.016, 8)
    m.tube("steel_grey", [(-1.5, -0.10, 0.06), (1.5, -0.10, 0.06)], 0.035, 10)
    for x in (-1.42, 1.42):
        m.tube("steel_grey", [(x, -0.65, 0.02), (x * 0.86, -0.66, 0.7), (x, -0.65, 1.38)], 0.014, 8)


@part("AwningGlass")
def awning_poly(m, _):
    """A canopy of tinted plastic on curved ribs, 3.0 long and 1.2 out."""
    a = np.linspace(0, np.pi / 2, 11)
    arc = np.column_stack([1.2 * np.sin(a), 0.42 * np.cos(a) - 0.42])
    for x in np.linspace(-1.5, 1.5, 4):
        m.sweep("steel", np.column_stack([np.full(11, x), arc[:, 1], arc[:, 0]]), [(-0.015, -0.02), (0.015, -0.02), (0.015, 0.02), (-0.015, 0.02)], False)
        m.bar("steel", (x, -0.42, 0), (x, -0.42, 1.2), 0.025, 0.025, up=(1, 0, 0))
    for side in (1, -1):
        v = np.array([[(x, y + 0.025 + 0.003 * side, z) for x in (-1.52, 1.52)] for z, y in arc])
        n = np.array([[(0, side * np.cos(t), side * np.sin(t))] * 2 for t in a])
        m.grid("canvas", v, n)
    m.box("steel", -1.52, -0.45, 1.18, 1.52, -0.41, 1.22, 0.003)


@part("SignBox")
def sign_box(m, _):
    """A sheet on a steel frame, 3.0 by 0.9, 0.08 deep. The picture goes on its front, z = 0.08, 0.03 in from the edges."""
    frame(m, "steel_grey", -1.5, 0, 1.5, 0.9, 0.03, 0.03, 0.08, 0.002)
    m.box("sign_blank", -1.475, 0.025, 0.055, 1.475, 0.875, 0.076, 0)
    for x in (-1.2, 0, 1.2):
        m.box("steel_grey", x - 0.015, 0.05, 0, x + 0.015, 0.85, 0.05, 0.002)


@part("SignLit")
def sign_lit(m, _):
    """A box with lamps inside, 3.0 by 0.9, 0.2 deep. The picture goes at z = 0.2."""
    m.box("alu", -1.5, 0, 0.0, 1.5, 0.9, 0.18, 0.004)
    frame(m, "alu", -1.5, 0, 1.5, 0.9, 0.035, 0.17, 0.205, 0.003)
    m.box("sign_blank", -1.47, 0.03, 0.17, 1.47, 0.87, 0.196, 0)


@part("SignBlade")
def sign_blade(m, _):
    """Stands out from the wall over the pavement: 0.6 out, 2.2 high. A picture on each side, x = +-0.085, from z 0.18 to 0.78."""
    m.box("alu", -0.08, 0, 0.18, 0.08, 2.2, 0.78, 0.006)
    for s in (-1, 1):
        x = sorted((s * 0.08, s * 0.084))
        m.box("sign_blank", x[0], 0.03, 0.21, x[1], 2.17, 0.75, 0)
    for y in (0.35, 1.85):
        m.box("steel_grey", -0.02, y - 0.02, 0, 0.02, y + 0.02, 0.2, 0.002)
        m.box("steel_grey", -0.06, y - 0.07, 0, 0.06, y + 0.07, 0.008, 0.002)


@part("SignRoof")
def sign_roof(m, _):
    """A hoarding on a roof: 4.0 by 1.6 on angle iron, foot of the picture at y = 0.7, picture at z = 0.06."""
    m.box("sign_blank", -2, 0.7, 0.03, 2, 2.3, 0.055, 0)
    frame(m, "steel_grey", -2.03, 0.67, 2.03, 2.33, 0.04, 0.0, 0.06, 0.002)
    for x in (-1.7, 0, 1.7):
        m.box("steel", x - 0.025, 0, -0.05, x + 0.025, 2.3, 0, 0.002)
        m.bar("steel", (x, 0, -1.2), (x, 1.9, -0.03), 0.04, 0.04, up=(1, 0, 0))
        m.bar("steel", (x, 0.03, -1.2), (x, 0.03, 0), 0.04, 0.04, up=(1, 0, 0))
    for y in (0.35, 1.5):
        m.box("steel", -2, y, -0.04, 2, y + 0.04, -0.01, 0.002)


# ---------------------------------------------------------------- temple, school, filling station, warehouse

@part("Dagoba")
def dagoba(m, _):
    """A white stupa, 8 m across its base and 9.5 high."""
    m.box("white", -4, 0, -4, 4, 0.45, 4, 0.02)
    m.box("white", -3.85, 0.45, -3.85, 3.85, 0.55, 3.85, 0.02, 0.9)
    rings = []
    for k in range(3):
        r, y = 3.35 - 0.28 * k, 0.55 + 0.32 * k
        rings += [(r, y), (r, y + 0.20), (r - 0.04, y + 0.25), (r - 0.10, y + 0.32)]
    t = np.linspace(0, 1, 22)
    bell = [(2.42 * (1 - t_ ** 3.2) ** 0.52 + 0.42 * t_ + 0.18 * np.exp(-t_ * 9), 1.51 + 3.3 * t_) for t_ in t]
    m.lathe("white", rings + bell + [(0.6, 4.81)], 64)
    m.box("white", -0.72, 4.75, -0.72, 0.72, 5.55, 0.72, 0.02)
    m.box("white", -0.82, 5.55, -0.82, 0.82, 5.68, 0.82, 0.02)
    m.box("white", -0.80, 4.70, -0.80, 0.80, 4.82, 0.80, 0.02)
    spire = [(0.55, 5.68)]
    for k in range(14):
        r, y = 0.50 - 0.030 * k, 5.72 + 0.19 * k
        spire += [(r, y), (r + 0.035, y + 0.05), (r + 0.035, y + 0.12), (r - 0.02, y + 0.17)]
    m.lathe("white", spire + [(0.06, 8.42)], 32)
    m.lathe("gold", [(0.06, 8.4), (0.13, 8.5), (0.15, 8.62), (0.07, 8.78), (0.05, 8.95), (0.09, 9.05), (0.03, 9.25), (0, 9.5)], 20)
    for k in range(4):                            # altars for flowers
        with m.at(ry=k * np.pi / 2):
            m.box("white", -0.7, 0.55, 3.25, 0.7, 1.35, 3.8, 0.02)
            m.box("trim", -0.8, 1.35, 3.18, 0.8, 1.43, 3.87, 0.015)


@part("BoWall")
def bo_wall(m, _):
    """3.0 of the wall round a bo tree: white, with niches for lamps and a golden rail."""
    m.box("white", -1.5, 0, -0.2, 1.5, 1.35, 0.2, 0.01)
    m.box("white", -1.5, 0, -0.26, 1.5, 0.2, 0.26, 0.01)
    m.extrude("white", [(-0.28, 1.35), (0.28, 1.35), (0.28, 1.42), (0, 1.5), (-0.28, 1.42)], -1.5, 1.5)
    for x in (-1.0, 0.0, 1.0):
        arch = shapely.Polygon([(x - 0.22, 0.5), (x + 0.22, 0.5), *[(x + 0.22 * np.cos(t), 0.85 + 0.22 * np.sin(t)) for t in np.linspace(0, np.pi, 13)]])
        m.plate("white", arch.buffer(0.05, join_style="mitre").difference(arch), 0.2, 0.23)
        m.plate("dark", arch, 0.2, 0.202)
    for x in np.arange(-1.45, 1.5, 0.145):
        m.tube("gold", [(x, 1.5, 0), (x, 2.0, 0)], 0.010, 6)
        with m.at(x, 2.0, 0):
            m.lathe("gold", [(0.0, 0), (0.026, 0.02), (0.02, 0.05), (0, 0.11)], 8)
    for y in (1.6, 1.92):
        m.box("gold", -1.5, y, -0.012, 1.5, y + 0.024, 0.012, 0.002)


@part("TempleColumn")
def temple_column(m, _):
    """3.2 high, eight sided, with a lotus head."""
    m.box("white", -0.24, 0, -0.24, 0.24, 0.5, 0.24, 0.015)
    m.lathe("white", [(0.2, 0.5), (0.2, 0.56), (0.165, 0.6), (0.15, 2.6), (0.17, 2.62), (0.17, 2.68), (0.14, 2.72), (0.22, 2.9), (0.26, 3.0)], 8, hard=15)
    m.box("white", -0.28, 3.0, -0.28, 0.28, 3.2, 0.28, 0.015)
    for a in np.arange(8) * np.pi / 4:
        with m.at(ry=a):
            m.bar("gold", (0, 2.72, 0.15), (0, 2.96, 0.245), 0.07, 0.02, 0.008)


@part("TempleFinial")
def finial(m, _):
    m.lathe("gold", [(0.16, 0), (0.18, 0.05), (0.10, 0.12), (0.09, 0.2), (0.19, 0.36), (0.20, 0.48), (0.08, 0.62), (0.06, 0.78), (0.09, 0.86), (0.02, 1.05), (0, 1.25)], 20)


@part("TempleArch")
def temple_arch(m, _):
    """The dragon arch round the door of an image house, as a plain relief: 2.4 wide, 3.4 high."""
    t = np.linspace(0, np.pi, 33)
    outer = shapely.Polygon([(-1.2, 0), (-1.2, 1.9), *[(-1.2 * np.cos(a), 1.9 + 1.25 * np.sin(a) ** 0.8) for a in t[1:-1]], (1.2, 1.9), (1.2, 0)])
    inner = shapely.Polygon([(-0.72, 0), (-0.72, 1.7), *[(-0.72 * np.cos(a), 1.7 + 0.72 * np.sin(a)) for a in t[1:-1]], (0.72, 1.7), (0.72, 0)])
    m.plate("white", outer.difference(inner), 0, 0.14)
    for r, slot in ((0.80, "gold"), (1.08, "gold")):
        path = [(-r, 0.5, 0.15), (-r, 1.75, 0.15), *[(-r * np.cos(a), 1.75 + r * np.sin(a) * 1.02, 0.15) for a in t[1:-1]], (r, 1.75, 0.15), (r, 0.5, 0.15)]
        m.tube(slot, path, 0.03, 8)
    for a in np.linspace(0.12, np.pi - 0.12, 17):
        with m.at(-0.94 * np.cos(a), 1.78 + 0.95 * np.sin(a), 0.14, rz=a - np.pi / 2):
            m.box("trim", -0.05, -0.09, 0, 0.05, 0.09, 0.035, 0.015)
    with m.at(0, 3.12, 0.12):
        m.lathe("gold", [(0.0, -0.2), (0.16, -0.12), (0.2, 0.02), (0.12, 0.16), (0.05, 0.22), (0, 0.4)], 16)
    for s in (-1, 1):
        m.box("white", s * 0.96 - 0.28, 0, 0, s * 0.96 + 0.28, 0.45, 0.2, 0.02)


@part("SchoolMesh")
def school_mesh(m, _):
    """Wire mesh in a frame above the half wall of a class room, 3.0 by 1.5."""
    frame(m, "steel", -1.5, 0, 1.5, 1.5, 0.035, 0, 0.035, 0.003)
    m.box("steel", -0.018, 0.03, 0, 0.018, 1.47, 0.035, 0.003)
    clip_to = shapely.box(-1.48, 0.02, 1.48, 1.48)
    for s in (-1, 1):
        for x in np.arange(-3.0, 3.0, 0.09):
            g = shapely.LineString([(x, 0), (x + s * 1.5, 1.5)]).intersection(clip_to)
            if g.length > 0.05:
                p, q = g.coords[0], g.coords[-1]
                m.bar("steel_grey", (*p, 0.017 + s * 0.002), (*q, 0.017 + s * 0.002), 0.004, 0.003, 0)


@part("FuelCanopy")
def fuel_canopy(m, _):
    """12 by 8, foot at y = 0, 0.9 high. The instance colour is that of its edge."""
    m.box("cream", -5.95, 0.05, -3.95, 5.95, 0.12, 3.95, 0.01)
    for x in np.arange(-5.8, 6.0, 0.4):
        m.box("dark", x - 0.004, 0.047, -3.9, x + 0.004, 0.051, 3.9, 0)
    m.box("steel_grey", -5.9, 0.5, -3.9, 5.9, 0.56, 3.9, 0.004)
    for s in (-1, 1):
        for a, b, slot in ((0.0, 0.14, "cream"), (0.14, 0.62, "panel"), (0.62, 0.9, "cream")):
            m.box(slot, -6, a, s * 3.94, 6, b, s * 4.0, 0.012)
            m.box(slot, s * 5.94, a, -4, s * 6.0, b, 4, 0.012)
    for x in (-4, -1.35, 1.35, 4):
        for z in (-2, 2):
            m.box("cream", x - 0.24, 0.02, z - 0.24, x + 0.24, 0.05, z + 0.24, 0.005)
            m.box("lamp", x - 0.2, 0.014, z - 0.2, x + 0.2, 0.022, z + 0.2, 0)


@part("FuelColumn")
def fuel_column(m, _):
    m.box("cream", -0.2, 0, -0.2, 0.2, 4.6, 0.2, 0.02)
    m.box("panel", -0.215, 0.9, -0.215, 0.215, 2.2, 0.215, 0.012)
    m.box("concrete", -0.35, 0, -0.35, 0.35, 0.15, 0.35, 0.02)


@part("FuelPump")
def fuel_pump(m, _):
    m.box("concrete", -1.4, 0, -0.55, 1.4, 0.15, 0.55, 0.04)
    m.box("panel", -0.5, 0.15, -0.28, 0.5, 1.0, 0.28, 0.02)
    m.box("cream", -0.48, 1.0, -0.26, 0.48, 1.62, 0.26, 0.02)
    m.box("panel", -0.52, 1.62, -0.29, 0.52, 1.85, 0.29, 0.02)
    for s in (-1, 1):
        m.box("dark", -0.34, 1.12, s * 0.25, 0.34, 1.50, s * 0.268, 0.004)
        for y in (1.18, 1.30, 1.41):
            m.box("lamp", -0.28, y, s * 0.266, 0.12, y + 0.06, s * 0.272, 0.002, 0.6)
        for x in (-0.58, 0.58):
            m.box("dark", x - 0.05, 0.75, s * 0.12 - 0.05, x + 0.05, 1.0, s * 0.12 + 0.05, 0.01)
            t = np.linspace(0, np.pi, 15)
            m.tube("cable", np.column_stack([np.full(15, x), 1.55 - 1.15 * np.sin(t), s * (0.12 + 0.02 * t)]), 0.016, 8)
    for x in (-1.2, 1.2):
        m.tube("steel", [(x, 0.15, -0.4), (x, 0.85, -0.4), (x, 0.9, -0.3), (x, 0.9, 0.3), (x, 0.85, 0.4), (x, 0.15, 0.4)], 0.04, 10)


@part("FuelPrices")
def fuel_prices(m, _):
    """The price board of a filling station, 5.2 high. The figures are drawn by the game on z = +-0.16, y 1.6 to 3.4."""
    for x in (-0.7, 0.7):
        m.box("steel_grey", x - 0.06, 0, -0.06, x + 0.06, 5.0, 0.06, 0.004)
    m.box("panel", -0.95, 3.6, -0.16, 0.95, 5.2, 0.16, 0.02)
    m.box("dark", -0.9, 1.5, -0.13, 0.9, 3.5, 0.13, 0.01)
    for k in range(4):
        for s in (-1, 1):
            m.box("sign_blank", -0.82, 1.6 + 0.47 * k, s * 0.13, 0.1, 2.0 + 0.47 * k, s * 0.136, 0)


@part("WarehouseDoor")
def warehouse_door(m, _):
    """A sliding door of ribbed sheet, 4.0 by 4.2, on a rail."""
    x, h, d = wave_line("box", -2.0, 2.0)
    for y0, y1 in ((0.05, 4.15),):
        v = np.stack([np.stack([x, np.full(len(x), y), 0.10 + h], 1) for y in np.linspace(y0, y1, 4)])
        n = np.tile(unit(np.stack([-d, 0 * d, np.ones(len(d))], 1)), (4, 1, 1))
        m.grid("sheet", v, n)
    frame(m, "steel_grey", -2.02, 0.03, 2.02, 4.17, 0.08, 0.06, 0.145, 0.004)
    m.box("steel_grey", -2.02, 2.05, 0.06, 2.02, 2.13, 0.145, 0.004)
    m.box("steel_grey", -0.04, 0.05, 0.06, 0.04, 4.15, 0.15, 0.004)
    m.box("steel_grey", -2.3, 4.2, 0.0, 4.3, 4.3, 0.14, 0.004)
    for q in (-1.5, 1.5):
        with m.at(q, 4.23, 0.1, rx=np.pi / 2):
            m.lathe("steel_grey", [(0, -0.03), (0.06, -0.03), (0.06, 0.03), (0, 0.03)], 14)


def wall_sheets(m, slot, kind, wide, high=1.0):
    corrugated(m, slot, kind, -wide / 2, wide / 2, high, 0.0, upright=True, cuts=0)


@part("SheetWall")
def sheet_wall(m, _):
    """Ribbed cladding, 6.0 long; its height is set by the rules, the ribs stand upright."""
    wall_sheets(m, "sheet", "box", 6.0)


@part("IronWall")
def iron_wall(m, _):
    """Old corrugated iron, 3.0 long, any height."""
    wall_sheets(m, "iron", "small", 3.0)


@part("PlankWall")
def plank_wall(m, _):
    """Upright boards, 2.4 long, any height."""
    for k in range(16):
        x = -1.2 + 0.15 * k
        m.box("timber", x + 0.002, 0, 0, x + 0.147, 1.0, 0.022 + m.rng.uniform(-0.004, 0.004), 0, m.rng.uniform(0.6, 1.2))


@part("RoofVent")
def roof_vent(m, _):
    """The spinning ventilator on warehouse roofs."""
    m.lathe("steel_grey", [(0.2, 0), (0.2, 0.25), (0.23, 0.26), (0.23, 0.29)], 20)
    for a in np.arange(20) * np.pi / 10:
        t = np.linspace(0, np.pi, 9)
        m.sweep("steel_grey", [(0.05 * np.cos(a) + (0.18 + 0.13 * np.sin(q)) * np.cos(a + 0.3 * np.sin(q)) * 0.95, 0.29 + 0.2 * (1 - np.cos(q)), (0.18 + 0.13 * np.sin(q)) * np.sin(a + 0.3 * np.sin(q))) for q in t],
                [(-0.035, -0.001), (0.035, -0.001), (0.035, 0.001), (-0.035, 0.001)], False)
    m.lathe("steel_grey", [(0.2, 0.68), (0.12, 0.73), (0, 0.74)], 20)


# ---------------------------------------------------------------- seen from far away only

@part("FarWindows2", "FarWindows4")
def far_windows(m, k):
    """A row of dark windows with light edges on a wall 1.0 long; 1.0 high stands for a whole storey."""
    n = (2, 4)[k]
    for j in range(n):
        x = -0.5 + (j + 0.5) / n
        w = 0.22 / n
        m.box("white", x - w * 1.2, 0.24, 0, x + w * 1.2, 0.74, 0.03, 0)
        m.box("window_glass", x - w, 0.28, 0.02, x + w, 0.70, 0.05, 0)


@part("FarShops")
def far_shops(m, _):
    """The ground floor of a row of shops, 1.0 long and high: dark openings and shutters below a light strip of boards."""
    for j in range(4):
        x = -0.5 + (j + 0.5) / 4
        m.box("dark" if j % 3 else "steel_grey", x - 0.105, 0, 0, x + 0.105, 0.72, 0.03, 0)
    m.box("sign_blank", -0.48, 0.75, 0, 0.48, 0.97, 0.15, 0)


# ---------------------------------------------------------------- files

def write_glb(path, name, mesh):
    blob, views, accessors, primitives, slots = bytearray(), [], [], [], sorted(mesh.slots)
    lo, hi, count = np.full(3, np.inf), np.full(3, -np.inf), 0

    def put(a, kind, component, target, bounds=False):
        while len(blob) % 4:
            blob.append(0)
        views.append(dict(buffer=0, byteOffset=len(blob), byteLength=a.nbytes, target=target))
        blob.extend(a.tobytes())
        x = dict(bufferView=len(views) - 1, componentType=component, count=len(a) if kind != "SCALAR" else a.size, type=kind)
        if component == 5121:
            x["normalized"] = True
        if bounds:
            x["min"], x["max"] = a.min(0).tolist(), a.max(0).tolist()
        accessors.append(x)
        return len(accessors) - 1

    for k, slot in enumerate(slots):
        pieces, base, faces = mesh.slots[slot], 0, []
        for v, f, *_ in pieces:
            faces.append(f + base)
            base += len(v)
        v, n, uv, c = (np.vstack([p[i] for p in pieces]) for i in (0, 2, 3, 4))
        f = np.vstack(faces)
        assert np.isfinite(v).all() and np.isfinite(n).all() and np.isfinite(uv).all(), (name, slot)
        lo, hi, count = np.minimum(lo, v.min(0)), np.maximum(hi, v.max(0)), count + len(f)
        attributes = dict(POSITION=put(v.astype("<f4"), "VEC3", 5126, 34962, True), NORMAL=put(n.astype("<f4"), "VEC3", 5126, 34962),
                          TEXCOORD_0=put((uv * (1, -1)).astype("<f4"), "VEC2", 5126, 34962))
        if SLOTS[slot][7]:                        # half of the byte is one, so that a tile can be lighter than its neighbours too
            attributes["COLOR_0"] = put((np.clip(np.column_stack([c * 0.5, np.ones(len(c))]), 0, 1) * 255).round().astype("u1"), "VEC4", 5121, 34962)
        primitives.append(dict(attributes=attributes, indices=put(f.astype("<u4").ravel(), "SCALAR", 5125, 34963), material=k))
    while len(blob) % 4:
        blob.append(0)
    head = dict(asset=dict(version="2.0", generator="Orbit kit.py"), scene=0, scenes=[dict(nodes=[0])], nodes=[dict(mesh=0, name=name)],
                meshes=[dict(name=name, primitives=primitives)], materials=[dict(name=s) for s in slots], buffers=[dict(byteLength=len(blob))],
                bufferViews=views, accessors=accessors)
    text = json.dumps(head, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    path.write_bytes(struct.pack("<III", 0x46546C67, 2, 28 + len(text) + len(blob)) + struct.pack("<II", len(text), 0x4E4F534A) + text +
                     struct.pack("<II", len(blob), 0x004E4942) + bytes(blob))
    return dict(slots=slots, lo=[round(float(a), 4) for a in lo], hi=[round(float(a), 4) for a in hi], triangles=count)


def fetch():
    """Scanned surfaces from Poly Haven (CC0) that the first game did not have."""
    names = dict(diff="Diffuse", nor="nor_gl", arm="arm")
    ask = lambda url: urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "asset-tool/1.0"}), timeout=120).read()
    for t in FETCH:
        missing = [s for s in names if not (NEW_TEXTURES / t / f"{s}.jpg").exists()]
        if missing:
            files = json.loads(ask(f"https://api.polyhaven.com/files/{t}"))
            (NEW_TEXTURES / t).mkdir(parents=True, exist_ok=True)
            for s in missing:
                (NEW_TEXTURES / t / f"{s}.jpg").write_bytes(ask(files[names[s]]["2k"]["jpg"]["url"]))


def folder_of(texture):
    for d in (NEW_TEXTURES, OLD_TEXTURES):
        if all((d / texture / f"{f}.jpg").exists() for f in ("diff", "nor", "arm")):
            return d / texture
    raise SystemExit(f"no texture {texture}")


GREY = {"timber"}                                  # painted wood: a pale paint must not take on the hue of the wood in the photograph


def mean_of(texture):
    """The average colour in linear light. Tinted slots divide by it, so that a wall gets the colour it was asked for."""
    a = np.asarray(Image.open(folder_of(texture) / "diff.jpg").convert("RGB").resize((256, 256), Image.BOX), float) / 255
    return [round(float(v), 4) for v in np.where(a <= 0.04045, a / 12.92, ((a + 0.055) / 1.055) ** 2.4).mean((0, 1))]


def slot_table():
    out = {}
    for name, (texture, metres, world, tint, colour, rough, metal, vertex) in SLOTS.items():
        s = dict(uv="world" if world else "metres", metres=metres, tint=tint, roughness=rough, metalness=metal, vertex=vertex)
        if texture:
            s["texture"], s["mean"], s["folder"] = texture, mean_of(texture), str(folder_of(texture).relative_to(ROOT))
        if name in GREY:
            s["grey"] = True
        if colour:
            s["colour"] = colour
        if name in SPECIAL:
            s["special"] = SPECIAL[name]
        out[name] = s
    return out


def names_in_header():
    return re.findall(r"^\s*X\((\w+),", (CORE / "Public" / "OrbitCore" / "Kit.h").read_text(), re.M)


def model(name):
    fn, k = PARTS[name]
    m = Mesh(name)
    fn(m, k)
    return write_glb(OUT / f"{name}.glb", name, m)


def main():
    words = [w.lower() for w in sys.argv[1:]]
    names = names_in_header()
    assert len(set(names)) == len(names), "a name stands twice in Kit.h"
    assert set(names) == set(PARTS), f"only in Kit.h: {set(names) - set(PARTS)}; only here: {set(PARTS) - set(names)}"
    OUT.mkdir(parents=True, exist_ok=True)
    fetch()
    table = OUT / "kit.json"
    parts = json.loads(table.read_text())["parts"] if table.exists() else {}
    wanted = [n for n in names if not (words and n in parts and (OUT / f"{n}.glb").exists()) or any(w in n.lower() for w in words)]
    with ProcessPoolExecutor(3) as pool:
        for name, facts in zip(wanted, pool.map(model, wanted)):
            parts[name] = facts
            print(f"{name:20} {facts['triangles']:7} triangles  {', '.join(facts['slots'])}", flush=True)
    for old in OUT.glob("*.glb"):
        if old.stem not in names:
            old.unlink()
    about = dict(tint="base colour = texture / mean * instance colour. Without tint: texture / mean * colour. Without a texture: the colour alone",
                 grey="take only the brightness of the texture: luminance(texture) / luminance(mean) * instance colour, with weights 0.2126, 0.7152, 0.0722",
                 vertex="multiply by twice the vertex colour (0.5 is one)", metres="metres for one repeat of the texture")
    table.write_text(json.dumps(dict(about=about, slots=slot_table(), parts={n: parts[n] for n in names}), indent=1))
    rows = "\n".join("\t{{%.3ff, %.3ff, %.3ff}, {%.3ff, %.3ff, %.3ff}},   // %s" % (*parts[n]["lo"], *parts[n]["hi"], n) for n in names)
    (CORE / "Private" / "Kit.cpp").write_text(f"""// Made by pipeline/unreal/kit.py. Do not edit: run it again.
#include "OrbitCore/Kit.h"

namespace orbit
{{
#define X(name, extra) #name,
const char* const KitNames[KitCount] = {{ORBIT_KIT_PARTS(X)}};
#undef X

#define X(name, extra) extra,
const char* const KitExtra[KitCount] = {{ORBIT_KIT_PARTS(X)}};
#undef X

const KitBounds KitSizes[KitCount] = {{
{rows}
}};
}}
""")
    print(f"{len(names)} parts, {sum(parts[n]['triangles'] for n in names):,} triangles, {sum(f.stat().st_size for f in OUT.glob('*.glb')) / 1e6:.0f} MB")


if __name__ == "__main__":
    main()
