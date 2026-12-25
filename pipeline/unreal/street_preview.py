"""Draws the parts of street.py in Blender, to judge them by eye. Always through the gate, from unreal/:

  Scripts/gate.sh blender -b -P ../pipeline/unreal/street_preview.py -- sheet out.png Name Name ...
  Scripts/gate.sh blender -b -P ../pipeline/unreal/street_preview.py -- place tower [lane ...]       (the names are in PLACES)

A place needs its scene first, which the rules themselves write:

  ORBIT_STREET_DUMP="-10_-3 -10_-2" ORBIT_ONLY=street ORBIT_TEST_OUT=Intermediate/CoreTests/street Scripts/test_core.sh street_over

The land, the houses and the trees are only stand-ins, so that the street does not stand in an empty field.
"""
import json
import math
import struct
import sys
import zlib
from pathlib import Path

import bpy
import numpy as np
from mathutils import Matrix, Vector

ROOT = Path(__file__).resolve().parents[2]
STREET = ROOT / "data" / "work" / "unreal" / "street"
SKY = ROOT / "data" / "raw" / "skies" / "kloofendal_48d_partly_cloudy_puresky_4k.hdr"
FOLDERS = (ROOT / "data" / "work" / "unreal" / "textures", ROOT / "game" / "assets" / "textures")
TABLE = json.loads((STREET / "street.json").read_text())
AXES = Matrix(((1, 0, 0), (0, 0, -1), (0, 1, 0)))              # from the axes of the game to those of Blender
CHUNK = 256.0

# Name: squares, eye (x, z), what it looks at (x, height above the land there, z), eye height, angle of view.
PLACES = {
    "tower": (["-10_-3", "-9_-3"], (-2362, -588), (-2326.5, 9.5, -538.5), 1.7, 62),
}


def read(path):
    """The arrays of one file of the world."""
    raw = zlib.decompress(path.read_bytes()[4:])
    n = struct.unpack("<I", raw[:4])[0]
    head, data = json.loads(raw[4:4 + n]), raw[4 + n:]
    return {k: np.frombuffer(data[v["at"]:v["at"] + v["size"]], v["type"]).reshape(v["shape"]) for k, v in head.items()}


# Materials

class Nodes:
    """Short words for building a material. A socket is linked, anything else is a value."""
    def __init__(self, tree):
        self.tree = tree
        tree.nodes.clear()

    def new(self, kind, inputs=None, out=0, **settings):
        n = self.tree.nodes.new(kind)
        for k, v in settings.items():
            setattr(n, k, v)
        for k, v in (inputs or {}).items():
            if isinstance(v, bpy.types.NodeSocket):
                self.tree.links.new(v, n.inputs[k])
            else:
                n.inputs[k].default_value = v
        return n.outputs[out]

    def math(self, op, a, b=0.0):
        return self.new("ShaderNodeMath", {0: a, 1: b}, operation=op)

    def times(self, a, b):
        return self.new("ShaderNodeVectorMath", {0: a, 1: b}, operation="MULTIPLY")

    def ramp(self, v, a, b):
        return self.new("ShaderNodeMapRange", {0: v, 1: a, 2: b}, interpolation_type="SMOOTHSTEP")

    def mix(self, k, a, b):
        n = self.tree.nodes.new("ShaderNodeMix")
        n.data_type = "RGBA"
        for socket, v in ((n.inputs[0], k), (n.inputs[6], a), (n.inputs[7], b)):
            if isinstance(v, bpy.types.NodeSocket):
                self.tree.links.new(v, socket)
            else:
                socket.default_value = v if socket is n.inputs[0] or len(v) == 4 else (*v, 1)
        return n.outputs[2]

    def noise(self, where, scale, detail=5.0):
        return self.new("ShaderNodeTexNoise", {"Vector": where, "Scale": scale, "Detail": detail, "Roughness": 0.62})

    def own(self, name, out="Fac"):
        n = self.tree.nodes.new("ShaderNodeAttribute")
        n.attribute_type, n.attribute_name = "OBJECT", name
        return n.outputs[out]

    def picture(self, name, kind, where, box):
        file = next((f / name / k for f in FOLDERS for k in (f"{kind}.jpg", f"{kind}_dx.jpg") if (f / name / k).exists()))
        im = bpy.data.images.load(str(file), check_existing=True)
        im.colorspace_settings.name = "sRGB" if kind == "diff" else "Non-Color"
        return self.new("ShaderNodeTexImage", {0: where}, image=im, projection="BOX" if box else "FLAT", projection_blend=0.15 if box else 0.0)


