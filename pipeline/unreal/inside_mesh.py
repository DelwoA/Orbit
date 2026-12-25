"""Goods as small meshes, and the tools that put many of them on a shelf. Used by the scripts that model the inside of shops.

Axes as in kit.py: metres, y up, the front of a thing looks along +z, its foot at y 0, its middle at x 0 and z 0.
A colour is linear light from 0 to 1. Slots marked "sheet" show a picture from inside_sheets.py; the vertex colour multiplies it.
"""
import functools
import json
import math
import random
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import kit  # noqa: E402
from kit import BOX_CORNERS, BOX_FACES, unit  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "data" / "work" / "unreal" / "inside"
SHEETS = json.loads((OUT / "sheets.json").read_text())
GROUPS = {}
for _name, _about in SHEETS.items():
    GROUPS.setdefault(_about["group"], []).append(_name)
TAU = math.tau

# slot: texture, metres per repeat, mapped in the world, tinted by the instance, own colour, roughness, metalness, vertex colour (as SLOTS in kit.py).
# With a texture, the own colour is what its mean becomes.
SLOTS = {
    "packets": ("inside_packets", 1, False, False, None, 0.42, 0, True),
    "wares": ("inside_wares", 1, False, False, None, 0.40, 0, True),
    "cloth": ("inside_cloth", 1, False, False, None, 0.85, 0, True),
    "things": ("inside_things", 1, False, False, None, 0.6, 0, True),
    "screen": ("inside_wares", 1, False, False, None, 0.12, 0, True),
    "wood": ("oak_veneer_01", 1.2, False, True, (0.21, 0.115, 0.055), 0.5, 0, True),
    "planks": ("weathered_brown_planks", 1.5, False, False, (0.17, 0.11, 0.065), 0.85, 0, True),
    "frame": (None, 1, False, True, None, 0.38, 0, True),
    "satin": (None, 1, False, False, (0.5, 0.5, 0.5), 0.36, 0, True),
    "gloss": (None, 1, False, False, (0.5, 0.5, 0.5), 0.10, 0, True),
    "matt": (None, 1, False, False, (0.5, 0.5, 0.5), 0.80, 0, True),
    "skin": (None, 1, False, False, (0.5, 0.5, 0.5), 0.48, 0, True),
    "steel": (None, 1, False, False, (0.5, 0.5, 0.5), 0.30, 1, True),
    "gold": (None, 1, False, False, (0.95, 0.62, 0.22), 0.22, 1, False),
    "mirror": (None, 1, False, False, (0.86, 0.88, 0.88), 0.03, 1, False),
    "sacking": ("hessian_230", 0.35, False, False, (0.30, 0.21, 0.115), 0.95, 0, True),
    "glass": (None, 1, False, False, (0.75, 0.80, 0.80), 0.05, 0, False),
    "lamp": (None, 1, False, False, (0.85, 0.87, 0.85), 0.30, 0, False),
    "lamp_green": (None, 1, False, False, (0.03, 0.55, 0.16), 0.30, 0, False),
    "lamp_warm": (None, 1, False, False, (0.85, 0.70, 0.45), 0.30, 0, False),
}
SHEET_SLOTS = ("packets", "wares", "cloth", "things", "screen")
HALF = {n for n, s in SLOTS.items() if s[4] == (0.5, 0.5, 0.5)}          # their vertex colour is the colour itself
kit.GRAIN.add("wood")
kit.SLOTS.update(SLOTS)                                       # kit.Mesh and kit.write_glb look the slots up there

WHITE, CREAM, GREY, DARK, BLACK = (0.72, 0.72, 0.70), (0.66, 0.60, 0.46), (0.30, 0.31, 0.32), (0.045, 0.047, 0.05), (0.012, 0.012, 0.014)
RED, GREEN, BLUE, YELLOW, ORANGE = (0.45, 0.018, 0.016), (0.02, 0.18, 0.05), (0.02, 0.08, 0.36), (0.72, 0.42, 0.02), (0.72, 0.18, 0.01)
CHROME, ALU = (0.62, 0.62, 0.61), (0.50, 0.51, 0.52)


def shade(c, k):
    return tuple(min(float(v) * k, 1.0) for v in c)


def blend(a, b, t):
    return tuple(p + (q - p) * t for p, q in zip(a, b))


