"""Draws the parts of kit.py in Blender, to judge them by eye. Always through the gate, from the root of the repository:

  unreal/Scripts/gate.sh blender -b -P pipeline/unreal/kit_preview.py -- sheet out.png Name Name ...
  unreal/Scripts/gate.sh blender -b -P pipeline/unreal/kit_preview.py -- street scene.json outfolder name=x,z,to_x,to_z[,eye,up,fov] ...

A view stands at x, z (world metres) with its eye 1.65 m above the ground and looks at to_x, to_z, `up` metres above the ground there.
The scene comes from the test program: see TEST(building_preview) in unreal/Tests/Core/test_building_preview.cpp.
The surfaces here follow kit.json, and show what the numbers wear and extra of a part are meant to do.
"""
import json
import math
import sys
from pathlib import Path

import bpy
import numpy as np
from mathutils import Matrix, Vector

ROOT = Path(__file__).resolve().parents[2]
KIT = ROOT / "data" / "work" / "unreal" / "kit"
WORLD = ROOT / "unreal" / "Content" / "World"
TABLE = json.loads((KIT / "kit.json").read_text())
AXES = Matrix(((1, 0, 0), (0, 0, -1), (0, 1, 0)))              # from the axes of the game to those of Blender


class Nodes:
    """Short words for building a material."""
    def __init__(self, material):
        self.tree = material.node_tree
        self.tree.nodes.clear()

    def new(self, kind, inputs=(), **settings):
        n = self.tree.nodes.new(kind)
        for k, v in settings.items():
            setattr(n, k, v)
        for k, v in (inputs.items() if isinstance(inputs, dict) else enumerate(inputs)):
            if v is None:
                continue
            if isinstance(v, bpy.types.NodeSocket):
                self.tree.links.new(v, n.inputs[k])
            else:
                n.inputs[k].default_value = v
        return n

    def math(self, op, a, b=None, clamp=False):
        return self.new("ShaderNodeMath", (a, b), operation=op, use_clamp=clamp).outputs[0]

    def vec(self, op, a, b=None, scale=None):
        n = self.new("ShaderNodeVectorMath", (a, b), operation=op)
        if scale is not None:
            if isinstance(scale, bpy.types.NodeSocket):
                self.tree.links.new(scale, n.inputs["Scale"])
            else:
                n.inputs["Scale"].default_value = scale
        return n.outputs["Value" if op in ("DOT_PRODUCT", "LENGTH") else "Vector"]

    def mix(self, t, a, b):
        n = self.new("ShaderNodeMix", data_type="RGBA")
        for socket, v in ((n.inputs["Factor"], t), (n.inputs[6], a), (n.inputs[7], b)):
            if isinstance(v, bpy.types.NodeSocket):
                self.tree.links.new(v, socket)
            else:
                socket.default_value = v
        return n.outputs[2]

    def ramp(self, v, a, b):
        return self.new("ShaderNodeMapRange", (v, a, b, 0.0, 1.0), interpolation_type="SMOOTHSTEP").outputs[0]

    def own(self, name):
        return self.new("ShaderNodeAttribute", attribute_type="OBJECT", attribute_name=name)


def image(path, colour=True):
    im = bpy.data.images.load(str(path), check_existing=True)
    im.colorspace_settings.name = "sRGB" if colour else "Non-Color"
    return im


