"""Draws the parts of inside_build.py and furnished rooms in Blender, to judge them by eye. Always through the gate, from the root of the repository:

  unreal/Scripts/gate.sh /opt/homebrew/bin/blender -b -P pipeline/unreal/inside_preview.py -- sheet out.png Name Name ...
  unreal/Scripts/gate.sh /opt/homebrew/bin/blender -b -P pipeline/unreal/inside_preview.py -- rooms scenes.json outfolder [room:view ...]

scenes.json comes from the test program (TEST(inside_preview) in test_inside.cpp). The views are door and middle, at eye height.
"""
import json
import math
import sys
import time
from pathlib import Path

import bpy
import numpy as np
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
from street_preview import AXES, ROOT, body, camera, end, material, plain, render, stand  # noqa: E402

ARGS = sys.argv[sys.argv.index("--") + 1:]
INSIDE = ROOT / "data" / "work" / "unreal" / "inside"
TABLE = json.loads((INSIDE / "inside.json").read_text())


def surface(slot):
    s = TABLE["slots"][slot]
    mat, n = material(f"inside {slot}")
    if slot == "glass":
        out = n.tree.nodes.new("ShaderNodeOutputMaterial")
        clear, shine = n.new("ShaderNodeBsdfTransparent", {0: (0.93, 0.96, 0.95, 1)}), n.new("ShaderNodeBsdfGlossy", {"Roughness": 0.02})
        n.tree.links.new(n.new("ShaderNodeMixShader", {0: n.new("ShaderNodeFresnel", {0: 1.35}), 1: clear, 2: shine}), out.inputs[0])
        return mat
    colour, pins = n.new("ShaderNodeCombineXYZ", dict(enumerate(s["colour"]))), dict(Metallic=s["metalness"], Roughness=s["roughness"])
    if s["tint"]:
        colour = n.times(colour, n.new("ShaderNodeObjectInfo", out="Color"))
    if s["texture"]:
        where = n.new("ShaderNodeUVMap")
        if s["mapping"] != "own":
            where = n.times(where, (1 / s["metres"],) * 3)
        picture = {}
        for kind in ("diff", "nor", "arm"):
            im = bpy.data.images.load(str(ROOT / s["folder"] / f"{kind}.jpg"), check_existing=True)
            im.colorspace_settings.name = "sRGB" if kind == "diff" else "Non-Color"
            picture[kind] = n.new("ShaderNodeTexImage", {0: where}, image=im)
        colour, pins["Normal"] = n.times(colour, picture["diff"]), n.new("ShaderNodeNormalMap", {0: 0.7, 1: picture["nor"]})
        rough = n.new("ShaderNodeSeparateColor", {0: picture["arm"]}, out=1)
        pins["Roughness"] = n.math("MINIMUM", n.math("MULTIPLY", rough, s["roughness"] / s["mean_roughness"]), 1.0)
    if s["vertex"]:
        colour = n.times(n.times(colour, n.new("ShaderNodeVertexColor", layer_name="Color")), (2.0, 2.0, 2.0))
    if s.get("light"):
        pins.update(Emission_Color=colour, Emission_Strength=0.9 if slot == "screen" else 5.0)
    end(n, Base_Color=colour, **pins)
    return mat


SURFACES = {}


