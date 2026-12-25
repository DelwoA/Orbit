"""Blender: take pictures of the finished vehicles with Cycles, from the glb files and vehicles.json alone, as the importer will see them.

Usage: unreal/Scripts/gate.sh blender -b -P pipeline/unreal/vehicle_look.py -- [--views front,back,side,seat,low,lamp] [--size 640] <name> ...
Pictures go to data/work/unreal/vehicles/previews/<name>_<view>.png.
"""
import json
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "data/work/unreal/vehicles")
PAINT = {"tuktuk": (0.42, 0.015, 0.012), "lorry": (0.035, 0.10, 0.36), "corolla_e70": (0.30, 0.035, 0.025), "corolla_e80": (0.10, 0.16, 0.24), "micra": (0.45, 0.03, 0.03), "sedan": (0.05, 0.12, 0.30),
         "tucson": (0.55, 0.55, 0.56), "bus": (0.75, 0.75, 0.73), "van": (0.72, 0.73, 0.72), "chr": (0.20, 0.22, 0.24), "sportage": (0.70, 0.71, 0.72), "scooter": (0.06, 0.16, 0.30)}


def option(name, value):
    args = sys.argv[sys.argv.index("--") + 1:]
    return args[args.index(name) + 1] if name in args else value


def picture(tree, file, data):
    n = tree.nodes.new("ShaderNodeTexImage")
    n.image = bpy.data.images.load(os.path.join(OUT, file), check_existing=True)
    n.image.alpha_mode = "CHANNEL_PACKED"                   # alpha is a mask of its own, not how solid the colour is
    if data:
        n.image.colorspace_settings.name = "Non-Color"
    return n


def dress(m, s, paint):
    """One material of the list."""
    m.use_nodes = True
    t = m.node_tree
    b = t.nodes["Principled BSDF"]
    for q in list(t.links):                                 # what the importer of Blender made up by itself
        if q.to_node == b:
            t.links.remove(q)
    b.inputs["Base Color"].default_value = (*(paint if s.get("paint") and paint else s["colour"]), 1)
    b.inputs["Roughness"].default_value = s["roughness"]
    b.inputs["Metallic"].default_value = s["metallic"]
    b.inputs["Coat Weight"].default_value = s.get("coat", 0)
    b.inputs["Coat Roughness"].default_value = 0.04
    if "opacity" in s:
        b.inputs["Alpha"].default_value = s["opacity"]
    if "picture" in s:
        n = picture(t, s["picture"], False)
        t.links.new(n.outputs["Color"], b.inputs["Base Color"])
        if s["picture"].startswith("plates"):
            uv, scale = t.nodes.new("ShaderNodeTexCoord"), t.nodes.new("ShaderNodeMapping")
            scale.inputs["Scale"].default_value = (0.25, 0.125, 1)
            t.links.new(uv.outputs["UV"], scale.inputs["Vector"])
            t.links.new(scale.outputs["Vector"], n.inputs["Vector"])
    files = s.get("pictures", {})
    if "color" in files:
        n = picture(t, files["color"], False)
        if "tinted" in s:
            mul, mix = t.nodes.new("ShaderNodeMix"), t.nodes.new("ShaderNodeMix")
            mul.data_type = mix.data_type = "RGBA"
            mul.blend_type = "MULTIPLY"
            mul.inputs["Factor"].default_value = 1
            t.links.new(n.outputs["Color"], mul.inputs["A"])
            mul.inputs["B"].default_value = (*(q * 1.25 for q in paint), 1)
            t.links.new(n.outputs["Alpha"], mix.inputs["Factor"])
            t.links.new(n.outputs["Color"], mix.inputs["A"])
            t.links.new(mul.outputs["Result"], mix.inputs["B"])
            t.links.new(mix.outputs["Result"], b.inputs["Base Color"])
            t.links.new(n.outputs["Alpha"], b.inputs["Coat Weight"])
        else:
            t.links.new(n.outputs["Color"], b.inputs["Base Color"])
            if "opacity" in s:
                t.links.new(n.outputs["Alpha"], b.inputs["Alpha"])
    if "surface" in files:
        n, split = picture(t, files["surface"], True), t.nodes.new("ShaderNodeSeparateColor")
        t.links.new(n.outputs["Color"], split.inputs["Color"])
        t.links.new(split.outputs["Green"], b.inputs["Roughness"])
        t.links.new(split.outputs["Blue"], b.inputs["Metallic"])
    if "normal" in files:
        n, bump = picture(t, files["normal"], True), t.nodes.new("ShaderNodeNormalMap")
        t.links.new(n.outputs["Color"], bump.inputs["Color"])
        t.links.new(bump.outputs["Normal"], b.inputs["Normal"])