def surface(slot):
    s = TABLE["slots"][slot]
    mat = bpy.data.materials.new(f"kit {slot}")
    mat.use_nodes = True
    n = Nodes(mat)
    out = n.new("ShaderNodeOutputMaterial")
    body = n.new("ShaderNodeBsdfPrincipled")
    n.tree.links.new(body.outputs[0], out.inputs[0])
    put = lambda socket, v: n.tree.links.new(v, body.inputs[socket]) if isinstance(v, bpy.types.NodeSocket) else setattr(body.inputs[socket], "default_value", v)
    put("Roughness", s["roughness"])
    put("Metallic", s["metalness"])
    geo = n.new("ShaderNodeNewGeometry")
    here, normal = geo.outputs["Position"], geo.outputs["True Normal"]
    seed, wear, extra = (n.own(k).outputs["Fac"] for k in ("seed", "wear", "extra"))
    if s["tint"]:
        base = n.new("ShaderNodeObjectInfo").outputs["Color"]
    else:
        base = (*s.get("colour", (0.5, 0.5, 0.5)), 1)
    if slot == "glass":
        put("Base Color", (0.75, 0.82, 0.8, 1))
        clear = n.new("ShaderNodeBsdfTransparent", ((0.80, 0.86, 0.84, 1),))
        shine = n.new("ShaderNodeBsdfGlossy", {"Roughness": 0.02})
        fresnel = n.new("ShaderNodeFresnel", (1.5,))
        blend = n.new("ShaderNodeMixShader", (fresnel.outputs[0], clear.outputs[0], shine.outputs[0]))
        n.tree.links.new(blend.outputs[0], out.inputs[0])
        return mat
    if slot == "window_glass":                                 # a stand-in for the room: a pale curtain in some, darkness in others
        uv = n.new("ShaderNodeUVMap").outputs[0]
        fold = n.new("ShaderNodeTexWave", {"Vector": uv, "Scale": 4.0, "Distortion": 1.5, "Detail": 1.0})
        curtain = n.mix(fold.outputs["Fac"], (0.10, 0.09, 0.075, 1), (0.22, 0.20, 0.17, 1))
        dark = n.math("GREATER_THAN", seed, 0.45)
        put("Base Color", n.mix(dark, curtain, (0.012, 0.014, 0.015, 1)))
        put("Specular IOR Level", 0.9)
        return mat
    if slot == "lamp":
        put("Base Color", base)
        put("Emission Color", (1, 0.97, 0.9, 1))
        put("Emission Strength", 1.5)
        return mat
    colour = base
    if s.get("texture"):
        folder = ROOT / s["folder"]
        if s["uv"] == "world":                                 # along the wall and up it, or flat on a floor
            up = n.new("ShaderNodeCombineXYZ", (0.0, 0.0, 1.0)).outputs[0]
            flat = n.math("GREATER_THAN", n.math("ABSOLUTE", n.new("ShaderNodeSeparateXYZ", (normal,)).outputs[2]), 0.7)
            side = n.vec("NORMALIZE", n.vec("CROSS_PRODUCT", up, normal))
            xyz = n.new("ShaderNodeSeparateXYZ", (here,))
            u = n.math("ADD", n.math("MULTIPLY", n.vec("DOT_PRODUCT", here, side), n.math("SUBTRACT", 1.0, flat)), n.math("MULTIPLY", xyz.outputs[0], flat))
            v = n.math("ADD", n.math("MULTIPLY", xyz.outputs[2], n.math("SUBTRACT", 1.0, flat)), n.math("MULTIPLY", xyz.outputs[1], flat))
            where = n.new("ShaderNodeCombineXYZ", (u, v, 0.0)).outputs[0]
        else:
            where = n.new("ShaderNodeUVMap").outputs[0]
            where = n.vec("ADD", where, n.vec("SCALE", (3.1, 7.7, 0), scale=seed))
        where = n.vec("SCALE", where, scale=1 / s["metres"])
        tex = n.new("ShaderNodeTexImage", (where,), image=image(folder / "diff.jpg"))
        mean = s["mean"]
        if s.get("grey"):
            weights = (0.2126, 0.7152, 0.0722)
            bright = n.math("DIVIDE", n.vec("DOT_PRODUCT", tex.outputs[0], weights), sum(w * m for w, m in zip(weights, mean)))
            even = n.new("ShaderNodeCombineXYZ", (bright, bright, bright)).outputs[0]
        else:
            even = n.vec("DIVIDE", tex.outputs[0], tuple(max(m, 0.01) for m in mean))
        colour = n.vec("MULTIPLY", even, base if isinstance(base, bpy.types.NodeSocket) else base[:3])
        arm = n.new("ShaderNodeTexImage", (where,), image=image(folder / "arm.jpg", False))
        rough = n.new("ShaderNodeSeparateColor", (arm.outputs[0],)).outputs[1]
        put("Roughness", n.math("MULTIPLY", n.math("ADD", rough, 0.35), s["roughness"], True))
        nor = n.new("ShaderNodeTexImage", (where,), image=image(folder / "nor.jpg", False))
        if s["uv"] == "world":
            w = n.new("ShaderNodeSeparateXYZ", (n.vec("ADD", n.vec("SCALE", nor.outputs[0], scale=2.0), (-1, -1, -1)),))
            across = n.new("ShaderNodeMix", {4: side, 5: (1, 0, 0)}, data_type="VECTOR")
            n.tree.links.new(flat, across.inputs["Factor"])
            upright = n.new("ShaderNodeMix", {4: (0, 0, 1), 5: (0, 1, 0)}, data_type="VECTOR")
            n.tree.links.new(flat, upright.inputs["Factor"])
            bent = n.vec("ADD", n.vec("ADD", n.vec("SCALE", across.outputs[1], scale=w.outputs[0]), n.vec("SCALE", upright.outputs[1], scale=w.outputs[1])),
                         n.vec("SCALE", normal, scale=w.outputs[2]))
            put("Normal", n.vec("NORMALIZE", bent))
        else:
            put("Normal", n.new("ShaderNodeNormalMap", (0.7, nor.outputs[0])).outputs[0])
    if s["vertex"]:
        c = n.new("ShaderNodeVertexColor", layer_name="Color").outputs[0]
        colour = n.vec("MULTIPLY", colour if isinstance(colour, bpy.types.NodeSocket) else colour[:3], n.vec("SCALE", c, scale=2.0))
    if slot in ("paint", "cement", "block", "brick", "trim", "concrete", "roof_deck", "asbestos", "clay", "white", "fascia", "canvas", "sheet"):
        colour, rough = dirt(n, slot, colour, here, normal, wear, extra, seed)
    if not isinstance(colour, bpy.types.NodeSocket):
        colour = (*colour[:3], 1)
    put("Base Color", colour)
    return mat