class Mesh(kit.Mesh):
    """kit.Mesh with pictures from the sheets and copies of finished pieces."""

    def __init__(self, name="piece"):
        super().__init__(name)
        self.r = random.Random(name)

    def add(self, slot, v, f, n=None, uv=None, c=1.0):
        c = np.asarray(c, float) * (2.0 if slot in HALF else 1.0)
        super().add(slot, v, f, n, uv, c)

    def put(self, piece, x=0.0, y=0.0, z=0.0, ry=0.0, rx=0.0, rz=0.0, size=1.0, c=1.0):
        """A copy of a piece. `c` multiplies its colours."""
        s = np.broadcast_to(np.asarray(size, float), 3)
        turned, at = self.place[-1]
        r = turned @ kit.turn(rx, ry, rz)
        t = at + turned @ np.array([x, y, z], float)
        for slot, pieces in piece.slots.items():
            for v, f, n, uv, col in pieces:
                self.slots.setdefault(slot, []).append(((v * s) @ r.T + t, f if s.prod() > 0 else f[:, ::-1], unit((n / s) @ r.T), uv, col * np.asarray(c, float)))

    def low(self):
        return np.min([v.min(0) for p in self.slots.values() for v, *_ in p], 0)

    def high(self):
        return np.max([v.max(0) for p in self.slots.values() for v, *_ in p], 0)

    # ------------------------------------------------------------ shapes with a picture

    def sheet(self, slot, v, uv=None, c=1.0, flip=False):
        """A smooth surface through a grid of points, its normals from the neighbours. It is seen from the side on which the columns run to the right
        and the rows run down, as in a picture; with `flip` from the side on which the rows run up. inside_test.py finds a body that is inside out."""
        v = np.asarray(v, float)
        n = np.cross(np.gradient(v, axis=1), np.gradient(v, axis=0))
        self.grid(slot, v, unit(n) * (1 if flip else -1), uv, c)

    def picture(self, name, x0, y0, x1, y1, z=0.0, slot=None, c=1.0):
        """A flat picture that looks along +z."""
        slot = slot or SHEETS[name]["sheet"].removeprefix("inside_")
        v = np.array([(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)], float)
        self.add(slot, v, [(0, 1, 2), (0, 2, 3)], np.tile((0, 0, 1.0), (4, 1)), at(name, [(0, 1), (1, 1), (1, 0), (0, 0)]), c)

    def printed(self, x0, y0, z0, x1, y1, z1, front=None, back=None, sides=None, top=None, edge=None, b=0.0012, slot="packets"):
        """A box with a picture on its faces and rounded edges in the plain colour `edge`. A face without a picture is plain too."""
        lo, hi = np.array((x0, y0, z0), float), np.array((x1, y1, z1), float)
        b = min(b, *(hi - lo) * 0.3)
        s = np.array([(x, y, z) for x in (0, 1) for y in (0, 1) for z in (0, 1)])
        full = lo + s * (hi - lo)
        v, n = np.repeat(full - (s * 2 - 1) * b, 3, 0), np.zeros((24, 3))
        for a in range(3):
            v[a::3, a] = full[:, a]
            n[a::3, a] = s[:, a] * 2 - 1
        edge = np.asarray(edge if edge is not None else SHEETS[front]["edge"] if front else (0.7, 0.7, 0.7), float)
        blank = np.tile(at("white" if slot == "packets" else "whiteware", [(0.5, 0.5)]), (24, 1))
        uv, c = blank.copy(), np.tile(edge, (24, 1))
        for axis, names in ((2, (back, front)), (0, (sides, sides)), (1, (None, top))):
            for side in (0, 1):
                name = names[side]
                if name is None:
                    continue
                k = [i * 3 + axis for i in range(8) if s[i][axis] == side]
                q = s[[i for i in range(8) if s[i][axis] == side]].astype(float)
                across = q[:, 0] if axis != 0 else q[:, 2]
                down = 1 - q[:, 1] if axis != 1 else q[:, 2]
                if (axis == 2 and side == 0) or (axis == 0 and side == 1):
                    across = 1 - across
                uv[k] = at(name, np.column_stack([across, down]))
                c[k] = edge if SHEETS[name]["group"] == "side" else 1.0
        faces = np.concatenate([BOX_FACES[i * 12:i * 12 + 4] for i in range(3)])
        bevels = np.concatenate([BOX_FACES[i * 12 + 4:i * 12 + 12] for i in range(3)] + [BOX_CORNERS])
        self.add(slot, v, faces, n, uv, c), self.add(slot, v, bevels, n, blank, edge)

    def turned(self, slot, profile, n=20, c=1.0, hard=35, name=None, across=(0.0, 1.0), start=0.0):
        """kit.lathe with a colour for each point of the profile, or with a picture round it whose middle looks along +z."""
        q0 = np.asarray(profile, float)
        c = np.asarray(c, float)
        rows = c.ndim == 2 and len(c) == len(q0)
        done = 0
        for q, qn in kit.smooth_runs(q0, hard):
            a = np.linspace(0, TAU, n + 1)
            ca, sa = -np.sin(a + start), -np.cos(a + start)       # starts at the back, runs to the left as seen from the front, so u grows to the right
            v = np.stack([q[:, None, 0] * ca, np.repeat(q[:, 1:], n + 1, 1), q[:, None, 0] * sa], -1)
            nn = np.stack([qn[:, None, 0] * ca, np.repeat(qn[:, 1:], n + 1, 1), qn[:, None, 0] * sa], -1)
            if name:
                t = (q[:, 1] - q0[:, 1].min()) / max(np.ptp(q0[:, 1]), 1e-9)
                uu, vv = np.meshgrid(across[0] + (across[1] - across[0]) * a / TAU, 1 - t)
                uv = at(name, np.stack([uu, vv], -1).reshape(-1, 2)).reshape(*uu.shape, 2)
            else:
                run = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(q, axis=0), axis=1))])
                uv = np.stack(np.broadcast_arrays(a[None, :] * max(q[:, 0].max(), 0.01), run[:, None]), -1)
            col = np.broadcast_to(c[done:done + len(q), None], (len(q), n + 1, 3)) if rows else c
            self.grid(slot, v, nn, uv, col)
            done += len(q) - 1

    def ball(self, slot, r, c, n=12, squash=1.0, rows=7, bump=0.0, seed=0, y=None):
        """A fruit: a ball that is not quite round. Stands on the ground unless y says where its middle is."""
        rng = np.random.default_rng(seed)
        a, t = np.linspace(0, TAU, n + 1), np.linspace(-math.pi / 2, math.pi / 2, rows + 1)
        k = 1 + bump * sum(np.sin(a[None] * f + rng.uniform(0, 6)) * np.cos(t[:, None] * g + rng.uniform(0, 6)) for f, g in ((1, 1), (2, 1), (3, 2))) / 2
        k[0], k[-1] = k[0].mean(), k[-1].mean()
        y = r * squash if y is None else y
        v = np.stack([r * k * np.cos(t)[:, None] * np.cos(a), y + r * squash * k * np.sin(t)[:, None], r * k * np.cos(t)[:, None] * np.sin(a)], -1)
        c = np.asarray(c, float)
        self.sheet(slot, v, None, np.broadcast_to(c[:, None] if c.ndim == 2 else c, v.shape))

    def cushion(self, slot, x0, y0, z0, x1, y1, z1, c=1.0, r=0.03, name=None, power=6.0, n=10):
        """A soft block: a box with edges as round as those of a cushion or a full sack."""
        t = np.linspace(-math.pi / 2, math.pi / 2, 2 * n + 1)
        f = lambda q: np.sign(q) * np.abs(q) ** (2 / power)
        lo, hi = np.array((x0, y0, z0), float), np.array((x1, y1, z1), float)
        for turned in (0, math.pi):                             # the front and the back, so that a print reads from left to right on both
            a = np.linspace(-math.pi / 2, math.pi / 2, 2 * n + 1) + turned
            x, y, z = f(np.cos(t))[:, None] * f(np.sin(a)), np.repeat(f(np.sin(t))[:, None], len(a), 1), f(np.cos(t))[:, None] * f(np.cos(a))
            across = -x if turned else x
            uv = None if name is None else at(name, np.stack([(across + 1) / 2, (1 - y) / 2], -1).reshape(-1, 2) * 0.96 + 0.02).reshape(*x.shape, 2)
            self.sheet(slot, (lo + hi) / 2 + np.stack([x, y, z], -1) * (hi - lo) / 2, uv, c, True)

    # ------------------------------------------------------------ furniture

    def shelf(self, slot, x0, x1, y, z0, z1, thick=0.018, c=1.0, lip=0.0):
        self.box(slot, x0, y - thick, z0, x1, y, z1, 0.002, c)
        if lip:
            self.box(slot, x0, y - thick - 0.012, z1, x1, y + lip, z1 + 0.012, 0.002, c)

    def glazing(self, x0, y0, z0, x1, y1, z1):
        """A pane of glass, thin along its shortest side."""
        self.box("glass", x0, y0, z0, x1, y1, z1, 0)