def load(name, folder=INSIDE, surfaces=surface):
    """The mesh of one part, read straight from its file: the importer of Blender takes seconds for each."""
    blob = (folder / f"{name}.glb").read_bytes()
    size = int.from_bytes(blob[12:16], "little")
    head, data = json.loads(blob[20:20 + size]), memoryview(blob)[28 + size:]

    def read(k):
        a = head["accessors"][k]
        view = head["bufferViews"][a["bufferView"]]
        kind = {5126: "<f4", 5125: "<u4", 5121: "u1"}[a["componentType"]]
        wide = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[a["type"]]
        return np.frombuffer(data, kind, a["count"] * wide, view["byteOffset"]).reshape(-1, wide)

    v, n, uv, c, f, which, base = [], [], [], [], [], [], 0
    me = bpy.data.meshes.new(name)
    for p in head["meshes"][0]["primitives"]:
        q = p["attributes"]
        v.append(read(q["POSITION"])), n.append(read(q["NORMAL"])), uv.append(read(q["TEXCOORD_0"]))
        c.append(read(q["COLOR_0"]) / 255 if "COLOR_0" in q else np.full((len(v[-1]), 4), 0.5))
        f.append(read(p["indices"]).reshape(-1, 3) + base)
        slot = head["materials"][p["material"]]["name"]
        if slot not in SURFACES:
            SURFACES[slot] = surfaces(slot)
        me.materials.append(SURFACES[slot])
        which.append(np.full(len(f[-1]), len(me.materials) - 1))
        base += len(v[-1])
    v, n, uv, c, f, which = (np.concatenate(a) for a in (v, n, uv, c, f, which))
    turned = lambda a: np.column_stack([a[:, 0], -a[:, 2], a[:, 1]])
    me.vertices.add(len(v)), me.vertices.foreach_set("co", turned(v).ravel())
    me.loops.add(len(f) * 3), me.loops.foreach_set("vertex_index", f.ravel())
    me.polygons.add(len(f)), me.polygons.foreach_set("loop_start", np.arange(len(f)) * 3), me.polygons.foreach_set("material_index", which)
    layer = me.uv_layers.new(name="UVMap")
    layer.data.foreach_set("uv", np.column_stack([uv[:, 0], 1 - uv[:, 1]])[f.ravel()].ravel().astype("f4"))
    me.color_attributes.new("Color", "FLOAT_COLOR", "POINT").data.foreach_set("color", c.ravel().astype("f4"))
    me.polygons.foreach_set("use_smooth", np.ones(len(f), bool))
    me.update()
    me.normals_split_custom_set_from_vertices(turned(n))
    return me


def studio(width, height, samples, exposure, sky):
    s = bpy.context.scene
    s.render.engine = "CYCLES"
    prefs = bpy.context.preferences.addons["cycles"].preferences
    prefs.compute_device_type = "METAL"
    prefs.get_devices()
    for d in prefs.devices:
        d.use = d.type == "METAL"
    s.cycles.device, s.cycles.samples, s.cycles.use_denoising, s.cycles.max_bounces, s.cycles.transparent_max_bounces = "GPU", samples, True, 6, 24
    s.render.resolution_x, s.render.resolution_y = width, height
    s.render.use_persistent_data = True
    s.view_settings.view_transform, s.view_settings.look, s.view_settings.exposure = "AgX", "AgX - Medium High Contrast", exposure
    s.world = bpy.data.worlds.new("sky")
    s.world.use_nodes = True
    s.world.node_tree.nodes["Background"].inputs[0].default_value, s.world.node_tree.nodes["Background"].inputs[1].default_value = (0.80, 0.90, 1.0, 1), sky


def lamp(at, watts, size, kind="AREA", to=(0, -1, 0)):
    d = bpy.data.lights.new("lamp", kind)
    d.energy, d.size, d.color = watts, size, (1.0, 0.97, 0.92)
    o = bpy.data.objects.new("lamp", d)
    o.location, o.rotation_euler = AXES @ Vector(at), (AXES @ Vector(to)).to_track_quat("-Z", "Y").to_euler()
    bpy.context.collection.objects.link(o)


COLOURS = [(0.62, 0.62, 0.58), (0.34, 0.50, 0.58), (0.55, 0.45, 0.26), (0.40, 0.55, 0.42)]