def dirt(n, slot, colour, here, normal, wear, extra, seed):
    """Rain and mould: broad stains, streaks that hang from the top edge, and a dark splash at the foot of what is worn."""
    p = n.new("ShaderNodeSeparateXYZ", (here,)).outputs
    size = n.new("ShaderNodeSeparateXYZ", (n.own("size").outputs["Vector"],)).outputs
    mine = n.new("ShaderNodeSeparateXYZ", (n.new("ShaderNodeTexCoord").outputs["Object"],)).outputs
    broad = n.new("ShaderNodeTexNoise", {"Vector": here, "Scale": 0.9, "Detail": 5.0, "Roughness": 0.62}).outputs[0]
    stains = n.math("MULTIPLY", n.ramp(broad, 0.42, 0.75), n.math("MULTIPLY", wear, 0.8))
    if slot in ("clay", "asbestos"):
        dark = n.math("MULTIPLY", n.ramp(broad, 0.30, 0.66), n.math("ADD", n.math("MULTIPLY", wear, 0.85), 0.05), True)
        return n.mix(dark, colour, (0.035, 0.034, 0.028, 1)), None
    where = n.new("ShaderNodeCombineXYZ", (n.math("MULTIPLY", p[0], 5.0), n.math("MULTIPLY", p[1], 5.0), n.math("MULTIPLY", p[2], 0.22))).outputs[0]
    lines = n.new("ShaderNodeTexNoise", {"Vector": where, "Scale": 1.0, "Detail": 4.0, "Roughness": 0.7}).outputs[0]
    below = n.math("MULTIPLY", n.math("SUBTRACT", 1.0, mine[2]), size[1])               # metres below the top edge of this piece
    hang = n.math("SUBTRACT", 1.0, n.ramp(below, 0.0, 2.2))
    wet = n.math("SUBTRACT", 1.0, extra)
    vertical = n.math("SUBTRACT", 1.0, n.math("ABSOLUTE", n.new("ShaderNodeSeparateXYZ", (normal,)).outputs[2]))
    streak = n.math("MULTIPLY", n.ramp(n.math("ADD", lines, n.math("MULTIPLY", hang, 0.22)), 0.52, 0.80), n.math("MULTIPLY", hang, n.math("MULTIPLY", wet, vertical)))
    dark = n.math("ADD", stains, n.math("MULTIPLY", streak, n.math("MULTIPLY", wear, 1.5)), True)
    return n.mix(n.math("MULTIPLY", dark, 0.85), colour, (0.045, 0.043, 0.036, 1)), None


