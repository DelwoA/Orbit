"""Blender: build the rooms behind the shop fronts and take one picture of each, with its depth.

Usage: blender -b -P shops.py -- <goods folder> <shops folder> <name or number of a room, or "all"> [samples] [width]
A room is 4.4 m wide, 4 m deep and 2.75 m high. The camera stands in the street, 3.2 m in front of the opening, and the opening fills
the picture exactly. The game (glass.gdshader) follows each line of sight into the picture with the help of the depth, so the room
shifts correctly when you walk past. Writes <room>.png: colour, and in the alpha channel the distance behind the opening / 4 m.
"""
import math
import os
import random
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

GOODS, OUT, WHICH = sys.argv[sys.argv.index("--") + 1:][:3]
REST = sys.argv[sys.argv.index("--") + 4:]
SAMPLES = int(REST[0]) if REST else 96
WIDTH = int(REST[1]) if len(REST) > 1 else 1536
W, D, H, FAR = 4.4, 4.0, 2.75, 3.2
rng = random.Random(1)
_loaded = {}
_mats = {}
_meshes = {}


# ---- materials ----

def mat(name, color, rough=0.6, metal=0.0, glow=0.0):
    if name not in _mats:
        m = bpy.data.materials.new(name)
        m.use_nodes = True
        b = m.node_tree.nodes["Principled BSDF"]
        b.inputs["Base Color"].default_value = (*color, 1)
        b.inputs["Roughness"].default_value = rough
        b.inputs["Metallic"].default_value = metal
        if glow:
            b.inputs["Emission Color"].default_value = (*color, 1)
            b.inputs["Emission Strength"].default_value = glow
        _mats[name] = m
    return _mats[name]


def solid(color, rough=0.55, metal=0.0):
    return mat("c%.3f %.3f %.3f %.2f %.1f" % (*color, rough, metal), color, rough, metal)


def picture(file, rough=0.35):
    if file not in _mats:
        m = bpy.data.materials.new(file)
        m.use_nodes = True
        t = m.node_tree.nodes.new("ShaderNodeTexImage")
        t.image = bpy.data.images.load(os.path.join(OUT, file))
        b = m.node_tree.nodes["Principled BSDF"]
        m.node_tree.links.new(t.outputs["Color"], b.inputs["Base Color"])
        b.inputs["Roughness"].default_value = rough
        _mats[file] = m
    return _mats[file]


def worn(name, color, other, scale=3.0, rough=0.7, bump=0.0):
    """A surface with faint stains of a second colour."""
    other = tuple(a + (b - a) * 0.45 for a, b in zip(color, other))
    if name not in _mats:
        m = bpy.data.materials.new(name)
        m.use_nodes = True
        n, l = m.node_tree.nodes, m.node_tree.links
        b = n["Principled BSDF"]
        place = n.new("ShaderNodeTexCoord")
        noise = n.new("ShaderNodeTexNoise")
        noise.inputs["Scale"].default_value = scale
        noise.inputs["Detail"].default_value = 8
        ramp = n.new("ShaderNodeValToRGB")
        ramp.color_ramp.elements[0].position, ramp.color_ramp.elements[1].position = 0.42, 0.72
        ramp.color_ramp.elements[0].color, ramp.color_ramp.elements[1].color = (*color, 1), (*other, 1)
        l.new(place.outputs["Object"], noise.inputs["Vector"])
        l.new(noise.outputs["Fac"], ramp.inputs["Fac"])
        l.new(ramp.outputs["Color"], b.inputs["Base Color"])
        b.inputs["Roughness"].default_value = rough
        _mats[name] = m
    return _mats[name]


def cloth(i):
    """Printed cloth: checks, stripes, flowers or plain."""
    name = f"cloth{i}"
    if name not in _mats:
        r = random.Random(i)
        m = bpy.data.materials.new(name)
        m.use_nodes = True
        n, l = m.node_tree.nodes, m.node_tree.links
        b = n["Principled BSDF"]
        b.inputs["Roughness"].default_value = 0.85
        import colorsys
        h = r.random()
        a = colorsys.hsv_to_rgb(h, r.uniform(0.3, 0.9), r.uniform(0.12, 0.75))
        c = colorsys.hsv_to_rgb((h + r.choice([0.08, 0.5, 0.33])) % 1, r.uniform(0.2, 0.8), r.uniform(0.4, 0.85))
        kind = i % 4
        if kind == 0:
            b.inputs["Base Color"].default_value = (*a, 1)
        else:
            place = n.new("ShaderNodeTexCoord")
            t = n.new({1: "ShaderNodeTexWave", 2: "ShaderNodeTexVoronoi", 3: "ShaderNodeTexChecker"}[kind])
            t.inputs["Scale"].default_value = {1: 14, 2: 26, 3: 30}[kind]
            mix = n.new("ShaderNodeMix")
            mix.data_type = "RGBA"
            mix.inputs["A"].default_value, mix.inputs["B"].default_value = (*a, 1), (*c, 1)
            l.new(place.outputs["Object"], t.inputs["Vector"])
            l.new(t.outputs["Fac" if kind != 2 else "Distance"], mix.inputs["Factor"])
            l.new(mix.outputs["Result"], b.inputs["Base Color"])
        _mats[name] = m
    return _mats[name]


# ---- shapes ----

def put(mesh, at=(0, 0, 0), turn=0.0, scale=1.0, tip=0.0, roll=0.0):
    o = bpy.data.objects.new("o", mesh)
    o.matrix_world = Matrix.Translation(at) @ Matrix.Rotation(turn, 4, "Z") @ Matrix.Rotation(tip, 4, "X") @ Matrix.Rotation(roll, 4, "Y") @ (
        Matrix.Diagonal((*((scale,) * 3 if not isinstance(scale, tuple) else scale), 1)))
    bpy.context.collection.objects.link(o)
    return o


def mesh_of(key, verts, faces, uvs, mats, which=None, smooth=False):
    if key not in _meshes:
        m = bpy.data.meshes.new(str(key))
        m.from_pydata(verts, [], faces)
        layer = m.uv_layers.new()
        for p in m.polygons:
            for k, li in enumerate(p.loop_indices):
                layer.data[li].uv = uvs[p.index][k] if uvs else (0, 0)
            p.material_index = which[p.index] if which else 0
            p.use_smooth = smooth
        for x in mats:
            m.materials.append(x)
        _meshes[key] = m
    return _meshes[key]