def material(name):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    return m, Nodes(m.node_tree)


def end(n, **pins):
    body = n.new("ShaderNodeBsdfPrincipled", {k.replace("_", " "): v for k, v in pins.items()})
    out = n.tree.nodes.new("ShaderNodeOutputMaterial")
    n.tree.links.new(body, out.inputs[0])
    return body, out


def surface(slot):
    """What street.json says of a slot, with stains, streaks and rust from the wear of the part."""
    s = TABLE["slots"][slot]
    m, n = material(f"street {slot}")
    m.use_backface_culling = False
    here = n.new("ShaderNodeNewGeometry")
    mine = n.times(n.new("ShaderNodeTexCoord", out=3), n.own("size", "Vector"))          # metres on the part itself, however it is stretched
    wear, seed = n.own("wear"), n.own("seed")
    shift = n.new("ShaderNodeCombineXYZ", {0: n.math("MULTIPLY", seed, 7.3), 1: n.math("MULTIPLY", seed, 3.1), 2: 0.0})
    box = s["mapping"] == "world"
    if box:
        where = n.new("ShaderNodeVectorMath", {0: mine, 1: shift}, operation="ADD")
    elif s["mapping"] == "uv":
        where = n.new("ShaderNodeVectorMath", {0: n.new("ShaderNodeUVMap"), 1: shift}, operation="ADD")
    else:
        where = n.new("ShaderNodeUVMap")
    if s["mapping"] != "own":
        where = n.times(where, (1 / s["metres"],) * 3)

    colour, rough, normal = (*s["colour"][:3], 1), s["roughness"], None
    if s["tint"]:
        colour = n.times(n.new("ShaderNodeObjectInfo", out=1), tuple(s["colour"][:3]))
    if s["texture"]:
        colour = n.times(n.picture(s["texture"], "diff", where, box), colour if isinstance(colour, bpy.types.NodeSocket) else colour[:3])
        green = n.new("ShaderNodeSeparateColor", {0: n.picture(s["texture"], "arm", where, box)}, out=1)
        rough = n.math("MINIMUM", n.math("MULTIPLY", green, s["roughness"] * 1.15), 1.0)
        if not box:
            normal = n.new("ShaderNodeNormalMap", {0: 0.8, 1: n.picture(s["texture"], "nor", where, box)})
        else:
            normal = n.new("ShaderNodeBump", {"Strength": 0.35, "Distance": 0.01, "Height": green})
    metal = s["metalness"]
    if s.get("worn"):
        up = n.new("ShaderNodeSeparateXYZ", {0: mine}, out=2)
        foot = n.ramp(up, 0.55, 0.0)
        old = n.picture(s["worn"], "diff", n.times(mine, (0.62,) * 3), True)
        patches = n.math("ADD", n.noise(here, 1.7, 7.0), n.math("MULTIPLY", foot, 0.12))
        patches = n.math("ADD", patches, n.math("MULTIPLY", n.math("SUBTRACT", wear, 0.75), 0.30))
        rusts = s["worn"] == "rusty_metal"
        much = n.math("MULTIPLY", n.ramp(patches, 0.56 if rusts else 0.50, 0.63 if rusts else 0.72), 0.9 if rusts else 0.75)
        colour = n.mix(much, colour, old)
        if not rusts:                                             # rain runs down in streaks
            lines = n.noise(n.times(here, (6.0, 6.0, 0.25)), 1.0, 4.0)
            colour = n.mix(n.math("MULTIPLY", n.ramp(lines, 0.50, 0.78), n.math("MULTIPLY", wear, 0.75)), colour, (0.055, 0.052, 0.042))
        elif metal:
            metal = n.math("MULTIPLY", n.math("SUBTRACT", 1.0, much), metal)
        rough = n.math("ADD", rough, n.math("MULTIPLY", much, 0.3)) if isinstance(rough, bpy.types.NodeSocket) else n.math("ADD", n.math("MULTIPLY", much, 0.4), rough)
    pins = dict(Base_Color=colour, Roughness=rough, Metallic=metal)
    if normal:
        pins["Normal"] = normal
    if s.get("lamp") == "signal":
        pins |= dict(Emission_Color=n.new("ShaderNodeObjectInfo", out=1), Emission_Strength=n.own("lit"))
    if s.get("opacity"):
        pins |= dict(Alpha=s["opacity"])
    end(n, **pins)
    return m