def at(name, uv):
    """A place on a picture (0 to 1, v runs down) as the UV that kit.write_glb wants."""
    x0, y0, x1, y1 = SHEETS[name]["box"]
    uv = np.asarray(uv, float)
    return np.column_stack([x0 + (x1 - x0) * uv[:, 0], -(y0 + (y1 - y0) * uv[:, 1])])


def some(r, group):
    return r.choice(GROUPS[group])


# ---------------------------------------------------------------- goods. Each gives a finished piece and its width, height and depth.

def piece(fn):
    """Remembers what it made: a shelf shows the same packet many times."""
    @functools.lru_cache(None)
    def made(*k):
        m = Mesh(f"{fn.__name__}{k}")
        size = fn(m, *k)
        return m, size
    return made


@piece
def carton(m, name, w, d):
    h = w / SHEETS[name]["aspect"]
    ends = name if SHEETS[name]["group"] == "appliance" else f"side{m.r.randrange(5)}" if SHEETS[name]["sheet"] == "inside_packets" else None
    m.printed(-w / 2, 0, -d / 2, w / 2, h, d / 2, name, name, ends, slot=SHEETS[name]["sheet"].removeprefix("inside_"))
    return w, h, d


@piece
def lying(m, name, w, h):
    """A pack that lies flat and shows its picture on top and its end to the customer."""
    d = w / SHEETS[name]["aspect"]
    m.printed(-w / 2, 0, -d / 2, w / 2, h, d / 2, None, None, None, name, SHEETS[name]["edge"], slot=SHEETS[name]["sheet"].removeprefix("inside_"))
    return w, h, d