def load(names):
    """One mesh for each name, with our own surfaces."""
    meshes, surfaces = {}, {}
    for name in names:
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=str(KIT / f"{name}.glb"))
        new = [o for o in bpy.data.objects if o not in before]
        mesh = next(o.data for o in new if o.type == "MESH")
        mesh.use_fake_user = True
        for k, m in enumerate(mesh.materials):
            slot = m.name.split(".")[0]
            if slot not in surfaces:
                surfaces[slot] = surface(slot)
            mesh.materials[k] = surfaces[slot]
        for o in new:
            bpy.data.objects.remove(o)
        meshes[name] = mesh
    return meshes


def stand(mesh, at, yaw=0.0, pitch=0.0, size=(1, 1, 1), colour=(0.6, 0.6, 0.6), wear=0.3, seed=0.5, extra=0.0):
    o = bpy.data.objects.new(mesh.name, mesh)
    cp, sp, cy, sy = math.cos(pitch), math.sin(pitch), math.cos(yaw), math.sin(yaw)
    tilt = Matrix(((1, 0, 0), (0, cp, -sp), (0, sp, cp)))
    spin = Matrix(((cy, 0, -sy), (0, 1, 0), (sy, 0, cy)))
    m = AXES @ spin @ tilt @ Matrix.Diagonal(Vector(size)) @ AXES.transposed()
    o.matrix_world = Matrix.Translation(AXES @ Vector(at)) @ m.to_4x4()
    o.color = (*colour, 1)
    o["wear"], o["seed"], o["extra"], o["size"] = float(wear), float(seed), float(extra), [float(v) for v in size]
    bpy.context.collection.objects.link(o)
    return o


def studio(width, height, samples, sun=(52, 200), strength=3.6, cloud=0.35, exposure=0.0):
    s = bpy.context.scene
    s.render.engine = "CYCLES"
    prefs = bpy.context.preferences.addons["cycles"].preferences
    prefs.compute_device_type = "METAL"
    prefs.get_devices()
    for d in prefs.devices:
        d.use = d.type == "METAL"
    s.cycles.device = "GPU"
    s.cycles.samples, s.cycles.use_denoising, s.cycles.max_bounces = samples, True, 6
    s.render.resolution_x, s.render.resolution_y = width, height
    s.view_settings.view_transform, s.view_settings.look = "AgX", "AgX - Medium High Contrast"
    s.view_settings.exposure = exposure
    lamp = bpy.data.lights.new("sun", "SUN")
    lamp.energy, lamp.angle, lamp.color = strength, 0.012, (1.0, 0.93, 0.82)
    o = bpy.data.objects.new("sun", lamp)
    high, round_ = math.radians(sun[0]), math.radians(sun[1])            # round: from the north over the east
    to = Vector((math.sin(round_) * math.cos(high), math.cos(round_) * math.cos(high), math.sin(high)))
    o.rotation_euler = to.to_track_quat("Z", "Y").to_euler()
    bpy.context.collection.objects.link(o)
    w = bpy.data.worlds.new("sky")
    s.world = w
    w.use_nodes = True
    n = Nodes(w)
    where = n.new("ShaderNodeTexCoord").outputs["Generated"]
    z = n.new("ShaderNodeSeparateXYZ", (where,)).outputs[2]
    blue = n.mix(n.ramp(z, 0.0, 0.7), (0.62, 0.71, 0.80, 1), (0.16, 0.33, 0.62, 1))
    flat = n.vec("DIVIDE", where, n.new("ShaderNodeCombineXYZ", (1.0, 1.0, 0.30)).outputs[0])
    puffs = n.ramp(n.new("ShaderNodeTexNoise", {"Vector": flat, "Scale": 1.6, "Detail": 7.0, "Roughness": 0.6}).outputs[0], 0.62 - cloud * 0.4, 0.85 - cloud * 0.3)
    sky = n.new("ShaderNodeBackground", (n.mix(puffs, blue, (0.86, 0.87, 0.89, 1)), 1.0))
    out = n.new("ShaderNodeOutputWorld")
    n.tree.links.new(sky.outputs[0], out.inputs[0])