def label_uv(i, x, y):
    """Place on packet i of the sheet: x from the left, y from below."""
    return ((i % 8 + 0.01 + 0.98 * x) / 8, 1 - (i // 8 + 1 - (0.01 + 0.98 * y)) / 8)


def box_mesh(w, d, h, i=None, material=None):
    """A box standing at the origin, its front (towards -y) printed with packet i."""
    v = [(x, y, z) for z in (0, h) for y in (-d / 2, d / 2) for x in (-w / 2, w / 2)]
    f = [(0, 1, 5, 4), (1, 3, 7, 5), (3, 2, 6, 7), (2, 0, 4, 6), (4, 5, 7, 6), (2, 3, 1, 0)]
    uv = None
    if i is not None:
        side = [label_uv(i, x, y) for x, y in ((0.0, 0.02), (0.05, 0.02), (0.05, 0.3), (0.0, 0.3))]
        whole = [label_uv(i, x, y) for x, y in ((0, 0), (1, 0), (1, 1), (0, 1))]
        uv = [whole, side, whole, side, side, side]
    return mesh_of(("box", round(w, 3), round(d, 3), round(h, 3), i, material.name if material else ""), v, f, uv, [material or picture("labels.png")])


def block(x0, y0, z0, x1, y1, z1, material):
    return put(box_mesh(x1 - x0, y1 - y0, z1 - z0, None, material), ((x0 + x1) / 2, (y0 + y1) / 2, z0))


def turned(key, profile, mats, bands, n=16, i=None):
    """A shape turned on a lathe. profile: (radius, height); bands: material of each step, 0 carries the label."""
    v, f, uv, which = [], [], [], []
    for r, z in profile:
        v += [(r * math.sin(2 * math.pi * k / n), -r * math.cos(2 * math.pi * k / n), z) for k in range(n)]
    for s in range(len(profile) - 1):
        for k in range(n):
            q = (k + 1) % n
            f.append((s * n + k, s * n + q, (s + 1) * n + q, (s + 1) * n + k))
            u0, u1 = (k / n * 2 + 0.5) % 1.0, ((k / n * 2 + 0.5) % 1.0) + 2 / n
            uv.append([label_uv(i, min(a, 1), b) for a, b in ((u0, 0), (u1, 0), (u1, 1), (u0, 1))] if i is not None and bands[s] == 0 else [(0, 0)] * 4)
            which.append(bands[s])
    return mesh_of(key, v, f, uv, mats, which, True)


def tin(i, r=0.045, h=0.13):
    steel = solid((0.6, 0.6, 0.6), 0.3, 1.0)
    return turned(("tin", i, r, h), [(0, 0), (r, 0), (r, h * 0.04), (r, h * 0.96), (r, h), (r * 0.95, h), (0, h * 0.99)], [picture("labels.png"), steel], [1, 1, 0, 1, 1, 1], i=i)


def bottle(i, r=0.035, h=0.26, color=(0.5, 0.2, 0.05), cap=(0.7, 0.05, 0.05)):
    return turned(("bottle", i, r, h, color), [(0, 0), (r, 0.005), (r, h * 0.22), (r, h * 0.56), (r * 0.95, h * 0.64), (r * 0.36, h * 0.86), (r * 0.36, h * 0.92), (r * 0.42, h * 0.92), (r * 0.42, h), (0, h)],
                  [picture("labels.png"), solid(color, 0.12), solid(cap, 0.4)], [1, 1, 0, 1, 1, 1, 2, 2, 2], i=i)


def jar(color, r=0.075, h=0.22, lid=(0.75, 0.05, 0.05)):
    return turned(("jar", color, r, h), [(0, 0), (r, 0.01), (r, h * 0.8), (r * 0.8, h * 0.86), (r * 0.85, h * 0.86), (r * 0.85, h), (0, h)], [solid(color, 0.15), solid(lid, 0.4)], [0, 0, 0, 1, 1, 1])


def bag(i, w=0.16, h=0.22, d=0.05):
    """A pillow packet, flat at both ends."""
    n, m = 7, 7
    v, f, uv = [], [], []
    for side in (-1, 1):
        for a in range(m):
            for b in range(n):
                x, z = b / (n - 1), a / (m - 1)
                puff = (max(0.0, math.sin(math.pi * x)) ** 0.5) * (max(0.0, math.sin(math.pi * z)) ** 0.6)
                v.append(((x - 0.5) * w * (1 - 0.06 * math.sin(math.pi * z)), side * d / 2 * puff + 0.003 * math.sin(x * 23) * (1 - puff), z * h))
    for side in range(2):
        for a in range(m - 1):
            for b in range(n - 1):
                k = side * n * m + a * n + b
                q = (k, k + 1, k + n + 1, k + n)
                t = [(b / (n - 1), a / (m - 1)), ((b + 1) / (n - 1), a / (m - 1)), ((b + 1) / (n - 1), (a + 1) / (m - 1)), (b / (n - 1), (a + 1) / (m - 1))]
                f.append(q if side == 0 else q[::-1])
                uv.append([label_uv(i, *p) for p in (t if side == 0 else t[::-1])])
    return mesh_of(("bag", i, w, h, d), v, f, uv, [picture("labels.png", 0.3)], None, True)


def ball(color, r=0.04, squash=0.9):
    prof = [(math.sin(math.pi * k / 7) * r, (1 - math.cos(math.pi * k / 7)) * r * squash) for k in range(8)]
    return turned(("ball", color, r, squash), prof, [solid(color, 0.45)], [0] * 7, 10)


def thing(name, at, turn=0.0, scale=1.0, tip=0.0):
    """One of the photographed objects from goods.py. They face -y, the street."""
    if name not in _loaded:
        path = os.path.join(GOODS, name + ".blend")
        with bpy.data.libraries.load(path) as (src, dst):
            dst.objects = src.objects[:1]
        _loaded[name] = dst.objects[0].data
    return put(_loaded[name], at, turn, scale, tip)


def poster(k, x, z, w, y=D - 0.012, wall="back"):
    h = w * 704 / 512
    u, t = k % 4 / 4, 1 - (k // 4 + 1) / 3
    uv = [[(u, t), (u + 0.25, t), (u + 0.25, t + 1 / 3), (u, t + 1 / 3)]]
    m = mesh_of(("poster", k, w), [(-w / 2, 0, 0), (w / 2, 0, 0), (w / 2, 0, h), (-w / 2, 0, h)], [(0, 1, 2, 3)], uv, [picture("posters.png", 0.45)])
    return put(m, (x, y, z) if wall == "back" else (x, y, z), {"back": 0, "left": math.pi / 2, "right": -math.pi / 2}[wall], roll=rng.uniform(-0.015, 0.015))


# ---- furniture ----

LEFT, RIGHT, BACK = "left", "right", "back"


def spot(wall, along, deep, z):
    """A place at a wall: metres along it (from the street for side walls, from the left for the back wall) and away from it."""
    if wall == BACK:
        return Vector((along - W / 2, D - deep, z)), 0.0
    if wall == LEFT:
        return Vector((-W / 2 + deep, along, z)), math.pi / 2
    return Vector((W / 2 - deep, along, z)), -math.pi / 2


def rack(wall, a, b, z0, z1, rows, fill, deep=0.34, wood=(0.30, 0.20, 0.12), back=None, top=True):
    """Shelves on a wall, filled by fill(row, room) -> [(mesh, width, height, turn)]."""
    m = worn("wood%.2f%.2f" % wood[:2], wood, tuple(c * 0.55 for c in wood), 9.0, 0.6)
    def plank(s0, s1, d0, d1, za, zb):
        p0, _ = spot(wall, s0, d0, za)
        p1, _ = spot(wall, s1, d1, zb)
        block(min(p0.x, p1.x), min(p0.y, p1.y), za, max(p0.x, p1.x), max(p0.y, p1.y), zb, m)
    if back:
        m_, m = m, solid(back, 0.7)
        plank(a, b, 0.0, 0.012, z0, z1)
        m = m_
    step = (z1 - z0) / rows
    for r in range(rows + (1 if top else 0)):
        plank(a, b, 0.0, deep, z0 + r * step, z0 + r * step + 0.022)
    n = max(1, round((b - a) / 1.0))
    for i in range(n + 1):
        s = a + (b - a) * i / n
        plank(max(a, s - 0.012), min(b, s + 0.012), 0.0, deep, z0, z1)
    for r in range(rows):
        room = step - 0.05
        s = a + 0.03
        while s < b - 0.08:
            what = fill(r, room)
            if what is None:
                s += rng.uniform(0.08, 0.3)
                continue
            mesh, w, h, d, many, high = what
            for k in range(many):
                if s + w > b - 0.02:
                    break
                for q in range(max(1, min(high, int(room / h)))):
                    for e in range(2):
                        if d * (e + 1) > deep - 0.02 or rng.random() < 0.05:
                            continue
                        p, turn = spot(wall, s + w / 2, deep - 0.02 - d * (e + 0.5), z0 + r * step + 0.022 + q * h)
                        put(mesh, p + Vector((rng.uniform(-0.004, 0.004), rng.uniform(-0.004, 0.004), 0)), turn + rng.gauss(0, 0.05))
                s += w * 1.05
            s += rng.uniform(0.0, 0.03)


def food(row, room):
    k = rng.random()
    i = rng.randrange(32)
    if k < 0.34:
        w, h, d = rng.uniform(0.09, 0.16), min(room * 0.95, rng.uniform(0.14, 0.24)), rng.uniform(0.05, 0.09)
        return box_mesh(round(w, 2), round(d, 2), round(h, 2), i), w, h, d, rng.randint(2, 5), rng.choice([1, 1, 2])
    if k < 0.60:
        w, h = rng.uniform(0.11, 0.17), min(room * 0.95, rng.uniform(0.16, 0.24))
        return bag(i, round(w, 2), round(h, 2)), w, h, 0.07, rng.randint(2, 5), 1
    if k < 0.76:
        r, h = rng.choice([(0.037, 0.11), (0.05, 0.14), (0.065, 0.17)])
        return tin(i, r, h), r * 2, h, r * 2, rng.randint(3, 6), 2
    if k < 0.93:
        c = rng.choice([(0.35, 0.02, 0.01), (0.60, 0.30, 0.02), (0.05, 0.02, 0.01), (0.10, 0.35, 0.06), (0.65, 0.55, 0.30)])
        h = min(room * 0.97, rng.choice([0.22, 0.27, 0.31]))
        return bottle(i, 0.036, h, c, rng.choice([(0.7, 0.05, 0.05), (0.05, 0.2, 0.6), (0.8, 0.8, 0.8)])), 0.075, h, 0.075, rng.randint(3, 7), 1
    return None


def medicine(row, room):
    i = 32 + rng.randrange(16)
    k = rng.random()
    if k < 0.70:
        w, h, d = rng.uniform(0.05, 0.11), rng.uniform(0.06, 0.14), 0.05
        return box_mesh(round(w, 2), round(d, 2), round(h, 2), i), w, h, d, rng.randint(2, 6), 3
    if k < 0.9:
        return bottle(i, 0.028, 0.15, rng.choice([(0.25, 0.08, 0.01), (0.7, 0.7, 0.7)]), (0.85, 0.85, 0.85)), 0.06, 0.15, 0.06, rng.randint(3, 6), 1
    return tin(i, 0.04, 0.09), 0.08, 0.09, 0.08, rng.randint(2, 4), 2


def care(row, room):
    return medicine(row, room) if rng.random() < 0.4 else (lambda i: (bottle(i, 0.04, min(room, 0.24), rng.choice([(0.7, 0.2, 0.4), (0.1, 0.35, 0.6), (0.8, 0.8, 0.75), (0.15, 0.5, 0.2)]), (0.9, 0.9, 0.9)), 0.085, 0.24, 0.085, 4, 1))(32 + rng.randrange(16))


def phones(row, room):
    return box_mesh(0.10, 0.05, 0.18, 56 + rng.randrange(8)), 0.10, 0.18, 0.05, rng.randint(1, 4), 1


def spares(row, room):
    i = 48 + rng.randrange(8)
    k = rng.random()
    if k < 0.55:
        w, h = rng.uniform(0.10, 0.24), rng.uniform(0.07, 0.15)
        return box_mesh(round(w, 2), 0.14, round(h, 2), i), w, h, 0.14, rng.randint(1, 4), 3
    if k < 0.85:
        return tin(i, 0.05, 0.19), 0.10, 0.19, 0.10, rng.randint(2, 5), 1
    return None


def paint_tins(row, room):
    r, h = rng.choice([(0.055, 0.12), (0.085, 0.19), (0.13, 0.30)])
    h = min(h, room)
    return tin(rng.choice([49, 51, 52, 53, 1, 9, 17]), r, h), r * 2, h, r * 2, rng.randint(2, 4), 2


def books(row, room):
    w, h = rng.uniform(0.012, 0.045), min(room, rng.uniform(0.20, 0.27))
    c = [(0.5, 0.05, 0.04), (0.04, 0.12, 0.4), (0.7, 0.65, 0.5), (0.05, 0.3, 0.15), (0.75, 0.5, 0.05), (0.1, 0.1, 0.1), (0.8, 0.8, 0.8), (0.4, 0.1, 0.35)][rng.randrange(8)]
    return box_mesh(round(w, 3), 0.17, round(h, 2), None, solid(c, 0.5)), w, h, 0.17, rng.randint(1, 9), 1


def folded(row, room):
    return "cloth"


def cloth_rack(wall, a, b, z0, z1, rows, deep=0.42, wood=(0.62, 0.60, 0.56)):
    """Piles of folded cloth on shelves."""
    rack(wall, a, b, z0, z1, rows, lambda r, room: None, deep, wood, back=(0.7, 0.69, 0.66))
    step = (z1 - z0) / rows
    for r in range(rows):
        s = a + 0.04
        while s < b - 0.22:
            w = rng.uniform(0.24, 0.34)
            z = z0 + r * step + 0.024
            while z < z0 + (r + 1) * step - 0.06 and rng.random() < 0.95:
                h = rng.uniform(0.018, 0.04)
                p, turn = spot(wall, s + w / 2, deep * 0.48, z)
                put(box_mesh(round(w - 0.02, 2), round(deep - 0.08, 2), round(h - 0.003, 3), None, cloth(rng.randrange(40))), p, turn + rng.gauss(0, 0.02))
                z += h
            s += w


def garment(i, long=0.9, wide=0.42):
    """A dress or shirt on a hanger, with folds."""
    n, m = 22, 12
    v, f = [], []
    for a in range(m):
        t = a / (m - 1)
        half = wide / 2 * (0.42 + 0.58 * min(1, t * 9)) * (1 - 0.18 * math.sin(min(1, t * 1.6) * math.pi)) * (1 + 0.25 * t * (long > 0.8))
        for b in range(n):
            x = b / (n - 1) * 2 - 1
            v.append((x * half, 0.035 * math.sin(x * 11 + i) * (0.2 + t) - 0.05 * math.sqrt(max(0, 1 - x * x)), -t * long - 0.05 * abs(x) * (t < 0.02)))
    for a in range(m - 1):
        for b in range(n - 1):
            k = a * n + b
            f.append((k, k + 1, k + n + 1, k + n))
    return mesh_of(("garment", i, long, wide), v, f, None, [cloth(i)], None, True)


def rail(x0, x1, y, z, along_x=True, sideways=False):
    """Clothes on a rail. sideways: shoulder to shoulder, seen from the edge."""
    steel = solid((0.7, 0.7, 0.7), 0.25, 1.0)
    block(x0, y - 0.012, z, x1, y + 0.012, z + 0.024, steel) if along_x else block(y - 0.012, x0, z, y + 0.012, x1, z + 0.024, steel)
    s = x0 + 0.05
    while s < x1 - 0.05:
        g = garment(rng.randrange(40), rng.choice([0.65, 0.75, 1.05]))
        at = (s, y, z - 0.02) if along_x else (y, s, z - 0.02)
        put(g, at, (math.pi / 2 if sideways == along_x else 0) + rng.gauss(0, 0.08))
        s += rng.uniform(0.035, 0.07) if sideways else rng.uniform(0.40, 0.50)


def counter(x0, x1, y, h=0.95, deep=0.5, glass=True, color=(0.55, 0.50, 0.43), fill=None):
    """A sales counter. With glass: a lit show case in the upper half, seen from the street."""
    m = worn("counter%.2f%.2f" % color[:2], color, tuple(c * 0.6 for c in color), 5.0, 0.4)
    if not glass:
        block(x0, y, 0, x1, y + deep, h, m)
        return
    block(x0, y, 0, x1, y + deep, 0.36, m)
    block(x0, y, h - 0.03, x1, y + deep, h, m)
    steel = solid((0.75, 0.75, 0.75), 0.25, 1.0)
    n = max(1, round((x1 - x0) / 0.8))
    for k in range(n + 1):
        x = x0 + (x1 - x0 - 0.02) * k / n
        for yy in (y, y + deep - 0.02):
            block(x, yy, 0.36, x + 0.02, yy + 0.02, h - 0.03, steel)
    block(x0, y + deep - 0.01, 0.36, x1, y + deep, h, solid((0.75, 0.74, 0.70), 0.6))
    block(x0, y + 0.03, 0.64, x1, y + deep - 0.03, 0.648, solid((0.8, 0.85, 0.85), 0.1))
    block(x0, y + 0.01, h - 0.05, x1, y + 0.03, h - 0.035, mat("strip", (1, 0.97, 0.9), glow=5.0))
    if fill:
        for z in (0.362, 0.65):
            x = x0 + 0.05
            while x < x1 - 0.1:
                what = fill(0, 0.24)
                if what is None:                               # a gap
                    x += 0.1
                    continue
                mesh, w, hh, d, many, high = what
                for k in range(many):
                    if x + w > x1 - 0.03:
                        break
                    put(mesh, (x + w / 2, y + 0.06 + d / 2 + rng.uniform(0, 0.05), z), rng.gauss(0, 0.06))
                    x += w * 1.12
                x += rng.uniform(0.01, 0.06)


def strips(x0, x1, y, z, first, many):
    """Chains of small packets hanging from a bar, as in every grocery here."""
    s = x0
    while s < x1:
        i = first + rng.randrange(many)
        n = rng.randint(6, 11)
        turn = rng.gauss(0, 0.25)
        for k in range(n):
            put(bag(i, 0.075, 0.095, 0.012), (s, y + rng.uniform(-0.006, 0.006), z - 0.095 * (k + 1)), turn + rng.gauss(0, 0.06))
        s += rng.uniform(0.085, 0.11)


def heap(x, y, z, r, color, n, size=0.045, name=None):
    """A pile of fruit. The colour varies a little from one to the next."""
    for k in range(n):
        a, t = rng.uniform(0, 2 * math.pi), math.sqrt(rng.random())
        zz = z + (1 - t) * r * 0.55 * rng.uniform(0.5, 1.0)
        at = (x + math.cos(a) * r * t, y + math.sin(a) * r * t, zz)
        if name:
            thing(name, at, rng.uniform(0, 6.28), rng.uniform(0.85, 1.05), rng.uniform(-0.5, 0.5))
        else:
            c = tuple(round(min(1, max(0, v * (0.85 + 0.1 * rng.randrange(4)))), 2) for v in color)
            put(ball(c, size, 0.92), at, rng.uniform(0, 6))


def shell(wall=(0.62, 0.64, 0.60), dirt=(0.45, 0.43, 0.37), tiles=(0.55, 0.50, 0.44), dado=None):
    """Walls, floor and ceiling of the room."""
    plaster = worn("wall", wall, dirt, 1.6, 0.8)
    block(-W / 2 - 0.1, 0, 0, -W / 2, D, H, plaster)
    block(W / 2, 0, 0, W / 2 + 0.1, D, H, plaster)
    block(-W / 2 - 0.1, D, 0, W / 2 + 0.1, D + 0.1, H, plaster)
    block(-W / 2 - 0.1, 0, H, W / 2 + 0.1, D + 0.1, H + 0.1, worn("ceiling", (0.70, 0.69, 0.65), (0.50, 0.47, 0.42), 1.2, 0.9))
    joint = solid(tuple(c * 0.45 for c in tiles), 0.8)
    block(-W / 2 - 0.1, -0.3, -0.05, W / 2 + 0.1, D + 0.1, -0.004, joint)
    k = 0.40
    for a in range(int(W / k) + 1):
        for b in range(int(D / k) + 1):
            shade = 1 + 0.07 * rng.uniform(-1, 1)
            m = solid(tuple(round(c * shade, 2) for c in tiles), 0.22)
            block(-W / 2 + a * k + 0.003, b * k + 0.003, -0.02, min(W / 2, -W / 2 + (a + 1) * k), min(D, (b + 1) * k), 0, m)
    if dado:
        c = solid(dado, 0.45)
        block(-W / 2, 0, 0, -W / 2 + 0.006, D, 1.0, c)
        block(W / 2 - 0.006, 0, 0, W / 2, D, 1.0, c)
        block(-W / 2, D - 0.006, 0, W / 2, D, 1.0, c)


def lamps(kind="tubes", color=(1.0, 0.96, 0.88), strength=16.0):
    if kind == "tubes":
        for x, y in ((-1.0, 1.1), (1.0, 1.1), (0.0, 2.9)):
            block(x - 0.6, y - 0.05, H - 0.07, x + 0.6, y + 0.05, H - 0.03, solid((0.8, 0.8, 0.8), 0.4))
            block(x - 0.58, y - 0.018, H - 0.105, x + 0.58, y + 0.018, H - 0.07, mat("tube", color, glow=strength))
    elif kind == "spots":
        for x in (-1.5, -0.5, 0.5, 1.5):
            for y in (0.9, 2.2, 3.4):
                put(turned("spot", [(0, 0), (0.055, 0), (0.055, 0.01), (0, 0.011)], [mat("warm", (1, 0.80, 0.52), glow=strength * 7)], [0, 0, 0], 12), (x, y, H - 0.012))
    else:
        for x, y in ((-0.9, 1.4), (0.9, 2.6)):
            block(x - 0.004, y - 0.004, H - 0.45, x + 0.004, y + 0.004, H, solid((0.05, 0.05, 0.05)))
            put(ball((1.0, 0.82, 0.55), 0.045, 1.0), (x, y, H - 0.54)).data.materials[0] = mat("bulb", (1, 0.80, 0.52), glow=strength * 9)


def fan(x=0.0, y=2.0):
    thing("ceiling_fan", (x, y, H - 0.516), rng.uniform(0, 1))


# ---- the rooms ----

def grocery():
    shell((0.60, 0.68, 0.60))
    rack(BACK, 0.05, 4.35, 0.30, 2.60, 7, food)
    rack(LEFT, 0.5, 3.6, 0.10, 2.55, 7, food)
    rack(RIGHT, 0.5, 3.6, 0.10, 2.55, 7, food)
    counter(-2.1, 0.9, 1.0, fill=food)
    for k in range(9):
        put(jar(rng.choice([(0.55, 0.30, 0.08), (0.7, 0.5, 0.2), (0.6, 0.1, 0.1), (0.75, 0.7, 0.55), (0.2, 0.35, 0.1)])), (-1.95 + k * 0.17, 1.17 + rng.uniform(0, 0.03), 0.95))
    thing("CashRegister_01", (0.45, 1.3, 0.95), 0.1, 0.7)
    strips(-2.1, 1.0, 0.9, 2.55, 0, 40)
    for k in range(4):
        thing("compost_bags" if k == 9 else "cement_bag", (1.45 + (k % 2) * 0.45, 0.9 + (k // 2) * 0.1, 0.02 + (k // 2) * 0.18), 0.1 * k)
    thing("plastic_crate_02", (1.35, 0.35, 0), 0.1)
    heap(1.35, 0.35, 0.16, 0.16, (0.72, 0.50, 0.25), 0, name=None)
    for k in range(16):
        thing("yellow_onion", (1.35 + rng.uniform(-0.17, 0.17), 0.35 + rng.uniform(-0.13, 0.13), 0.17 + rng.uniform(0, 0.05)), rng.uniform(0, 6))
    thing("wicker_basket_01", (1.9, 0.35, 0), 0.4)
    heap(1.9, 0.35, 0.08, 0.13, (0.65, 0.12, 0.08), 24, 0.03)
    lamps()


def supermarket():
    shell((0.76, 0.77, 0.76), (0.66, 0.66, 0.64), (0.66, 0.65, 0.62))
    white = (0.72, 0.72, 0.71)
    rack(BACK, 0.05, 4.35, 0.10, 2.30, 6, food, 0.40, white, (0.6, 0.6, 0.6))
    rack(LEFT, 0.3, 3.8, 0.10, 2.10, 6, care, 0.40, white, (0.6, 0.6, 0.6))
    rack(RIGHT, 0.3, 3.8, 0.10, 2.10, 6, food, 0.40, white, (0.6, 0.6, 0.6))
    for x in (-0.75, 0.75):                                    # an aisle in the middle, seen from its end
        block(x - 0.02, 1.0, 0.1, x + 0.02, 3.0, 1.5, solid(white, 0.5))
        for z in (0.1, 0.45, 0.80, 1.15):
            block(x - 0.32, 1.0, z, x + 0.32, 3.0, z + 0.02, solid(white, 0.5))
            for side in (-1, 1):
                y = 1.05
                while y < 2.9:
                    m, w, h, d, many, high = food(0, 0.31) or (tin(3), 0.1, 0.13, 0.1, 2, 1)
                    for k in range(many):
                        if y < 2.9:
                            put(m, (x + side * 0.25, y, z + 0.02), side * math.pi / 2)
                            y += w * 1.05
        for k in range(5):
            m, w, h, d, many, high = food(0, 0.31) or (tin(3), 0.1, 0.13, 0.1, 2, 1)
            put(m, (x - 0.25 + k * 0.13, 0.96, 0.12 + 0.35 * (k % 4)))
    lamps(strength=22)


def pharmacy():
    shell((0.74, 0.78, 0.76), (0.62, 0.66, 0.64), (0.68, 0.68, 0.66))
    white = (0.74, 0.75, 0.74)
    for wall, a, b in ((BACK, 0.05, 4.35), (LEFT, 0.6, 3.6), (RIGHT, 0.6, 3.6)):
        rack(wall, a, b, 0.75, 2.55, 8, medicine, 0.24, white, (0.66, 0.74, 0.70))
    counter(-2.15, 2.15, 1.35, color=(0.70, 0.74, 0.72), fill=medicine)
    for x, i in ((-1.6, 34), (-1.3, 37), (0.9, 40)):
        put(box_mesh(0.22, 0.14, 0.30, i), (x, 1.55, 0.95), rng.gauss(0, 0.2))
    thing("CashRegister_01", (1.6, 1.6, 0.95), -0.1, 0.65)
    thing("medical_box", (0.3, 1.6, 0.95), 0.2)
    green = mat("cross", (0.02, 0.60, 0.16), glow=2.5)
    block(-0.10, D - 0.36, 2.20, 0.10, D - 0.33, 2.62, green)
    block(-0.21, D - 0.36, 2.31, 0.21, D - 0.33, 2.51, green)
    poster(6, -1.9, 1.2, 0.4, 0.5, "left")
    lamps(strength=20)


def textiles():
    shell((0.76, 0.70, 0.62), (0.64, 0.58, 0.50), (0.60, 0.52, 0.44))
    cloth_rack(BACK, 0.05, 4.35, 0.35, 2.60, 6)
    cloth_rack(LEFT, 1.4, 3.6, 0.35, 2.60, 6)
    rail(0.25, 3.4, W / 2 - 0.35, 2.15, along_x=False, sideways=True)
    rail(0.25, 3.4, W / 2 - 0.35, 1.15, along_x=False, sideways=True)
    rail(-2.0, 2.0, 0.55, 2.55)
    rail(-2.0, -0.3, 1.5, 1.45, sideways=True)
    counter(-0.1, 1.6, 2.2, glass=False, color=(0.42, 0.26, 0.15))
    for k in range(6):
        put(box_mesh(0.5, 0.35, 0.03, None, cloth(rng.randrange(40))), (0.5 + rng.uniform(-0.1, 0.1), 2.45, 0.95 + k * 0.03), rng.gauss(0, 0.15))
    lamps("spots", strength=9)


def phone_shop():
    shell((0.24, 0.32, 0.46), (0.18, 0.24, 0.36), (0.45, 0.45, 0.46))
    rack(BACK, 0.1, 4.3, 1.05, 2.45, 5, phones, 0.20, (0.70, 0.71, 0.73), (0.55, 0.58, 0.64))
    rack(LEFT, 0.6, 3.5, 1.05, 2.45, 5, phones, 0.20, (0.70, 0.71, 0.73), (0.55, 0.58, 0.64))
    counter(-2.15, 1.3, 1.2, color=(0.70, 0.71, 0.73), fill=phones)
    for k, x in enumerate((0.3, 1.3, 2.3)):
        poster((k * 3 + 1) % 12, W / 2 - 0.012, 1.2, 0.62, 0.7 + x, "right")
    thing("classic_laptop", (-0.9, 1.45, 0.95), 0.4, 0.8)
    thing("gamepad", (0.1, 1.4, 0.95), 0.4)
    strips(-1.9, 0.6, 1.0, 2.6, 56, 8)
    thing("metal_stool_01", (1.7, 0.9, 0), 0.4, 0.8)
    lamps(strength=22, color=(0.92, 0.97, 1.0))


def hardware():
    shell((0.52, 0.50, 0.45), (0.36, 0.33, 0.28), (0.36, 0.34, 0.31))
    rack(BACK, 0.05, 4.35, 0.10, 2.60, 6, paint_tins, 0.42, (0.32, 0.33, 0.34))
    rack(LEFT, 0.5, 3.6, 0.10, 2.60, 7, spares, 0.36, (0.32, 0.33, 0.34))
    board = solid((0.50, 0.36, 0.22), 0.8)
    block(W / 2 - 0.02, 0.3, 0.9, W / 2, 3.5, 2.5, board)
    tools = ["handsaw_wood", "cross_pein_hammer", "combination_wrench", "screwdriver", "rusted_spade_01", "garden_hose_wall_mounted_01"]
    for k in range(26):
        name = rng.choice(tools[:4]) if k > 3 else tools[4 + k % 2]
        thing(name, (W / 2 - 0.07, 0.45 + (k % 13) * 0.24, 1.0 + 0.75 * (k // 13) + rng.uniform(0, 0.12)), -math.pi / 2)
    counter(-2.1, 0.3, 1.2, glass=False, color=(0.40, 0.30, 0.20))
    for x, n in ((-1.8, "metal_toolbox"), (-1.2, "Drill_01"), (-0.8, "oil_tin"), (-0.6, "spray_paint_bottles"), (-0.1, "lubricant_spray")):
        thing(n, (x, 1.45, 0.95), rng.uniform(-0.4, 0.4))
    for k in range(5):
        thing("cement_bag", (1.5, 0.75, 0.18 * k), math.pi / 2 + rng.gauss(0, 0.05))
    for k in range(9):                                         # pipes in the corner
        put(turned("pipe", [(0.028, 0), (0.028, 2.4), (0.020, 2.4), (0.020, 0)], [solid((0.70, 0.70, 0.68), 0.4)], [0, 0, 0], 10), (0.75 + k * 0.06, 2.6 + 0.03 * (k % 3), 0), 0, 1.0, 0.10)
    for k, c in enumerate(((0.6, 0.05, 0.05), (0.05, 0.2, 0.55), (0.1, 0.4, 0.15))):
        for q in range(4):
            put(turned(("bucket", c), [(0.10, 0), (0.15, 0.26), (0.145, 0.26), (0.095, 0.01)], [solid(c, 0.4)], [0, 0, 0], 18), (0.65 + k * 0.33, 0.45, q * 0.055))
    thing("wooden_ladder", (1.9, 3.0, 0), 0.4)
    strips(-2.0, 0.2, 1.05, 2.6, 48, 6)
    lamps(strength=12)


def bakery():
    shell((0.78, 0.70, 0.54), (0.62, 0.52, 0.38), (0.56, 0.44, 0.34), (0.50, 0.24, 0.14))
    buns = lambda r, room: (rng.choice([_loaded_mesh("croissant"), _loaded_mesh("hamburger_buns"), ball((0.62, 0.34, 0.12), 0.055, 0.6)]), 0.17, 0.07, 0.12, 4, 1)
    counter(-2.15, 0.9, 1.1, h=1.25, fill=buns, color=(0.62, 0.60, 0.55))
    rack(BACK, 0.2, 2.6, 0.9, 2.5, 4, food, 0.30)
    for z in (0.95, 1.30, 1.65):                               # loaves on a stand
        block(0.7, 3.2, z, 2.1, 3.75, z + 0.02, solid((0.4, 0.3, 0.2)))
        for k in range(7):
            put(bag(13, 0.17, 0.26, 0.13), (0.82 + k * 0.19, 3.45, z + 0.02))
    for x, n, s in ((-1.7, "carrot_cake", 1.0), (-1.2, "strawberry_chocolate_cake", 1.0), (-0.4, "tea_set_01", 0.8), (0.5, "CashRegister_01", 0.6)):
        thing(n, (x, 1.35, 1.25), rng.uniform(-0.3, 0.3), s)
    table(1.55, 0.95)
    poster(7, -W / 2 + 0.012, 1.3, 0.5, 2.0, "left")
    poster(9, W / 2 - 0.012, 1.3, 0.5, 2.3, "right")
    fan(0.6, 2.4)
    lamps("bulbs", strength=15)


def _loaded_mesh(name):
    o = thing(name, (0, 0, -20))
    bpy.data.objects.remove(o)
    return _loaded[name]


def table(x, y, chairs=2, turn=0.0):
    block(x - 0.38, y - 0.38, 0.70, x + 0.38, y + 0.38, 0.73, solid((0.55, 0.10, 0.08), 0.3))
    for a in (-0.33, 0.33):
        for b in (-0.33, 0.33):
            block(x + a - 0.018, y + b - 0.018, 0, x + a + 0.018, y + b + 0.018, 0.70, solid((0.75, 0.75, 0.75), 0.3, 1.0))
    for k in range(chairs):
        a = math.pi / 2 + math.pi * k + turn
        thing("plastic_monobloc_chair_01", (x + math.cos(a) * 0.52, y + math.sin(a) * 0.52, 0), a - math.pi / 2 + math.pi, 0.95)
    put(jar((0.6, 0.12, 0.03), 0.03, 0.12), (x + 0.1, y + 0.05, 0.73))
    put(bottle(8, 0.036, 0.27, (0.35, 0.02, 0.01)), (x - 0.08, y - 0.05, 0.73))
    put(tin(4, 0.04, 0.10), (x + 0.02, y - 0.16, 0.73))


def eating_house():
    shell((0.56, 0.68, 0.70), (0.42, 0.52, 0.54), (0.48, 0.46, 0.44), (0.20, 0.36, 0.42))
    for x, y in ((-1.3, 0.8), (0.3, 1.0), (1.6, 0.8), (-1.2, 2.3), (0.4, 2.4)):
        table(x, y, 2, rng.choice([0, math.pi / 2]))
    counter(0.8, 2.1, 3.0, h=1.15, deep=0.45, color=(0.60, 0.58, 0.54), fill=lambda r, room: (_loaded_mesh("pot_enamel_01"), 0.27, 0.18, 0.18, 2, 1))
    rack(BACK, 0.1, 2.2, 1.0, 2.4, 4, food, 0.28)
    for k in range(6):
        thing("brass_pot_01" if k % 2 else "metal_jug", (0.95 + k * 0.2, 3.2, 1.15), rng.uniform(0, 6), 0.8)
    for k, x in enumerate((0.9, 1.6)):
        poster(k * 4 + 1, x, 1.55, 0.45)
    thing("wall_clock", (-0.1, D - 0.03, 2.35))
    fan(-0.6, 1.7)
    lamps(strength=13)


def salon():
    shell((0.72, 0.66, 0.70), (0.60, 0.52, 0.58), (0.62, 0.60, 0.60))
    mirror = solid((0.86, 0.88, 0.88), 0.02, 1.0)
    for x in (-1.35, 0.0, 1.35):
        block(x - 0.45, D - 0.03, 0.95, x + 0.45, D - 0.01, 2.05, mirror)
        block(x - 0.50, D - 0.02, 0.90, x + 0.50, D - 0.005, 2.10, solid((0.12, 0.10, 0.10)))
        block(x - 0.42, D - 0.06, 2.12, x + 0.42, D - 0.02, 2.17, mat("tube", (1.0, 0.96, 0.88), glow=16))
        thing("BarberShopChair_01", (x, D - 1.35, 0), math.pi + rng.uniform(-0.5, 0.5), 0.9)
    block(-2.1, D - 0.38, 0.78, 2.1, D, 0.82, solid((0.70, 0.68, 0.66), 0.3))
    for k in range(26):
        i = 32 + rng.randrange(16)
        put(rng.choice([bottle(i, 0.03, 0.18, (0.6, 0.6, 0.65)), tin(i, 0.03, 0.09), bottle(i, 0.025, 0.14, (0.3, 0.1, 0.3))]), (-2.0 + k * 0.158, D - 0.2 + rng.uniform(-0.1, 0.08), 0.82))
    for k, y in enumerate((0.7, 1.5, 2.3)):
        poster((k * 5) % 12, -W / 2 + 0.012, 1.1, 0.6, y, "left")
        poster((k * 5 + 3) % 12, W / 2 - 0.012, 1.1, 0.6, y, "right")
    for y in (0.5, 1.0, 1.5):
        thing("plastic_monobloc_chair_01", (1.8, y, 0), -math.pi / 2)
    lamps(strength=17)


def vegetables():
    shell((0.54, 0.58, 0.46), (0.36, 0.38, 0.28), (0.38, 0.36, 0.33))
    wood = worn("crate", (0.42, 0.28, 0.16), (0.24, 0.15, 0.08), 8.0, 0.8)
    kinds = [((0.70, 0.10, 0.04), None, 0.036), ((0.10, 0.30, 0.05), "food_lime_01", 0.03), ((0.85, 0.35, 0.03), None, 0.042), (None, "yellow_onion", 0.04), (None, "sweet_potato", 0.04),
             ((0.32, 0.06, 0.22), None, 0.045), (None, "food_apple_01", 0.045), (None, "food_pomegranate_01", 0.05), ((0.80, 0.62, 0.12), None, 0.05), ((0.14, 0.36, 0.08), None, 0.055),
             ((0.62, 0.45, 0.28), None, 0.032), (None, "food_avocado_01", 0.05), (None, "food_ginger_01", 0.05), ((0.86, 0.84, 0.76), None, 0.045), ((0.42, 0.55, 0.12), None, 0.04)]
    k = 0
    for row in range(3):                                       # steps of crates facing the street
        y, z = 0.75 + row * 0.62, 0.42 + row * 0.27
        for c in range(6):
            x = -1.85 + c * 0.66
            block(x - 0.31, y - 0.29, 0, x + 0.31, y + 0.29, z - 0.12, wood) if c % 6 == 0 or c == 5 else None
            block(x - 0.31, y - 0.29, z - 0.14, x + 0.31, y + 0.29, z - 0.12, wood)
            for a0, b0, a1, b1 in ((-0.31, -0.29, 0.31, -0.27), (-0.31, 0.27, 0.31, 0.29), (-0.31, -0.29, -0.29, 0.29), (0.29, -0.29, 0.31, 0.29)):
                block(x + a0, y + b0, z - 0.14, x + a1, y + b1, z + 0.02, wood)
            color, name, size = kinds[k % len(kinds)]
            k += 1
            for q in range(55):
                at = (x + rng.uniform(-0.25, 0.25), y + rng.uniform(-0.23, 0.23), z - 0.09 + rng.uniform(0, 0.13))
                if name:
                    thing(name, at, rng.uniform(0, 6), 1.0, rng.uniform(-0.6, 0.6))
                else:
                    put(ball(tuple(round(v * (0.8 + 0.12 * rng.randrange(4)), 2) for v in color), size, 0.92), at)
    for x in (-1.6, -1.0, -0.4, 0.3, 0.9, 1.5):                 # bunches of bananas on hooks
        block(x - 0.004, 0.55, 2.1, x + 0.004, 0.558, H, solid((0.1, 0.1, 0.1)))
        for q in range(5):
            thing("bananas", (x + rng.uniform(-0.05, 0.05), 0.56 + rng.uniform(-0.06, 0.06), 1.45 + q * 0.13), rng.uniform(0, 6), 0.75, 1.2)
    rack(BACK, 0.1, 4.3, 1.55, 2.6, 3, food, 0.30)
    counter(-0.5, 0.9, 2.9, glass=False, color=(0.36, 0.28, 0.20))
    thing("CashRegister_01", (0.2, 3.1, 0.95), 0.2, 0.6)
    lamps("bulbs", strength=16)


def books_shop():
    shell((0.74, 0.70, 0.58), (0.60, 0.55, 0.44), (0.50, 0.44, 0.38))
    rack(BACK, 0.05, 4.35, 0.10, 2.60, 8, books, 0.26, (0.42, 0.27, 0.15))
    rack(LEFT, 0.4, 3.6, 0.10, 2.60, 8, books, 0.26, (0.42, 0.27, 0.15))
    rack(RIGHT, 0.4, 3.6, 0.10, 2.60, 8, lambda r, room: books(r, room) if rng.random() < 0.6 else spares(r, room), 0.26, (0.42, 0.27, 0.15))
    counter(-1.6, 1.2, 1.3, fill=lambda r, room: (box_mesh(0.16, 0.02, 0.21, 52), 0.16, 0.21, 0.02, 3, 1), color=(0.46, 0.30, 0.17))
    for x, n in ((-1.3, "stationery_supplies"), (-0.8, "book_encyclopedia_set_01"), (0.0, "binder_notebook"), (0.8, "desk_lamp_arm_01")):
        thing(n, (x, 1.5, 0.95), rng.uniform(-0.4, 0.4))
    strips(-1.5, 1.1, 1.05, 2.6, 48, 8)
    lamps(strength=16)


def electronics():
    shell((0.70, 0.71, 0.73), (0.60, 0.60, 0.62), (0.56, 0.56, 0.57))
    screen = [mat(f"screen{k}", c, 0.2, glow=2.2) for k, c in enumerate(((0.05, 0.25, 0.6), (0.5, 0.15, 0.1), (0.1, 0.4, 0.2), (0.6, 0.4, 0.1)))]
    for k in range(6):
        x, z = -1.45 + (k % 3) * 1.45, 1.15 + (k // 3) * 0.78
        block(x - 0.56, D - 0.09, z, x + 0.56, D - 0.03, z + 0.66, solid((0.015, 0.015, 0.018), 0.25))
        block(x - 0.54, D - 0.095, z + 0.02, x + 0.54, D - 0.09, z + 0.64, screen[k % 4])
        block(x - 0.35, D - 0.097, z + 0.12, x + 0.1, D - 0.095, z + 0.42, screen[(k + 1) % 4])
    white = solid((0.78, 0.78, 0.77), 0.25)
    for k in range(5):                                         # refrigerators and washing machines
        y = 0.7 + k * 0.72
        h = 1.65 if k % 2 == 0 else 0.88
        m = white if k % 3 else solid((0.45, 0.46, 0.48), 0.25, 0.8)
        block(-W / 2 + 0.05, y - 0.31, 0.03, -W / 2 + 0.68, y + 0.31, h, m)
        if k % 2:
            put(turned("porthole", [(0, 0), (0.17, 0), (0.20, 0.02), (0.20, 0.0)], [solid((0.06, 0.07, 0.09), 0.1), solid((0.7, 0.7, 0.7), 0.2, 1)], [0, 1, 1], 24), (-W / 2 + 0.68, y, 0.46), math.pi / 2, 1.0, math.pi / 2)
        else:
            block(-W / 2 + 0.68, y - 0.31, 1.14, -W / 2 + 0.685, y + 0.31, 1.15, solid((0.1, 0.1, 0.1)))
            block(-W / 2 + 0.68, y + 0.22, 0.75, -W / 2 + 0.72, y + 0.25, 1.08, solid((0.6, 0.6, 0.6), 0.2, 1))
    rack(RIGHT, 0.4, 3.6, 0.10, 2.40, 4, lambda r, room: (box_mesh(0.34, 0.26, 0.30, 48 + rng.randrange(8)), 0.34, 0.30, 0.26, 2, 1), 0.44, (0.70, 0.71, 0.73))
    counter(-0.6, 1.2, 2.0, fill=spares, color=(0.70, 0.71, 0.73))
    thing("boombox", (0.0, 2.2, 0.95), 0.2, 0.8)
    thing("Television_01", (0.8, 2.25, 0.95), -0.2)
    fan(0.3, 1.3)
    lamps(strength=20, color=(0.95, 0.98, 1.0))


def tyre_shop():
    shell((0.44, 0.44, 0.43), (0.22, 0.21, 0.20), (0.24, 0.23, 0.22))
    for z in (0.05, 0.80, 1.55):
        block(-2.1, D - 0.75, z, 1.0, D - 0.72, z + 0.03, solid((0.5, 0.1, 0.05), 0.4))
        block(-2.1, D - 0.35, z, 1.0, D - 0.32, z + 0.03, solid((0.5, 0.1, 0.05), 0.4))
        for k in range(15):
            thing("old_tyre", (-2.0 + k * 0.2, D - 0.53, z + 0.03), math.pi / 2 + rng.gauss(0, 0.05), rng.uniform(0.95, 1.12))
    for s, y in ((0, 0.8), (1, 1.6), (2, 2.4)):
        for k in range(5 - s):
            thing("old_tyre", (-1.75 + rng.uniform(-0.04, 0.04), y, 0.10 + 0.17 * k), rng.uniform(0, 6), 1.05, math.pi / 2)
    rack(RIGHT, 0.6, 3.5, 0.6, 2.5, 5, spares, 0.36, (0.32, 0.33, 0.34))
    thing("metal_toolbox", (0.7, 1.6, 0), 0.4)
    thing("small_lpg_tank", (1.4, 2.9, 0), 0.0, 1.4)
    thing("oil_tin", (0.2, 1.3, 0), 0.3)
    thing("rusted_spade_01", (1.9, 0.5, 0))
    for x in (1.35, 1.75):
        poster(int(x * 6) % 12, x, 1.5, 0.42)
    thing("hand_truck", (0.3, 2.6, 0), -0.4)
    lamps(strength=10)


def office():
    shell((0.76, 0.75, 0.71), (0.68, 0.66, 0.60), (0.52, 0.50, 0.47))
    counter(-2.1, 1.0, 2.0, h=1.05, glass=False, color=(0.44, 0.28, 0.16))
    block(-2.15, 1.96, 0.75, 1.05, 2.0, 1.0, solid((0.05, 0.22, 0.45), 0.4))
    for x in (-1.6, -0.6, 0.4):
        thing("classic_laptop", (x, 2.3, 1.05), math.pi + 0.2, 0.8)
        thing("WoodenChair_01", (x, 2.9, 0), math.pi, 0.75)
    for k in range(4):
        thing("plastic_monobloc_chair_01", (1.75, 0.6 + 0.62 * k, 0), -math.pi / 2)
    thing("potted_plant_01", (-1.75, 0.7, 0), 0.3)
    thing("potted_plant_02", (1.6, 3.4, 0), 1.3)
    thing("wall_clock", (-0.6, D - 0.03, 2.05))
    for k, x in enumerate((-1.7, 0.5)):
        poster(k * 7 + 2, x, 1.35, 0.5)
    thing("painted_wooden_cabinet", (1.2, 3.65, 0), 0.0, 1.0)
    fan(-0.6, 1.1)
    lamps(strength=17)


def shoes():
    shell((0.72, 0.68, 0.60), (0.60, 0.55, 0.48), (0.50, 0.42, 0.34))
    def pair(row, room):
        c = rng.choice([(0.03, 0.03, 0.03), (0.30, 0.14, 0.06), (0.65, 0.62, 0.58), (0.5, 0.05, 0.08), (0.05, 0.12, 0.35), (0.55, 0.38, 0.22)])
        return shoe(c), 0.115, 0.13, 0.27, 2, 1
    for wall, a, b in ((BACK, 0.05, 4.35), (LEFT, 0.5, 3.6), (RIGHT, 0.5, 3.6)):
        rack(wall, a, b, 0.25, 2.50, 7, pair, 0.32, (0.66, 0.60, 0.50), (0.72, 0.68, 0.60))
    for x in (-0.8, 0.5):
        thing("painted_wooden_bench", (x, 1.7, 0), 0, 0.8)
    for k in range(14):
        put(box_mesh(0.20, 0.32, 0.11, None, solid(rng.choice([(0.55, 0.40, 0.26), (0.7, 0.7, 0.7), (0.5, 0.1, 0.1)]), 0.7)), (1.6 - 0.22 * (k % 2), 0.7, 0.11 * (k // 2)), rng.gauss(0, 0.06))
    lamps("spots", strength=9)


def shoe(color):
    key = ("shoe", color)
    if key not in _meshes:
        v, f = [], []
        n, m = 12, 10
        for a in range(n):                                     # sections along the foot, heel at +y, toe at -y
            t = a / (n - 1)
            half = 0.036 + 0.012 * math.sin(math.pi * min(1, t * 1.15)) if t < 0.93 else 0.026
            top = 0.095 - 0.06 * max(0, min(1, (t - 0.25) / 0.45)) if t < 0.93 else 0.022
            for b in range(m):
                k = math.pi * b / (m - 1)
                v.append((-math.cos(k) * half, 0.13 - t * 0.26, math.sin(k) ** 0.6 * top))
        for a in range(n - 1):
            for b in range(m - 1):
                f.append((a * m + b, (a + 1) * m + b, (a + 1) * m + b + 1, a * m + b + 1))
        mesh_of(key, v, f, None, [solid(color, 0.35)], None, True)
    return _meshes[key]


def jeweller():
    shell((0.32, 0.06, 0.07), (0.24, 0.04, 0.05), (0.42, 0.36, 0.30))
    gold = solid((0.95, 0.60, 0.18), 0.22, 1.0)
    velvet = solid((0.02, 0.03, 0.10), 0.9)
    ring = turned("ring", [(0.050, 0), (0.054, 0.004), (0.050, 0.008), (0.046, 0.004), (0.050, 0)], [gold], [0] * 4, 20)
    for k in range(4):                                         # necklaces on busts in lit niches
        for q in range(2):
            x, z = -1.6 + k * 1.07, 1.10 + q * 0.72
            block(x - 0.48, D - 0.10, z, x + 0.48, D - 0.02, z + 0.62, velvet)
            block(x - 0.48, D - 0.12, z + 0.60, x + 0.48, D - 0.09, z + 0.62, mat("strip", (1, 0.88, 0.66), glow=7))
            for c in (-0.24, 0.24):
                put(turned("bust", [(0, 0), (0.07, 0), (0.10, 0.10), (0.095, 0.20), (0.035, 0.27), (0.03, 0.36), (0, 0.37)], [solid((0.03, 0.03, 0.04), 0.8)], [0] * 6, 16), (x + c, D - 0.16, z + 0.03), 0, 1.15)
                for r in range(3):
                    put(ring, (x + c, D - 0.27 - 0.01 * r, z + 0.32 - 0.05 * r), 0, 1.0 + 0.45 * r, 1.15)
    def trays(r, room):
        return ring, 0.075, 0.02, 0.1, 5, 1
    counter(-2.1, 1.2, 1.3, color=(0.24, 0.13, 0.07), fill=trays)
    for k in range(60):
        put(ring, (-2.0 + rng.uniform(0, 3.1), 1.4 + rng.uniform(0, 0.32), 0.665), 0, rng.uniform(0.3, 0.9))
    thing("metal_stool_01", (0.0, 0.8, 0), 0.4, 0.8)
    thing("metal_stool_01", (-1.0, 0.8, 0), 0.9, 0.8)
    lamps("spots", strength=11)


ROOMS = [grocery, supermarket, pharmacy, textiles, phone_shop, hardware, bakery, eating_house, salon, vegetables, books_shop, electronics, tyre_shop, office, shoes, jeweller]


# ---- the pictures ----

def render(name):
    s = bpy.context.scene
    s.render.engine = "CYCLES"
    s.cycles.device = "CPU"
    s.cycles.samples = SAMPLES
    s.cycles.use_denoising = True
    s.cycles.max_bounces = 6
    s.cycles.diffuse_bounces = 4
    s.cycles.sample_clamp_indirect = 6.0
    s.render.threads_mode = "FIXED"
    s.render.threads = int(os.environ.get("THREADS", "6"))
    s.render.resolution_x, s.render.resolution_y = WIDTH, round(WIDTH * H / W)
    s.render.film_transparent = False
    s.view_settings.view_transform = "Standard"
    world = bpy.data.worlds.new("w")
    s.world = world
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.65, 0.80, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.25
    cam = bpy.data.cameras.new("c")
    cam.angle = 2 * math.atan(W / 2 / FAR)
    eye = 1.5
    cam.shift_y = (H / 2 - eye) / W
    o = bpy.data.objects.new("c", cam)
    o.location = (0, -FAR, eye)
    o.rotation_euler = (math.pi / 2, 0, 0)
    s.collection.objects.link(o)
    s.camera = o
    day = bpy.data.lights.new("day", "AREA")                   # daylight from the street
    day.shape = "RECTANGLE"
    day.size, day.size_y = W, H
    day.energy = 95
    day.color = (0.88, 0.94, 1.0)
    d = bpy.data.objects.new("day", day)
    d.location = (0, -0.7, H / 2 + 0.3)
    d.rotation_euler = (math.radians(82), 0, 0)
    d.visible_camera = False
    s.collection.objects.link(d)
    s.render.image_settings.file_format = "OPEN_EXR"
    s.render.image_settings.color_depth = "32"
    s.render.filepath = os.path.join(OUT, name + "_c.exr")
    bpy.ops.render.render(write_still=True)
    # The same picture again, every surface showing how far behind the opening it is.
    m = bpy.data.materials.new("depth")
    m.use_nodes = True
    n, l = m.node_tree.nodes, m.node_tree.links
    n.clear()
    geo, sep, em, out = n.new("ShaderNodeNewGeometry"), n.new("ShaderNodeSeparateXYZ"), n.new("ShaderNodeEmission"), n.new("ShaderNodeOutputMaterial")
    l.new(geo.outputs["Position"], sep.inputs[0])
    l.new(sep.outputs["Y"], em.inputs["Color"])
    l.new(em.outputs[0], out.inputs["Surface"])
    s.view_layers[0].material_override = m
    d.hide_render = True
    s.cycles.samples = 1
    s.cycles.use_denoising = False
    s.cycles.pixel_filter_type = "BOX"
    s.cycles.filter_width = 0.01
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.0
    s.render.filepath = os.path.join(OUT, name + "_d.exr")
    bpy.ops.render.render(write_still=True)
    size = (s.render.resolution_x, s.render.resolution_y)
    read = []
    for part in ("_c", "_d"):
        im = bpy.data.images.load(os.path.join(OUT, name + part + ".exr"))
        im.colorspace_settings.name = "Linear Rec.709" if part == "_c" else "Non-Color"
        p = np.empty(size[0] * size[1] * 4, np.float32)
        im.pixels.foreach_get(p)
        read.append(p.reshape(size[1], size[0], 4))
        os.remove(os.path.join(OUT, name + part + ".exr"))
    color, depth = read[0][..., :3], read[1][..., 0]
    grey = color @ np.array([0.2126, 0.7152, 0.0722], np.float32)
    color = color * (0.145 / np.exp(np.mean(np.log(grey + 1e-3))))          # every room equally bright
    color = np.where(color > 0.6, 0.6 + 0.4 * (1 - np.exp(-(color - 0.6) / 0.4)), color)      # lamps fade to white softly
    color = np.where(color <= 0.0031308, color * 12.92, 1.055 * np.maximum(color, 1e-6) ** (1 / 2.4) - 0.055)
    whole = np.dstack([np.clip(color, 0, 1), np.clip(depth / D, 0, 1)])
    out = bpy.data.images.new("out", *size, alpha=True)
    out.colorspace_settings.name = "Non-Color"
    out.alpha_mode = "CHANNEL_PACKED"
    out.pixels.foreach_set(whole.astype(np.float32).ravel())
    out.filepath_raw = os.path.join(OUT, name + ".png")
    out.file_format = "PNG"
    out.save()


def main():
    global rng
    for k, room in enumerate(ROOMS):
        if WHICH not in ("all", str(k), room.__name__) and str(k) not in WHICH.split(","):
            continue
        bpy.ops.wm.read_factory_settings(use_empty=True)
        for d in (_loaded, _mats, _meshes):
            d.clear()
        rng = random.Random(100 + k)
        try:
            room()
            render(room.__name__)
            print("ZZ", room.__name__, len(bpy.data.objects), "objects", flush=True)
        except Exception as e:
            import traceback
            print("ZZ", room.__name__, "failed:", repr(e), traceback.format_exc()[-500:].replace("\n", " | "), flush=True)


main()
