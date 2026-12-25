"""The modelled parts of the street: walls, gates, poles, signs, stalls and landmarks.

  uv run python unreal/street.py --textures                          gets the surfaces that game/assets/textures does not have
  blender -b -P unreal/street.py -- [part of a name ...]             makes data/work/unreal/street/<Name>.glb and street.json

Everything here is written in the axes of the parts: metres, x along the wall, y up, +z towards the street. The names are those of the
list in Street.h. The origin is on the ground in the middle of a part, except where the part says something else.

Sizes come from: CEB standard 044-1 (reinforced poles) and 140-2 (prestressed poles) for the poles, Gazette 1940/21 of 2015 (Motor
Traffic signs) for the road signs, and the Daily News of 30 April 2003 for the clock tower. The rest is estimated.
"""
import functools
import json
import math
import random
import re
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "data" / "work" / "unreal" / "street"
TEXTURES = ROOT / "data" / "work" / "unreal" / "textures"
HAVEN = ROOT / "data" / "work" / "polyhaven"
FONT = ROOT / "game" / "assets" / "fonts" / "Yaldevi_wght.ttf"
HEADER = ROOT / "unreal" / "Source" / "OrbitCore" / "Public" / "OrbitCore" / "Street.h"
TAU = math.tau

EXTRA_TEXTURES = ("interlocking_concrete_pavers", "concrete_moss", "damp_sand", "gravel_floor", "wood_planks_grey", "hessian_230", "large_red_bricks",
                  "rusty_metal_02")


def slot(texture=None, metres=1.0, tint=False, rough=0.8, metal=0.0, colour=(1, 1, 1), **more):
    """`mean` is the linear colour a textured slot has on average (without it the texture stays as it is); street.json turns it into a
    `colour` that multiplies the texture. `worn` names the surface that shows through where the part is worn."""
    return dict(texture=texture, metres=metres, tint=tint, roughness=rough, metalness=metal, colour=list(colour), **more)


SLOTS = {
    "plaster": slot("plastered_wall_04", 2.2, True, 0.9, mean=(0.86, 0.86, 0.86), worn="worn_mossy_plasterwall"),
    "plaster_mossy": slot("worn_mossy_plasterwall", 2.0, True, 0.95, mean=(0.42, 0.42, 0.42)),
    "block": slot("concrete_block_wall", 1.6, True, 0.95, mean=(0.27, 0.265, 0.255), worn="concrete_moss"),
    "concrete": slot("dirty_concrete", 1.6, True, 0.9, mean=(0.40, 0.39, 0.37), worn="concrete_moss"),
    "concrete_mossy": slot("concrete_moss", 1.8, True, 0.95, mean=(0.20, 0.20, 0.20)),
    "pavers": slot("dirty_concrete", 1.1, True, 0.9, mean=(0.34, 0.33, 0.31)),
    "brick": slot("large_red_bricks", 1.4, False, 0.95),
    "wood": slot("wood_planks_grey", 1.5, True, 0.85, mean=(0.24, 0.20, 0.155)),
    "sand": slot("damp_sand", 1.2, False, 1.0),
    "aggregate": slot("gravel_floor", 1.0, False, 0.95),
    "mud": slot("brown_mud_02", 1.4, False, 0.55),
    "water": slot(rough=0.08, colour=(0.018, 0.02, 0.014)),
    "sacking": slot("hessian_230", 0.35, True, 0.95, mean=(0.62, 0.60, 0.55)),
    "asphalt": slot("asphalt_04", 2.0, False, 0.9),
    "corrugated": slot("worn_corrugated_iron", 1.2, True, 0.6, 0.3, mean=(0.62, 0.62, 0.62)),
    "gate_paint": slot(tint=True, rough=0.42, worn="rusty_metal"),
    "paint": slot(tint=True, rough=0.55),
    "road_white": slot(rough=0.75, colour=(0.62, 0.61, 0.57), worn="dirty_concrete"),
    "road_black": slot(rough=0.8, colour=(0.018, 0.018, 0.018), worn="dirty_concrete"),
    "zinc": slot(rough=0.42, metal=0.85, colour=(0.52, 0.54, 0.55), worn="rusty_metal"),
    "rust": slot("rusty_metal", 1.0, False, 0.85, 0.2),
    "steel_dark": slot(rough=0.5, metal=0.6, colour=(0.05, 0.05, 0.055), worn="rusty_metal"),
    "white": slot(rough=0.5, colour=(0.74, 0.73, 0.69)),
    "black": slot(rough=0.55, colour=(0.012, 0.012, 0.012)),
    "rubber": slot(rough=0.9, colour=(0.02, 0.02, 0.02)),
    "porcelain": slot(rough=0.18, colour=(0.085, 0.028, 0.014)),
    "porcelain_white": slot(rough=0.2, colour=(0.68, 0.66, 0.6)),
    "grey_paint": slot(rough=0.5, colour=(0.21, 0.23, 0.225), worn="rusty_metal"),
    "red": slot(rough=0.4, colour=(0.46, 0.012, 0.012), worn="rusty_metal"),
    "stop_blue": slot(rough=0.45, colour=(0.012, 0.075, 0.33), worn="rusty_metal"),
    "sign_yellow": slot(rough=0.38, colour=(0.80, 0.42, 0.006)),
    "sign_black": slot(rough=0.45, colour=(0.012, 0.012, 0.012)),
    "sign_white": slot(rough=0.38, colour=(0.78, 0.78, 0.76)),
    "sign_red": slot(rough=0.38, colour=(0.56, 0.01, 0.014)),
    "sign_blue": slot(rough=0.38, colour=(0.006, 0.075, 0.36)),
    "glass": slot(rough=0.05, colour=(0.75, 0.8, 0.8), opacity=0.18),
    "glass_dark": slot(rough=0.08, colour=(0.012, 0.016, 0.018)),
    "lamp_sodium": slot(rough=0.15, colour=(0.75, 0.62, 0.42), light=[1.0, 0.43, 0.09]),
    "lamp_led": slot(rough=0.2, colour=(0.85, 0.85, 0.8), light=[0.86, 0.92, 1.0]),
    "lamp_globe": slot(rough=0.35, colour=(0.8, 0.79, 0.74), light=[1.0, 0.78, 0.5]),
    "signal_lens": slot(tint=True, rough=0.25, light=[1, 1, 1], lamp="signal"),
    "clock_dial": slot(rough=0.5, colour=(0.70, 0.67, 0.56), light=[1.0, 0.9, 0.7]),
    "tower_orange": slot("plastered_wall_04", 2.0, False, 0.9, mean=(0.60, 0.17, 0.06)),
    "tower_cream": slot("plastered_wall_04", 2.2, False, 0.9, mean=(0.72, 0.66, 0.50)),
    "whitewash": slot("plastered_wall_04", 2.4, False, 0.85, mean=(0.80, 0.80, 0.77), worn="worn_mossy_plasterwall"),
    "gold": slot(rough=0.32, metal=0.7, colour=(0.80, 0.45, 0.10)),
    "robe": slot(rough=0.5, colour=(0.78, 0.76, 0.68)),
    "cloth": slot(tint=True, rough=0.9, two_sided=True),
    "cloth_white": slot(rough=0.9, colour=(0.72, 0.70, 0.64), two_sided=True),
    "flag_blue": slot(rough=0.85, colour=(0.012, 0.05, 0.42), two_sided=True),
    "flag_yellow": slot(rough=0.85, colour=(0.80, 0.50, 0.01), two_sided=True),
    "flag_red": slot(rough=0.85, colour=(0.60, 0.012, 0.014), two_sided=True),
    "flag_white": slot(rough=0.85, colour=(0.78, 0.77, 0.73), two_sided=True),
    "flag_orange": slot(rough=0.85, colour=(0.76, 0.17, 0.01), two_sided=True),
    "king_coconut": slot(rough=0.5, colour=(0.56, 0.19, 0.015)),
    "coconut_green": slot(rough=0.55, colour=(0.13, 0.17, 0.03)),
    "fruit_orange": slot(rough=0.5, colour=(0.72, 0.24, 0.012)),
    "fruit_yellow": slot(rough=0.5, colour=(0.75, 0.48, 0.03)),
    "fruit_green": slot(rough=0.5, colour=(0.12, 0.24, 0.02)),
    "fruit_red": slot(rough=0.35, colour=(0.38, 0.02, 0.015)),
    "fruit_brown": slot(rough=0.7, colour=(0.16, 0.07, 0.028)),
    "leaf": slot(rough=0.6, colour=(0.05, 0.12, 0.015), two_sided=True),
    "paper": slot(rough=0.8, colour=(0.70, 0.68, 0.62), two_sided=True),
    "card": slot(rough=0.9, colour=(0.30, 0.18, 0.09), two_sided=True),
    "stainless": slot(rough=0.28, metal=0.95, colour=(0.60, 0.60, 0.58)),
    "gas_blue": slot(rough=0.4, colour=(0.012, 0.06, 0.34), worn="rusty_metal"),
    "gas_yellow": slot(rough=0.4, colour=(0.78, 0.40, 0.01), worn="rusty_metal"),
}


def fetch():
    import urllib.request

    def get(url):
        return urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "asset-tool/1.0"}), timeout=120).read()

    for name in EXTRA_TEXTURES:
        out = TEXTURES / name
        out.mkdir(parents=True, exist_ok=True)
        files = json.loads(get(f"https://api.polyhaven.com/files/{name}"))
        for key, short in (("Diffuse", "diff"), ("nor_gl", "nor"), ("arm", "arm")):
            if not (out / f"{short}.jpg").exists():
                (out / f"{short}.jpg").write_bytes(get(files[key]["2k"]["jpg"]["url"]))
        print(name)


if "--textures" in sys.argv:
    fetch()
    sys.exit()

import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix, Vector, noise  # noqa: E402

PARTS = {}


def part(f):
    PARTS[f.__name__] = f
    return f


def lengthways(f):
    """Turns a part so that it runs along z and what faced +z faces +x."""
    @functools.wraps(f)
    def turned():
        return Model().put(f(), yaw=-math.pi / 2)
    return turned


def move(x=0.0, y=0.0, z=0.0, yaw=0.0, pitch=0.0, roll=0.0, size=1.0):
    """yaw turns x towards z and pitch y towards z, as in Parts.h. roll turns x towards y and is applied first."""
    s = size if isinstance(size, tuple) else (size,) * 3
    c, n = math.cos(yaw), math.sin(yaw)
    turn = Matrix(((c, 0, -n, 0), (0, 1, 0, 0), (n, 0, c, 0), (0, 0, 0, 1)))
    c, n = math.cos(pitch), math.sin(pitch)
    tip = Matrix(((1, 0, 0, 0), (0, c, -n, 0), (0, n, c, 0), (0, 0, 0, 1)))
    c, n = math.cos(roll), math.sin(roll)
    lean = Matrix(((c, -n, 0, 0), (n, c, 0, 0), (0, 0, 1, 0), (0, 0, 0, 1)))
    return Matrix.Translation((x, y, z)) @ turn @ tip @ lean @ Matrix.Diagonal((*s, 1))


def _inside_out(verts, faces):
    """Whether a closed shape shows its inside."""
    edges, volume = {}, 0.0
    for f in faces:
        a = verts[f[0]]
        for i, j in zip(f, (*f[1:], f[0])):
            edges[min(i, j), max(i, j)] = edges.get((min(i, j), max(i, j)), 0) + 1
        for i, j in zip(f[1:], f[2:]):
            b, c = verts[i], verts[j]
            volume += a[0] * (b[1] * c[2] - b[2] * c[1]) + a[1] * (b[2] * c[0] - b[0] * c[2]) + a[2] * (b[0] * c[1] - b[1] * c[0])
    return volume < 0 and all(n == 2 for n in edges.values())