def camera(eye, look, fov):
    """Eye and target in the axes of the game."""
    c = bpy.data.cameras.new("eye")
    c.angle, c.clip_end = math.radians(fov), 3000
    o = bpy.data.objects.new("eye", c)
    a, b = AXES @ Vector(eye), AXES @ Vector(look)
    o.location = a
    o.rotation_euler = (b - a).to_track_quat("-Z", "Y").to_euler()
    bpy.context.collection.objects.link(o)
    bpy.context.scene.camera = o


def plain(name, colour, rough=0.9):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value, b.inputs["Roughness"].default_value = (*colour, 1), rough
    return m


COLOURS = {"clay": (0.32, 0.12, 0.055), "asbestos": (0.33, 0.33, 0.31), "sheet": (0.16, 0.07, 0.05), "iron": (0.35, 0.32, 0.29), "timber": (0.13, 0.055, 0.025), "plastic": (0.02, 0.02, 0.022),
           "alu": (0.45, 0.45, 0.44), "steel": (0.22, 0.24, 0.26), "canvas": (0.05, 0.16, 0.10)}


def sheet(path, names):
    """Parts side by side against a grey wall, each made to fit its place."""
    cols = math.ceil(math.sqrt(len(names) * 1.6))
    rows = math.ceil(len(names) / cols)
    meshes = load(names)
    cell = 3.4
    for k, name in enumerate(names):
        p = TABLE["parts"][name]
        lo, hi = np.array(p["lo"]), np.array(p["hi"])
        scale = min(2.7 / max(hi[0] - lo[0], hi[1] - lo[1], (hi[2] - lo[2]) * 0.8), 6)
        colour = next((COLOURS[s] for s in COLOURS if s in p["slots"]), (0.62, 0.60, 0.55))
        mid = (lo + hi) / 2
        x, y = (k % cols + 0.5) * cell, (rows - k // cols - 0.5) * cell
        yaw = 0.5
        c, s = math.cos(yaw), math.sin(yaw)
        mx, mz = mid[0] * c - mid[2] * s, mid[0] * s + mid[2] * c
        stand(meshes[name], (x - mx * scale, y - mid[1] * scale, -mz * scale), yaw, 0, (scale,) * 3, colour, 0.3, 0.8, 1.0)
        text = bpy.data.curves.new(name, "FONT")
        text.body, text.size, text.align_x = name, 0.22, "CENTER"
        o = bpy.data.objects.new(name, text)
        o.location, o.rotation_euler = AXES @ Vector((x, y - cell * 0.49, 1.6)), (math.pi / 2, 0, 0)
        text.materials.append(plain("text", (0, 0, 0)))
        bpy.context.collection.objects.link(o)
    bpy.ops.mesh.primitive_plane_add(size=200, location=AXES @ Vector((0, 0, -3.2)), rotation=(math.pi / 2, 0, 0))
    bpy.context.object.data.materials.append(plain("back", (0.32, 0.34, 0.36)))
    studio(cols * 230, rows * 230, 40, (48, 215), 3.2)
    w, h = cols * cell, rows * cell
    c = bpy.data.cameras.new("eye")
    c.type, c.ortho_scale = "ORTHO", max(w, h)
    o = bpy.data.objects.new("eye", c)
    o.location, o.rotation_euler = AXES @ Vector((w / 2, h / 2 + 8, 40)), (math.radians(90 - 11.3), 0, 0)
    bpy.context.collection.objects.link(o)
    bpy.context.scene.camera = o
    bpy.context.scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


def boards(rows):
    """The pictures of the boards, cut from the pages in Content/World/signs."""
    table = json.loads((WORLD / "signs.json").read_text())
    pages = {}
    for sign, x, y, z, yaw, wide, high in rows:
        page, x0, y0, x1, y1 = table["rects"][int(sign) % len(table["rects"])][:5]
        if page not in pages:
            m = bpy.data.materials.new(f"signs {page}")
            m.use_nodes = True
            n = Nodes(m)
            tex = n.new("ShaderNodeTexImage", image=image(WORLD / "signs" / f"page_{page:02}.jpg"))
            b = n.new("ShaderNodeBsdfPrincipled", {"Base Color": tex.outputs[0], "Roughness": 0.45})
            n.tree.links.new(b.outputs[0], n.new("ShaderNodeOutputMaterial").inputs[0])
            pages[page] = m
        size = table["page"]
        c, s = math.cos(yaw), math.sin(yaw)
        v = [AXES @ Vector((x + c * a, y + b, z + s * a)) for a, b in ((-wide / 2, 0), (wide / 2, 0), (wide / 2, high), (-wide / 2, high))]
        me = bpy.data.meshes.new("board")
        me.from_pydata(v, [], [(0, 1, 2, 3)])
        uv = me.uv_layers.new()
        for k, q in enumerate(((x0, y1), (x1, y1), (x1, y0), (x0, y0))):
            uv.data[k].uv = (q[0] / size, 1 - q[1] / size)
        me.materials.append(pages[page])
        bpy.context.collection.objects.link(bpy.data.objects.new("board", me))


def ground(scene):
    """The land and the roads of the place, plain, only to stand the houses on."""
    g = scene["ground"]
    h = np.array(g["height"]).reshape(g["rows"], g["cols"])
    v = [AXES @ Vector((g["x"] + i * g["step"], h[j, i] - 0.03, g["z"] + j * g["step"])) for j in range(g["rows"]) for i in range(g["cols"])]
    f = [(j * g["cols"] + i, (j + 1) * g["cols"] + i, (j + 1) * g["cols"] + i + 1, j * g["cols"] + i + 1) for j in range(g["rows"] - 1) for i in range(g["cols"] - 1)]
    me = bpy.data.meshes.new("land")
    me.from_pydata(v, [], f)
    m = bpy.data.materials.new("land")
    m.use_nodes = True
    n = Nodes(m)
    here = n.new("ShaderNodeNewGeometry").outputs["Position"]
    grass, soil = (n.new("ShaderNodeTexImage", (n.vec("SCALE", here, scale=0.4),), image=image(ROOT / "game/assets/textures" / t / "diff.jpg")) for t in ("sparse_grass", "red_laterite_soil_stones"))
    patch = n.ramp(n.new("ShaderNodeTexNoise", {"Vector": here, "Scale": 0.25, "Detail": 6.0}).outputs[0], 0.40, 0.60)
    b = n.new("ShaderNodeBsdfPrincipled", {"Base Color": n.mix(patch, soil.outputs[0], grass.outputs[0]), "Roughness": 0.95})
    n.tree.links.new(b.outputs[0], n.new("ShaderNodeOutputMaterial").inputs[0])
    me.materials.append(m)
    bpy.context.collection.objects.link(bpy.data.objects.new("land", me))
    tar = bpy.data.materials.new("tar")
    tar.use_nodes = True
    n = Nodes(tar)
    here = n.new("ShaderNodeNewGeometry").outputs["Position"]
    t = n.new("ShaderNodeTexImage", (n.vec("SCALE", here, scale=0.33),), image=image(ROOT / "game/assets/textures/asphalt_02/diff.jpg"))
    b = n.new("ShaderNodeBsdfPrincipled", {"Base Color": t.outputs[0], "Roughness": 0.85})
    n.tree.links.new(b.outputs[0], n.new("ShaderNodeOutputMaterial").inputs[0])
    path = plain("path", (0.27, 0.25, 0.22))
    for road in scene["roads"]:
        p = np.array(road["points"])
        d = np.gradient(p[:, [0, 2]], axis=0)
        d /= np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-6)
        for half, lift, mat in ((road["width"] / 2 + 1.3, 0.03, path), (road["width"] / 2, 0.06, tar)):
            left = p + np.stack([-d[:, 1] * half, np.full(len(p), lift), d[:, 0] * half], 1)
            right = p + np.stack([d[:, 1] * half, np.full(len(p), lift), -d[:, 0] * half], 1)
            v = [AXES @ Vector(q) for pair in zip(left, right) for q in pair]
            me = bpy.data.meshes.new("road")
            me.from_pydata(v, [], [(2 * k, 2 * k + 1, 2 * k + 3, 2 * k + 2) for k in range(len(p) - 1)])
            me.materials.append(mat)
            bpy.context.collection.objects.link(bpy.data.objects.new("road", me))