def load(names):
    """One mesh for each name, with the surfaces above."""
    meshes, surfaces = {}, {}
    for name in names:
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=str(STREET / f"{name}.glb"))
        new = [o for o in bpy.data.objects if o not in before]
        mesh = next(o.data for o in new if o.type == "MESH")
        for k, m in enumerate(mesh.materials):
            slot = m.name.split(".")[0]
            if slot not in surfaces:
                surfaces[slot] = surface(slot)
            mesh.materials[k] = surfaces[slot]
        mesh.use_fake_user = True
        for o in new:
            bpy.data.objects.remove(o)
        meshes[name] = mesh
    return meshes


def stand(mesh, at, yaw=0.0, pitch=0.0, size=(1, 1, 1), colour=(1, 1, 1), wear=0.3, seed=0.5):
    """A part as the game places it: size first, then pitch about its own x, then yaw, which turns x towards z."""
    o = bpy.data.objects.new(mesh.name, mesh)
    cp, sp, cy, sy = math.cos(pitch), math.sin(pitch), math.cos(yaw), math.sin(yaw)
    tilt = Matrix(((1, 0, 0), (0, cp, -sp), (0, sp, cp)))
    spin = Matrix(((cy, 0, -sy), (0, 1, 0), (sy, 0, cy)))
    m = AXES @ spin @ tilt @ Matrix.Diagonal(Vector(size)) @ AXES.transposed()
    o.matrix_world = Matrix.Translation(AXES @ Vector(at)) @ m.to_4x4()
    o.color = (*colour, 1)
    o["wear"], o["seed"], o["size"] = float(wear), float(seed), [float(size[0]), float(size[2]), float(size[1])]
    bpy.context.collection.objects.link(o)
    return o


def body(name, v, f, m):
    me = bpy.data.meshes.new(name)
    me.from_pydata([AXES @ Vector(p) for p in v], [], f)
    me.materials.append(m)
    o = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(o)
    return o


def plain(name, colour, rough=0.9):
    m, n = material(name)
    end(n, Base_Color=(*colour, 1), Roughness=rough)
    return m


# The picture

def studio(width, height, samples, turn):
    s = bpy.context.scene
    s.render.engine = "CYCLES"
    prefs = bpy.context.preferences.addons["cycles"].preferences
    prefs.compute_device_type = "METAL"
    prefs.get_devices()
    for d in prefs.devices:
        d.use = d.type == "METAL"
    s.cycles.device = "GPU"
    s.cycles.samples, s.cycles.use_denoising, s.cycles.max_bounces = samples, True, 5
    s.render.resolution_x, s.render.resolution_y = width, height
    s.view_settings.view_transform, s.view_settings.look = "AgX", "AgX - Medium High Contrast"
    w = bpy.data.worlds.new("sky")
    s.world = w
    w.use_nodes = True
    n = Nodes(w.node_tree)
    way = n.new("ShaderNodeMapping", {0: n.new("ShaderNodeTexCoord"), 2: (0, 0, math.radians(turn))})
    sky = n.new("ShaderNodeTexEnvironment", {0: way}, image=bpy.data.images.load(str(SKY)))
    out = n.tree.nodes.new("ShaderNodeOutputWorld")
    n.tree.links.new(n.new("ShaderNodeBackground", {0: sky, 1: 1.0}), out.inputs[0])


def camera(eye, look, angle):
    c = bpy.data.cameras.new("eye")
    c.angle, c.clip_end = math.radians(angle), 3000
    o = bpy.data.objects.new("eye", c)
    a, b = AXES @ Vector(eye), AXES @ Vector(look)
    o.location, o.rotation_euler = a, (b - a).to_track_quat("-Z", "Y").to_euler()
    bpy.context.collection.objects.link(o)
    bpy.context.scene.camera = o


def render(path):
    path.parent.mkdir(parents=True, exist_ok=True)
    bpy.context.scene.render.filepath = str(path)
    bpy.ops.render.render(write_still=True)