class Model:
    """Faces with a slot each, in the axes of the part."""

    def __init__(self):
        self.v, self.f, self.s, self.uv = [], [], [], []

    def add(self, verts, faces, what, uv=None):
        n = len(self.v)
        if _inside_out(verts, faces):
            faces = [f[::-1] for f in faces]
            uv = [u[::-1] for u in uv] if uv else None
        self.v += [tuple(p) for p in verts]
        for k, f in enumerate(faces):
            self.f.append(tuple(n + i for i in f))
            self.s.append(what)
            self.uv.append(uv[k] if uv else None)

    def put(self, other, m=None, **where):
        m = m or move(**where)
        n = len(self.v)
        self.v += [tuple(m @ Vector(p)) for p in other.v]
        flip = m.determinant() < 0
        self.f += [tuple(n + i for i in (reversed(f) if flip else f)) for f in other.f]
        self.s += other.s
        self.uv += [tuple(reversed(u)) if flip and u else u for u in other.uv]
        return self

    def box(self, x0, y0, z0, x1, y1, z1, what, bevel=0.006):
        """A box with its edges cut off."""
        lo, hi = (min(x0, x1), min(y0, y1), min(z0, z1)), (max(x0, x1), max(y0, y1), max(z0, z1))
        b = min(bevel, 0.45 * min(h - l for l, h in zip(lo, hi)))
        verts, at = [], {}
        for i in range(8):
            side = [i >> k & 1 for k in range(3)]
            for axis in range(3):                                # one point for each face that meets in this corner
                p = [(hi if side[k] else lo)[k] + (0 if k == axis else (-b if side[k] else b)) for k in range(3)]
                at[i, axis] = len(verts)
                verts.append(p)
        faces = []
        for axis in range(3):
            u, w = (axis + 1) % 3, (axis + 2) % 3
            for s in (0, 1):
                q = [(s << axis) | (a << u) | (c << w) for a, c in ((0, 0), (1, 0), (1, 1), (0, 1))]
                f = [at[i, axis] for i in q]
                faces.append(f if s else f[::-1])
            for a, c in ((0, 0), (1, 0), (1, 1), (0, 1)):        # the edge along this axis
                i, j = (a << u) | (c << w), (1 << axis) | (a << u) | (c << w)
                f = [at[i, u], at[j, u], at[j, w], at[i, w]]
                faces.append(f if a == c else f[::-1])
        for i in range(8):
            f = [at[i, 0], at[i, 1], at[i, 2]]
            faces.append(f if bin(i).count("1") % 2 else f[::-1])
        self.add(verts, faces, what)
        return self

    def rough(self, x0, y0, z0, x1, y1, z1, what, step=0.05, round_=0.012, amp=0.004, chip=0.0, seed=0.0, fine=5.0):
        """A cast or worn block: rounded edges, an uneven face and, with `chip`, pieces broken off its edges."""
        lo, hi = Vector((x0, y0, z0)), Vector((x1, y1, z1))
        n = [max(2, min(60, round((hi[k] - lo[k]) / step))) for k in range(3)]
        verts, at, faces = [], {}, []

        def vert(i):
            if i not in at:
                p = Vector([lo[k] + (hi[k] - lo[k]) * i[k] / n[k] for k in range(3)])
                r = min(round_, 0.45 * min(hi[k] - lo[k] for k in range(3)))
                core = Vector([min(max(p[k], lo[k] + r), hi[k] - r) for k in range(3)])
                d = p - core
                if d.length > 1e-9:
                    out = d.normalized()
                    edge = sum(1 for k in range(3) if abs(d[k]) > 1e-9)
                    q = core + out * r
                else:
                    out, edge, q = Vector((0, 1, 0)), 0, p
                where = p * fine + Vector((seed * 7.3, seed * 3.1, seed * 5.7))
                q += out * (noise.noise(where) * amp)
                if chip and edge >= 2:
                    q -= out * max(0.0, noise.noise(where * 1.7 + Vector((9, 4, 2))) - 0.18) * chip * 2.2
                at[i] = len(verts)
                verts.append(q)
            return at[i]

        for axis in range(3):
            u, w = (axis + 1) % 3, (axis + 2) % 3
            for s in (0, n[axis]):
                for a in range(n[u]):
                    for c in range(n[w]):
                        f = []
                        for da, dc in ((0, 0), (1, 0), (1, 1), (0, 1)):
                            i = [0, 0, 0]
                            i[axis], i[u], i[w] = s, a + da, c + dc
                            f.append(vert(tuple(i)))
                        faces.append(f if s else f[::-1])
        self.add(verts, faces, what)
        return self

    def tube(self, a, b, r0, r1, what, n=12, bevel=0.0):
        """A round bar from a to b."""
        a, b = Vector(a), Vector(b)
        d = (b - a).normalized()
        u = d.cross(Vector((0, 0, 1)) if abs(d.z) < 0.9 else Vector((1, 0, 0))).normalized()
        w = d.cross(u)
        rings = [(a, r0), (b, r1)]
        if bevel:
            rings = [(a, r0 - bevel), (a + d * bevel, r0), (b - d * bevel, r1), (b, r1 - bevel)]
        verts = [c + (u * math.cos(TAU * k / n) + w * math.sin(TAU * k / n)) * r for c, r in rings for k in range(n)]
        faces = [[j * n + k, j * n + (k + 1) % n, (j + 1) * n + (k + 1) % n, (j + 1) * n + k] for j in range(len(rings) - 1) for k in range(n)]
        faces += [list(range(n))[::-1], [(len(rings) - 1) * n + k for k in range(n)]]
        self.add(verts, faces, what)
        return self

    def bent(self, points, r, what, n=8, flat=None):
        """A round bar along a line of points. `flat` squeezes it to a strip of that thickness."""
        p = [Vector(q) for q in points]
        verts = []
        last = None
        for i, c in enumerate(p):
            d = (p[min(i + 1, len(p) - 1)] - p[max(i - 1, 0)]).normalized()
            u = last - d * last.dot(d) if last else d.cross(Vector((0, 0, 1)) if abs(d.z) < 0.9 else Vector((0, 1, 0)))
            u.normalize()
            last = u
            w = d.cross(u)
            verts += [c + u * math.cos(TAU * k / n) * r + w * math.sin(TAU * k / n) * (flat or r) for k in range(n)]
        m = len(p)
        faces = [[j * n + k, j * n + (k + 1) % n, (j + 1) * n + (k + 1) % n, (j + 1) * n + k] for j in range(m - 1) for k in range(n)]
        faces += [list(range(n))[::-1], [(m - 1) * n + k for k in range(n)]]
        self.add(verts, faces, what)
        return self

    def lathe(self, profile, what, n=24, x=0.0, y=0.0, z=0.0):
        """Turns a line of (radius, height) round the upright axis."""
        verts, faces, rows = [], [], []
        for r, h in profile:
            if r < 1e-6:
                rows.append([len(verts)] * n)
                verts.append((x, y + h, z))
            else:
                rows.append([len(verts) + k for k in range(n)])
                verts += [(x + r * math.cos(TAU * k / n), y + h, z - r * math.sin(TAU * k / n)) for k in range(n)]
        for a, b in zip(rows, rows[1:]):
            for k in range(n):
                f = [a[k], a[(k + 1) % n], b[(k + 1) % n], b[k]]
                f = list(dict.fromkeys(f))
                if len(f) > 2:
                    faces.append(f)
        self.add(verts, faces, what)
        return self

    def plate(self, outline, z0, z1, what):
        """A flat shape in x and y with a thickness."""
        n = len(outline)
        if sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(outline, outline[1:] + outline[:1])) < 0:
            outline = outline[::-1]
        verts = [(x, y, z0) for x, y in outline] + [(x, y, z1) for x, y in outline]
        faces = [list(range(n))[::-1], list(range(n, 2 * n))] + [[k, (k + 1) % n, n + (k + 1) % n, n + k] for k in range(n)]
        self.add(verts, faces, what)
        return self

    def along(self, outline, x0, x1, what):
        """A profile of (z, y) pulled along x."""
        if sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(outline, outline[1:] + outline[:1])) < 0:
            outline = outline[::-1]
        n = len(outline)
        verts = [(x0, y, z) for z, y in outline] + [(x1, y, z) for z, y in outline]
        faces = [list(range(n)), list(range(n, 2 * n))[::-1]] + [[(k + 1) % n, k, n + k, n + (k + 1) % n] for k in range(n)]
        self.add(verts, faces, what)
        return self

    def sheet(self, f, nu, nv, what, thick=0.0):
        """A curved sheet: f(u, v) gives a point, u and v from 0 to 1."""
        verts = [Vector(f(i / nu, j / nv)) for j in range(nv + 1) for i in range(nu + 1)]
        w = nu + 1
        faces = [[j * w + i, j * w + i + 1, (j + 1) * w + i + 1, (j + 1) * w + i] for j in range(nv) for i in range(nu)]
        if thick:
            normals = [Vector((0, 0, 0)) for _ in verts]
            for q in faces:
                d = (verts[q[2]] - verts[q[0]]).cross(verts[q[3]] - verts[q[1]])
                for i in q:
                    normals[i] += d
            m = len(verts)
            verts += [p - n.normalized() * thick for p, n in zip(verts, normals)]
            rim = [(j * w, (j + 1) * w) for j in range(nv)] + [((j + 1) * w + nu, j * w + nu) for j in range(nv)]
            rim += [(i + 1, i) for i in range(nu)] + [(nv * w + i, nv * w + i + 1) for i in range(nu)]
            faces += [[i + m for i in reversed(q)] for q in faces] + [[a, b, b + m, a + m] for a, b in rim]
        self.add(verts, faces, what)
        return self

    def ball(self, x, y, z, r, what, n=12, squash=1.0):
        return self.lathe([(0, -r * squash)] + [(r * math.cos(a), r * squash * math.sin(a)) for a in [math.pi * (k / (n // 2) - 0.5) for k in range(1, n // 2)]]
                          + [(0, r * squash)], what, n, x, y, z)


# Poly Haven models

_found = {}


def haven(name, slots=None, keep=1.0):
    """A scanned object from Poly Haven. Its own pictures become textures of the same name; `slots` replaces materials by ours, `keep` is the share of its triangles that stays."""
    if name in _found:
        return _found[name]
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=str(HAVEN / name / f"{name}.gltf"))
    bpy.context.view_layer.update()
    m, new = Model(), [o for o in bpy.data.objects if o not in before]
    for o in new:
        if o.type != "MESH":
            continue
        if keep < 1:
            o.modifiers.new("lighter", "DECIMATE").ratio = keep
        bpy.context.view_layer.update()
        mesh, w = o.evaluated_get(bpy.context.evaluated_depsgraph_get()).data, o.matrix_world
        n = len(m.v)
        m.v += [(q.x, q.z, -q.y) for q in (w @ v.co for v in mesh.vertices)]
        layer = mesh.uv_layers.active.data
        for p in mesh.polygons:
            m.f.append(tuple(n + i for i in p.vertices))
            own = mesh.materials[p.material_index].name.split(".0")[0] if mesh.materials else name
            m.s.append((slots or {}).get(own, f"scan_{name.lower()}"))
            m.uv.append(tuple(tuple(layer[i].uv) for i in p.loop_indices))
    for o in new:
        bpy.data.objects.remove(o)
    if f"scan_{name.lower()}" in m.s:
        out = TEXTURES / name
        out.mkdir(parents=True, exist_ok=True)
        for key, short in (("_diff_", "diff"), ("_nor_gl_", "nor"), ("_arm_", "arm")):
            files = sorted((HAVEN / name / "textures").glob(f"*{key}*"), key=lambda f: len(f.name))
            shutil.copy(files[0], out / f"{short}.jpg")
        SLOTS[f"scan_{name.lower()}"] = slot(name, 0, False, 0.7, own_uv=True)
    _found[name] = m
    return m


# Output

def finish(name, m):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata([(x, -z, y) for x, y, z in m.v], [], m.f)
    used = list(dict.fromkeys(m.s))
    for s in used:
        mat = bpy.data.materials.get(s) or bpy.data.materials.new(s)
        mat.use_nodes = True
        mat.use_backface_culling = not SLOTS[s].get("two_sided")
        b = mat.node_tree.nodes["Principled BSDF"]
        b.inputs["Base Color"].default_value = (*[min(c, 1.0) for c in SLOTS[s]["colour"]], 1)
        b.inputs["Roughness"].default_value = SLOTS[s]["roughness"]
        b.inputs["Metallic"].default_value = SLOTS[s]["metalness"]
        mesh.materials.append(mat)
    layer = mesh.uv_layers.new(name="UVMap").data
    for p, s, uv in zip(mesh.polygons, m.s, m.uv):
        p.material_index = used.index(s)
        n = p.normal
        axis = max(range(3), key=lambda k: abs(n[k]))
        for k, i in enumerate(p.loop_indices):
            if uv:
                layer[i].uv = uv[k]
            else:
                x, z, y = mesh.vertices[mesh.loops[i].vertex_index].co
                layer[i].uv = (-z if axis == 0 else x, -z if axis == 2 else y)
    mesh.shade_smooth()
    mesh.set_sharp_from_angle(angle=math.radians(42))
    mesh.validate()
    o = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(o)
    bpy.ops.object.select_all(action="DESELECT")
    o.select_set(True)
    bpy.context.view_layer.objects.active = o
    weigh = o.modifiers.new("weigh", "WEIGHTED_NORMAL")
    weigh.keep_sharp = True
    bpy.ops.export_scene.gltf(filepath=str(OUT / f"{name}.glb"), export_format="GLB", use_selection=True, export_apply=True, export_yup=True)
    bpy.data.objects.remove(o)
    lo = [round(min(p[k] for p in m.v), 3) for k in range(3)]
    hi = [round(max(p[k] for p in m.v), 3) for k in range(3)]
    return dict(slots=used, min=lo, max=hi, triangles=sum(len(f) - 2 for f in m.f))


def names():
    """The parts and which of their axes the rules stretch, from the list in Street.h: X(Name, "xy")."""
    return re.findall(r'^\s*X\((\w+),\s*"(\w*)"\)', HEADER.read_text(), re.M)


# Walls. The body and the coping are pulled to their length and height; pillars and end pieces hide the joints.

@part
def WallPlaster():
    return Model().box(-0.5, 0, -0.075, 0.5, 1, 0.075, "plaster", 0.004)


@part
def WallBlock():
    return Model().box(-0.5, 0, -0.075, 0.5, 1, 0.075, "block", 0.004)


@part
def WallPlinth():
    """The thicker foot of a wall, green and black from the rain that splashes up. Its top slopes."""
    return Model().along([(-0.105, -0.8), (0.105, -0.8), (0.105, 0.20), (0.078, 0.245), (-0.078, 0.245), (-0.105, 0.20)], -0.5, 0.5, "plaster_mossy")


@part
def WallCoping():
    return Model().along([(-0.125, 0.0), (-0.115, 0.0), (-0.105, 0.012), (-0.095, 0.0), (0.095, 0.0), (0.105, 0.012), (0.115, 0.0), (0.125, 0.0), (0.125, 0.052),
                          (0.115, 0.062), (0.0, 0.074), (-0.115, 0.062), (-0.125, 0.052)], -0.5, 0.5, "concrete")


@part
def WallCopingRidge():
    """A coping with two slopes, as on older walls."""
    return Model().along([(-0.13, 0.0), (0.13, 0.0), (0.13, 0.03), (0.02, 0.105), (-0.02, 0.105), (-0.13, 0.03)], -0.5, 0.5, "plaster_mossy")


@part
def WallBroken():
    """A wall end of 0.9 m whose top corner has come down. The blocks show where the plaster fell off."""
    rng = random.Random(4)
    top = [(0.45, 1.0), (0.13, 1.0), (0.10, 0.965), (0.02, 0.955), (-0.01, 0.90), (-0.12, 0.885), (-0.14, 0.80), (-0.25, 0.79), (-0.27, 0.70), (-0.36, 0.685), (-0.39, 0.61), (-0.45, 0.60)]
    m = Model().plate([(-0.45, 0), (0.45, 0)] + top, -0.058, 0.058, "block")
    skin = [(x + (0.05 if x < 0.44 else 0) + rng.uniform(-0.015, 0.02), y - 0.05 - rng.uniform(0, 0.05) if x < 0.3 else y) for x, y in top]
    for z0, z1 in ((0.058, 0.076), (-0.076, -0.058)):
        m.plate([(-0.45, 0), (0.45, 0)] + skin[:-1] + [(-0.36, 0.54), (-0.45, 0.50)], z0, z1, "plaster")
    return m


def _grille_block(m, x, y, s, kind):
    """One cast screen block with holes that go right through."""
    t, d = 0.022, 0.045
    m.box(x, y, -d, x + s, y + t, d, "concrete", 0.003).box(x, y + s - t, -d, x + s, y + s, d, "concrete", 0.003)
    m.box(x, y, -d, x + t, y + s, d, "concrete", 0.003).box(x + s - t, y, -d, x + s, y + s, d, "concrete", 0.003)
    c, h = (x + s / 2, y + s / 2), s / 2 - t * 0.5
    if kind == "leaf":                                           # four leaves that meet in the middle
        for k in range(4):
            a = math.pi / 4 + k * math.pi / 2
            tip = (c[0] + math.cos(a) * h * 1.30, c[1] + math.sin(a) * h * 1.30)
            for side in (-1, 1):
                line = []
                for i in range(9):
                    u = i / 8
                    bulge = math.sin(math.pi * u) * h * 0.36 * side
                    line.append((c[0] + (tip[0] - c[0]) * u - math.sin(a) * bulge, c[1] + (tip[1] - c[1]) * u + math.cos(a) * bulge))
                _band(m, line, 0.016, d * 0.8)
    else:                                                        # a ring in a diamond
        _band(m, [(c[0] + math.cos(TAU * i / 20) * h * 0.52, c[1] + math.sin(TAU * i / 20) * h * 0.52) for i in range(21)], 0.018, d * 0.8)
        for k in range(4):
            a = k * math.pi / 2
            p = (c[0] + math.cos(a) * h, c[1] + math.sin(a) * h)
            q = (c[0] + math.cos(a + math.pi / 2) * h, c[1] + math.sin(a + math.pi / 2) * h)
            _band(m, [p, q], 0.018, d * 0.8)


def _band(m, line, w, d, what="concrete"):
    """A strip w wide and 2 d deep that follows a line in x and y."""
    n = len(line)
    verts = []
    for i, (x, y) in enumerate(line):
        a, b = line[max(i - 1, 0)], line[min(i + 1, n - 1)]
        l = math.hypot(b[0] - a[0], b[1] - a[1]) or 1
        nx, ny = -(b[1] - a[1]) / l * w / 2, (b[0] - a[0]) / l * w / 2
        verts += [(x + nx, y + ny, -d), (x + nx, y + ny, d), (x - nx, y - ny, d), (x - nx, y - ny, -d)]
    faces = [[4 * i + k, 4 * i + (k + 1) % 4, 4 * i + 4 + (k + 1) % 4, 4 * i + 4 + k] for i in range(n - 1) for k in range(4)]
    m.add(verts, [f[::-1] for f in faces] + [[0, 1, 2, 3], [4 * n - 1, 4 * n - 2, 4 * n - 3, 4 * n - 4]], what)


def _grille(kind):
    m = Model()
    for i in range(4):
        for j in range(2):
            _grille_block(m, -0.6 + 0.3 * i + 0.002, 0.3 * j + 0.002, 0.296, kind)
    return m


@part
def WallGrilleA():
    """1.2 m of screen blocks, two rows of 0.3 m, for the upper half of a wall."""
    return _grille("leaf")


@part
def WallGrilleB():
    return _grille("ring")


@part
def WallBars():
    """1.2 m of steel bars with spear points, 0.6 m high, for on top of a low wall."""
    m = Model()
    for y in (0.07, 0.47):
        m.box(-0.6, y, -0.006, 0.6, y + 0.032, 0.006, "gate_paint", 0.002)
    for i in range(9):
        x = -0.6 + 0.0667 + i * 0.1333
        m.box(x - 0.007, -0.02, -0.007, x + 0.007, 0.54, 0.007, "gate_paint", 0.002)
        m.plate([(x - 0.007, 0.53), (x + 0.007, 0.53), (x + 0.019, 0.56), (x, 0.615), (x - 0.019, 0.56)], -0.004, 0.004, "gate_paint")
        if i < 8:
            _band(m, [(x + 0.0667 + math.cos(TAU * k / 14) * 0.052, 0.27 + math.sin(TAU * k / 14) * 0.052) for k in range(15)], 0.006, 0.006, "gate_paint")
    return m


@part
def WallPillar():
    return Model().box(-0.17, 0, -0.17, 0.17, 1, 0.17, "plaster", 0.006)


@part
def PillarCap():
    m = Model().box(-0.20, 0, -0.20, 0.20, 0.035, 0.20, "concrete", 0.006)
    return m.box(-0.235, 0.035, -0.235, 0.235, 0.095, 0.235, "concrete", 0.008)


@part
def PillarCapPeak():
    m = Model().box(-0.225, 0, -0.225, 0.225, 0.055, 0.225, "concrete", 0.008)
    b, t = 0.215, 0.02
    m.add([(-b, 0.052, -b), (b, 0.052, -b), (b, 0.052, b), (-b, 0.052, b), (-t, 0.20, -t), (t, 0.20, -t), (t, 0.20, t), (-t, 0.20, t)],
          [[0, 1, 2, 3], [7, 6, 5, 4], [3, 2, 6, 7], [2, 1, 5, 6], [1, 0, 4, 5], [0, 3, 7, 4]], "plaster_mossy")
    return m


@part
def PillarBall():
    """The cement ball on a cap."""
    m = Model().lathe([(0, 0), (0.085, 0), (0.085, 0.02), (0.05, 0.035), (0.042, 0.06), (0.07, 0.075)] +
                      [(0.115 * math.cos(a), 0.17 + 0.115 * math.sin(a)) for a in [math.radians(-55 + 145 * k / 12) for k in range(12)]] + [(0, 0.285)], "concrete", 24)
    return m


@part
def PillarLamp():
    m = Model().lathe([(0, 0), (0.065, 0), (0.065, 0.015), (0.03, 0.03), (0.025, 0.07), (0.07, 0.085), (0.07, 0.105), (0, 0.105)], "steel_dark", 20)
    m.lathe([(0.055, 0.10)] + [(0.115 * math.cos(a), 0.205 + 0.115 * math.sin(a)) for a in [math.radians(-58 + 148 * k / 14) for k in range(14)]] + [(0, 0.32)], "lamp_globe", 24)
    return m


def _corrugated(w, waves, depth, r=6):
    """The line (x, z) of a corrugated sheet."""
    n = waves * r
    return [(-w / 2 + w * i / n, depth * math.sin(TAU * i / r)) for i in range(n + 1)]


@part
def SheetFence():
    """One roofing sheet of 0.8 m, nailed upright on two rails. Its height is pulled; the lower edge is ragged from rust."""
    line = _corrugated(0.82, 10, 0.009, 8)
    rng = random.Random(8)
    n = len(line)
    rows = [0, 0.03, 0.3, 0.62, 1.0]
    verts, slots = [], []
    for j, y in enumerate(rows):
        for i, (x, z) in enumerate(line):
            verts.append((x, y + (rng.uniform(-0.01, 0.022) if j == 0 else 0), z + 0.006 * math.sin(y * 5 + x * 3)))
    m = Model()
    faces = [[j * n + i, j * n + i + 1, (j + 1) * n + i + 1, (j + 1) * n + i] for j in range(4) for i in range(n - 1)]
    m.add(verts, faces, "corrugated")
    m.add([(x, y, z - 0.0015) for x, y, z in verts], [f[::-1] for f in faces], "corrugated")
    for y in (0.22, 0.80):
        for i in range(5):
            m.ball(-0.33 + i * 0.164, y, 0.012, 0.007, "rust", 6, 0.8)
    return m


@part
def SheetPost():
    """A sawn timber post, for sheets and hedges."""
    m = Model().rough(-0.045, -0.6, -0.04, 0.045, 1.0, 0.04, "wood", 0.09, 0.006, 0.006, seed=3)
    return m


@part
def FencePost():
    """A cast post of 1.5 m with a bent top for the barbed wire, painted at the foot long ago."""
    m = Model().rough(-0.05, -0.5, -0.05, 0.05, 1.28, 0.05, "concrete", 0.05, 0.01, 0.003, 0.012, 2.0)
    m.put(Model().rough(-0.045, 0, -0.045, 0.045, 0.30, 0.045, "concrete", 0.05, 0.01, 0.003, 0.01, 5.0), y=1.24, pitch=0.6)
    m.rough(-0.053, 0.0, -0.053, 0.053, 0.42, 0.053, "paint", 0.06, 0.01, 0.002, 0.008, 7.0)
    return m


@part
def BarbedPanel():
    """2.4 m of five barbed wires. It hangs between two posts, so its ends are at the middle of the posts."""
    m, rng = Model(), random.Random(1)
    for i in range(5):
        y0, z0 = 0.24 + 0.24 * i, 0.058
        sag = rng.uniform(0.012, 0.04)

        def at(x):
            return y0 - sag * (1 - (x / 1.2) ** 2)
        m.bent([(x, at(x), z0) for x in [-1.2 + 0.3 * k for k in range(9)]], 0.0021, "rust", 5)
        for k in range(20):
            x = -1.14 + 0.12 * k + rng.uniform(-0.01, 0.01)
            a = rng.uniform(0, math.pi)
            for s in (0, 1.4):
                d = (math.cos(a + s) * 0.017, math.sin(a + s) * 0.017)
                m.tube((x + s * 0.004 - 0.006, at(x) - d[0], z0 - d[1]), (x + s * 0.004 + 0.006, at(x) + d[0], z0 + d[1]), 0.0014, 0.0014, "rust", 4)
    return m


# Gates. A leaf hangs on its origin and reaches 1.8 m along +x; its height of 1 to 1.9 m is pulled.

GATE_H = 1.8


def _frame(m, w, h, t=0.022, mid=()):
    m.box(0.02, 0.06, -t, 0.065, h, t, "gate_paint", 0.004).box(w - 0.055, 0.06, -t, w - 0.01, h, t, "gate_paint", 0.004)
    for y in (0.06, h - 0.045, *mid):
        m.box(0.02, y, -t, w - 0.01, y + 0.045, t, "gate_paint", 0.004)


def _hinges(m, h):
    for y in (0.3, h - 0.35):
        m.tube((0.0, y - 0.05, 0), (0.0, y + 0.05, 0), 0.016, 0.016, "steel_dark", 10, 0.002)
        m.box(0.0, y - 0.018, -0.006, 0.05, y + 0.018, 0.006, "steel_dark", 0.002)


@part
def GateLeafSheet():
    """Steel sheet on a frame, with pressed panels and a row of spears."""
    m, w, h = Model(), 1.8, GATE_H
    _frame(m, w, h, mid=(h * 0.62,))
    _hinges(m, h)
    m.box(0.05, 0.08, -0.004, w - 0.03, h - 0.02, 0.004, "gate_paint", 0.001)
    for x0, x1 in ((0.13, 0.88), (0.96, 1.68)):
        for y0, y1 in ((0.17, h * 0.62 - 0.07), (h * 0.62 + 0.11, h - 0.11)):
            _band(m, [(x0, y0), (x1, y0), (x1, y1), (x0, y1), (x0, y0)], 0.028, 0.013, "gate_paint")
            m.plate([((x0 + x1) / 2, y0 + 0.08), (x1 - 0.12, (y0 + y1) / 2), ((x0 + x1) / 2, y1 - 0.08), (x0 + 0.12, (y0 + y1) / 2)], 0.003, 0.014, "gate_paint")
    for i in range(12):
        x = 0.10 + i * 0.145
        m.plate([(x - 0.007, h - 0.01), (x + 0.007, h - 0.01), (x + 0.019, h + 0.055), (x, h + 0.12), (x - 0.019, h + 0.055)], -0.005, 0.005, "gate_paint")
    m.box(w - 0.14, 0.92, 0.02, w - 0.03, 0.96, 0.045, "steel_dark", 0.004)
    m.tube((w - 0.04, 0.10, 0.03), (w - 0.04, 0.52, 0.03), 0.008, 0.008, "steel_dark", 8)
    return m


@part
def GateLeafBars():
    """Upright bars with rings between two rails and a curved top."""
    m, w, h = Model(), 1.8, GATE_H

    def top(x):
        return h - 0.22 + 0.24 * math.sin(math.pi / 2 * x / w)
    m.box(0.02, 0.06, -0.02, 0.06, top(0), 0.02, "gate_paint", 0.004).box(w - 0.05, 0.06, -0.02, w - 0.01, top(w), 0.02, "gate_paint", 0.004)
    for y in (0.06, 0.52, 0.68):
        m.box(0.02, y, -0.018, w - 0.01, y + 0.035, 0.018, "gate_paint", 0.003)
    _band(m, [(0.02 + (w - 0.03) * k / 16, top((w - 0.03) * k / 16) - 0.02) for k in range(17)], 0.036, 0.018, "gate_paint")
    _hinges(m, h - 0.2)
    for i in range(14):
        x = 0.145 + i * 0.116
        m.box(x - 0.008, 0.08, -0.008, x + 0.008, top(x) + 0.05, 0.008, "gate_paint", 0.002)
        m.plate([(x - 0.008, top(x) + 0.04), (x + 0.008, top(x) + 0.04), (x + 0.020, top(x) + 0.075), (x, top(x) + 0.14), (x - 0.020, top(x) + 0.075)], -0.004, 0.004, "gate_paint")
        if i < 13:
            _band(m, [(x + 0.058 + math.cos(TAU * k / 14) * 0.046, 0.6175 + math.sin(TAU * k / 14) * 0.052) for k in range(15)], 0.008, 0.007, "gate_paint")
    for s in (0, 1):                                             # scrolls in the middle
        line = [(0.93 + (1 - 2 * s) * (0.30 - 0.20 * u) * math.cos(4.4 * u), 1.10 + (0.30 - 0.20 * u) * math.sin(4.4 * u) * 0.9) for u in [k / 18 for k in range(19)]]
        _band(m, line, 0.009, 0.010, "gate_paint")
    m.box(w - 0.13, 0.88, 0.016, w - 0.03, 0.92, 0.04, "steel_dark", 0.004)
    return m


@part
def GateLeafHalf():
    """Sheet below, bars above."""
    m, w, h = Model(), 1.8, GATE_H
    _frame(m, w, h, mid=(1.02,))
    _hinges(m, h)
    m.box(0.05, 0.08, -0.004, w - 0.03, 1.04, 0.004, "gate_paint", 0.001)
    for i in range(8):                                           # folds that stiffen the sheet
        x = 0.16 + i * 0.205
        m.box(x, 0.16, 0.003, x + 0.02, 0.96, 0.013, "gate_paint", 0.005)
    for i in range(13):
        x = 0.155 + i * 0.123
        m.tube((x, 1.05, 0), (x, h - 0.03, 0), 0.008, 0.008, "gate_paint", 8)
    m.box(w - 0.13, 0.90, 0.02, w - 0.03, 0.94, 0.045, "steel_dark", 0.004)
    return m


@part
def GateSliding():
    """One leaf of 3.75 m on wheels, its middle at the origin. It runs behind the pillars on a rail."""
    m, w, h = Model(), 3.75, GATE_H
    x0 = -w / 2
    for x in (x0, x0 + w / 3 - 0.02, x0 + 2 * w / 3 - 0.02, x0 + w - 0.045):
        m.box(x, 0.10, -0.022, x + 0.045, h, 0.022, "gate_paint", 0.004)
    for y in (0.10, 0.62, 1.16, h - 0.045):
        m.box(x0, y, -0.021, x0 + w, y + 0.045, 0.021, "gate_paint", 0.004)
    line = []
    n = int((w - 0.06) / 0.16)
    for i in range(n):                                           # folded sheet
        x = x0 + 0.03 + i * (w - 0.06) / n
        line += [(x, 0.0), (x + 0.10, 0.0), (x + 0.115, 0.014), (x + 0.145, 0.014)]
    m.add([(x, y, z - 0.004) for y in (0.12, h - 0.02) for x, z in line], [[i, i + 1, len(line) + i + 1, len(line) + i] for i in range(len(line) - 1)], "gate_paint")
    m.add([(x, y, z - 0.007) for y in (0.12, h - 0.02) for x, z in line], [[i + 1, i, len(line) + i, len(line) + i + 1] for i in range(len(line) - 1)], "gate_paint")
    for x in (x0 + 0.35, -x0 - 0.35):
        m.tube((x, 0.055, -0.02), (x, 0.055, 0.02), 0.05, 0.05, "steel_dark", 18, 0.004)
        m.box(x - 0.06, 0.06, -0.028, x + 0.06, 0.13, 0.028, "steel_dark", 0.004)
    m.bent([(x0 + 0.12, 0.88, 0.022), (x0 + 0.12, 0.90, 0.06), (x0 + 0.12, 1.06, 0.06), (x0 + 0.12, 1.08, 0.022)], 0.009, "steel_dark", 8)
    return m


@part
def GateRail():
    """The rail in the ground for a sliding gate, set in a strip of concrete."""
    m = Model().rough(-1.95, -0.12, -0.11, 1.95, 0.008, 0.11, "concrete", 0.09, 0.008, 0.004, seed=6)
    return m.along([(-0.018, 0.0), (0.018, 0.0), (0.004, 0.022), (-0.004, 0.022)], -1.95, 1.95, "rust")


@part
def GateWicket():
    """The small gate for people on foot, 0.95 m, hanging on its origin."""
    m, w, h = Model(), 0.95, GATE_H
    _frame(m, w, h, 0.018, mid=(1.02,))
    _hinges(m, h)
    m.box(0.05, 0.08, -0.004, w - 0.03, 1.04, 0.004, "gate_paint", 0.001)
    _band(m, [(0.14, 0.20), (w - 0.13, 0.20), (w - 0.13, 0.93), (0.14, 0.93), (0.14, 0.20)], 0.024, 0.013, "gate_paint")
    for i in range(6):
        x = 0.16 + i * 0.125
        m.tube((x, 1.05, 0), (x, h - 0.03, 0), 0.008, 0.008, "gate_paint", 8)
    m.box(w - 0.12, 0.90, 0.016, w - 0.03, 0.94, 0.04, "steel_dark", 0.004)
    return m


# Electricity. The arms of a pole reach along z, across the line of wires; +z is the side of the road.

TALL, LOW = 9.2, 7.6                                            # above the ground: an 11 m pole and a 9 m pole


@part
def PoleTall():
    """The 11 m prestressed pole of the CEB: 0.31 by 0.22 at the foot, 0.165 by 0.16 at the top, hollowed on two sides."""
    m = Model()
    y0, y1 = -0.7, TALL

    def half(y):
        u = (y + 1.8) / 11.0
        return (0.110 + (0.080 - 0.110) * u, 0.154 + (0.0825 - 0.154) * u)      # x, z
    rows = [y0, 0, 0.9, 1.15] + [1.15 + (y1 - 2.35) * k / 7 for k in range(1, 8)] + [y1 - 0.95, y1]
    verts, w = [], 12
    for y in rows:
        a, b = half(y)
        hollow = 0.0 if y < 1.0 or y > y1 - 1.0 else 0.048       # the hollow runs between a full foot and a full head
        c = 0.012
        side = [(a - c, -b), (a, -b + c), (a, -b * 0.62), (a - hollow, -b * 0.42), (a - hollow, b * 0.42), (a, b * 0.62), (a, b - c), (a - c, b)]
        ring = [(x, z) for x, z in side] + [(-x, z) for x, z in reversed(side)]
        w = len(ring)
        verts += [(x, y, z) for x, z in ring]
    faces = [[j * w + k, (j + 1) * w + k, (j + 1) * w + (k + 1) % w, j * w + (k + 1) % w] for j in range(len(rows) - 1) for k in range(w)]
    faces += [list(range(w)), [(len(rows) - 1) * w + k for k in range(w)][::-1]]
    m.add(verts, faces, "concrete")
    for k in range(14):                                          # holes for bolts and steps
        y = 2.6 + k * 0.44
        b = half(y)[1]
        for z in (b * 0.80, -b * 0.80):
            a = half(y)[0]
            m.tube((-a - 0.0015, y, z), (a + 0.0015, y, z), 0.009, 0.009, "black", 8)
    m.box(-0.045, 3.0, half(3.0)[1] - 0.004, 0.045, 3.09, half(3.0)[1] + 0.003, "zinc", 0.001)
    return m


@part
def PoleRound():
    """A spun round pole of the same height."""
    m = Model().lathe([(0, -0.7), (0.172, -0.7), (0.165, 0), (0.092, TALL - 0.02), (0.075, TALL), (0, TALL)], "concrete", 28)
    for y in (2.2, 6.8, 8.0):
        r = 0.165 - 0.073 * y / TALL
        m.lathe([(r - 0.002, y), (r + 0.004, y), (r + 0.004, y + 0.03), (r - 0.002, y + 0.03)], "zinc", 28)
    m.box(-0.045, 3.0, 0.135, 0.045, 3.09, 0.146, "zinc", 0.001)
    return m


@part
def PoleLow():
    """The 9 m reinforced pole for low voltage: square, tapered, chipped by lorries and handcarts."""
    m = Model()
    b = Model().rough(-0.5, -0.6, -0.5, 0.5, LOW, 0.5, "concrete", 0.055, 0.001, 0.0, seed=4)
    for i, (x, y, z) in enumerate(b.v):
        u = (y + 0.6) / (LOW + 0.6)
        a, c = 0.128 - 0.056 * u, 0.143 - 0.063 * u
        chip = max(0.0, noise.noise(Vector((x * 2, y * 1.3, z * 2))) - 0.25) * 0.05 if abs(x) > 0.4 and abs(z) > 0.4 else 0
        k = noise.noise(Vector((x * 3, y * 2.2, z * 3))) * 0.003
        b.v[i] = (x * 2 * (a - chip + k), y, z * 2 * (c - chip + k))
    m.put(b)
    for y in (LOW - 0.35, LOW - 0.65, LOW - 0.95):
        m.tube((0, y, -0.11), (0, y, 0.11), 0.009, 0.009, "zinc", 8)
    return m


@part
def PoleBands():
    """Black and white paint round the foot of a pole beside a main road."""
    m = Model()
    for k in range(4):
        y = 0.10 + 0.30 * k
        g = 0.006
        a0, a1 = 0.1055 - 0.0027 * y + g, 0.1055 - 0.0027 * (y + 0.30) + g
        b0, b1 = 0.1425 - 0.0065 * y + g, 0.1425 - 0.0065 * (y + 0.30) + g
        ring = [(-1, -1), (1, -1), (1, 1), (-1, 1)]
        v = [(x * a0, y, z * b0) for x, z in ring] + [(x * a1, y + 0.30, z * b1) for x, z in ring]
        m.add(v, [[4 + i, 4 + (i + 1) % 4, (i + 1) % 4, i] for i in range(4)], "road_black" if k % 2 == 0 else "road_white")
    return m


def _pin(m, y, z, x=0.0):
    """A brown pin insulator."""
    m.tube((x, y, z), (x, y + 0.10, z), 0.011, 0.011, "zinc", 8)
    m.lathe([(0, 0.06), (0.062, 0.06), (0.066, 0.075), (0.045, 0.105), (0.072, 0.112), (0.074, 0.125), (0.042, 0.155), (0.046, 0.175), (0.030, 0.185), (0.034, 0.21), (0.022, 0.225), (0, 0.225)],
            "porcelain", 18, x, y, z)


@part
def CrossArm():
    """The steel arm with three insulators for 11 000 volts. The wires lie at y 0.31, at z -0.72, 0 and 0.72. Its origin is at the middle of the pole."""
    m = Model()
    for x0, x1 in ((0.085, 0.092), (0.092, 0.140)):
        m.box(x0, 0.0 if x1 < 0.1 else 0.068, -0.85, x1, 0.075, 0.85, "zinc", 0.002)
    for z in (-0.72, 0.72):
        _pin(m, 0.075, z, 0.115)
    m.box(0.080, 0.0, -0.03, 0.092, 0.22, 0.03, "zinc", 0.002)
    _pin(m, 0.09, 0.0, 0.115)
    for s in (-1, 1):
        m.tube((0.093, 0.03, 0.50 * s), (0.093, -0.42, 0.06 * s), 0.013, 0.013, "zinc", 6)
    m.box(-0.10, -0.45, -0.10, 0.10, -0.40, 0.10, "zinc", 0.003)
    m.box(-0.10, 0.01, -0.095, 0.10, 0.05, 0.095, "zinc", 0.003)
    return m


@part
def LvRack():
    """Four white reel insulators below each other for bare wires, on the side of the road. The wires lie at z 0.20, 0.22 m apart, down from y 0."""
    m = Model().box(-0.022, -0.76, 0.095, 0.022, 0.10, 0.103, "zinc", 0.002)
    for i in range(4):
        y = -0.22 * i
        m.box(-0.018, y + 0.043, 0.10, 0.018, y + 0.048, 0.225, "zinc", 0.001).box(-0.018, y - 0.048, 0.10, 0.018, y - 0.043, 0.225, "zinc", 0.001)
        m.tube((0, y - 0.07, 0.20), (0, y + 0.06, 0.20), 0.008, 0.008, "zinc", 8)
        m.lathe([(0, -0.040), (0.036, -0.040), (0.041, -0.030), (0.041, -0.018), (0.026, -0.006), (0.026, 0.006), (0.041, 0.018), (0.041, 0.030), (0.036, 0.040), (0, 0.040)],
                "porcelain_white", 18, 0, y, 0.20)
    return m


@part
def AbcClamp():
    """The hook and clamp of the twisted black cable. The cable passes at y -0.09, z 0.19."""
    m = Model().box(-0.05, -0.05, 0.085, 0.05, 0.09, 0.10, "zinc", 0.003)
    m.bent([(0, 0.05, 0.10), (0, 0.05, 0.16), (0, 0.02, 0.20), (0, -0.02, 0.20), (0, -0.04, 0.17)], 0.009, "zinc", 8)
    m.box(-0.07, -0.08, 0.168, 0.07, -0.03, 0.212, "black", 0.012)
    for x in (-0.04, 0.04):
        m.tube((x, -0.055, 0.15), (x, -0.055, 0.23), 0.008, 0.008, "zinc", 6)
    for y in (0.07, -0.03):
        m.box(-0.115, y - 0.01, -0.12, 0.115, y + 0.01, 0.12, "zinc", 0.002)
    return m


@part
def Transformer():
    """A pole transformer of 100 to 160 kVA on its brackets. The origin is at the middle of the pole, on top of the brackets; it hangs away from the road."""
    m = Model()
    for x in (-0.16, 0.12):
        m.box(x, -0.10, -1.30, x + 0.05, 0.0, 0.18, "zinc", 0.004)
        m.tube((x + 0.025, -0.08, -1.15), (x + 0.025, -0.95, -0.13), 0.022, 0.022, "zinc", 8)
    m.box(-0.60, 0.0, -1.28, 0.60, 0.05, -1.22, "zinc", 0.004).box(-0.60, 0.0, -0.32, 0.60, 0.05, -0.26, "zinc", 0.004)
    m.box(-0.46, 0.05, -1.02, 0.46, 0.92, -0.50, "grey_paint", 0.03)
    m.box(-0.50, 0.92, -1.06, 0.50, 0.95, -0.46, "grey_paint", 0.004)
    for z0, z1 in ((-1.24, -1.02), (-0.50, -0.30)):              # cooling fins
        for i in range(12):
            x = -0.42 + i * 0.0764
            m.box(x - 0.005, 0.16, z0, x + 0.005, 0.82, z1, "grey_paint", 0.003)
    m.tube((-0.50, 1.12, -0.80), (-0.02, 1.12, -0.80), 0.11, 0.11, "grey_paint", 24, 0.01)       # the oil vessel
    m.tube((-0.26, 0.95, -0.80), (-0.26, 1.03, -0.80), 0.02, 0.02, "grey_paint", 8)
    for i in range(3):
        x = 0.05 + i * 0.17
        m.lathe([(0, 0), (0.05, 0), (0.05, 0.03)] + [(r, 0.05 + 0.028 * k) for k in range(8) for r in ((0.055,) if k % 2 == 0 else (0.034,))] + [(0.02, 0.29), (0.02, 0.34), (0, 0.34)],
                "porcelain", 16, x, 0.95, -0.62)
    for i in range(4):
        x = -0.02 + i * 0.13
        m.lathe([(0, 0), (0.035, 0), (0.04, 0.03), (0.026, 0.05), (0.036, 0.07), (0.022, 0.10), (0.012, 0.15), (0, 0.15)], "porcelain_white", 14, x, 0.95, -0.95)
        m.bent([(x, 1.10, -0.95), (x, 1.22, -1.00), (x * 0.6, 1.10, -1.16), (0.05 * i - 0.08, 0.5, -1.27), (0.03 * i - 0.05, -0.2, -0.6), (0.02 * i, -1.0, -0.15), (0.02 * i, -2.0, -0.14)], 0.011, "black", 6)
    return m


@part
def FuseArm():
    """Three fuses and surge arresters above a transformer, on their own arm. The origin is at the middle of the pole."""
    m = Model().box(0.08, 0, -0.80, 0.14, 0.07, 0.80, "zinc", 0.003)
    m.box(-0.10, 0.01, -0.115, 0.10, 0.05, 0.115, "zinc", 0.003)
    for z in (-0.68, 0.0, 0.68):
        f = Model().lathe([(0, -0.20)] + [(0.045 if k % 2 else 0.028, -0.18 + 0.03 * k) for k in range(13)] + [(0, 0.20)], "porcelain", 14)
        f.tube((0.085, -0.22, 0), (0.105, 0.20, 0), 0.014, 0.014, "card", 10)
        f.box(0.0, -0.22, -0.012, 0.10, -0.20, 0.012, "zinc", 0.002).box(0.0, 0.18, -0.012, 0.12, 0.20, 0.012, "zinc", 0.002)
        m.put(f, x=0.20, y=-0.02, z=z, roll=0.30)
        m.lathe([(0, 0)] + [(0.040 if k % 2 else 0.026, 0.02 + 0.025 * k) for k in range(9)] + [(0, 0.25)], "porcelain_white", 14, 0.11, 0.07, z + 0.12)
        m.bent([(0.30, -0.24, z), (0.26, -0.7, z * 0.8), (0.10, -1.1, -0.5 + z * 0.25), (0.05 + z * 0.24, -1.42, -0.62)], 0.006, "black", 5)
    return m


@part
def SwitchBox():
    """The box with the switches of a transformer, on the pole at the height of a man. The origin is at the middle of the pole."""
    m = Model().box(-0.24, 0, -0.42, 0.24, 0.75, -0.15, "grey_paint", 0.012)
    m.box(-0.26, 0.75, -0.45, 0.26, 0.775, -0.13, "grey_paint", 0.004)
    m.box(-0.225, 0.02, -0.427, -0.004, 0.73, -0.418, "grey_paint", 0.003).box(0.004, 0.02, -0.427, 0.225, 0.73, -0.418, "grey_paint", 0.003)
    m.box(0.02, 0.34, -0.445, 0.035, 0.44, -0.425, "steel_dark", 0.003)
    m.plate([(-0.06 - 0.05, 0.50), (0.05 - 0.06, 0.50), (-0.06, 0.60)], -0.431, -0.426, "sign_yellow")
    for x in (-0.12, 0.0, 0.12):
        m.tube((x, 0.0, -0.28), (x, -1.6, -0.24), 0.02, 0.02, "black", 8)
    for y in (0.12, 0.60):
        m.box(-0.13, y, -0.155, 0.13, y + 0.04, 0.155, "zinc", 0.003)
    return m


@part
def StayAnchor():
    """Where a stay wire goes into the ground: rod, turnbuckle and a yellow sleeve. It leans to -x, towards its pole, at 60 degrees."""
    m = Model()
    d = (-0.5, 0.866)
    m.tube((0.12, -0.21, 0), (d[0] * 0.55, d[1] * 0.55, 0), 0.010, 0.010, "rust", 8)
    m.box(d[0] * 0.62 - 0.03, d[1] * 0.55, -0.02, d[0] * 0.62 + 0.03, d[1] * 0.75, 0.02, "zinc", 0.005)
    m.tube((d[0] * 0.75, d[1] * 0.75, 0), (d[0] * 2.4, d[1] * 2.4, 0), 0.024, 0.024, "sign_yellow", 12, 0.003)
    m.rough(-0.13, -0.15, -0.13, 0.16, 0.035, 0.13, "concrete", 0.05, 0.02, 0.012, seed=2)
    return m


@part
def PhoneBox():
    """The black box of the telephone lines on a pole, with coils of spare cable. The origin is at the middle of the pole."""
    m = Model().box(-0.11, 0.0, 0.13, 0.11, 0.34, 0.24, "black", 0.012)
    m.box(-0.12, 0.33, 0.12, 0.12, 0.36, 0.25, "black", 0.005)
    for y in (0.05, 0.27):
        m.box(-0.125, y, -0.15, 0.125, y + 0.018, 0.15, "zinc", 0.002)
    for k, r in enumerate((0.17, 0.15, 0.185)):
        m.bent([(math.cos(TAU * i / 20) * r, -0.38 + math.sin(TAU * i / 20) * r * 1.15, 0.165 + 0.014 * k) for i in range(21)], 0.0055, "black", 6)
    for x in (-0.07, -0.02, 0.05):
        m.bent([(x, 0.0, 0.19), (x * 1.3, -0.12, 0.19), (x * 0.4, -0.24, 0.18)], 0.005, "black", 6)
    return m


@part
def PhoneCabinet():
    """The street cabinet of the telephone company on its plinth."""
    m = Model().rough(-0.48, -0.25, -0.24, 0.48, 0.16, 0.24, "concrete", 0.05, 0.012, 0.004, 0.012, 3.0)
    m.box(-0.42, 0.16, -0.19, 0.42, 1.32, 0.19, "grey_paint", 0.012).box(-0.45, 1.32, -0.22, 0.45, 1.37, 0.22, "grey_paint", 0.01)
    for x0, x1 in ((-0.405, -0.004), (0.004, 0.405)):
        m.box(x0, 0.19, 0.188, x1, 1.30, 0.200, "grey_paint", 0.004)
        for k in range(6):
            m.box(x0 + 0.08, 1.12 + k * 0.022, 0.199, x1 - 0.08, 1.128 + k * 0.022, 0.205, "black", 0.001)
    m.box(0.03, 0.70, 0.198, 0.05, 0.82, 0.222, "steel_dark", 0.004)
    m.add([(-0.32, 0.55, 0.2015), (-0.12, 0.56, 0.2015), (-0.125, 0.84, 0.2015), (-0.325, 0.83, 0.2015)], [[0, 1, 2, 3]], "paper")
    return m


@part
def LampSodium():
    """The old lamp: a bent pipe on the pole and an oval head with an orange lamp. The origin is at the middle of the pole, the light at (0, 0.42, 1.95)."""
    m = Model()
    for y in (-0.10, 0.22):
        m.box(-0.12, y, -0.13, 0.12, y + 0.03, 0.13, "zinc", 0.002)
    m.bent([(0, -0.15, 0.125), (0, 0.22, 0.13), (0, 0.38, 0.26), (0, 0.46, 0.55), (0, 0.53, 1.10), (0, 0.56, 1.60)], 0.021, "zinc", 10)
    head = Model().lathe([(0, 0), (0.05, 0.02), (0.105, 0.09), (0.125, 0.22), (0.12, 0.36), (0.085, 0.50), (0.045, 0.58), (0.03, 0.60), (0, 0.60)], "grey_paint", 24)
    m.put(head, m=move(0, 0.555, 2.13, pitch=-math.pi / 2 + 0.05, size=(1, 1, 0.55)))
    bowl = Model().lathe([(0, 0.05), (0.08, 0.08), (0.105, 0.20), (0.10, 0.32), (0, 0.38)], "lamp_sodium", 20)
    m.put(bowl, m=move(0, 0.525, 2.13, pitch=-math.pi / 2 + 0.05, size=(1, 1, 0.75)))
    return m


@part
def LampLed():
    """The new lamp: a flat head with cooling ribs on a short straight pipe. The light is at (0, 0.30, 1.32)."""
    m = Model()
    for y in (-0.02, 0.14):
        m.box(-0.12, y, -0.13, 0.12, y + 0.03, 0.13, "zinc", 0.002)
    m.tube((0, 0.06, 0.11), (0, 0.34, 1.05), 0.022, 0.022, "zinc", 12)
    h = Model().box(-0.11, -0.03, 0, 0.11, 0.03, 0.46, "grey_paint", 0.014).box(-0.045, -0.04, -0.14, 0.045, 0.04, 0.02, "grey_paint", 0.01)
    for i in range(9):
        h.box(-0.09 + i * 0.0225 - 0.003, 0.025, 0.05, -0.09 + i * 0.0225 + 0.003, 0.050, 0.42, "grey_paint", 0.001)
    h.box(-0.09, -0.034, 0.10, 0.09, -0.029, 0.43, "lamp_led", 0.001)
    m.put(h, y=0.36, z=1.10, pitch=0.10)
    return m


# The edge of the road. These parts are written along x with the road on the side of +z and its surface at y 0, and then turned: in the
# file they run along z, so that `pitch` can lay them on a slope, and the road is on the side of +x.

def _kerb(looks, top=0.15):
    m = Model()
    for i in range(6):
        m.rough(-1.5 + 0.5 * i + 0.003, -0.2, -0.13, -1.0 + 0.5 * i - 0.003, top, 0.0, looks[i % len(looks)], 0.03, 0.018, 0.003, 0.016, 1.0 + 3 * i)
    return m


@part
@lengthways
def Kerb():
    """3 m of cast kerb. Its top is at 0.15."""
    return _kerb(("concrete",))


@part
@lengthways
def KerbPainted():
    """Black and white, as at junctions, crossings and bus stops."""
    return _kerb(("road_black", "road_white"))


@part
@lengthways
def KerbDropped():
    """Set low where vehicles cross it."""
    return _kerb(("concrete",), 0.035)


DRAIN = 0.62                                                    # how wide a drain is with its walls


def _drain_walls(m, w=3.0):
    for z0, z1, s in ((-0.09, 0.0, 1.0), (-DRAIN, -DRAIN + 0.09, 3.0)):
        m.rough(-w / 2, -0.3, z0, w / 2, 0.075, z1, "concrete_mossy", 0.06, 0.012, 0.005, 0.012, s)
    m.box(-w / 2, -0.05, -DRAIN + 0.05, w / 2, 0.012, -0.05, "mud", 0.001)


def _slab(x, seed, y=0.075, tip=0.0, lean=0.0, cut=None, what="concrete"):
    s = Model().rough(-0.294, 0, -DRAIN / 2 + 0.012, 0.294 if cut is None else cut, 0.075, DRAIN / 2 - 0.012, what, 0.035, 0.012, 0.004, 0.022, seed)
    if cut is None:
        for k in (-0.15, 0.15):                                  # holes to lift it
            s.box(k - 0.035, 0.0745, -0.012, k + 0.035, 0.0785, 0.012, "black", 0.0005)
    return s, move(x, y, -DRAIN / 2, pitch=tip, roll=lean)


def _drain(skip=(), broken=(), loose=()):
    m, rng = Model(), random.Random(len(skip) * 7 + len(broken) * 3 + len(loose))
    _drain_walls(m)
    for i in range(5):
        x, seed = -1.2 + 0.6 * i, rng.uniform(1, 40)
        if i in skip:
            continue
        if i in broken:
            s, at = _slab(x, seed, cut=0.02)
            m.put(s, at)
            s, at = _slab(x + 0.12, seed + 5, y=-0.005, tip=0.10, lean=-0.55, cut=-0.06)
            m.put(s, at)
        elif i in loose:
            s, at = _slab(x, seed, y=0.082, tip=0.045, lean=0.03)
            m.put(s, at)
        else:
            s, at = _slab(x + rng.uniform(-0.004, 0.004), seed, 0.075 + rng.uniform(-0.004, 0.006), rng.uniform(-0.008, 0.008), rng.uniform(-0.006, 0.006),
                          what="concrete_mossy" if rng.random() < 0.3 else "concrete")
            m.put(s, at)
    return m


@part
@lengthways
def DrainSlabs():
    """3 m of drain under five slabs. Its top is at 0.15, as high as the kerb. The road is at z 0."""
    return _drain()


@part
@lengthways
def DrainSlabsGap():
    m = _drain(skip=(2,), loose=(4,))
    rng = random.Random(3)
    for _ in range(9):                                           # what lands in the hole
        x, z = rng.uniform(-0.25, 0.25), rng.uniform(-0.45, -0.17)
        m.put(_litter(rng), x=x, y=0.02, z=z, yaw=rng.uniform(0, 6))
    return m


@part
@lengthways
def DrainSlabsBroken():
    return _drain(broken=(1,), loose=(3,))


@part
@lengthways
def DrainOpen():
    """3 m of drain without slabs, with dark water, leaves and rubbish."""
    m, rng = Model(), random.Random(12)
    _drain_walls(m)
    m.box(-1.5, 0.0, -DRAIN + 0.12, 1.5, 0.020, -0.16, "water", 0.001)
    for _ in range(16):
        m.put(_litter(rng), x=rng.uniform(-1.4, 1.4), y=0.022, z=rng.uniform(-0.47, -0.15), yaw=rng.uniform(0, 6))
    return m


def _litter(rng):
    """One small piece of rubbish or a leaf, lying flat."""
    what = rng.choice(("leaf", "leaf", "leaf", "paper", "card", "cloth_white"))
    a, b = (rng.uniform(0.05, 0.11), rng.uniform(0.02, 0.035)) if what == "leaf" else (rng.uniform(0.03, 0.07), rng.uniform(0.03, 0.05))
    bend = rng.uniform(0.004, 0.02)
    shape = (lambda u, v: ((u - 0.5) * 2 * a, bend * (1 - (2 * u - 1) ** 2) + bend * 0.6 * abs(2 * v - 1), (v - 0.5) * 2 * b * math.sin(math.pi * min(max(u, 0.06), 0.94)))) if what == "leaf" else \
        (lambda u, v: ((u - 0.5) * 2 * a, bend * abs(math.sin(5 * u + 3 * v)), (v - 0.5) * 2 * b))
    return Model().sheet(shape, 5, 4, what)


def _pavers(worn):
    """3 m by 1.2 m of interlock blocks, 0.2 by 0.1 m, laid as a herringbone. The top is at 0.15, the road side at z 0."""
    m, rng = Model(), random.Random(31 if worn else 30)
    a, b = 0.1, 0.2
    for j in range(-1, 12):                                      # a herringbone repeats after four blocks and moves on by one in each row
        for i in range(-4, 9):
            for upright in (0, 1):
                x, z = -1.5 + (i * 4 + j + 3 * upright) * a, -1.2 + j * a
                x0, x1, z0, z1 = (x, x + a, z, z + b) if upright else (x, x + b, z, z + a)
                x0, x1, z0, z1 = max(x0, -1.5), min(x1, 1.5), max(z0, -1.2), min(z1, 0.0)
                if x1 - x0 < 0.02 or z1 - z0 < 0.02:
                    continue
                cx, cz = (x0 + x1) / 2, (z0 + z1) / 2
                dip = 0.012 * noise.noise(Vector((cx * 1.3, cz * 1.3, 4))) + rng.uniform(-0.0015, 0.0015)
                if worn:
                    dip = 0.03 * noise.noise(Vector((cx * 1.6, cz * 1.6, 9))) + rng.uniform(-0.004, 0.003)
                    if noise.noise(Vector((cx * 2.3, cz * 2.3, 17))) > 0.42:
                        continue                                 # blocks that are gone
                g = 0.0022
                k = Model().box(-(x1 - x0) / 2 + g, -0.05, -(z1 - z0) / 2 + g, (x1 - x0) / 2 - g, 0, (z1 - z0) / 2 - g, "pavers", 0.005)
                e = 0.02 if worn else 0.006
                m.put(k, x=cx, y=0.148 + min(dip, 0.012), z=cz, pitch=rng.uniform(-e, e), roll=rng.uniform(-e, e))
    m.box(-1.5, -0.2, -1.2, 1.5, 0.108 if worn else 0.118, 0.0, "sand", 0.002)
    return m


@part
@lengthways
def Pavers():
    return _pavers(False)


@part
@lengthways
def PaversWorn():
    return _pavers(True)


@part
def ManholeCover():
    """An iron cover in a ring of concrete, flat with the road."""
    m = Model().lathe([(0.355, -0.05), (0.50, -0.05), (0.49, 0.008), (0.355, 0.012)], "concrete", 40)
    return m.put(haven("water_manhole_cover"), y=-0.028)


@part
def WaterMeter():
    """The small concrete box of the water board beside a gate, with a pipe and a tap."""
    m = Model().rough(-0.20, -0.12, -0.14, 0.20, 0.17, 0.14, "concrete", 0.04, 0.012, 0.004, 0.015, 9.0)
    m.box(-0.13, 0.168, -0.08, 0.13, 0.180, 0.08, "rust", 0.003).box(-0.02, 0.178, 0.045, 0.02, 0.188, 0.06, "steel_dark", 0.002)
    m.bent([(0.27, -0.1, 0), (0.27, 0.26, 0), (0.27, 0.30, 0.02), (0.27, 0.31, 0.06)], 0.011, "zinc", 8)
    m.tube((0.27, 0.31, 0.06), (0.27, 0.27, 0.09), 0.014, 0.010, "gold", 10)
    m.box(0.255, 0.325, 0.04, 0.285, 0.331, 0.08, "gold", 0.002)
    return m


@part
def SpeedHump():
    """1 m of the width of a hump; it runs across the road along x and is 1.8 m long in the direction of travel, 0.07 high, with white stripes."""
    m = Model()
    line = [(-0.9 + 1.8 * i / 18, 0.07 * math.cos(math.pi * (i / 18 - 0.5)) ** 0.8 - 0.004) for i in range(19)]
    m.along([(-0.9, -0.05), *line, (0.9, -0.05)], -0.5, 0.5, "asphalt")
    for z0, z1 in ((-0.62, -0.32), (0.32, 0.62)):
        for x in (-0.5, 0.0):
            pts = [z0 + (z1 - z0) * k / 4 for k in range(5)]

            def top(z):
                return 0.07 * max(math.cos(math.pi * (z / 1.8)), 0) ** 0.8 - 0.004 + 0.003
            m.add([(x + 0.02 + e, top(z), z) for z in pts for e in (0, 0.27)], [[2 * k, 2 * k + 2, 2 * k + 3, 2 * k + 1] for k in range(4)], "road_white")
    return m


def _w_beam(m, x0, x1, end=False):
    line = [(0.0, 0.42), (0.018, 0.435), (0.075, 0.475), (0.075, 0.515), (0.012, 0.555), (0.012, 0.605), (0.075, 0.645), (0.075, 0.685), (0.018, 0.725), (0.0, 0.74)]
    line = [(z + 0.10, y) for z, y in line]
    m.along(line + [(z - 0.004, y) for z, y in reversed(line)], x0, x1, "zinc")


@part
@lengthways
def GuardRail():
    """4 m of steel guard rail with two posts. The road is on the side of +z."""
    m = Model()
    _w_beam(m, -2.02, 2.02)
    for x in (-1.0, 1.0):
        m.box(x - 0.05, -0.6, -0.05, x + 0.05, 0.76, -0.044, "zinc", 0.001).box(x - 0.05, -0.6, 0.044, x + 0.05, 0.76, 0.05, "zinc", 0.001)
        m.box(x - 0.003, -0.6, -0.046, x + 0.003, 0.76, 0.046, "zinc", 0.001)
        m.box(x - 0.045, 0.43, 0.048, x + 0.045, 0.73, 0.108, "zinc", 0.003)
        m.ball(x, 0.58, 0.115, 0.014, "zinc", 8, 0.7)
        m.box(x - 0.05, 0.60, 0.176, x + 0.05, 0.66, 0.182, "sign_red", 0.002)
    return m


@part
@part
def KmStone():
    """A kilometre stone: a whitewashed post with a round head and a yellow top. No number: which one belongs here is not known."""
    m = Model()
    b = Model().rough(-0.17, -0.3, -0.11, 0.17, 0.78, 0.11, "road_white", 0.035, 0.02, 0.005, 0.02, 11.0)
    for i, (x, y, z) in enumerate(b.v):
        if y > 0.50:
            b.v[i] = (x, 0.50 + (y - 0.50) * math.sqrt(max(1 - (x / 0.19) ** 2, 0.12)), z)
    m.put(b)
    cap = Model().rough(-0.174, 0.50, -0.114, 0.174, 0.785, 0.114, "sign_yellow", 0.035, 0.02, 0.004, 0.0, 11.0)
    for i, (x, y, z) in enumerate(cap.v):
        cap.v[i] = (x, 0.50 + (y - 0.50) * math.sqrt(max(1 - (x / 0.194) ** 2, 0.12)), z)
    return m.put(cap)


@part
@lengthways
def CulvertParapet():
    """2 m of the low wall over a culvert, with black and white ends."""
    m = Model().rough(-0.72, -0.6, -0.11, 0.72, 0.62, 0.11, "concrete_mossy", 0.06, 0.02, 0.006, 0.02, 3.0)
    for s in (-1, 1):
        for k, what in enumerate(("road_white", "road_black", "road_white")):
            y = [-0.6, 0.18, 0.42, 0.68][k:k + 2]
            m.rough(min(s * 0.72, s), y[0], -0.13, max(s * 0.72, s), y[1], 0.13, what, 0.05, 0.012, 0.004, 0.012, 5.0 + k + s)
    m.rough(-0.74, 0.60, -0.14, 0.74, 0.68, 0.14, "concrete", 0.05, 0.012, 0.004, 0.015, 8.0)
    return m


@part
@lengthways
def BridgeRailing():
    """2 m of the railing of a bridge: a concrete post and two pipes."""
    m = Model().rough(-0.10, -0.6, -0.10, 0.10, 0.98, 0.10, "concrete", 0.05, 0.014, 0.004, 0.016, 4.0)
    m.rough(-1.0, -0.6, -0.12, 1.0, 0.16, 0.12, "concrete_mossy", 0.07, 0.014, 0.005, 0.016, 6.0)
    for y in (0.48, 0.82):
        m.tube((-1.0, y, 0), (1.0, y, 0), 0.038, 0.038, "zinc", 14)
        for x in (-0.115, 0.115):
            m.tube((x - 0.012, y, 0), (x + 0.012, y, 0), 0.052, 0.052, "zinc", 14, 0.002)
    return m


# Bus stops

@part
def BusShelter():
    """A shelter as the councils build them: concrete floor and back wall, blue steel posts, a curved roof and a bench. The road is at +z."""
    m = Model().rough(-2.1, -0.4, -1.0, 2.1, 0.14, 0.95, "concrete", 0.09, 0.02, 0.005, 0.015, 2.0)
    m.box(-1.92, 0.14, -0.88, 1.92, 1.02, -0.76, "plaster", 0.008).box(-1.97, 1.02, -0.92, 1.97, 1.08, -0.72, "concrete", 0.008)
    m.box(-1.93, 0.14, -0.755, 1.93, 0.34, -0.745, "stop_blue", 0.002)
    for x in (-1.85, 0.0, 1.85):
        m.box(x - 0.035, 0.14, -0.70, x + 0.035, 2.45, -0.63, "stop_blue", 0.006)
        if x:
            m.box(x - 0.035, 0.14, 0.55, x + 0.035, 2.36, 0.62, "stop_blue", 0.006)
            m.box(x - 0.09, 0.14, 0.50, x + 0.09, 0.152, 0.67, "stop_blue", 0.002)
        m.bent([(x, 2.42, -0.80), (x, 2.56, -0.35), (x, 2.56, 0.20), (x, 2.44, 0.62), (x, 2.30, 0.90)], 0.024, "stop_blue", 8)
    for z, y in ((-0.72, 2.48), (-0.05, 2.60), (0.58, 2.48)):
        m.box(-2.02, y - 0.02, z - 0.02, 2.02, y + 0.02, z + 0.02, "stop_blue", 0.004)

    def roof(u, v):
        z = -0.98 + 2.0 * v
        return (-2.15 + 4.3 * u, 2.625 - 0.33 * (z / 1.0) ** 2 + 0.010 * math.sin(TAU * u * 34), z)
    m.sheet(roof, 34 * 6, 10, "corrugated", 0.004)
    m.box(-2.12, 2.20, 0.96, 2.12, 2.50, 0.985, "sign_blue", 0.004)                              # the board over the front, for a name
    m.box(-2.14, 2.485, 0.955, 2.14, 2.515, 0.99, "white", 0.003).box(-2.14, 2.185, 0.955, 2.14, 2.215, 0.99, "white", 0.003)
    for x in (-1.45, 0.0, 1.45):
        m.rough(x - 0.07, 0.14, -0.66, x + 0.07, 0.53, -0.36, "concrete", 0.05, 0.012, 0.004, 0.01, x + 3)
    m.rough(-1.75, 0.53, -0.70, 1.75, 0.60, -0.30, "concrete", 0.06, 0.014, 0.003, 0.012, 7.0)
    return m


def _circle(r, n=36, x=0.0, y=0.0):
    return [(x + r * math.cos(TAU * k / n), y + r * math.sin(TAU * k / n)) for k in range(n)]


def _bus(m, s, z, what, back):
    """The front three quarters of a bus as a flat picture, 2 s wide."""
    m.plate([(-s, -0.30 * s), (s * 0.96, -0.30 * s), (s, -0.1 * s), (s * 0.97, 0.44 * s), (s * 0.88, 0.52 * s), (-0.92 * s, 0.52 * s), (-s, 0.44 * s)], z, z + 0.0012, what)
    for i in range(5):
        x = -0.90 * s + i * 0.36 * s
        m.plate([(x, 0.08 * s), (x + 0.29 * s, 0.08 * s), (x + 0.29 * s, 0.38 * s), (x, 0.38 * s)], z + 0.0012, z + 0.0020, back)
    for x in (-0.55 * s, 0.55 * s):
        m.plate(_circle(0.19 * s, 24, x, -0.30 * s), z, z + 0.0022, what)
        m.plate(_circle(0.08 * s, 16, x, -0.30 * s), z + 0.0022, z + 0.0028, back)


@part
def BusStopSign():
    """The blue sign of a bus stop on a striped post: a bus on a white field. +z faces the traffic."""
    m = _post(2.75)
    m.box(-0.30, 1.98, 0.034, 0.30, 2.72, 0.040, "sign_blue", 0.002)
    m.box(-0.23, 2.24, 0.040, 0.23, 2.64, 0.0408, "sign_white", 0.0003)
    p = Model()
    _bus(p, 0.185, 0.0408, "sign_black", "sign_white")
    m.put(p, y=2.42)
    m.box(-0.23, 2.06, 0.040, 0.23, 2.17, 0.0408, "sign_white", 0.0003)
    m.box(-0.30, 1.98, 0.030, 0.30, 2.72, 0.034, "zinc", 0.001)
    return m


# Road signs, after the list in Gazette 1940/21. The middle of a plate is at the origin and it hangs on a post behind it.

def _post(h):
    m, y, k = Model(), 0.0, 0
    while y < h - 0.01:                                          # the law asks for black and white bands
        t = min(y + 0.30, h)
        m.tube((0, y if k else -0.5, 0), (0, t, 0), 0.030, 0.030, "road_black" if k % 2 == 0 else "road_white", 16)
        y, k = t, k + 1
    m.lathe([(0.031, 0), (0.031, 0.008), (0, 0.016)], "black", 16, 0, h, 0)
    return m.rough(-0.13, -0.2, -0.13, 0.13, 0.02, 0.13, "concrete", 0.05, 0.02, 0.01, seed=1)


@part
def SignPost():
    """2.7 m high. The plate of a sign goes at y 2.25, z 0.04."""
    m = _post(2.7)
    for y in (2.05, 2.45):
        m.box(-0.04, y - 0.015, -0.034, 0.04, y + 0.015, 0.034, "zinc", 0.002)
    return m


def _stroke(m, line, w, z, what="sign_black"):
    """A painted line with square ends and round bends."""
    _band(m, line, w, 0.0006, what)
    k = len(m.v) - 4 * len(line)
    for i in range(k, len(m.v)):
        x, y, d = m.v[i]
        m.v[i] = (x, y, z + d + 0.0006)


def _tip(m, x, y, a, s, z, what="sign_black"):
    """The point of an arrow at (x, y) that looks in direction a."""
    c, n = math.cos(a), math.sin(a)
    m.plate([(x + c * s, y + n * s), (x - n * s * 0.75, y + c * s * 0.75), (x + n * s * 0.75, y - c * s * 0.75)], z, z + 0.0012, what)


def _diamond():
    """600 mm sides, black line of 10 mm, yellow."""
    r = 0.6 / math.sqrt(2)

    def shape(e):
        q, c = r - e, 0.03
        return [(q - c, -c), (q, 0), (q - c, c), (c, q - c), (0, q), (-c, q - c), (-q + c, c), (-q, 0), (-q + c, -c), (-c, -q + c), (0, -q), (c, -q + c)]
    m = Model().plate(shape(0), -0.002, 0.0, "sign_yellow").plate(shape(0.0), -0.003, -0.002, "zinc")
    n = 12
    a, b = shape(0.012), shape(0.026)
    m.add([(x, y, 0.0008) for x, y in a + b], [[k, (k + 1) % n, n + (k + 1) % n, n + k] for k in range(n)], "sign_black")
    return m


def _curve(points, n=8):
    """A smooth line through a few points."""
    out = []
    for i in range(len(points) - 1):
        p = [points[max(min(j, len(points) - 1), 0)] for j in (i - 1, i, i + 1, i + 2)]
        for k in range(n):
            t = k / n
            out.append(tuple(0.5 * (2 * p[1][d] + (p[2][d] - p[0][d]) * t + (2 * p[0][d] - 5 * p[1][d] + 4 * p[2][d] - p[3][d]) * t * t +
                                    (3 * p[1][d] - p[0][d] - 3 * p[2][d] + p[3][d]) * t ** 3) for d in (0, 1)))
    return out + [points[-1]]


Z = 0.0010


def _bend(s):
    m = _diamond()
    _stroke(m, _curve([(0.09 * s, -0.23), (0.09 * s, -0.05), (0.03 * s, 0.05), (-0.07 * s, 0.10)]), 0.06, Z)
    _tip(m, -0.07 * s, 0.10, math.pi - 0.42 if s > 0 else 0.42, 0.13, Z)
    return m


@part
def SignBendLeft():
    """DWS-01"""
    return _bend(1)


@part
def SignBendRight():
    """DWS-02"""
    return _bend(-1)


@part
def SignCrossroads():
    """DWS-12"""
    m = _diamond()
    _stroke(m, [(0, -0.24), (0, 0.24)], 0.075, Z)
    _stroke(m, [(-0.24, 0), (0.24, 0)], 0.075, Z)
    return m


@part
def SignTJunction():
    """DWS-15"""
    m = _diamond()
    _stroke(m, [(0, -0.24), (0, 0.10)], 0.075, Z)
    _stroke(m, [(-0.20, 0.10), (0.20, 0.10)], 0.075, Z)
    return m


@part
def SignSideRoadLeft():
    """DWS-18"""
    m = _diamond()
    _stroke(m, [(0.04, -0.24), (0.04, 0.24)], 0.08, Z)
    _stroke(m, [(-0.20, 0), (0.04, 0)], 0.055, Z)
    return m


@part
def SignSideRoadRight():
    """DWS-20"""
    m = _diamond()
    _stroke(m, [(-0.04, -0.24), (-0.04, 0.24)], 0.08, Z)
    _stroke(m, [(0.20, 0), (-0.04, 0)], 0.055, Z)
    return m


@part
def SignLights():
    """DWS-26"""
    m = _diamond()
    m.plate([(-0.075, -0.20), (0.075, -0.20), (0.075, 0.20), (-0.075, 0.20)], Z, Z + 0.001, "sign_black")
    for y, what in ((0.125, "sign_red"), (0.0, "fruit_orange"), (-0.125, "fruit_green")):
        m.plate(_circle(0.048, 24, 0, y), Z + 0.001, Z + 0.002, what)
    return m


def _walker(m, x, y, s, z, what="sign_black", skirt=False):
    """A person who walks to the left, s tall."""
    m.plate(_circle(0.085 * s, 18, x - 0.02 * s, y + 0.90 * s), z, z + 0.001, what)
    m.plate([(x - 0.08 * s, y + 0.78 * s), (x + 0.09 * s, y + 0.78 * s), (x + 0.10 * s, y + 0.44 * s), (x - 0.07 * s, y + 0.44 * s)], z, z + 0.001, what)
    if skirt:
        m.plate([(x - 0.07 * s, y + 0.50 * s), (x + 0.10 * s, y + 0.50 * s), (x + 0.17 * s, y + 0.26 * s), (x - 0.13 * s, y + 0.26 * s)], z, z + 0.001, what)
    for line in ([(-0.02, 0.46), (-0.12, 0.24), (-0.20, 0.0)], [(0.05, 0.46), (0.13, 0.24), (0.25, 0.04)]):
        _stroke(m, [(x + a * s, y + b * s) for a, b in line], 0.085 * s, z, what)
    for line in ([(-0.04, 0.72), (-0.18, 0.58), (-0.28, 0.52)], [(0.05, 0.72), (0.17, 0.56), (0.20, 0.42)]):
        _stroke(m, [(x + a * s, y + b * s) for a, b in line], 0.06 * s, z, what)


def _stripes(m, y, z, what="sign_black", w=0.30):
    for i in range(5):
        x = -w / 2 + i * w / 4
        m.plate([(x - 0.022, y - 0.045), (x + 0.018, y - 0.045), (x + 0.022, y), (x - 0.018, y)], z, z + 0.001, what)


@part
def SignCrossingAhead():
    """DWS-32"""
    m = _diamond()
    _walker(m, 0.01, -0.09, 0.30, Z)
    _stripes(m, -0.115, Z)
    return m


@part
def SignChildren():
    """DWS-33"""
    m = _diamond()
    _walker(m, -0.075, -0.14, 0.27, Z)
    _walker(m, 0.095, -0.14, 0.235, Z, skirt=True)
    return m


@part
def SignHump():
    """DWS-44"""
    m = _diamond()
    top = [(-0.12 + 0.24 * k / 14, -0.06 + 0.115 * math.sin(math.pi * k / 14)) for k in range(15)]
    m.plate([(0.25, -0.10), (0.25, -0.06), *reversed(top), (-0.25, -0.06), (-0.25, -0.10)], Z, Z + 0.001, "sign_black")
    return m


def _disc(border="sign_red", field="sign_white", w=0.06):
    m = Model().plate(_circle(0.30, 48), -0.002, 0.0, border).plate(_circle(0.30, 48), -0.003, -0.002, "zinc")
    return m.plate(_circle(0.30 - w, 48), 0.0, 0.0008, field)


@part
def SignNoEntry():
    """PHS-01"""
    m = Model().plate(_circle(0.30, 48), -0.002, 0.0, "sign_red").plate(_circle(0.30, 48), -0.003, -0.002, "zinc")
    return m.plate([(-0.22, -0.045), (0.22, -0.045), (0.22, 0.045), (-0.22, 0.045)], 0.0, 0.0008, "sign_white")


@part
def SignNoParking():
    """PHS-23: blue with a red ring and one bar."""
    m = _disc("sign_red", "sign_blue", 0.045)
    a = math.radians(-45)
    _stroke(m, [(-0.27 * math.cos(a), -0.27 * math.sin(a)), (0.27 * math.cos(a), 0.27 * math.sin(a))], 0.045, Z, "sign_red")
    return m


def _letters(m, text, size, z, what, y=0.0):
    """Letters as a flat shape, from the open font Yaldevi."""
    font = bpy.data.fonts.get("street") or bpy.data.fonts.load(str(FONT))
    font.name = "street"
    c = bpy.data.curves.new("text", "FONT")
    c.body, c.size, c.font, c.align_x, c.align_y, c.resolution_u, c.extrude, c.offset = text, size, font, "CENTER", "CENTER", 4, 0.0005, size * 0.018
    o = bpy.data.objects.new("text", c)
    bpy.context.scene.collection.objects.link(o)
    bpy.context.view_layer.update()
    mesh = bpy.data.meshes.new_from_object(o.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    m.add([(v.co.x, v.co.y + y, z + v.co.z + 0.0005) for v in mesh.vertices], [tuple(p.vertices) for p in mesh.polygons], what)
    bpy.data.objects.remove(o)


@part
def SignStop():
    """The red sign with eight sides."""
    r = 0.30 / math.cos(math.pi / 8)

    def eight(q):
        return [(q * math.cos(math.pi / 8 + k * math.pi / 4), q * math.sin(math.pi / 8 + k * math.pi / 4)) for k in range(8)]
    m = Model().plate(eight(r), -0.002, 0.0, "sign_white").plate(eight(r), -0.003, -0.002, "zinc").plate(eight(r - 0.018), 0.0, 0.0008, "sign_red")
    _letters(m, "STOP", 0.215, 0.0008, "sign_white")
    return m


@part
def SignGiveWay():
    def tri(q):
        return [(q * math.cos(math.radians(-90 + 120 * k + d)), 0.06 + q * math.sin(math.radians(-90 + 120 * k + d))) for k in range(3) for d in (-3, 3)]
    m = Model().plate(tri(0.40), -0.002, 0.0, "sign_red").plate(tri(0.40), -0.003, -0.002, "zinc")
    return m.plate(tri(0.265), 0.0, 0.0008, "sign_white")


@part
def SignCrossing():
    """The blue square at a crossing: a person in a white triangle."""
    m = Model().plate([(-0.30, -0.30), (0.30, -0.30), (0.30, 0.30), (-0.30, 0.30)], -0.002, 0.0, "sign_blue").plate([(-0.30, -0.30), (0.30, -0.30), (0.30, 0.30), (-0.30, 0.30)], -0.003, -0.002, "zinc")
    m.plate([(-0.26, -0.21), (0.26, -0.21), (0.0, 0.25)], 0.0, 0.0008, "sign_white")
    _walker(m, 0.005, -0.15, 0.27, Z)
    _stripes(m, -0.16, Z, w=0.32)
    return m


@part
def SignSpeed():
    """PHS: 50 km/h, the limit for most vehicles in built-up places."""
    m = _disc()
    _letters(m, "50", 0.30, 0.0008, "sign_black")
    return m


# Traffic lights. +z faces the drivers who wait.

@part
def TrafficPost():
    m = Model().lathe([(0, -0.4), (0.10, -0.4), (0.10, 0.0), (0.095, 0.9), (0.078, 0.95), (0.066, 6.02), (0.03, 6.08), (0, 6.09)], "zinc", 24)
    m.lathe([(0, 0.0), (0.19, 0.0), (0.19, 0.022), (0, 0.022)], "zinc", 24)
    for k in range(4):
        a = TAU * (k + 0.5) / 4
        m.tube((0.15 * math.cos(a), 0.02, 0.15 * math.sin(a)), (0.15 * math.cos(a), 0.06, 0.15 * math.sin(a)), 0.014, 0.014, "zinc", 6)
    m.box(-0.05, 0.45, 0.088, 0.05, 0.75, 0.100, "grey_paint", 0.006)
    for y in (2.60, 3.40):
        m.box(-0.02, y, 0.06, 0.02, y + 0.04, 0.17, "zinc", 0.003)
    return m


@part
def TrafficArm():
    """1 m of the arm over the road, along +x from its origin."""
    return Model().tube((0, 0, 0), (1, 0, 0), 0.052, 0.042, "zinc", 18)


@part
def TrafficHead():
    """The black housing with three hoods. The lenses lie at y 0.33, 0 and -0.33, z 0.10."""
    m = Model().box(-0.17, -0.52, -0.10, 0.17, 0.52, 0.09, "black", 0.02)
    m.box(-0.25, -0.60, -0.012, 0.25, 0.60, -0.004, "black", 0.003)
    for y in (0.33, 0.0, -0.33):
        n = 18
        outer = [(math.cos(a), math.sin(a)) for a in [math.radians(-32 + 244 * k / n) for k in range(n + 1)]]
        verts = [(x * r, y + s * r - (0.0 if d == 0 else 0.02), 0.085 + d * (1 if s > -0.3 else 0.65)) for r in (0.135, 0.131) for d in (0, 0.19) for x, s in outer]
        w = n + 1
        faces = []
        for k in range(n):
            faces += [[k, k + 1, w + k + 1, w + k], [2 * w + k + 1, 2 * w + k, 3 * w + k, 3 * w + k + 1], [w + k, w + k + 1, 3 * w + k + 1, 3 * w + k]]
        m.add(verts, faces, "black")
        m.lathe([(0.12, 0), (0.137, 0), (0.137, 0.012), (0.12, 0.012)], "black", 24)
        ring = m.v[-96:]
        m.v[-96:] = [(x, y - z, 0.088 + h) for x, h, z in ring]
    return m


@part
def TrafficLens():
    """One lens of 0.24 m. The instance colour is that of the light; `extra` says when it burns."""
    m = Model()
    lens = Model().lathe([(0.12, 0.0), (0.105, 0.012), (0.06, 0.022), (0, 0.026)], "signal_lens", 24)
    m.v, m.f, m.s, m.uv = [(x, -z, y) for x, y, z in lens.v], lens.f, lens.s, lens.uv
    return m


@part
def TrafficCountdown():
    """The box beside the lights that counts the seconds. Its screen is 0.44 by 0.30 m at z 0.075, for two digits."""
    m = Model().box(-0.27, -0.20, -0.07, 0.27, 0.20, 0.07, "black", 0.015)
    m.box(-0.29, 0.19, -0.07, 0.29, 0.205, 0.17, "black", 0.004)
    m.box(-0.22, -0.15, 0.069, 0.22, 0.15, 0.073, "glass_dark", 0.001)
    return m


# Stalls and small things. +z is the side of the customers.

def _umbrella(r=1.15, h=2.25, seed=0, second="cloth_white"):
    """A stall umbrella with eight ribs. Every second field has the instance colour."""
    m, rng = Model(), random.Random(seed)
    m.tube((0, 0, 0), (0, h + 0.10, 0), 0.019, 0.019, "zinc", 12)
    m.ball(0, h + 0.12, 0, 0.03, "black", 10)
    n = 8
    for k in range(n):
        a, b = TAU * k / n, TAU * (k + 1) / n
        e = [rng.uniform(-0.02, 0.02) for _ in range(2)]

        def field(u, v, a=a, b=b, e=e):
            g = a + (b - a) * u
            belly = math.sin(math.pi * u)
            q = r * v * (math.cos(math.pi / n) / math.cos(g - (a + b) / 2)) * (1 - 0.03 * belly * v)
            return (q * math.cos(g), h - 0.42 * v ** 1.35 - 0.035 * belly * v * (1 - v) * 4 + e[0] * v * belly, q * math.sin(g))

        def edge(u, v, field=field):
            x, y, z = field(u, 1.0)
            return (x, y - 0.13 * v - 0.025 * v * abs(math.sin(math.pi * 2 * u)), z)
        m.sheet(field, 8, 8, "cloth" if k % 2 == 0 else second, 0.002)
        m.sheet(edge, 8, 2, "cloth" if k % 2 == 0 else second, 0.002)
        tip = (r * 0.99 * math.cos(a), h - 0.42, r * 0.99 * math.sin(a))
        m.bent([(0, h - 0.02, 0), (tip[0] * 0.5, h - 0.02 - 0.42 * 0.5 ** 1.35, tip[2] * 0.5), tip], 0.005, "zinc", 5)
        m.tube((0, h - 0.62, 0), (tip[0] * 0.48, h - 0.20, tip[2] * 0.48), 0.004, 0.004, "zinc", 5)
    return m


@part
def Umbrella():
    m = _umbrella()
    return m.rough(-0.22, 0, -0.22, 0.22, 0.12, 0.22, "concrete", 0.05, 0.03, 0.01, 0.02, 4.0)


@part
def LotteryBooth():
    """The seller of lottery tickets: a small painted cabinet on wheels, tickets in rows on the sloping top, an umbrella and a stool."""
    m, rng = Model(), random.Random(5)
    m.box(-0.60, 0.14, -0.32, 0.60, 0.82, 0.22, "paint", 0.008)
    m.box(-0.63, 0.82, -0.35, 0.63, 0.85, 0.26, "wood", 0.005)
    for x in (-0.60, 0.0, 0.56):
        m.box(x, 0.18, 0.219, x + 0.04, 0.80, 0.232, "white", 0.003)
    for x in (-0.48, 0.48):
        for z in (-0.24, 0.14):
            m.tube((x - 0.02, 0.07, z), (x + 0.02, 0.07, z), 0.07, 0.07, "rubber", 16, 0.01)
    rack = Model().box(-0.60, 0, -0.012, 0.60, 0.72, 0.0, "white", 0.003)
    colours = ("fruit_yellow", "flag_blue", "fruit_red", "fruit_green", "fruit_orange", "sign_white", "flag_red", "flag_yellow")
    for row in range(5):
        kind = [rng.choice(colours) for _ in range(4)]
        for i in range(11):
            x = -0.575 + i * 0.105
            t = Model().box(-0.046, 0, 0, 0.046, 0.115, 0.0015, "paper", 0.0002).box(-0.042, 0.06, 0.0015, 0.042, 0.11, 0.0022, kind[i // 3], 0.0001).box(-0.042, 0.012, 0.0015, 0.0, 0.05, 0.0022, kind[(i // 3 + 1) % 4], 0.0001)
            rack.put(t, x=x + 0.046, y=0.02 + row * 0.138, z=0.001 + 0.002 * (i % 2), roll=rng.uniform(-0.04, 0.04), pitch=0.02)
        rack.tube((-0.59, 0.137 + row * 0.138, 0.006), (0.59, 0.137 + row * 0.138, 0.006), 0.002, 0.002, "zinc", 5)
    m.put(rack, y=0.86, z=0.20, pitch=-0.95)
    m.put(_umbrella(1.05, 2.2, 3), x=0.0, z=-0.42)
    m.put(haven("metal_stool_01"), x=0.1, z=-0.72)
    return m


def _king(m, x, y, z, r, rng, what="king_coconut"):
    """One coconut: longer than wide, with three soft edges and the cut stalk."""
    c = Model().lathe([(0, 0), (r * 0.42, 0.05 * r), (r * 0.80, 0.42 * r), (r * 0.99, 1.05 * r), (r * 0.94, 1.60 * r), (r * 0.66, 2.10 * r), (r * 0.26, 2.36 * r), (0, 2.40 * r)], what, 12)
    c.v = [(p[0] * (1 + 0.05 * math.cos(3 * math.atan2(p[2], p[0]))), p[1], p[2] * (1 + 0.05 * math.cos(3 * math.atan2(p[2], p[0])))) for p in c.v]
    c.lathe([(r * 0.24, 2.34 * r), (r * 0.27, 2.46 * r), (0, 2.50 * r)], "leaf", 8)
    m.put(c, x=x, y=y, z=z, yaw=rng.uniform(0, 6), pitch=rng.uniform(-0.5, 0.5), roll=rng.uniform(-0.5, 0.5))


@part
def CoconutPile():
    """King coconuts in bunches on the ground."""
    m, rng = Model(), random.Random(9)
    for layer, n in enumerate((26, 14, 6)):
        for i in range(n):
            a, q = i * 2.399, math.sqrt((i + 0.4) / n) * (0.60 - 0.17 * layer)
            _king(m, math.cos(a) * q * 1.25, 0.005 + 0.165 * layer, math.sin(a) * q * 0.72, rng.uniform(0.082, 0.10), rng)
    for k in range(5):
        a = k * 1.3
        m.bent([(0.2 * math.cos(a), 0.36, 0.12 * math.sin(a)), (0.3 * math.cos(a), 0.48, 0.2 * math.sin(a)), (0.5 * math.cos(a), 0.52, 0.3 * math.sin(a))], 0.008, "coconut_green", 6)
    return m


@part
def CoconutStall():
    """King coconuts for drinking: a timber table with coconuts hanging in bunches from a rail under a sheet roof."""
    m, rng = Model(), random.Random(17)
    for x in (-0.95, 0.95):
        for z, h in ((-0.42, 2.12), (0.42, 2.28)):
            m.rough(x - 0.035, -0.05, z - 0.035, x + 0.035, h, z + 0.035, "wood", 0.12, 0.006, 0.006, seed=x + z)
    for z, y in ((-0.42, 2.10), (0.42, 2.25), (0.42, 1.86)):
        m.rough(-1.08, y, z - 0.025, 1.08, y + 0.05, z + 0.025, "wood", 0.12, 0.006, 0.005, seed=y)

    def roof(u, v):
        z = -0.75 + 1.5 * v
        return (-1.25 + 2.5 * u, 2.27 + (z - 0.0) * 0.18 + 0.012 * math.sin(TAU * u * 30), z)
    m.sheet(roof, 180, 4, "corrugated", 0.002)
    for i in range(5):
        m.rough(-1.0, 0.72, -0.44 + i * 0.175, 1.0, 0.75, -0.275 + i * 0.175, "wood", 0.12, 0.004, 0.004, seed=i)
    m.rough(-1.0, 0.62, 0.40, 1.0, 0.72, 0.43, "wood", 0.12, 0.004, 0.004, seed=9)
    for b in range(5):                                           # bunches
        x = -0.78 + b * 0.39
        m.bent([(x, 1.88, 0.42), (x, 1.80, 0.46), (x + 0.01, 1.52, 0.44)], 0.012, "coconut_green", 6)
        for k in range(9):
            a = k * 2.399
            q = 0.105 * (1 - 0.25 * (k // 4))
            _king(m, x + math.cos(a) * q, 1.36 + 0.055 * k - 0.12, 0.45 + math.sin(a) * q, rng.uniform(0.066, 0.078), rng)
    for k in range(11):
        _king(m, -0.85 + 0.17 * k, 0.755, rng.uniform(-0.28, 0.12), rng.uniform(0.078, 0.092), rng)
    for k in range(9):
        _king(m, rng.uniform(-0.8, 0.8), 0.0, rng.uniform(-0.25, 0.25), rng.uniform(0.08, 0.095), rng)
    m.box(0.55, 0.75, 0.18, 0.88, 0.80, 0.36, "wood", 0.01)                                     # chopping block and knife
    m.plate([(0.58, 0.0), (0.84, 0.0), (0.86, 0.05), (0.60, 0.06)], 0.0, 0.003, "stainless")
    q = m.v[-8:]
    m.v[-8:] = [(x, 0.803 + z, 0.24 - y) for x, y, z in q]
    return m


def _fruit(m, kind, x0, z0, w, d, y, rng, slope=0.0):
    """A heap of one kind of fruit on a patch of w by d."""
    what, r, tall = {"orange": ("fruit_orange", 0.036, 1.0), "mango": ("fruit_green", 0.045, 0.85), "apple": ("fruit_red", 0.038, 0.92), "papaya": ("fruit_yellow", 0.066, 1.7),
                     "pine": ("fruit_brown", 0.062, 1.5), "mangosteen": ("fruit_brown", 0.030, 0.9), "guava": ("fruit_green", 0.034, 1.0)}[kind]
    for layer in range(3):
        nx, nz = int(w / (2.05 * r)) - layer, int(d / (2.05 * r * max(tall * 0.8, 1))) - layer
        for i in range(max(nx, 0)):
            for j in range(max(nz, 0)):
                if layer == 2 and rng.random() < 0.35:
                    continue
                x = x0 + w * (i + 0.5 + layer * 0.5) / (nx + layer)
                z = z0 + d * (j + 0.5 + layer * 0.5) / (nz + layer)
                f = Model().ball(0, 0, 0, r * rng.uniform(0.92, 1.06), what, 10, tall)
                m.put(f, x=x, y=y + r + layer * r * 1.45 + slope * (z0 + d - z), z=z, pitch=1.2 if tall > 1.2 else rng.uniform(0, 3), yaw=rng.uniform(-0.3, 0.3) if tall > 1.2 else rng.uniform(0, 6))


@part
def FruitStall():
    """A fruit seller's table: sloping racks with crates of fruit, bananas hanging in front, scales and an umbrella."""
    m, rng = Model(), random.Random(23)
    for x in (-1.02, 0.0, 1.02):
        m.rough(x - 0.03, 0, -0.50, x + 0.03, 0.98, -0.44, "wood", 0.12, 0.005, 0.004, seed=x)
        m.rough(x - 0.03, 0, 0.36, x + 0.03, 0.60, 0.42, "wood", 0.12, 0.005, 0.004, seed=x + 1)
    top = Model()
    for i in range(6):
        top.rough(-1.10, -0.02, -0.50 + i * 0.168, 1.10, 0.0, -0.345 + i * 0.168, "wood", 0.12, 0.004, 0.003, seed=i)
    m.put(top, y=0.82, pitch=-0.33 * -1)
    kinds = [("orange", "apple", "mango", "guava"), ("papaya", "pine", "orange", "mangosteen")]
    for row in range(2):
        for i in range(4):
            c = Model()
            w, d = 0.50, 0.40
            for a in ((0, 0, w, 0.012), (0, d - 0.012, w, d), (0, 0, 0.012, d), (w - 0.012, 0, w, d)):
                c.box(a[0], 0, a[1], a[2], 0.13, a[3], "wood", 0.003)
            c.box(0, 0, 0, w, 0.01, d, "wood", 0.002)
            _fruit(c, kinds[row][i], 0.015, 0.015, w - 0.03, d - 0.03, 0.05, rng)
            m.put(c, m=move(0, 0.835, 0, pitch=0.33) @ move(-1.06 + i * 0.535, 0, -0.47 + row * 0.46))
    for x in (-1.08, 1.08):
        m.rough(x - 0.025, 0, 0.42, x + 0.025, 2.0, 0.47, "wood", 0.12, 0.005, 0.004, seed=x + 4)
    m.rough(-1.15, 1.95, 0.42, 1.15, 1.99, 0.47, "wood", 0.12, 0.005, 0.004, seed=8)
    hand = haven("bananas", keep=0.035)                             # 47,000 triangles each as they come
    for i in range(3):                                           # bunches of bananas
        x = -0.62 + i * 0.62
        m.tube((x, 1.96, 0.445), (x, 1.25, 0.445), 0.012, 0.016, "coconut_green", 8)
        for k in range(6):
            m.put(hand, x=x + 0.03 * math.cos(k * 2.2), y=1.30 + k * 0.10, z=0.445 + 0.03 * math.sin(k * 2.2), yaw=k * 2.2, roll=0.4)
    m.lathe([(0, 0), (0.10, 0), (0.10, 0.02), (0.02, 0.04), (0.02, 0.16), (0.13, 0.17), (0.15, 0.20), (0.145, 0.20), (0.12, 0.18), (0, 0.18)], "stainless", 20, 0.92, 1.0, -0.36)
    m.put(_umbrella(1.45, 2.45, 7), z=-0.62)
    return m


@part
def KottuCart():
    """The cart of a kottu maker: stainless counter, a hot plate, glass at the front, a striped roof, a gas bottle and two wheels."""
    m, rng = Model(), random.Random(2)
    m.box(-0.95, 0.42, -0.40, 0.95, 0.92, 0.40, "paint", 0.012).box(-1.0, 0.92, -0.45, 1.0, 0.96, 0.45, "stainless", 0.006)
    m.box(-0.93, 0.50, 0.40, 0.93, 0.84, 0.408, "white", 0.004)
    for x in (-0.96, 0.96):
        for z in (-0.40, 0.40):
            m.box(x - 0.015, 0.96, z - 0.015, x + 0.015, 2.05, z + 0.015, "stainless", 0.003)
    m.box(-0.95, 0.96, 0.392, 0.95, 1.36, 0.398, "glass", 0.001)
    m.box(-0.95, 1.36, 0.385, 0.95, 1.38, 0.405, "stainless", 0.003)
    m.box(-0.78, 0.96, -0.30, 0.02, 0.985, 0.26, "steel_dark", 0.005)                              # the hot plate and what is on it
    for _ in range(90):
        a, q = rng.uniform(0, 6.28), rng.uniform(0, 0.16)
        f = Model().box(-0.022, 0, -0.008, 0.022, 0.006, 0.008, rng.choice(("fruit_yellow", "paper", "fruit_green", "fruit_orange", "card")), 0.002)
        m.put(f, x=-0.38 + q * math.cos(a) * 1.4, y=0.985 + 0.045 * (1 - q / 0.16) * rng.random() + 0.001, z=-0.02 + q * math.sin(a), yaw=rng.uniform(0, 6), pitch=rng.uniform(-0.4, 0.4))
    for x, y in ((-0.45, 0.03), (-0.30, 0.05)):                                                 # the two blades
        m.box(x, 0.99 + y, -0.10, x + 0.004, 1.09 + y, 0.02, "stainless", 0.001).tube((x + 0.002, 1.09 + y, -0.04), (x + 0.002, 1.20 + y, -0.04), 0.011, 0.011, "wood", 8)
    for i, what in enumerate(("fruit_green", "fruit_orange", "paper", "fruit_red")):
        x = 0.22 + (i % 2) * 0.30
        z = -0.18 + (i // 2) * 0.28
        m.lathe([(0, 0), (0.085, 0), (0.12, 0.09), (0.125, 0.09), (0.09, -0.002)], "stainless", 20, x, 0.965, z)
        m.lathe([(0.10, 0.06), (0.06, 0.095), (0, 0.11)], what, 16, x, 0.965, z)

    def roof(u, v):
        z = -0.62 + 1.25 * v
        return (-1.12 + 2.24 * u, 2.10 + 0.20 * math.cos(math.pi * (v - 0.5)), z)
    for i in range(8):
        m.sheet(lambda u, v, i=i: roof((i + u) / 8, v), 1, 10, "cloth" if i % 2 == 0 else "cloth_white", 0.003)
        m.sheet(lambda u, v, i=i: (roof((i + u) / 8, 1)[0], 2.10 - 0.15 * v - 0.03 * v * math.sin(math.pi * u), 0.635), 6, 2, "cloth" if i % 2 == 0 else "cloth_white", 0.003)
    for s in (-1, 1):
        x = s * 0.62
        m.tube((x, 0.29, 0.43), (x, 0.29, 0.47), 0.045, 0.045, "steel_dark", 12)
        m.lathe([(0.24, -0.02), (0.29, -0.02), (0.30, 0.0), (0.29, 0.02), (0.24, 0.02)], "rubber", 28)
        ring = m.v[-140:]
        m.v[-140:] = [(x + a, 0.30 - c, 0.45 + b) for a, b, c in ring]
        for k in range(10):
            a = TAU * k / 10
            m.tube((x, 0.30, 0.45), (x + 0.25 * math.cos(a), 0.30 + 0.25 * math.sin(a), 0.45), 0.004, 0.004, "zinc", 5)
        m.box(s * 0.85 - 0.02, 0, -0.38, s * 0.85 + 0.02, 0.44, -0.34, "zinc", 0.004)
    m.put(haven("small_lpg_tank"), x=0.75, z=-0.66)
    return m


@part
def ThreeWheelBoard():
    """The board of a three-wheeler stand on two posts: a yellow field with a drawing of the vehicle."""
    m = Model()
    for x in (-0.62, 0.62):
        m.tube((x, -0.4, 0), (x, 2.35, 0), 0.026, 0.026, "zinc", 12)
    m.box(-0.75, 1.50, 0.026, 0.75, 2.32, 0.040, "sign_yellow", 0.004)
    _band(m, [(-0.72, 1.53), (0.72, 1.53), (0.72, 2.29), (-0.72, 2.29), (-0.72, 1.53)], 0.03, 0.001, "sign_black")
    m.v[-20:] = [(x, y, z + 0.0412) for x, y, z in m.v[-20:]]
    p = Model()
    p.plate([(-0.34, 0.10), (0.30, 0.10), (0.33, 0.24), (0.16, 0.30), (-0.34, 0.30)], 0, 0.0012, "sign_red")
    p.plate([(-0.36, 0.30), (0.15, 0.30), (0.20, 0.52), (0.10, 0.60), (-0.32, 0.60), (-0.37, 0.52)], 0, 0.0012, "sign_black")
    p.plate([(-0.20, 0.33), (0.10, 0.33), (0.13, 0.52), (-0.20, 0.52)], 0.0012, 0.002, "sign_white")
    for x in (-0.22, 0.26):
        p.plate(_circle(0.085, 24, x, 0.09), 0.0012, 0.0024, "sign_black").plate(_circle(0.035, 16, x, 0.09), 0.0024, 0.0030, "sign_white")
    m.put(p, y=1.57, z=0.0405)
    return m


@part
def Dustbin():
    """A wheeled bin of the council, 240 litres. The instance colour says green, blue or orange."""
    m = Model()
    rows = [(0.03, 0.21, 0.24), (0.10, 0.225, 0.26), (0.90, 0.285, 0.33), (0.96, 0.29, 0.335)]
    ring = [(-1, -0.9), (-0.9, -1), (0.9, -1), (1, -0.9), (1, 0.9), (0.9, 1), (-0.9, 1), (-1, 0.9)]
    v = [(x * a, y, z * b) for y, a, b in rows for x, z in ring]
    m.add(v, [[j * 8 + k, j * 8 + 8 + k, j * 8 + 8 + (k + 1) % 8, j * 8 + (k + 1) % 8] for j in range(3) for k in range(8)] + [list(range(8))], "paint")
    m.box(-0.30, 0.94, -0.35, 0.30, 0.975, 0.35, "paint", 0.012)
    m.sheet(lambda u, w: (-0.30 + 0.60 * u, 0.975 + 0.085 * math.sin(math.pi * min(max(u, 0.0), 1.0)) ** 0.4 * (0.6 + 0.4 * w), -0.33 + 0.69 * w), 14, 6, "paint", 0.004)
    m.box(-0.30, 0.955, 0.33, 0.30, 0.985, 0.375, "paint", 0.008)
    m.tube((-0.24, 0.99, -0.40), (0.24, 0.99, -0.40), 0.016, 0.016, "paint", 10)
    for x in (-0.24, 0.24):
        m.box(x - 0.015, 0.93, -0.41, x + 0.015, 1.0, -0.33, "paint", 0.004)
        m.tube((x - 0.03 if x < 0 else x - 0.02, 0.10, -0.27), (x + 0.02 if x < 0 else x + 0.03, 0.10, -0.27), 0.10, 0.10, "rubber", 20, 0.01)
    m.tube((-0.26, 0.10, -0.27), (0.26, 0.10, -0.27), 0.011, 0.011, "zinc", 8)
    return m


@part
def RubbishBags():
    """Bags and boxes put out for the lorry."""
    m, rng = Model(), random.Random(6)
    bag, box = haven("trashbag"), haven("cardboard_box_01")
    for x, z, a, s in ((-0.35, -0.05, 0.4, 1.0), (0.12, -0.12, 2.0, 0.9), (0.48, 0.05, 4.0, 0.75), (-0.05, 0.22, 5.2, 0.65)):
        m.put(bag, x=x, z=z, yaw=a, size=s)
    m.put(box, x=0.62, y=0.17, z=-0.25, yaw=0.7)
    for _ in range(26):
        m.put(_litter(rng), x=rng.gauss(0, 0.45), y=0.006, z=rng.gauss(0.1, 0.25), yaw=rng.uniform(0, 6), size=1.2)
    return m


def _heap(rx, rz, h, what, seed, n=36, grain=0.02, power=1.25, cut=0.03):
    """A tipped heap: steep at the top, flat where it runs out."""
    m = Model()

    def at(u, v):
        a, q = TAU * u, v
        wob = 1 + 0.16 * noise.noise(Vector((math.cos(a) * 1.3, math.sin(a) * 1.3, seed)))
        x, z = rx * q * wob * math.cos(a), rz * q * wob * math.sin(a)
        y = h * (1 - q) ** power * (1 + 0.25 * noise.noise(Vector((x * 1.8, z * 1.8, seed + 3)))) - cut * q + grain * noise.noise(Vector((x * 9, z * 9, seed))) * (1 - q ** 3)
        return (x, y, -z)
    m.sheet(at, n * 2, n, what)
    m.uv = [None] * len(m.f)
    return m


@part
def RubbishHeap():
    """Loose rubbish at a corner: plastic, paper, leaves, coconut husks."""
    m, rng = _heap(1.05, 0.65, 0.34, "mud", 2.0, 24, 0.04), random.Random(13)
    for i in range(210):
        a, q = rng.uniform(0, TAU), rng.random() ** 0.7
        x, z = 1.0 * q * math.cos(a), 0.62 * q * math.sin(a)
        m.put(_litter(rng), x=x, y=0.34 * (1 - q) ** 1.25 + 0.02, z=z, yaw=rng.uniform(0, 6), pitch=rng.uniform(-0.7, 0.7), roll=rng.uniform(-0.7, 0.7), size=rng.uniform(1.0, 2.2))
    for i in range(7):
        a, q = rng.uniform(0, TAU), rng.uniform(0.2, 0.8)
        _king(m, q * math.cos(a), 0.30 * (1 - q) ** 1.2, 0.6 * q * math.sin(a), 0.085, rng, "fruit_brown")
    m.put(haven("trashbag"), x=-0.35, y=0.10, z=0.05, yaw=1.0, size=0.8).put(haven("trashbag"), x=0.42, y=0.06, z=-0.12, yaw=3.0, size=0.7)
    return m


@part
def SandPile():
    return _heap(1.35, 1.0, 0.85, "sand", 5.0)


@part
def MetalPile():
    """Broken stone for concrete, which people here call metal."""
    m, rng = _heap(1.15, 0.9, 0.66, "aggregate", 8.0, 30, 0.03), random.Random(3)
    for _ in range(420):
        a, q = rng.uniform(0, TAU), rng.random() ** 0.5 * 1.12
        s = rng.uniform(0.010, 0.019)
        k = Model().box(-s, -s * 0.7, -s, s, s * 0.7, s, "aggregate", s * 0.5)
        k.v = [(x * rng.uniform(0.7, 1.2), y, z * rng.uniform(0.7, 1.2)) for x, y, z in k.v]
        m.put(k, x=1.15 * q * math.cos(a), y=0.66 * max(1 - q, 0) ** 1.25 + 0.006, z=0.9 * q * math.sin(a), yaw=rng.uniform(0, 6), pitch=rng.uniform(0, 3))
    return m


@part
def CementBags():
    """Fifteen bags on a pallet, half covered."""
    m, rng = Model(), random.Random(4)
    for z in (-0.40, 0.0, 0.40):
        m.rough(-0.75, 0, z - 0.05, 0.75, 0.09, z + 0.05, "wood", 0.1, 0.005, 0.004, seed=z)
    for i in range(7):
        m.rough(-0.75 + i * 0.22, 0.09, -0.48, -0.57 + i * 0.22, 0.115, 0.48, "wood", 0.1, 0.004, 0.003, seed=i)
    bag = haven("cement_bag")
    for layer in range(4):
        for i in range(3 if layer < 3 else 2):
            m.put(bag, x=-0.48 + i * 0.48 + rng.uniform(-0.02, 0.02), y=0.115 + layer * 0.155, z=rng.uniform(-0.02, 0.02), yaw=rng.uniform(-0.05, 0.05) + (math.pi if layer % 2 else 0))
    return m


@part
def BrickPile():
    """Bricks for a new wall, stacked and tipped."""
    m, rng = Model(), random.Random(7)
    L, H, W = 0.215, 0.065, 0.10

    def brick():
        return Model().box(-L / 2, 0, -W / 2, L / 2, H, W / 2, "brick", 0.005)
    for y in range(8):
        for i in range(5):
            for j in range(4):
                if y > 5 and rng.random() < 0.45:
                    continue
                m.put(brick(), x=-0.46 + i * 0.225 + rng.uniform(-0.004, 0.004), y=y * 0.0665, z=-0.17 + j * 0.108, yaw=rng.uniform(-0.03, 0.03))
    for _ in range(26):
        m.put(brick(), x=0.72 + rng.uniform(-0.16, 0.35), y=rng.uniform(0, 0.09), z=rng.uniform(-0.3, 0.35), yaw=rng.uniform(0, 6), pitch=rng.uniform(-0.5, 0.5), roll=rng.uniform(-0.4, 0.4))
    return m


@part
def PostBox():
    """The red pillar box of the post: round, with a cap and a black foot."""
    m = Model().lathe([(0, -0.2), (0.235, -0.2), (0.235, 0.16), (0.215, 0.19), (0.20, 0.20)], "black", 36)
    m.lathe([(0.20, 0.19), (0.20, 1.24), (0.215, 1.25), (0.215, 1.28), (0.245, 1.30), (0.25, 1.335), (0.235, 1.355), (0.12, 1.43), (0.03, 1.455), (0, 1.456)], "red", 36)
    m.box(-0.12, 1.10, 0.165, 0.12, 1.145, 0.208, "black", 0.006).box(-0.14, 1.145, 0.16, 0.14, 1.165, 0.235, "red", 0.006)
    m.box(-0.13, 0.42, 0.14, 0.13, 0.96, 0.200, "red", 0.012).box(0.09, 0.66, 0.198, 0.115, 0.71, 0.208, "black", 0.003)
    m.box(-0.075, 0.78, 0.199, 0.075, 0.90, 0.204, "white", 0.002)
    return m


def _buddha(h):
    """A seated figure in meditation, made of soft bodies that are melted into one. h is its height."""
    shapes = [((0, 0.13, 0.02), (0.40, 0.115, 0.27)), ((0.24, 0.13, 0.10), (0.20, 0.10, 0.15)), ((-0.24, 0.13, 0.10), (0.20, 0.10, 0.15)), ((0, 0.20, 0.20), (0.15, 0.05, 0.07)),
              ((0, 0.36, -0.03), (0.185, 0.22, 0.125)), ((0, 0.54, -0.03), (0.215, 0.13, 0.115)), ((0.235, 0.46, -0.01), (0.068, 0.17, 0.075)), ((-0.235, 0.46, -0.01), (0.068, 0.17, 0.075)),
              ((0.20, 0.29, 0.10), (0.065, 0.075, 0.14)), ((-0.20, 0.29, 0.10), (0.065, 0.075, 0.14)), ((0, 0.665, -0.02), (0.062, 0.07, 0.062)), ((0, 0.79, 0.0), (0.098, 0.128, 0.108)),
              ((0, 0.905, -0.02), (0.050, 0.045, 0.050)), ((0, 0.975, -0.02), (0.016, 0.05, 0.016)), ((0.099, 0.775, -0.005), (0.014, 0.05, 0.02)), ((-0.099, 0.775, -0.005), (0.014, 0.05, 0.02)),
              ((0, 0.775, 0.105), (0.015, 0.03, 0.018))]
    verts, faces = [], []
    for (cx, cy, cz), (rx, ry, rz) in shapes:
        b = Model().ball(0, 0, 0, 1, "robe", 20)
        n = len(verts)
        verts += [(cx + x * rx, -(cz + z * rz), cy + y * ry) for x, y, z in b.v]
        faces += [tuple(n + i for i in f) for f in b.f]
    mesh = bpy.data.meshes.new("b")
    mesh.from_pydata(verts, [], faces)
    o = bpy.data.objects.new("b", mesh)
    bpy.context.scene.collection.objects.link(o)
    r = o.modifiers.new("r", "REMESH")
    r.mode, r.voxel_size = "VOXEL", 0.0085
    s = o.modifiers.new("s", "SMOOTH")
    s.factor, s.iterations = 0.5, 6
    out = bpy.data.meshes.new_from_object(o.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    m = Model()
    m.add([(v.co.x * h, v.co.z * h, -v.co.y * h) for v in out.vertices], [tuple(p.vertices) for p in out.polygons], "robe")
    bpy.data.objects.remove(o)
    return m


@part
def Shrine():
    """A small Buddha shrine as at many junctions: a tiled foot, a glass case on four pillars, a stepped roof with a pinnacle, and a shelf for flowers and lamps."""
    m, rng = Model(), random.Random(21)
    m.rough(-0.95, -0.4, -0.85, 0.95, 0.14, 1.05, "whitewash", 0.1, 0.012, 0.004, 0.008, 1.0)
    m.box(-0.72, 0.14, -0.70, 0.72, 1.02, 0.58, "whitewash", 0.012)
    m.box(-0.74, 0.14, 0.575, 0.74, 0.30, 0.592, "tower_orange", 0.003)
    m.box(-0.80, 1.02, -0.78, 0.80, 1.10, 0.66, "whitewash", 0.012)
    for x in (-0.62, 0.62):
        for z in (-0.58, 0.48):
            m.box(x - 0.06, 1.10, z - 0.06, x + 0.06, 2.20, z + 0.06, "whitewash", 0.01)
            m.box(x - 0.08, 1.10, z - 0.08, x + 0.08, 1.17, z + 0.08, "gold", 0.008).box(x - 0.08, 2.10, z - 0.08, x + 0.08, 2.16, z + 0.08, "gold", 0.008)
    m.box(-0.56, 1.10, -0.60, 0.56, 2.20, -0.56, "sign_blue", 0.004)
    for a in ((-0.56, 0.475, 0.56, 0.481), (-0.623, -0.52, -0.617, 0.42), (0.617, -0.52, 0.623, 0.42)):
        m.box(a[0], 1.10, a[1], a[2], 2.20, a[3], "glass", 0.001)
    m.box(-0.008, 1.10, 0.470, 0.008, 2.20, 0.488, "gold", 0.002)
    m.box(-0.40, 1.10, -0.48, 0.40, 1.20, 0.12, "whitewash", 0.01).box(-0.34, 1.20, -0.44, 0.34, 1.28, 0.06, "gold", 0.012)
    m.put(_buddha(0.80), y=1.265, z=-0.19)
    m.lathe([(0, -0.006), (0.21, -0.006), (0.225, 0), (0.21, 0.006), (0, 0.006)], "gold", 32)                       # the halo behind the head
    ring = m.v[-(3 * 32 + 2):]
    m.v[-(3 * 32 + 2):] = [(x, 1.93 - z, -0.40 + y) for x, y, z in ring]
    y = 2.20
    for a, h in ((0.86, 0.09), (0.70, 0.10), (0.50, 0.12), (0.32, 0.12)):
        m.box(-a, y, -a * 0.92 - 0.05, a, y + h * 0.5, a * 0.92 - 0.05, "whitewash", 0.012).box(-a * 0.93, y + h * 0.5, -a * 0.86 - 0.05, a * 0.93, y + h, a * 0.86 - 0.05, "tower_orange", 0.01)
        y += h
    m.lathe([(0.20, 0), (0.21, 0.05), (0.17, 0.16), (0.09, 0.22), (0.05, 0.25), (0.06, 0.28), (0.03, 0.38), (0.012, 0.52), (0, 0.55)], "gold", 24, 0, y, -0.05)
    m.box(-0.62, 0.80, 0.58, 0.62, 0.85, 0.92, "whitewash", 0.008)
    for x in (-0.5, 0.5):
        m.box(x - 0.03, 0.14, 0.80, x + 0.03, 0.80, 0.86, "whitewash", 0.006)
    for i in range(7):                                           # clay lamps, then flowers
        m.lathe([(0, 0), (0.024, 0), (0.042, 0.018), (0.040, 0.022), (0.022, 0.008), (0, 0.008)], "tower_orange", 14, -0.5 + 0.166 * i, 0.85, 0.84)
    for _ in range(70):
        m.ball(rng.uniform(-0.52, 0.52), 0.862 + rng.uniform(0, 0.02), rng.uniform(0.63, 0.77), rng.uniform(0.013, 0.022), rng.choice(("flag_white", "flag_white", "flag_yellow", "fruit_red")), 6, 0.6)
    m.box(-0.05, 2.12, 0.30, 0.05, 2.17, 0.40, "lamp_globe", 0.01)
    return m


def _cord(m, w, sag, z=0.0):
    def y(x):
        return -sag * (1 - (2 * x / w) ** 2)
    m.bent([(-w / 2 + w * k / 16, y(-w / 2 + w * k / 16), z) for k in range(17)], 0.0035, "white", 5)
    return y


@part
def FlagString():
    """5 m of cord with ten Buddhist flags. Its ends are at y 0."""
    m, rng = Model(), random.Random(3)
    y = _cord(m, 5.0, 0.20)
    fields = ("flag_blue", "flag_yellow", "flag_red", "flag_white", "flag_orange")
    for i in range(10):
        x, w, h = -2.42 + i * 0.5, 0.34, 0.23
        a, s = rng.uniform(-0.35, 0.35), rng.uniform(0, 6)

        def at(u, v, x=x, a=a, s=s):
            wave = 0.022 * math.sin(5 * u + s) * v
            return (x + w * u, y(x + w * u) - h * v, a * h * v + wave)
        for k, what in enumerate(fields):
            m.sheet(lambda u, v, k=k: at((k + u) / 6, v), 2, 5, what, 0.0012)
            m.sheet(lambda u, v, k=k: at((5 + u) / 6, (k + v) / 5), 2, 1, what, 0.0012)
    return m


@part
def FlagBunting():
    """5 m of cord with small pointed flags in bright plastic."""
    m, rng = Model(), random.Random(9)
    y = _cord(m, 5.0, 0.22)
    for i in range(20):
        x, what = -2.45 + i * 0.25, ("flag_red", "flag_yellow", "fruit_green", "flag_blue", "flag_white", "flag_orange")[i % 6]
        a = rng.uniform(-0.5, 0.5)
        pts = [(x, y(x), 0), (x + 0.18, y(x + 0.18), 0), (x + 0.09, y(x + 0.09) - 0.24, 0.24 * math.sin(a))]
        m.add(pts + [(p[0], p[1], p[2] - 0.001) for p in pts], [[0, 2, 1], [3, 4, 5]], what)
    return m


@part
def Banner():
    """A cloth banner of 4 by 0.9 m with cords at its corners. Its middle is at the origin; what is printed on it is up to the game."""
    m, w, h = Model(), 4.0, 0.9

    def at(u, v):
        x = -w / 2 + w * u
        belly = 0.10 * math.sin(math.pi * u) * math.sin(math.pi * v) + 0.03 * math.sin(9 * u + 3 * v)
        return (x, -h / 2 + h * v - 0.05 * math.sin(math.pi * u), belly)
    n = len(m.f)
    m.sheet(at, 40, 12, "cloth")
    m.uv = m.uv[:n] + [tuple((i % 41 / 40, i // 41 / 12) for i in f) for f in m.f[n:]]                          # 0 to 1 over the cloth, for a picture
    for sx in (-1, 1):
        m.box(sx * w / 2 - 0.02, -h / 2 - 0.02, -0.02, sx * w / 2 + 0.02, h / 2 + 0.02, 0.02, "wood", 0.006)
        for sy in (-1, 1):
            m.tube((sx * w / 2, sy * h / 2, 0), (sx * (w / 2 + 0.55), sy * (h / 2 + 0.10), 0), 0.004, 0.004, "white", 5)
    return m


@part
def Chair():
    return Model().put(haven("plastic_monobloc_chair_01"))


@part
def Crates():
    """Plastic crates in two stacks, as beside every shop that sells drinks."""
    m, c = Model(), haven("plastic_crate_02")
    for x, n in ((-0.27, 3), (0.27, 2)):
        for k in range(n):
            m.put(c, x=x, y=0.235 * k, yaw=0.03 * (k - 1))
    return m


@part
def LpgCage():
    """The cage in front of a shop with gas bottles, blue and yellow."""
    m, rng = Model(), random.Random(1)
    w, d, h = 1.5, 0.62, 1.45
    for x in (-w / 2, 0, w / 2):
        for z in (-d / 2, d / 2):
            m.box(x - 0.016, 0, z - 0.016, x + 0.016, h, z + 0.016, "gate_paint", 0.003)
    for y in (0.08, 0.76, h - 0.03):
        for z in (-d / 2, d / 2):
            m.box(-w / 2, y - 0.014, z - 0.014, w / 2, y + 0.014, z + 0.014, "gate_paint", 0.003)
        for x in (-w / 2, w / 2):
            m.box(x - 0.014, y - 0.014, -d / 2, x + 0.014, y + 0.014, d / 2, "gate_paint", 0.003)
    m.box(-w / 2, 0.075, -d / 2, w / 2, 0.082, d / 2, "gate_paint", 0.001).box(-w / 2, 0.755, -d / 2, w / 2, 0.762, d / 2, "gate_paint", 0.001).box(-w / 2 - 0.03, h, -d / 2 - 0.03, w / 2 + 0.03, h + 0.006, d / 2 + 0.03, "zinc", 0.001)
    for side in (-d / 2, d / 2):                                 # wire mesh
        for i in range(29):
            x = -w / 2 + w * (i + 0.5) / 29
            m.tube((x, 0.08, side), (x, h - 0.03, side), 0.0022, 0.0022, "gate_paint", 4)
        for j in range(26):
            y = 0.10 + j * 0.051
            m.tube((-w / 2, y, side), (w / 2, y, side), 0.0022, 0.0022, "gate_paint", 4)
    for shelf in (0.082, 0.762):
        for i in range(4):
            if rng.random() < 0.15:
                continue
            what = "gas_blue" if i < 2 else "gas_yellow"
            x = -0.55 + i * 0.365
            m.lathe([(0, 0.03), (0.10, 0.03), (0.148, 0.09), (0.150, 0.33), (0.115, 0.42), (0.04, 0.455), (0, 0.455)], what, 22, x, shelf, 0.0)
            m.lathe([(0.105, 0.0), (0.108, 0.0), (0.108, 0.06), (0.105, 0.06)], what, 20, x, shelf, 0.0)
            m.tube((x, shelf + 0.45, 0), (x, shelf + 0.50, 0), 0.016, 0.014, "gold", 8)
            for k in range(3):
                a = k * TAU / 3
                m.tube((x + 0.075 * math.cos(a), shelf + 0.42, 0.075 * math.sin(a)), (x + 0.075 * math.cos(a), shelf + 0.56, 0.075 * math.sin(a)), 0.008, 0.008, what, 6)
            m.bent([(x + 0.08 * math.cos(TAU * k / 16), shelf + 0.56, 0.08 * math.sin(TAU * k / 16)) for k in range(17)], 0.009, what, 6)
    return m


@part
def Bench():
    """A concrete bench, given by somebody to the town."""
    m = Model()
    for x in (-0.55, 0.55):
        m.rough(x - 0.05, -0.05, -0.20, x + 0.05, 0.41, 0.20, "concrete", 0.05, 0.012, 0.004, 0.012, x)
        m.put(Model().rough(x - 0.05, 0, -0.04, x + 0.05, 0.45, 0.04, "concrete", 0.05, 0.012, 0.004, 0.012, x + 2), y=0.40, z=-0.19, pitch=-0.16)
    m.rough(-0.80, 0.41, -0.22, 0.80, 0.47, 0.24, "concrete", 0.05, 0.014, 0.003, 0.014, 5.0)
    m.put(Model().rough(-0.80, 0, -0.025, 0.80, 0.30, 0.025, "concrete", 0.05, 0.012, 0.003, 0.012, 6.0), y=0.56, z=-0.20, pitch=-0.16)
    return m


# Landmarks

CLOCK_Y, CLOCK_Z = 16.0, 2.06


def _shaft(m, rows, what, corner, cut=0.34):
    """A square tower with cut corners. rows: (height, half width)."""
    for (y0, h0), (y1, h1) in zip(rows, rows[1:]):
        for k in range(4):
            t = move(yaw=k * math.pi / 2)
            f = Model()
            f.add([(-h0 + cut, y0, h0), (h0 - cut, y0, h0), (h1 - cut, y1, h1), (-h1 + cut, y1, h1)], [[0, 1, 2, 3]], what)
            f.add([(h0 - cut, y0, h0), (h0, y0, h0 - cut), (h1, y1, h1 - cut), (h1 - cut, y1, h1)], [[0, 1, 2, 3]], corner)
            m.put(f, t)
    for y, h, up in ((rows[0][0], rows[0][1], False), (rows[-1][0], rows[-1][1], True)):
        ring = [(-h + cut, h), (h - cut, h), (h, h - cut), (h, -h + cut), (h - cut, -h), (-h + cut, -h), (-h, -h + cut), (-h, h - cut)]
        m.add([(x, y, z) for x, z in ring], [list(range(8)) if up else list(range(8))[::-1]], what)


def _arch_band(m, w0, w1, y0, y1, z0, z1, what, n=20):
    """A frame round an arched opening: inner half width w0, outer w1, from y0, the arch springs at y1."""
    line = [(w0, y0), (w0, y1)] + [(w0 * math.cos(math.pi * k / n), y1 + w0 * math.sin(math.pi * k / n)) for k in range(1, n)] + [(-w0, y1), (-w0, y0)]
    out = [(w1, y0), (w1, y1)] + [(w1 * math.cos(math.pi * k / n), y1 + w1 * math.sin(math.pi * k / n)) for k in range(1, n)] + [(-w1, y1), (-w1, y0)]
    c = len(line)
    v = [(x, y, z) for z in (z0, z1) for x, y in line + out]
    f = []
    for k in range(c - 1):
        a, b, p, q = k, k + 1, c + k, c + k + 1
        t = 2 * c
        f += [[t + a, t + p, t + q, t + b], [a, b, q, p], [p, q, t + q, t + p], [b, a, t + a, t + b]]
    f += [[0, c, 3 * c, 2 * c], [2 * c - 1, c - 1, 3 * c - 1, 4 * c - 1]]
    m.add(v, f, what)


@part
def ClockTower():
    """The clock tower of Piliyandala, finished on 30 April 1953: 23.8 m high, 4.9 m wide, three storeys, brick and cement, a dial on each side.
    Known: those sizes, dials over 1.52 m wide, a minute hand of 0.76 m, an hour hand of 0.61 m and three bells. The proportions, the colours, the
    arches and the eight-sided crown follow the tower of the Godot game (landmarks.gd). The mouldings, louvres and steps are estimated.
    The dials are at y 16.0, 2.06 m from the middle; their hands are parts of their own."""
    m = Model()
    m.rough(-3.25, -1.0, -3.25, 3.25, 0.14, 3.25, "concrete", 0.25, 0.03, 0.008, 0.02, 2.0).rough(-2.98, 0.0, -2.98, 2.98, 0.30, 2.98, "concrete", 0.25, 0.025, 0.006, 0.02, 3.0)
    cream, orange = "tower_cream", "tower_orange"

    def shaft(*rows, a=cream, b=cream, cut=0.34):
        _shaft(m, rows, a, b, cut)
    shaft((0.28, 2.50), (0.72, 2.50), (0.80, 2.45), (3.95, 2.40))
    shaft((3.93, 2.46), (4.02, 2.52), (4.10, 2.74), (4.36, 2.74), (4.40, 2.66), (4.62, 2.18), a=orange, b=orange, cut=0.36)
    shaft((4.55, 2.14), (17.55, 1.90), b=orange)
    for y in (8.92, 13.42):                                      # thin bands between the storeys
        h = 2.14 - 0.24 * (y - 4.55) / 13.0
        shaft((y, h + 0.01), (y + 0.03, h + 0.07), (y + 0.15, h + 0.07), (y + 0.20, h + 0.005), a=orange, b=orange)
    shaft((17.45, 1.92), (17.52, 2.02), (17.64, 2.02), (17.70, 1.84), a=orange, b=orange)
    shaft((17.62, 1.80), (21.30, 1.77), b=orange)
    shaft((21.20, 1.78), (21.32, 1.94), (21.46, 1.94), (21.52, 1.84), cut=0.40)
    q = math.pi / 8

    def crown(rows, what):
        c = Model().lathe(rows, what, 8)
        m.put(c, yaw=q)
    crown([(0, 21.45), (1.74, 21.45), (1.74, 21.62), (1.68, 21.66), (1.66, 23.40), (1.72, 23.44), (1.84, 23.56), (1.84, 23.72), (1.76, 23.80), (0, 23.80)], cream)
    for k in range(8):
        t = Model().box(-0.26, 22.05, 1.50, 0.26, 23.05, 1.560, "tower_orange", 0.01).box(-0.19, 22.12, 1.52, 0.19, 22.98, 1.572, "black", 0.004)
        for i in range(5):
            t.put(Model().box(-0.19, -0.006, -0.05, 0.19, 0.006, 0.05, "tower_cream", 0.002), y=22.22 + i * 0.17, z=1.572, pitch=-0.6)
        m.put(t, yaw=k * math.pi / 4)
    m.lathe([(0.10, 23.78), (0.10, 23.86), (0.04, 23.92), (0.03, 24.05), (0.018, 25.6), (0.005, 27.2), (0, 27.2)], "steel_dark", 12)
    side = Model()
    _arch_band(side, 0.48, 0.66, 0.30, 2.30, 2.38, 2.60, orange)
    side.box(-0.76, 0.28, 2.36, -0.48, 0.52, 2.64, orange, 0.01).box(0.48, 0.28, 2.36, 0.76, 0.52, 2.64, orange, 0.01)
    side.plate([(0.10, 2.94), (0.14, 3.16), (-0.14, 3.16), (-0.10, 2.94)], 2.40, 2.66, cream)                     # keystone
    side.plate([(-0.48, 0.30), (0.48, 0.30), (0.48, 2.30)] + [(0.48 * math.cos(math.pi * k / 16), 2.30 + 0.48 * math.sin(math.pi * k / 16)) for k in range(1, 16)] + [(-0.48, 2.30)], 2.40, 2.462, "steel_dark")
    for x in (-0.32, -0.16, 0.0, 0.16, 0.32):
        side.box(x - 0.012, 0.32, 2.462, x + 0.012, 2.62, 2.482, "zinc", 0.003)
    for y in (6.0, 10.4):                                        # slot windows with a sill and a hood
        z = 2.14 - 0.24 * (y + 0.8 - 4.55) / 13.0
        side.box(-0.24, y - 0.10, z - 0.10, 0.24, y, z + 0.10, orange, 0.01).box(-0.24, y + 1.60, z - 0.10, 0.24, y + 1.72, z + 0.13, orange, 0.01)
        for s in (-1, 1):
            side.box(s * 0.14, y, z - 0.10, s * 0.21, y + 1.60, z + 0.05, cream, 0.006)
        side.box(-0.14, y, z - 0.10, 0.14, y + 1.60, z + 0.012, "glass_dark", 0.002)
        for i in range(7):
            side.box(-0.14, y + 0.2 + i * 0.2, z, 0.14, y + 0.216 + i * 0.2, z + 0.022, "steel_dark", 0.002)
    # The opening for the bells: two columns, louvres, a stepped hood.
    side.box(-0.55, 17.95, 1.72, 0.55, 20.10, 1.812, "black", 0.004)
    for i in range(13):
        side.put(Model().box(-0.46, -0.009, -0.07, 0.46, 0.009, 0.07, cream, 0.003), y=18.10 + i * 0.152, z=1.86, pitch=-0.65)
    for x in (-0.58, 0.58):
        side.lathe([(0.15, 17.90), (0.15, 18.02), (0.115, 18.08), (0.10, 19.86), (0.115, 19.90), (0.15, 19.96), (0.15, 20.10)], orange, 20, x, 0, 1.90)
    side.box(-0.84, 20.10, 1.70, 0.84, 20.27, 2.09, cream, 0.015).box(-0.84, 17.72, 1.70, 0.84, 17.90, 2.09, cream, 0.015)
    for a, y0, y1 in ((0.56, 20.27, 20.58), (0.39, 20.58, 20.84), (0.21, 20.84, 21.06)):
        side.box(-a, y0, 1.70, a, y1, 1.90, orange, 0.012)
    # The dial in its ring.
    dial = Model().lathe([(0, 0.0), (0.80, 0.0), (0.80, 0.03), (0, 0.034)], "clock_dial", 64)
    dial.lathe([(0.79, -0.12), (1.04, -0.12), (1.04, 0.06), (1.00, 0.10), (0.86, 0.10), (0.79, 0.05)], orange, 64)
    for k in range(60):
        r0, w = (0.675, 0.017) if k % 5 == 0 else (0.725, 0.007)
        dial.put(Model().box(r0, 0.030, -w, 0.765, 0.038, w, "sign_black", 0.0005), yaw=TAU * k / 60)
    face = Model()
    face.v, face.f, face.s, face.uv = [(x, -z, y) for x, y, z in dial.v], dial.f, dial.s, dial.uv
    for n in range(1, 13):
        a = TAU * n / 12
        t = Model()
        _letters(t, str(n), 0.20, 0.036, "sign_black")
        face.put(t, x=0.56 * math.sin(a), y=0.56 * math.cos(a))
    side.put(face, y=CLOCK_Y, z=CLOCK_Z - 0.04)
    for k in range(4):
        m.put(side, yaw=k * math.pi / 2)
        rail = Model()
        for i in range(24):
            rail.tube((-2.85 + i * 0.248, 0.28, 2.88), (-2.85 + i * 0.248, 1.10, 2.88), 0.009, 0.009, "steel_dark", 6)
        for y in (0.42, 1.08):
            rail.box(-2.88, y, 2.865, 2.88, y + 0.035, 2.895, "steel_dark", 0.004)
        rail.rough(-2.98, 0.28, 2.78, -2.78, 1.24, 2.98, cream, 0.07, 0.015, 0.003, 0.01, k)
        m.put(rail, yaw=k * math.pi / 2)
    return m


def _hand(length, w, tail):
    return Model().plate([(-w, -tail), (w, -tail), (w * 0.72, length * 0.80), (0, length), (-w * 0.72, length * 0.80)], 0, 0.012, "sign_black").put(
        Model().tube((0, 0, -0.01), (0, 0, 0.02), w * 1.5, w * 1.5, "sign_black", 20))


@part
def ClockHourHand():
    """0.61 m, points up at twelve. It turns about z."""
    return _hand(0.61, 0.035, 0.13)


@part
def ClockMinuteHand():
    """0.76 m."""
    return _hand(0.76, 0.024, 0.17)


@part
def Stupa():
    """A white dagoba in the bubble shape, 1 m in radius over its terrace; the rules pull it to its size."""
    m = Model().lathe([(1.0, -0.12), (1.0, 0.015), (0.985, 0.022), (0, 0.022)], "granite", 96)
    m.lathe([(0.90, 0.02), (0.90, 0.062), (0.905, 0.066), (0.905, 0.074), (0.85, 0.078), (0.85, 0.116), (0.855, 0.120), (0.855, 0.128), (0.80, 0.132), (0.80, 0.168), (0.805, 0.172), (0.805, 0.180), (0.72, 0.184)], "whitewash", 96)
    dome = []
    for k in range(33):
        a = -0.20 + (1.40 + 0.20) * k / 32
        dome.append((0.70 * math.cos(a), 0.184 + 0.70 * (math.sin(a) + math.sin(0.20)) * 0.99))
    m.lathe(dome, "whitewash", 96)
    y = dome[-1][1] - 0.012
    m.box(-0.150, y - 0.03, -0.150, 0.150, y + 0.145, 0.150, "whitewash", 0.004)
    for a, h in ((0.160, 0.0), (0.172, 0.014)):
        m.box(-a, y + 0.145 + h, -a, a, y + 0.160 + h, a, "whitewash", 0.003).box(-a, y - 0.004 - h * 0.3, -a, a, y + 0.012, a, "whitewash", 0.003)
    for k in range(4):                                           # the sun on each side of the square
        t = Model().lathe([(0.052, 0), (0.052, 0.006), (0, 0.010)], "gold", 24)
        t.v = [(x, -z, h) for x, h, z in t.v]
        m.put(t, m=move(yaw=k * math.pi / 2) @ move(0, y + 0.075, 0.150))
    y += 0.175
    rings = []
    for k in range(17):
        u = k / 16
        r = 0.112 * (1 - u) + 0.030 * u
        rings += [(r, y + 0.60 * u), (r * 1.02, y + 0.60 * u + 0.012), (r * 0.86, y + 0.60 * u + 0.024)]
    m.lathe(rings, "whitewash", 48)
    m.lathe([(0.030, 0), (0.048, 0.03), (0.018, 0.075), (0.028, 0.105), (0.006, 0.17), (0.003, 0.215), (0, 0.22)], "gold", 24, 0, y + 0.62, 0)
    for k in range(4):                                           # altars at the four sides, and steps
        t = Model().box(-0.085, 0.02, 0.84, 0.085, 0.16, 0.945, "whitewash", 0.003).box(-0.10, 0.155, 0.83, 0.10, 0.17, 0.955, "whitewash", 0.002)
        t.box(-0.07, 0.17, 0.80, 0.07, 0.32, 0.84, "whitewash", 0.003).plate([(-0.085, 0.32), (0.085, 0.32), (0.0, 0.39)], 0.795, 0.845, "tower_orange")
        m.put(t, yaw=k * math.pi / 2)
    return m


@part
def BoTerrace():
    """The walled terrace of a sacred fig, 1 m from its middle to a side; the rules pull it in x and z. The tree is planted by others at its middle, 1.1 m up."""
    m = Model()
    m.box(-1, -0.9, -1, 1, 1.02, 1, "whitewash", 0.004).box(-0.93, 1.0, -0.93, 0.93, 1.10, 0.93, "sand", 0.004)
    for y0, y1, g in ((0.0, 0.22, 0.035), (0.96, 1.16, 0.03)):
        m.box(-1 - g, y0, -1 - g, 1 + g, y1, -0.92, "whitewash", 0.006).box(-1 - g, y0, 0.92, 1 + g, y1, 1 + g, "whitewash", 0.006)
        m.box(-1 - g, y0, -0.94, -0.92, y1, 0.94, "whitewash", 0.006).box(0.92, y0, -0.94, 1 + g, y1, 0.94, "whitewash", 0.006)
    return m


@part
def BoRailing():
    """1.2 m of the golden railing on that terrace, with a lotus on each post."""
    m = Model()
    for x in (-0.6,):
        m.box(x - 0.03, 0, -0.03, x + 0.03, 0.80, 0.03, "gold", 0.006).lathe([(0.03, 0), (0.045, 0.03), (0.03, 0.07), (0, 0.11)], "gold", 14, x, 0.80, 0)
    for y in (0.10, 0.66):
        m.box(-0.6, y, -0.012, 0.6, y + 0.03, 0.012, "gold", 0.003)
    for i in range(7):
        x = -0.45 + i * 0.15
        m.tube((x, 0.12, 0), (x, 0.67, 0), 0.008, 0.008, "gold", 8)
        m.plate(_circle(0.032, 14, x, 0.40), -0.004, 0.004, "gold")
    return m


@part
def OilLampStand():
    """The rack for oil lamps at a temple, with rows of small flames' cups under a roof."""
    m = Model()
    for x in (-0.7, 0.7):
        m.box(x - 0.02, 0, -0.22, x + 0.02, 1.35, -0.18, "steel_dark", 0.004).box(x - 0.02, 0, 0.18, x + 0.02, 1.35, 0.22, "steel_dark", 0.004)
    for y in (0.70, 0.90, 1.10):
        z = 0.12 - (y - 0.70) * 0.6
        m.box(-0.70, y, z - 0.07, 0.70, y + 0.012, z + 0.07, "steel_dark", 0.002)
        for i in range(11):
            m.lathe([(0, 0), (0.022, 0), (0.038, 0.018), (0.036, 0.022), (0.02, 0.008), (0, 0.008)], "tower_orange", 12, -0.62 + i * 0.124, y + 0.012, z)
    m.plate([(-0.78, 1.35), (0.78, 1.35), (0.0, 1.62)], -0.02, 0.0, "steel_dark")
    m.sheet(lambda u, v: (-0.80 + 1.6 * u, 1.36 + 0.26 * (1 - abs(2 * u - 1)), -0.32 + 0.64 * v), 8, 1, "rust", 0.003)
    return m


@part
def FuelCanopy():
    """The flat roof of a filling station on four columns: 12 by 7.8 m, 4.7 m clear. The rules pull it a little. Its colours are invented, no company's."""
    m, x, z = Model(), 6.0, 3.9
    m.box(-x, 4.70, -z, x, 5.42, z, "white", 0.03)
    m.box(-x - 0.03, 4.86, -z - 0.03, x + 0.03, 5.34, z + 0.03, "sign_blue", 0.01).box(-x - 0.045, 4.86, -z - 0.045, x + 0.045, 4.96, z + 0.045, "sign_red", 0.01)
    m.box(-x - 0.045, 4.99, -z - 0.045, x + 0.045, 5.03, z + 0.045, "sign_yellow", 0.006)
    for i in range(24):                                          # joints of the ceiling
        a = -x + 0.25 + i * 0.5
        m.box(a - 0.006, 4.694, -z + 0.1, a + 0.006, 4.702, z - 0.1, "grey_paint", 0.001)
    for sx in (-3.3, 3.3):
        for sz in (-2.42, 2.42):
            m.box(sx - 0.17, -0.8, sz - 0.17, sx + 0.17, 4.72, sz + 0.17, "white", 0.02).box(sx - 0.18, 0.10, sz - 0.18, sx + 0.18, 1.0, sz + 0.18, "sign_blue", 0.01)
        for lz in (-1.2, 1.2):
            m.box(sx - 0.30, 4.675, lz - 0.30, sx + 0.30, 4.70, lz + 0.30, "lamp_led", 0.005)
    return m


@part
def FuelIsland():
    """A raised island of 6 m with two pumps, a bin and a bucket of sand."""
    m = Model().rough(-0.62, -0.6, -3.0, 0.62, 0.16, 3.0, "concrete", 0.12, 0.03, 0.005, 0.02, 3.0)
    for k in range(6):
        for s in (-1, 1):
            m.box(s * 0.615, 0.03, -2.9 + k * 1.0, s * 0.632, 0.15, -2.45 + k * 1.0, "sign_yellow", 0.003)
    for sz in (-0.95, 0.95):
        m.box(-0.26, 0.16, sz - 0.44, 0.26, 1.45, sz + 0.44, "white", 0.02).box(-0.28, 1.45, sz - 0.47, 0.28, 1.86, sz + 0.47, "sign_blue", 0.02)
        m.box(-0.275, 0.16, sz - 0.455, 0.275, 0.42, sz + 0.455, "sign_red", 0.01)
        for s in (-1, 1):
            m.box(s * 0.258, 1.05, sz - 0.32, s * 0.268, 1.36, sz + 0.32, "glass_dark", 0.003)
            for j in range(3):
                m.box(s * 0.268, 1.27 - j * 0.09, sz - 0.12, s * 0.270, 1.32 - j * 0.09, sz + 0.24, "lamp_led", 0.0005)
            for n, e in enumerate((-0.30, 0.30)):
                x = s * 0.30
                m.box(s * 0.255, 0.80, sz + e - 0.04, s * 0.30, 0.98, sz + e + 0.04, "black", 0.008)
                m.bent([(x, 0.95, sz + e), (x + s * 0.05, 1.02, sz + e), (x + s * 0.06, 0.90, sz + e)], 0.018, "fruit_green" if n else "sign_red", 8)
                m.bent([(x + s * 0.04, 0.98, sz + e), (x + s * 0.10, 0.60, sz + e * 1.3), (x + s * 0.06, 0.32, sz + e * 1.5), (x, 0.40, sz + e * 1.55), (x - s * 0.05, 1.30, sz + e * 1.55)], 0.013, "rubber", 8)
    m.lathe([(0, 0.16), (0.11, 0.16), (0.15, 0.46), (0.155, 0.46), (0.115, 0.158)], "sign_red", 20, 0.30, 0, 2.2)
    m.lathe([(0.14, 0.42), (0.05, 0.45), (0, 0.45)], "sand", 16, 0.30, 0, 2.2)
    return m


SLOTS["granite"] = slot("granite_tile", 0.2, False, 0.6)


def brightness(texture):
    """Mean linear brightness of the picture of a surface."""
    file = next(p for p in (folder / texture / "diff.jpg" for folder in (TEXTURES, ROOT / "game" / "assets" / "textures")) if p.exists())
    picture = bpy.data.images.load(str(file), check_existing=True)
    picture.scale(128, 128)
    c = np.array(picture.pixels[:]).reshape(-1, 4)[:, :3]
    return float(np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4).mean())


def main():
    asked = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    known = dict(names())
    if set(known) != set(PARTS):
        raise SystemExit(f"Street.h and street.py differ: {sorted(set(known) ^ set(PARTS))}")
    OUT.mkdir(parents=True, exist_ok=True)
    listing = OUT / "street.json"
    made = json.loads(listing.read_text()) if asked and listing.exists() else dict(parts={}, slots={})
    if not asked:
        for old in OUT.glob("*.glb"):
            old.unlink()
    for name in known:
        if asked and not any(a.lower() in name.lower() for a in asked):
            continue
        random.seed(name)
        about = finish(name, PARTS[name]())
        made["parts"][name] = dict(about, stretched=known[name])
        print(f"{name:20} {about['triangles']:8} {about['min']} {about['max']}", flush=True)
    made["parts"] = {n: made["parts"][n] for n in known if n in made["parts"]}
    used = {s for p in made["parts"].values() for s in p["slots"]}
    pulled = {s for p in made["parts"].values() if p["stretched"] for s in p["slots"]}
    slots = {**made["slots"], **SLOTS}
    for s in used:
        want = slots[s].pop("mean", None)
        if want:
            slots[s]["colour"] = [round(w / brightness(slots[s]["texture"]), 3) for w in want]
    made["slots"] = {s: dict(slots[s], mapping="own" if slots[s].get("own_uv") else "world" if s in pulled else "uv") for s in sorted(used)}
    listing.write_text(json.dumps(made, indent=1))
    print(len(made["parts"]), "parts,", sum(p["triangles"] for p in made["parts"].values()), "triangles")


if __name__ == "__main__":
    bpy.ops.wm.read_factory_settings(use_empty=True)
    main()