def world(scene):
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 32
    scene.cycles.use_denoising = True
    try:
        p = bpy.context.preferences.addons["cycles"].preferences
        p.compute_device_type = "METAL"
        p.get_devices()
        for d in p.devices:
            d.use = True
        scene.cycles.device = "GPU"
    except TypeError:
        pass
    scene.view_settings.view_transform = "AgX"
    w = bpy.data.worlds.new("w")
    scene.world = w
    w.use_nodes = True
    t = w.node_tree
    sky = t.nodes.new("ShaderNodeTexSky")
    try:
        sky.sky_type = "MULTIPLE_SCATTERING"
    except TypeError:
        pass
    sky.sun_elevation, sky.sun_rotation = math.radians(48), math.radians(35)
    sky.sun_disc = True
    t.links.new(sky.outputs["Color"], t.nodes["Background"].inputs["Color"])
    t.nodes["Background"].inputs["Strength"].default_value = 0.11
    bpy.ops.mesh.primitive_plane_add(size=80)
    ground = bpy.context.view_layer.objects.active
    g = bpy.data.materials.new("ground")
    g.use_nodes = True
    g.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.12, 0.12, 0.12, 1)
    g.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.85
    ground.data.materials.append(g)
    return ground


def shoot(name, views, size):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    book = json.load(open(os.path.join(OUT, "vehicles.json")))
    v = json.load(open(os.path.join(OUT, f"{name}.json")))
    bpy.ops.import_scene.gltf(filepath=os.path.join(OUT, v["file"]))
    paint = PAINT.get(name, (0.5, 0.5, 0.5))
    for m in list(bpy.data.materials):
        s = book["slots"].get(m.name.split(".")[0])
        if s is None:
            print("ZZ", name, "has a slot that is not in the list:", m.name)
            continue
        dress(m, s, paint)
    scene = bpy.context.scene
    things = [o for o in scene.objects if o.type == "MESH"]
    world(scene)
    scene.render.resolution_x, scene.render.resolution_y = size, int(size * 0.64)
    cam = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
    scene.collection.objects.link(cam)
    scene.camera = cam
    cam.data.clip_start = 0.02
    bpy.context.view_layer.update()
    p = np.array([o.matrix_world @ Vector(c) for o in things for c in o.bound_box])
    mid = Vector(((p.min(0) + p.max(0)) / 2).tolist())
    span = float(np.ptp(p, axis=0).max())
    seat = Vector((v["driver"][0], -v["driver"][2], v["driver"][1]))

    def look(at, to, lens):
        cam.location, cam.data.lens = at, lens
        cam.rotation_euler = (Vector(to) - Vector(at)).to_track_quat("-Z", "Y").to_euler()
    for view in views:
        wheel = next(w for w in v["wheels"] if w["name"][6] == "f")
        w = Vector((wheel["at"][0], -wheel["at"][2], wheel["at"][1]))
        lamp = next((q for q in v["lamps"] if q["use"] == "front"), v["lamps"][0])["at"]
        back = next((q for q in v["lamps"] if q["use"] == "brake"), v["lamps"][0])["at"]
        if view == "front":
            look(mid + Vector((0.72, 1, 0.30)).normalized() * span * 1.75, mid, 50)
        elif view == "back":
            look(mid + Vector((-0.8, -1, 0.34)).normalized() * span * 1.75, mid, 50)
        elif view == "side":
            look(mid + Vector((1, 0, 0.05)).normalized() * span * 1.75, mid, 50)
        elif view == "seat":
            eye = seat + Vector((0, -0.12, 0.70))
            look(eye, eye + Vector((-0.25, 1, -0.42)), 18)
        elif view == "low":
            look(Vector((mid.x + span * 0.42, mid.y - span * 0.75, 0.10)), Vector((0, 0, 0.35)), 32)
        elif view == "wheel":
            side = -1 if w.x < 0 else 1
            look(w + Vector((side * 1.1, 0.75, 0.25)), w, 55)
        elif view == "lamp":
            q = Vector((lamp[0], -lamp[2], lamp[1]))
            look(q + Vector((0.45 * (1 if q.x >= 0 else -1), 1.2, 0.25)), q, 45)
        elif view == "tail":
            q = Vector((back[0], -back[2], back[1]))
            look(q + Vector((0.45 * (1 if q.x >= 0 else -1), -1.2, 0.25)), q, 45)
        elif view == "open":
            for o in things:
                if o.name == "door_fr":
                    o.rotation_mode = "XYZ"
                    o.rotation_euler.z += 1.05
                if o.name == "door_fl":
                    o.rotation_mode = "XYZ"
                    o.rotation_euler.z += -1.05
            look(mid + Vector((1, 0.25, 0.28)).normalized() * span * 1.6, mid, 50)
        scene.view_settings.exposure = 2.2 if view == "seat" else -0.9
        scene.render.filepath = os.path.join(OUT, "previews", f"{name}_{view}.png")
        bpy.ops.render.render(write_still=True)


args = sys.argv[sys.argv.index("--") + 1:]
names, skip = [], False
for a in args:
    if skip or a.startswith("--"):
        skip = not skip
        continue
    names.append(a)
os.makedirs(os.path.join(OUT, "previews"), exist_ok=True)
for n in names:
    shoot(n, option("--views", "front,back,side").split(","), int(option("--size", "640")))