def trees(rows):
    """The trees of the map with the models of the first version of the game, so that the houses stand among something green."""
    names = ["coconut", "coconut", "broad_a", "broad_b", "broad_c", "banana", "shrub_a", "shrub_b", "banyan"]
    slim = [0.92, 0.52, 1.25, 1.05, 1.15, 1, 1, 1, 1]
    models = {}
    for k, (x, y, z, high, turn, species) in enumerate(rows):
        species = int(species)
        name = names[species]
        if name not in models:
            before = set(bpy.data.objects)
            bpy.ops.import_scene.gltf(filepath=str(ROOT / "game/assets/trees" / f"{name}.glb"))
            new = [o for o in bpy.data.objects if o not in before]
            keep = next(o.data for o in new if o.type == "MESH" and o.name.startswith("lod0"))
            keep.use_fake_user = True
            for m in keep.materials:
                if m.name.startswith("LEAF"):                  # the picture of the leaves lies beside the model
                    n = Nodes(m)
                    tex = n.new("ShaderNodeTexImage", image=image(ROOT / "game/assets/trees" / f"{name}_leaf.png"))
                    colour = n.vec("MULTIPLY", tex.outputs[0], (0.80, 1.05, 0.55))
                    b = n.new("ShaderNodeBsdfPrincipled", {"Base Color": colour, "Roughness": 0.6, "Alpha": tex.outputs[1], "Transmission Weight": 0.0})
                    n.tree.links.new(b.outputs[0], n.new("ShaderNodeOutputMaterial").inputs[0])
            for o in new:
                bpy.data.objects.remove(o)
            top = max(v.co.z for v in keep.vertices)
            models[name] = keep, top
        mesh, top = models[name]
        o = bpy.data.objects.new("tree", mesh)
        scale = high / top
        o.location, o.scale, o.rotation_euler = AXES @ Vector((x, y - 0.05, z)), (scale * slim[species], scale * slim[species], scale), (0, 0, turn)
        bpy.context.collection.objects.link(o)