@piece
def pillow(m, name, w, d):
    """A packet of foil: full in the middle, flat and crimped at both ends."""
    h = w / SHEETS[name]["aspect"]
    cols, rows = 9, 13
    x, y = np.meshgrid(np.linspace(0, 1, cols), np.linspace(0, 1, rows))
    full = np.maximum(np.sin(np.pi * x), 0) ** 0.45 * np.maximum(np.sin(np.pi * np.clip((y - 0.045) / 0.91, 0, 1)), 0) ** 0.5
    crease = 0.0022 * np.sin(x * 21 + m.r.uniform(0, 6)) * np.sin(y * 5 + m.r.uniform(0, 6)) + 0.0014 * np.sin((x + y) * 31)
    crimp = 0.0010 * np.sin(x * 60) * (full < 0.05)
    wide = w * (1 - 0.07 * np.sin(np.pi * y) ** 0.5)
    slot = SHEETS[name]["sheet"].removeprefix("inside_")
    for s in (1, -1):
        v = np.stack([(x - 0.5) * wide, y * h, s * (full * d / 2 + crease * full + 0.0006) + crimp], -1)
        uv = at(name, np.stack([x if s > 0 else 1 - x, 1 - y], -1).reshape(-1, 2)).reshape(rows, cols, 2)
        m.sheet(slot, v, uv, 1.0, s > 0)
    return w, h, d


@piece
def tin(m, name, r, h):
    steel = (0.55, 0.55, 0.54)
    m.turned("packets", [(r, 0.05 * h), (r, 0.95 * h)], 20, 1.0, name=name)
    m.lathe("steel", [(0, 0.004), (r * 0.94, 0.004), (r * 0.98, 0), (r * 1.02, 0.002), (r * 1.015, 0.05 * h), (r, 0.05 * h)], 20, steel)
    m.lathe("steel", [(r, 0.95 * h), (r * 1.015, 0.95 * h), (r * 1.02, h - 0.002), (r * 0.98, h), (r * 0.93, h - 0.004), (r * 0.70, h - 0.004), (r * 0.66, h - 0.003), (0, h - 0.004)], 20, steel)
    return 2.05 * r, h, 2.05 * r