def sheet(path, names):
    """Parts side by side on a floor of their own, each made to fit its place, seen a little from the left and from above."""
    names = [n for n in TABLE["parts"] if any(w.lower() in n.lower() for w in names)] if names else list(TABLE["parts"])
    cols = math.ceil(math.sqrt(len(names) * 1.5))
    rows, cell = math.ceil(len(names) / cols), 3.2
    meshes, grey, ink = load(names), plain("back", (0.30, 0.32, 0.34)), plain("ink", (0, 0, 0))
    colours = {"plaster": (0.75, 0.66, 0.45), "gate_paint": (0.10, 0.16, 0.22), "paint": (0.05, 0.20, 0.12), "cloth": (0.5, 0.05, 0.05), "signal_lens": (1.0, 0.1, 0.05)}
    for k, name in enumerate(names):
        p = TABLE["parts"][name]
        lo, hi = np.array(p["min"]), np.array(p["max"])
        scale = min(2.5 / max(hi[0] - lo[0], hi[1] - lo[1], (hi[2] - lo[2]) * 0.9), 8)
        mid = (lo + hi) / 2
        x, y = (k % cols + 0.5) * cell, (rows - k // cols - 0.5) * cell
        yaw = -0.45 if hi[0] - lo[0] > 0.02 else -1.1
        c, s = math.cos(yaw), math.sin(yaw)
        colour = next((colours[q] for q in p["slots"] if q in colours), (0.85, 0.83, 0.79))
        o = stand(meshes[name], (x - (mid[0] * c - mid[2] * s) * scale, y - mid[1] * scale, -(mid[0] * s + mid[2] * c) * scale), yaw, 0, (scale,) * 3, colour, 0.5, 0.3)
        o["size"], o["lit"] = [1.0, 1.0, 1.0], 1.0
        text = bpy.data.curves.new(name, "FONT")
        text.body, text.size, text.align_x = name, 0.2, "CENTER"
        t = bpy.data.objects.new(name, text)
        t.location, t.rotation_euler = AXES @ Vector((x, y - cell * 0.49, 1.7)), (math.pi / 2, 0, 0)
        text.materials.append(ink)
        bpy.context.collection.objects.link(t)
    body("back", [(-90, -90, -3.4), (90, -90, -3.4), (90, 90, -3.4), (-90, 90, -3.4)], [(0, 1, 2, 3)], grey)
    studio(cols * 250, rows * 250, 40, 150)
    w, h = cols * cell, rows * cell
    c = bpy.data.cameras.new("eye")
    c.type, c.ortho_scale = "ORTHO", max(w, h)
    o = bpy.data.objects.new("eye", c)
    o.location, o.rotation_euler = AXES @ Vector((w / 2, h / 2 + 8, 40)), (math.radians(90 - 11.3), 0, 0)
    bpy.context.collection.objects.link(o)
    bpy.context.scene.camera = o
    render(Path(path))


# Stand-ins for what other parts of the game make

def land(key, scene, chunk):
    cx, cz = (int(v) for v in key.split("_"))
    h = np.array(scene["height"]).reshape(65, 65)
    m, n = material(f"land {key}")
    ctrl = chunk["ctrl"].astype(np.float32) / 255
    im = bpy.data.images.new(f"ctrl {key}", 512, 512, float_buffer=True, is_data=True)
    im.pixels.foreach_set(np.dstack([ctrl[::-1], np.ones((512, 512), np.float32)]).ravel())
    here = n.new("ShaderNodeNewGeometry")
    p = n.tree.nodes.new("ShaderNodeSeparateXYZ")
    n.tree.links.new(here, p.inputs[0])
    where = n.new("ShaderNodeCombineXYZ", {0: n.math("DIVIDE", n.math("SUBTRACT", p.outputs[0], cx * CHUNK), CHUNK),
                                           1: n.math("SUBTRACT", 1.0, n.math("DIVIDE", n.math("SUBTRACT", n.math("MULTIPLY", p.outputs[1], -1.0), cz * CHUNK), CHUNK))})
    soft = n.new("ShaderNodeSeparateColor", {0: n.new("ShaderNodeTexImage", {0: where}, image=im, extension="EXTEND")}).node
    hard = n.new("ShaderNodeSeparateColor", {0: n.new("ShaderNodeTexImage", {0: where}, image=im, extension="EXTEND", interpolation="Closest")}).node
    flat = lambda t, metres: n.picture(t, "diff", n.times(here, (1 / metres,) * 3), False)
    rough = n.math("MULTIPLY", n.math("SUBTRACT", n.noise(here, 1.2), 0.5), 0.02)
    grass = n.mix(n.ramp(n.noise(here, 0.35), 0.42, 0.58), flat("red_laterite_soil_stones", 2.5), flat("sparse_grass", 2.0))
    ground = n.mix(n.ramp(n.math("ADD", soft.outputs[2], rough), 0.495, 0.510), grass, flat("concrete_floor_worn_001", 3.0))
    road = n.mix(n.ramp(hard.outputs[1], 0.1, 0.3), n.times(flat("asphalt_02", 3.0), (0.75, 0.75, 0.78)), flat("red_laterite_soil_stones", 2.0))
    end(n, Base_Color=n.mix(n.ramp(n.math("ADD", soft.outputs[0], rough), 0.508, 0.498), ground, road), Roughness=0.92)
    v = [(cx * CHUNK + i * 4, float(h[j, i]), cz * CHUNK + j * 4) for j in range(65) for i in range(65)]
    body(f"land {key}", v, [(j * 65 + i, (j + 1) * 65 + i, (j + 1) * 65 + i + 1, j * 65 + i + 1) for j in range(64) for i in range(64)], m)
    return h


def houses(chunk):
    walls = [plain(f"house {k}", c) for k, c in enumerate(((0.62, 0.57, 0.44), (0.68, 0.66, 0.60), (0.45, 0.50, 0.46), (0.58, 0.40, 0.28)))]
    roofs = [plain("tiles", (0.26, 0.09, 0.045)), plain("sheets", (0.27, 0.26, 0.24))]
    for i, b in enumerate(chunk["bld"]):
        high = 3.3 * max(int(b[5]), 1)
        c, s = math.cos(b[3]), math.sin(b[3])
        for x, z, a, d in chunk["rects"][int(b[10]):int(b[10] + b[11])]:
            corner = lambda u, w, y: (x + c * u - s * w, float(b[1]) + y, z + s * u + c * w)
            ring = [(-a, -d), (a, -d), (a, d), (-a, d)]
            body("house", [corner(u, w, y) for y in (-1, high) for u, w in ring], [(k, (k + 1) % 4, (k + 1) % 4 + 4, k + 4) for k in range(4)], walls[i % 4])
            ridge = max(a - d, 0.05), max(d - a, 0.05)
            v = [corner(u * (1 + 0.6 / a), w * (1 + 0.6 / d), high) for u, w in ring] + [corner(-ridge[0], -ridge[1], high + min(a, d) * 0.45), corner(ridge[0], ridge[1], high + min(a, d) * 0.45)]
            body("roof", v, [(0, 1, 5, 4), (1, 2, 5), (2, 3, 4, 5), (3, 0, 4)] if a >= d else [(0, 1, 4), (1, 2, 5, 4), (2, 3, 5), (3, 0, 4, 5)], roofs[i % 2])


def leaves(name, count, size, rng, shape):
    v, f = [], []
    for _ in range(count):
        c = shape(rng)
        a, b = rng.normal(size=3) * size, rng.normal(size=3) * size
        i = len(v)
        v += [tuple(c - a), tuple(c + b), tuple(c + a), tuple(c - b)]
        f.append((i, i + 1, i + 2, i + 3))
    me = bpy.data.meshes.new(name)
    me.from_pydata([AXES @ Vector(p) for p in v], [], f)
    me.materials.append(bpy.data.materials.get("leaf") or plain("leaf", (0.055, 0.105, 0.025), 0.65))
    return me


def ball(rng):
    d = rng.normal(size=3)
    return d / np.linalg.norm(d) * (0.4 + 0.6 * rng.random() ** 0.4)


def plants(chunk, scene, eye):
    rng = np.random.default_rng(3)
    crowns = [leaves(f"crown {k}", 2600, 0.055, rng, ball) for k in range(3)]
    hedge = leaves("hedge", 5000, 0.022, rng, lambda r: r.random(3) - (0.5, 0, 0.5))
    bark = plain("bark", (0.13, 0.10, 0.07))
    for k, t in enumerate(chunk.get("trees", [])):
        x, y, z = (float(q) for q in t[:3])
        if math.hypot(x - eye[0], z - eye[1]) < 9:
            continue
        high = 6 + 5 * rng.random()
        o = bpy.data.objects.new("tree", crowns[k % 3])
        o.location, o.scale = AXES @ Vector((x, y + high * 0.68, z)), (high * 0.34, high * 0.34, high * 0.36)
        bpy.context.collection.objects.link(o)
        w = 0.13
        body("trunk", [(x + a, y + q, z + b) for q in (-0.3, high * 0.6) for a, b in ((-w, -w), (w, -w), (w, w), (-w, w))], [(i, (i + 1) % 4, (i + 1) % 4 + 4, i + 4) for i in range(4)], bark)
    for x0, y0, z0, x1, y1, z1, high in scene["hedges"]:
        o = bpy.data.objects.new("hedge", hedge)
        o.matrix_world = Matrix.Translation(AXES @ Vector(((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2))) @ Matrix.Rotation(-math.atan2(z1 - z0, x1 - x0), 4, "Z") @ Matrix.Diagonal((math.hypot(x1 - x0, z1 - z0), 0.55, high, 1))
        bpy.context.collection.objects.link(o)


# A place

def wires(rows, at):
    black = plain("wire", (0.012, 0.012, 0.012), 0.6)
    c = bpy.data.curves.new("wires", "CURVE")
    c.dimensions, c.bevel_depth, c.bevel_resolution = "3D", 1.0, 1
    for x0, y0, z0, x1, y1, z1, sag, radius, _kind in rows:
        line = c.splines.new("POLY")
        line.points.add(14)
        for k, p in enumerate(line.points):
            u = k / 14
            p.co = (*(AXES @ Vector((at[0] + x0 + (x1 - x0) * u, y0 + (y1 - y0) * u - 4 * sag * u * (1 - u), at[1] + z0 + (z1 - z0) * u))), 1)
            p.radius = radius
    c.materials.append(black)
    bpy.context.collection.objects.link(bpy.data.objects.new("wires", c))


def place(name):
    keys, eye, look, high, angle = PLACES[name]
    scenes = {k: json.loads((STREET / f"scene_{k}.json").read_text()) for k in keys}
    meshes = load(sorted({p[0] for s in scenes.values() for p in s["parts"]} | {"ClockHourHand", "ClockMinuteHand"}))
    paint, n = material("paint")
    end(n, Base_Color=n.mix(n.ramp(n.noise(n.new("ShaderNodeNewGeometry"), 9.0, 8.0), 0.52, 0.66), (0.60, 0.59, 0.55), (0.12, 0.12, 0.12)), Roughness=0.8)
    heights = {}
    for key, s in scenes.items():
        cx, cz = (int(v) for v in key.split("_"))
        x0, z0 = cx * CHUNK, cz * CHUNK
        chunk = read(ROOT / "unreal" / "Content" / "World" / "chunks" / f"{key}.bin")
        heights[cx, cz] = land(key, s, chunk)
        for p in s["parts"]:
            o = stand(meshes[p[0]], (x0 + p[1], p[2], z0 + p[3]), p[4], p[5], p[6:9], p[9:12], p[12], p[13])
            o["lit"] = 1.5 if p[0] == "TrafficLens" and p[9] > 0.9 and p[10] < 0.1 else 0.0      # all red
        for x, y, z, yaw in s["dials"]:
            for hand, turn in (("ClockHourHand", 10 / 12), ("ClockMinuteHand", 8 / 60)):
                o = stand(meshes[hand], (x0 + x, y, z0 + z), yaw)
                o.matrix_world = o.matrix_world @ Matrix.Rotation(turn * math.tau, 4, "Y")
        wires(s["curves"], (x0, z0))
        if s["paint"]:
            k = s["index"]
            body("paint", [(x0 + x, y + 0.012, z0 + z) for x, y, z in s["paint"]], [tuple(k[i:i + 3]) for i in range(0, len(k), 3)], paint)
        houses(chunk)
        plants(chunk, s, eye)

    def ground(x, z):
        cx, cz = math.floor(x / CHUNK), math.floor(z / CHUNK)
        u, v = (x - cx * CHUNK) / 4, (z - cz * CHUNK) / 4
        i, j = min(int(u), 63), min(int(v), 63)
        h, u, v = heights[cx, cz], u - i, v - j
        return float((h[j, i] * (1 - u) + h[j, i + 1] * u) * (1 - v) + (h[j + 1, i] * (1 - u) + h[j + 1, i + 1] * u) * v)

    studio(1100, 620, 48, 150)
    camera((eye[0], ground(*eye) + high, eye[1]), (look[0], ground(look[0], look[2]) + look[1], look[2]), angle)
    render(STREET / "previews" / f"{name}.png")


if __name__ == "__main__":
    bpy.ops.wm.read_factory_settings(use_empty=True)
    words = sys.argv[sys.argv.index("--") + 1:]
    if words[0] == "sheet":
        sheet(words[1], words[2:])
    else:
        for w in words[1:]:
            bpy.ops.wm.read_factory_settings(use_empty=True)
            place(w)