def garden_walls(rows):
    """The walls round the gardens as plain boxes: the street models draw them in the game."""
    mat = plain("garden wall", (0.42, 0.40, 0.35))
    for x0, y0, z0, x1, y1, z1, kind, high, seed in rows:
        a, b = AXES @ Vector((x0, y0, z0)), AXES @ Vector((x1, y1, z1))
        side = (b - a).cross(Vector((0, 0, 1)))
        if side.length < 0.01:
            continue
        side = side.normalized() * 0.07
        low, top = Vector((0, 0, -0.3)), Vector((0, 0, high))
        v = [q + e + t for t in (low, top) for q, e in ((a, side), (b, side), (b, -side), (a, -side))]
        me = bpy.data.meshes.new("garden wall")
        me.from_pydata(v, [], [(0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (4, 5, 6, 7)])
        me.materials.append(mat)
        bpy.context.collection.objects.link(bpy.data.objects.new("garden wall", me))


def street(scene_file, out, views):
    scene = json.loads(Path(scene_file).read_text())
    names = scene["names"]
    meshes = load(sorted({names[p[0]] for p in scene["parts"]}))
    for p in scene["parts"]:
        stand(meshes[names[p[0]]], p[1:4], p[4], p[5], p[6:9], p[9:12], p[12], p[13], p[14])
    boards(scene["boards"])
    ground(scene)
    trees(scene["trees"])
    garden_walls(scene["walls"])
    studio(960, 540, 48, (56, 150), 5.5, 0.35, 0.45)
    g = scene["ground"]
    h = np.array(g["height"]).reshape(g["rows"], g["cols"])
    land = lambda x, z: h[int(round((z - g["z"]) / g["step"])), int(round((x - g["x"]) / g["step"]))]
    Path(out).mkdir(parents=True, exist_ok=True)
    for v in views:
        name, numbers = v.split("=")
        numbers = [float(q) for q in numbers.split(",")]
        x, z, tx, tz = numbers[:4]
        eye, up, fov = (numbers[4:] + [1.65, 2.6, 68][len(numbers) - 4:])
        camera((x, land(x, z) + eye, z), (tx, land(tx, tz) + up, tz), fov)
        bpy.context.scene.render.filepath = str(Path(out) / f"{name}.png")
        bpy.ops.render.render(write_still=True)


bpy.ops.wm.read_factory_settings(use_empty=True)
words = sys.argv[sys.argv.index("--") + 1:]
if words[0] == "sheet":
    sheet(words[1], words[2:])
else:
    street(words[1], words[2], words[3:])