@piece
def bottle(m, name, r, h, colour, cap, kind="pet", slot="gloss"):
    """kind: pet (soft drinks, water), sauce (glass with a long neck), oil (shoulders), pump (shampoo)."""
    a, b = {"pet": (0.36, 0.62), "sauce": (0.16, 0.50), "oil": (0.18, 0.62), "pump": (0.12, 0.70)}[kind]
    neck = {"pet": 0.36, "sauce": 0.40, "oil": 0.40, "pump": 0.42}[kind] * r
    shoulder = {"pet": 0.86, "sauce": 0.78, "oil": 0.86, "pump": 0.84}[kind]
    foot = [(0, 0.004), (r * 0.72, 0.004), (r * 0.92, 0.006), (r, 0.03 * h)]
    waist = [(r, a * h * 0.45), (r * 0.955, a * h * 0.55), (r * 0.955, a * h * 0.62), (r, a * h * 0.75)] if kind == "pet" else []
    t = np.linspace(0, 1, 7)
    top = [(neck + (r - neck) * (1 - s ** 1.8) ** (0.8 if kind == "pet" else 0.6), (b + 0.02 + (shoulder - b - 0.02) * s) * h) for s in t]
    body = [*foot, *waist, (r, a * h - 0.001), (r * 0.992, a * h), (r * 0.992, b * h), (r, b * h + 0.001), *top, (neck, 0.915 * h)]
    colour = np.asarray(colour, float)
    c = np.array([colour * (1.0 if y < 0.80 * h else 1.5) + (0 if y < 0.80 * h else 0.04) for _, y in body])       # empty above the liquid
    m.turned(slot, body, 18, np.clip(c, 0, 0.9), 40)
    m.turned("packets", [(r * 1.004, a * h), (r * 1.004, b * h)], 18, 1.0, name=name)
    m.lathe("satin", [(neck * 1.1, 0.915 * h), (neck * 1.18, 0.92 * h), (neck * 1.18, 0.985 * h), (neck * 1.05, h), (0, h)], 14, cap)
    if kind == "pump":
        m.box("satin", -neck * 0.4, h, -neck * 0.4, neck * 0.4, h * 1.05, neck * 1.9, 0.002, cap)
    return 2 * r, h, 2 * r


@piece
def jar(m, name, r, h, colour, cap):
    """A short jar with a wide lid: jam, sweets, balm."""
    m.turned("gloss", [(0, 0.003), (r * 0.9, 0.003), (r, 0.04 * h), (r, 0.72 * h), (r * 0.94, 0.80 * h), (r * 0.80, 0.84 * h)], 20, colour, 40)
    if name:
        m.turned("packets" if SHEETS[name]["sheet"] == "inside_packets" else "wares", [(r * 1.005, 0.16 * h), (r * 1.005, 0.64 * h)], 20, 1.0, name=name)
    m.lathe("satin", [(r * 0.86, 0.83 * h), (r * 0.90, 0.84 * h), (r * 0.90, 0.985 * h), (r * 0.86, h), (0, h)], 20, cap)
    return 2 * r, h, 2 * r


@piece
def tub(m, name, r, h):
    edge = SHEETS[name]["edge"]
    m.turned("packets", [(r * 0.86, 0.0), (r * 0.98, 0.84 * h)], 22, 1.0, name=name)
    m.lathe("satin", [(r, 0.82 * h), (r * 1.03, 0.84 * h), (r * 1.03, 0.97 * h), (r * 0.98, h), (r * 0.90, 0.98 * h), (0, 0.98 * h)], 22, edge)
    return 2.06 * r, h, 2.06 * r