def sheet(path, names):
    """Parts side by side against a grey wall, each made to fit its place."""
    cols = max(1, round(math.sqrt(len(names) * 1.9)))
    rows, cell, across = math.ceil(len(names) / cols), 3.0, 2.3
    for k, name in enumerate(names):
        p = TABLE["parts"][name]
        lo, hi = np.array(p["lo"]), np.array(p["hi"])
        scale = min(2.15 / ((hi[0] - lo[0]) * 0.92 + (hi[2] - lo[2]) * 0.4), 2.45 / ((hi[1] - lo[1]) * 0.97 + (hi[2] - lo[2]) * 0.22 + (hi[0] - lo[0]) * 0.08), 9)
        mid, yaw = (lo + hi) / 2, 0.42
        x, y = (k % cols + 0.5) * across, (rows - k // cols - 0.5) * cell
        mx, mz = mid[0] * math.cos(yaw) - mid[2] * math.sin(yaw), mid[0] * math.sin(yaw) + mid[2] * math.cos(yaw)
        stand(load(name), (x - mx * scale, y - mid[1] * scale, -mz * scale), yaw, 0, (scale,) * 3, COLOURS[k % 4])
        text = bpy.data.curves.new(name, "FONT")
        text.body, text.size, text.align_x = name, 0.17, "CENTER"
        o = bpy.data.objects.new(name, text)
        o.location, o.rotation_euler = AXES @ Vector((x, y - cell * 0.40, 1.5)), (math.pi / 2, 0, 0)
        text.materials.append(plain("text", (0, 0, 0)))
        bpy.context.collection.objects.link(o)
    bpy.ops.mesh.primitive_plane_add(size=200, location=AXES @ Vector((0, 0, -2.6)), rotation=(math.pi / 2, 0, 0))
    bpy.context.object.data.materials.append(plain("back", (0.30, 0.32, 0.34)))
    w, h = cols * across, rows * cell
    studio(round(cols * across * 95), round(rows * cell * 95), 24, 0.35, 0.6)
    lamp((w * 0.2, h + 8, 14), 2600, 6, to=(0.25, -0.55, -0.8))
    c = bpy.data.cameras.new("eye")
    c.type, c.ortho_scale = "ORTHO", max(w, h)
    o = bpy.data.objects.new("eye", c)
    o.location, o.rotation_euler = AXES @ Vector((w / 2, h / 2 + 9, 40)), (math.radians(90 - 12.7), 0, 0)
    bpy.context.collection.objects.link(o)
    bpy.context.scene.camera = o
    render(Path(path))


def tiles(name, colour, size, rough, grout=0.55):
    m, n = material(name)
    brick = n.new("ShaderNodeTexBrick", {0: n.new("ShaderNodeTexCoord", out=3), "Color1": (*colour, 1), "Color2": (*(c * 0.94 for c in colour), 1), "Mortar": (*(c * grout for c in colour), 1), "Scale": 1.0,
                                         "Mortar Size": 0.0025, "Brick Width": size, "Row Height": size})
    brick.node.offset = 0
    end(n, Base_Color=brick, Roughness=rough)
    return m


def cement(name, colour, rough):
    m, n = material(name)
    noise = n.new("ShaderNodeTexNoise", {0: n.new("ShaderNodeTexCoord", out=3), "Scale": 1.7, "Detail": 9.0, "Roughness": 0.65})
    end(n, Base_Color=n.times(n.new("ShaderNodeMapRange", {0: noise, 1: 0.3, 2: 0.7, 3: 0.90, 4: 1.05}), colour), Roughness=rough)
    return m


WORKSHOPS = ("hardware", "tyre_shop", "vegetables")


def room(scene):
    """Floor, walls with a painted lower part, ceiling and the open front with the street before it. The building makes these in the game."""
    x, y, z, kind = scene["wide"] / 2, scene["high"], scene["deep"] / 2, scene["kind"]
    paint = [(0.80, 0.78, 0.70), (0.70, 0.78, 0.74), (0.80, 0.76, 0.62), (0.72, 0.77, 0.80)][scene["seed"] % 4]
    wall, low = cement("wall", paint, 0.75), cement("dado", tuple(c * k for c, k in zip(paint, (0.42, 0.55, 0.55))), 0.5)
    floor = cement("floor", (0.30, 0.29, 0.27), 0.45) if kind in WORKSHOPS else tiles("floor", (0.66, 0.63, 0.57), 0.4, 0.16)
    street, road, far = cement("pavement", (0.38, 0.36, 0.33), 0.9), cement("road", (0.09, 0.09, 0.09), 0.85), cement("opposite", (0.62, 0.56, 0.44), 0.9)

    def quad(name, a, b, c, d, m):
        body(name, [a, b, c, d], [(0, 1, 2, 3)], m)

    quad("floor", (-x, 0, -z), (-x, 0, z), (x, 0, z), (x, 0, -z), floor)
    quad("ceiling", (-x, y, -z), (x, y, -z), (x, y, z), (-x, y, z), plain("ceiling", (0.80, 0.80, 0.78)))
    dado = 0.95 if kind in WORKSHOPS or kind == "eating_house" else 0.0
    for a, b, m in ((0, dado, low), (dado, y, wall)):
        if b > a:
            quad("left", (-x, a, -z), (-x, a, z), (-x, b, z), (-x, b, -z), m), quad("right", (x, a, z), (x, a, -z), (x, b, -z), (x, b, z), m), quad("back", (x, a, -z), (-x, a, -z), (-x, b, -z), (x, b, -z), m)
    if scene["backDoor"] < 50:
        d, leaf = scene["backDoor"], plain("door", (0.16, 0.09, 0.05), 0.5)
        quad("back door", (d + 0.42, 0, -z + 0.012), (d - 0.42, 0, -z + 0.012), (d - 0.42, 2.05, -z + 0.012), (d + 0.42, 2.05, -z + 0.012), leaf)
    for a, b in ((-x, -x + 0.25), (x - 0.25, x)):
        quad("pier", (a, 0, z), (b, 0, z), (b, y, z), (a, y, z), wall)
    quad("beam", (-x, 2.45, z), (x, 2.45, z), (x, y, z), (-x, y, z), wall)
    quad("pavement", (-30, -0.03, z), (-30, -0.03, z + 2.2), (30, -0.03, z + 2.2), (30, -0.03, z), street)
    quad("road", (-30, -0.12, z + 2.2), (-30, -0.12, z + 11), (30, -0.12, z + 11), (30, -0.12, z + 2.2), road)
    quad("opposite", (30, -0.12, z + 11), (-30, -0.12, z + 11), (-30, 5.5, z + 11), (30, 5.5, z + 11), far)
    quad("awning", (-x - 1, 2.7, z + 0.02), (x + 1, 2.7, z + 0.02), (x + 1, 2.45, z + 1.4), (-x - 1, 2.45, z + 1.4), plain("awning", (0.35, 0.36, 0.36)))


def eye(scene, view):
    """Where the player stands: in the door, or where the customer who stands deepest in the room is."""
    x, z = scene["wide"] / 2, scene["deep"] / 2
    if view == "door":
        return (0.12, 1.6, z + 0.9), (-0.05 * x, 1.15, -z), 66
    if view == "out":
        return (-x * 0.3, 1.6, -z + 1.0), (x * 0.35, 1.1, z), 78
    spots = [p for p in scene["people"] if p[0] == "customer" and p[2] < 0.1]
    _, px, _, pz, yaw = min(spots, key=lambda p: p[3])
    turn = yaw + (0.5 if px * math.cos(yaw) > 0 else -0.5)
    back = 0.25
    return (px + math.sin(yaw) * back, 1.6, pz - math.cos(yaw) * back), (px - math.sin(turn) * 2, 1.15, pz + math.cos(turn) * 2), 72


def rooms(scenes, folder, wishes):
    scenes = json.loads(Path(scenes).read_text())
    studio(840, 520, 14, 0.55, 1.6)
    done = None
    for wish in wishes:
        k, view = wish.split(":")
        scene = scenes[int(k)]
        if done != k:
            for o in list(bpy.data.objects):
                bpy.data.objects.remove(o)
            room(scene)
            meshes = {}
            for name, px, py, pz, yaw, wide, *colour in scene["parts"]:
                meshes[name] = meshes.get(name) or load(name)
                stand(meshes[name], (px, py, pz), yaw, 0, (wide, 1, 1), colour)
            for at in scene["lamps"]:
                lamp((at[0], at[1] - 0.05, at[2]), 34, 0.5)
            lamp((0, 9, scene["deep"] / 2 + 7), 900, 5, to=(0, -0.62, -0.78))
            done = k
        camera(*eye(scene, view))
        render(Path(folder) / f"{scene['kind']}_{k}_{view}.png")


if __name__ == "__main__":
    began = time.time()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    if ARGS[0] == "sheet":
        sheet(ARGS[1], ARGS[2:])
    else:
        rooms(ARGS[1], ARGS[2], ARGS[3:])
    print(f"done in {time.time() - began:.0f} s")