@piece
def paint_tin(m, name, r, h, big):
    """A tin with a press lid, or a pail with a handle."""
    if big:
        m.turned("wares", [(r * 0.88, 0.06 * h), (r * 0.98, 0.86 * h)], 28, 1.0, name=name)
        m.lathe("satin", [(0, 0), (r * 0.87, 0), (r * 0.88, 0.06 * h)], 28, WHITE), m.lathe("satin", [(r * 0.98, 0.86 * h), (r * 1.03, 0.87 * h), (r * 1.03, 0.90 * h), (r, 0.91 * h), (r * 1.02, 0.93 * h), (r * 1.02, 0.985 * h), (r * 0.97, h), (r * 0.9, 0.985 * h), (0, 0.985 * h)], 28, WHITE)
        a = np.linspace(-0.2, math.pi + 0.2, 17)
        m.tube("steel", np.column_stack([r * 1.04 * np.cos(a), 0.80 * h - r * 0.62 * np.maximum(np.sin(a), -0.05), r * 0.78 * np.maximum(np.sin(a), 0) + 0.004]), 0.0022, 6, c=(0.5, 0.5, 0.5))
    else:
        m.turned("wares", [(r, 0.03 * h), (r, 0.95 * h)], 24, 1.0, name=name)
        m.lathe("steel", [(0, 0), (r, 0), (r * 1.015, 0.012 * h), (r, 0.03 * h)], 24, (0.55, 0.55, 0.54))
        m.lathe("steel", [(r, 0.95 * h), (r * 1.02, 0.96 * h), (r * 1.02, h), (r * 0.94, h), (r * 0.90, 0.965 * h), (r * 0.80, 0.965 * h), (r * 0.78, 0.985 * h), (0, 0.985 * h)], 24, (0.55, 0.55, 0.54))
    return 2.06 * r, h, 2.06 * r


@piece
def can(m, name, w, h, colour):
    """A flat plastic can for oil, with a grip beside its cap."""
    d = w * 0.42
    m.cushion("satin", -w / 2, 0, -d / 2, w / 2, 0.80 * h, d / 2, colour, power=9, n=6)
    m.box("satin", -w * 0.42, 0.78 * h, -d * 0.28, -w * 0.30, 0.93 * h, d * 0.28, 0.006, colour), m.box("satin", -w * 0.42, 0.90 * h, -d * 0.28, w * 0.14, 0.955 * h, d * 0.28, 0.006, colour), m.box("satin", w * 0.04, 0.78 * h, -d * 0.28, w * 0.14, 0.93 * h, d * 0.28, 0.006, colour)
    with m.at(w * 0.30, 0.78 * h, 0):
        m.lathe("satin", [(d * 0.24, 0), (d * 0.24, 0.06 * h), (d * 0.31, 0.07 * h), (d * 0.31, 0.19 * h), (d * 0.27, 0.205 * h), (0, 0.205 * h)], 14, shade(colour, 0.35))
    m.picture(name, -w * 0.40, 0.14 * h, w * 0.40, 0.14 * h + w * 0.8 / SHEETS[name]["aspect"], d / 2 + 0.0012)
    return w, h, d


@piece
def eggs(m, layers):
    """Trays of thirty eggs."""
    tray, g = (0.30, 0.27, 0.23), 0.048
    egg = Mesh("egg")
    t = np.linspace(-math.pi / 2, math.pi / 2, 8)
    egg.lathe("skin", [(0.0215 * math.cos(a) * (1 - 0.10 * math.sin(a)), 0.0285 * math.sin(a)) for a in t], 10, (0.62, 0.40, 0.24))
    for k in range(layers):
        y = k * 0.046
        xs, zs = np.meshgrid(np.linspace(-0.148, 0.148, 26), np.linspace(-0.125, 0.125, 22))
        hollow = 0.016 * np.cos(xs / g * TAU) * np.cos(zs / g * TAU + math.pi)
        m.sheet("matt", np.stack([xs, y + 0.018 + hollow * 0.8, zs], -1), None, tray, False), m.sheet("matt", np.stack([xs, y + 0.015 + hollow * 0.8, zs], -1), None, tray, True)
        if k == layers - 1:
            for i in range(6):
                for j in range(5):
                    if m.r.random() < 0.08:
                        continue
                    m.put(egg, -0.12 + i * g, y + 0.040, -0.096 + j * g, m.r.uniform(0, 6), m.r.uniform(-0.15, 0.15), size=m.r.uniform(0.94, 1.05), c=m.r.uniform(0.85, 1.25))
    return 0.30, layers * 0.046 + 0.04, 0.25


@piece
def folded(m, name, w, h, d):
    """Folded cloth: the fold looks to the front, the layers show at the sides."""
    n = 11
    t = np.linspace(-math.pi / 2, math.pi / 2, n)
    layers = max(1, round(h / 0.012))
    each = h / layers
    lean = [m.r.uniform(-0.004, 0.004) for _ in range(layers)]
    for k in range(layers):
        y = (k + 0.5) * each
        ring = [(-d / 2, y + each * 0.46)] + [(d / 2 - each / 2 + each * 0.5 * math.cos(a) + lean[k], y - each * 0.48 * math.sin(a)) for a in t] + [(-d / 2, y - each * 0.46)]
        z, yy = np.array(ring).T
        xs = np.linspace(-w / 2, w / 2, 5)
        v = np.stack([np.broadcast_to(xs, (len(z), 5)), np.repeat(yy[:, None], 5, 1), np.repeat(z[:, None], 5, 1)], -1)
        run = np.concatenate([[0], np.cumsum(np.hypot(np.diff(z), np.diff(yy)))])
        uv = at(name, np.stack(np.meshgrid(np.linspace(0.04, 0.04 + min(w / 0.5, 0.9), 5), np.clip(0.98 - run / 0.75, 0.02, 1)), -1).reshape(-1, 2)).reshape(len(z), 5, 2)
        c = 1.0 - 0.45 * (np.abs(yy - y) > each * 0.40)
        m.sheet("cloth", v, uv, np.repeat(np.repeat(c[:, None, None], 5, 1), 3, 2))
        for s in (-1, 1):                                      # the cut ends
            f = [(0, i, i + 1) for i in range(1, len(z) - 1)]
            m.add("cloth", np.column_stack([np.full(len(z), s * w / 2), yy, z]), f, np.tile((float(s), 0, 0), (len(z), 1)), at(name, np.column_stack([np.linspace(0.1, 0.9, len(z)), np.full(len(z), 0.5)])), 0.75)
    return w, h, d


@piece
def roll(m, name, r, long):
    """A roll of cloth or plastic that lies along x."""
    with m.at(0, r, 0, rz=math.pi / 2):
        a = np.linspace(0, TAU, 25)
        ys = np.linspace(-long / 2, long / 2, 5)
        wave = r * (1 + 0.02 * np.sin(a * 3))
        v = np.stack([np.repeat((wave * np.cos(a))[:, None], 5, 1), np.broadcast_to(ys, (25, 5)), np.repeat((wave * np.sin(a))[:, None], 5, 1)], -1)
        uv = at(name, np.stack(np.meshgrid(np.linspace(0.02, 0.98, 5), np.abs(np.mod(a / TAU * 1.6, 2) - 1) * 0.96 + 0.02), -1).reshape(-1, 2)).reshape(25, 5, 2)
        m.sheet("cloth", v, uv, 1.0, True)
        for s in (-1, 1):
            for k in range(6):                                  # the turns of the cloth and the card tube in the middle
                r0, r1 = r * (0.20 + 0.133 * k), r * (0.20 + 0.133 * (k + 1))
                ring = np.stack([np.stack([q * np.cos(a), np.full(25, s * (long / 2 + (0.0015 if e else -0.001))), q * np.sin(a)], -1) for q, e in ((r0, 0), (r1, 1))])
                m.grid("cloth", ring, np.broadcast_to((0, float(s), 0), ring.shape), at(name, np.tile((0.5, 0.4), (50, 1))).reshape(2, 25, 2), 0.7 + 0.12 * (k % 2))
            m.lathe("matt", [(0, s * (long / 2 - 0.004)), (r * 0.20, s * (long / 2 - 0.004))], 12, (0.10, 0.06, 0.035))
    return long, 2 * r, 2 * r


@functools.lru_cache(None)
def scan(name, part=None):
    """A scanned object. `part` picks one of its loose bodies, the largest first."""
    q = np.load(OUT / "scans" / f"{name}.npz")
    v, n, uv, f = (q[k].astype(float) for k in ("v", "n", "uv", "f"))
    f = f.astype(int)
    if part is not None:
        from scipy.sparse import coo_matrix
        from scipy.sparse.csgraph import connected_components
        _, same = np.unique(v.round(4), axis=0, return_inverse=True)
        links = coo_matrix((np.ones(len(f) * 2), (np.concatenate([same[f[:, 0]], same[f[:, 0]]]), np.concatenate([same[f[:, 1]], same[f[:, 2]]]))), shape=(same.max() + 1,) * 2)
        body = connected_components(links, False)[1][same]
        sizes = np.bincount(body[f[:, 0]])
        f = f[body[f[:, 0]] == np.argsort(-sizes)[part]]
        used, back = np.unique(f, return_inverse=True)
        v, n, uv, f = v[used], n[used], uv[used], back.reshape(-1, 3)
        lo, hi = v.min(0), v.max(0)
        v = v - ((lo[0] + hi[0]) / 2, lo[1], (lo[2] + hi[2]) / 2)
    m = Mesh(f"scan {name} {part}")
    m.add("things", v, f, unit(n), at(name, np.clip(uv, 0.004, 0.996)))
    return m, tuple(np.ptp(v, axis=0))


# ---------------------------------------------------------------- filling

def fill(m, x0, x1, y, z0, z1, room, choose, gap=0.06, tip=0.03, deep=3):
    """Goods on one shelf, from x0 to x1, their fronts near z1. choose(r, room) gives (piece, size, how many side by side, how high a stack).

    Shopkeepers stand the same thing side by side and one behind the other; what is sold leaves holes in the front row.
    """
    r = m.r
    x = x0 + r.uniform(0.0, 0.02)
    while x < x1 - 0.03:
        if r.random() < gap:
            x += r.uniform(0.04, 0.14)
            continue
        got = choose(r, room)
        if not got:                                             # does not go under this board
            x += 0.02
            continue
        thing, (w, h, d), many, high = got
        if w > x1 - x0:
            continue
        high = max(1, min(high, int(room / h)))
        for _ in range(many):
            if x + w > x1:
                break
            rows = max(1, min(deep, int((z1 - z0 + 0.01) / d)))
            gone = r.choice([0, 0, 0, 0, 1]) if rows > 1 else 0      # the front one is sold
            for k in range(gone, rows):
                stack = high if k > gone else r.randint(max(1, high - 2), high)
                front = z1 - d / 2 - k * d - r.uniform(0.002, 0.014)
                for e in range(stack):
                    if e == 0 and stack == 1 and k == gone and h > 1.3 * w and h < room * 0.9 and h > 0.10 and h + 0.04 < z1 - z0 and r.random() < tip:
                        m.put(thing, x + w / 2, y + d / 2 + 0.001, max(front - d * 0.2, z0 + h + 0.01), r.uniform(-0.5, 0.5), -math.pi / 2)        # fallen on its back
                        continue
                    m.put(thing, x + w / 2 + r.uniform(-0.002, 0.002), y + e * h, front + r.uniform(-0.002, 0.002) * e, r.gauss(0, 0.045))
            x += w + r.uniform(0.001, 0.006)
        x += r.uniform(0.0, 0.02)


def heap(m, x0, x1, z0, z1, y, high, pieces, count, size=(0.9, 1.1), spread=1.0, turn=TAU):
    """A pile of loose things: each comes to rest on those below it, highest in the middle."""
    r = m.r
    cell = 0.012
    nx, nz = max(int((x1 - x0) / cell), 1), max(int((z1 - z0) / cell), 1)
    top = np.zeros((nx, nz))
    for _ in range(count):
        thing, (w, h, d) = r.choice(pieces)
        s = r.uniform(*size)
        half = max(min(w, d), 0.02) * s * 0.42
        best = None
        for _ in range(4):                                      # of a few places the lowest
            x, z = r.uniform(x0 + half, x1 - half), r.uniform(z0 + half, z1 - half)
            a0, a1, b0, b1 = int((x - half - x0) / cell), int((x + half - x0) / cell) + 1, int((z - half - z0) / cell), int((z + half - z0) / cell) + 1
            level = top[max(a0, 0):a1, max(b0, 0):b1].mean()
            dome = high * (1 - spread * 0.55 * max(abs(2 * (x - x0) / (x1 - x0) - 1), abs(2 * (z - z0) / (z1 - z0) - 1)) ** 2)
            if level + h * s * 0.4 < dome and (best is None or level < best[0]):
                best = level, x, z, a0, a1, b0, b1
        if best is None:
            continue
        level, x, z, a0, a1, b0, b1 = best
        tilt = r.uniform(-0.6, 0.6)
        m.put(thing, x, y + level + 0.12 * h * s * abs(tilt), z, r.uniform(0, TAU) if turn == TAU else r.uniform(-turn, turn), tilt, r.uniform(-0.6, 0.6) if turn == TAU else 0, s, r.uniform(0.88, 1.08))
        top[max(a0, 0):a1, max(b0, 0):b1] = level + h * s * 0.72
