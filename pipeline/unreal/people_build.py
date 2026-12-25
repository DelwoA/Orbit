"""Makes a file for Unreal of each person that people_dress.py put together, and pictures to look at them. Runs in Blender:

unreal/Scripts/gate.sh /opt/homebrew/bin/blender -b -P pipeline/unreal/people_build.py -- [fbx] [picture <file.png>] [part of a name ...]

Out: data/work/unreal/people/meshes/<name>.fbx, in centimetres, with one skeleton for all: root, Pelvis and the 79 bones of the Rocketbox people.
"""
import json
import math
import os
import sys
from pathlib import Path

import bpy
import numpy as np
from mathutils import Matrix

ROOT = Path(__file__).resolve().parents[2]
PEOPLE = ROOT / "data/work/unreal/people"
WORK = ROOT / os.environ.get("ORBIT_PEOPLE", PEOPLE)              # player_look.py puts the player's body elsewhere
TINTS = {"cloth_lower": (0.10, 0.03, 0.05), "cloth_upper": (0.75, 0.75, 0.72), "cloth_robe": (0.50, 0.13, 0.02), "vest": (0.45, 0.75, 0.05)}


def material(name):
    if name in bpy.data.materials:
        return bpy.data.materials[name]
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    tree = m.node_tree
    tree.nodes.clear()
    out, b = tree.nodes.new("ShaderNodeOutputMaterial"), tree.nodes.new("ShaderNodeBsdfPrincipled")
    tree.links.new(b.outputs[0], out.inputs[0])
    b.inputs["Roughness"].default_value = 0.75
    file = PEOPLE / "textures" / (f"{name}.png" if name.endswith("_hair") else f"{name}_color.png")
    if file.exists():
        t = tree.nodes.new("ShaderNodeTexImage")
        t.image = bpy.data.images.load(str(file))
        t.image.alpha_mode = "CHANNEL_PACKED"
        tree.links.new(t.outputs[0], b.inputs["Base Color"])
        if name.endswith("_hair"):
            tree.links.new(t.outputs[1], b.inputs["Alpha"])
    else:
        b.inputs["Base Color"].default_value = (*TINTS.get(name, (0.5, 0.5, 0.5)), 1)
    return m


def load(name, scale=1.0):
    d = np.load(WORK / "looks" / f"{name}.npz", allow_pickle=False)
    bones, parents = [str(b) for b in d["bones"]], [str(b) for b in d["parents"]]
    data = bpy.data.armatures.new(name)
    arm = bpy.data.objects.new("Armature", data)
    bpy.context.scene.collection.objects.link(arm)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="EDIT")
    root = None
    if "root" not in bones:                                              # the mannequin of the player brings its own
        root = data.edit_bones.new("root")
        root.head, root.tail = (0, 0, 0), (0, 0, 0.1 * scale)
    for b, up, m in zip(bones, parents, d["rest"]):
        e = data.edit_bones.new(b)
        e.head, e.tail = (0, 0, 0), (0, 0.05 * scale, 0)
        t = Matrix(m.tolist())
        t.translation *= scale
        e.matrix = t
        e.parent = data.edit_bones[up] if up else root
    bpy.ops.object.mode_set(mode="OBJECT")
    mesh = bpy.data.meshes.new(name)
    v, tri = d["v"] * scale, d["tri"]
    mesh.vertices.add(len(v))
    mesh.vertices.foreach_set("co", v.astype(np.float32).ravel())
    mesh.loops.add(3 * len(tri))
    mesh.loops.foreach_set("vertex_index", tri.astype(np.int32).ravel())
    mesh.polygons.add(len(tri))
    mesh.polygons.foreach_set("loop_start", np.arange(0, 3 * len(tri), 3, dtype=np.int32))
    mesh.polygons.foreach_set("loop_total", np.full(len(tri), 3, dtype=np.int32))
    for m in d["mats"]:
        mesh.materials.append(material(str(m)))
    mesh.polygons.foreach_set("material_index", d["slot"].astype(np.int32))
    layer = mesh.uv_layers.new(name="UVMap")
    layer.data.foreach_set("uv", d["uv"].astype(np.float32).ravel())
    mesh.update(calc_edges=True)
    mesh.normals_split_custom_set(d["n"].reshape(-1, 3).tolist())
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    w = d["w"]
    for k, b in enumerate(bones):
        on = np.flatnonzero(w[:, k] > 0)
        if len(on):
            g = obj.vertex_groups.new(name=b)
            for i in on:
                g.add([int(i)], float(w[i, k]), "REPLACE")
    obj.parent = arm
    obj.modifiers.new("Armature", "ARMATURE").object = arm
    return arm, obj


def clear():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def export(name):
    clear()
    bpy.context.scene.unit_settings.scale_length = 0.01
    load(name, 100.0)
    bpy.ops.export_scene.fbx(filepath=str(WORK / "meshes" / f"{name}.fbx"), object_types={"ARMATURE", "MESH"}, add_leaf_bones=False, bake_anim=False, use_armature_deform_only=False,
                             mesh_smooth_type="OFF", use_tspace=False, primary_bone_axis="Y", secondary_bone_axis="X", axis_forward="-Z", axis_up="Y", global_scale=1.0, apply_unit_scale=True)
    print("wrote", name)


def pose(arm, stride):
    """The middle of a step, to see how cloth follows: x of the body is the axis on which a leg swings."""
    for bone, angle in {"L_Thigh": -28, "R_Thigh": 20, "R_Calf": 25, "L_UpperArm": 0, "R_UpperArm": 0}.items():
        p = arm.pose.bones[bone]
        turn = Matrix.Rotation(math.radians(angle * stride), 4, "X")
        if "UpperArm" in bone:
            turn = Matrix.Rotation(math.radians(38 if bone[0] == "L" else -38), 4, "Y")
        m = p.matrix
        p.matrix = Matrix.Translation(m.translation) @ turn @ Matrix.Translation(-m.translation) @ m
        bpy.context.view_layer.update()


def picture(file, names, close=False, stride=0.0, turns=(0,)):
    clear()
    scene = bpy.context.scene
    across = min(max(len(names) * len(turns), 1), 12)
    for i, (name, t) in enumerate((n, t) for n in names for t in turns):
        arm, _ = load(name)
        if stride:
            pose(arm, stride)
        arm.location = ((i % across) * 0.85, 0, -(i // across) * 1.95)
        arm.rotation_euler = (0, 0, math.radians(t))
    rows = (len(names) * len(turns) - 1) // across + 1
    cam = bpy.data.objects.new("Camera", bpy.data.cameras.new("Camera"))
    scene.collection.objects.link(cam)
    scene.camera = cam
    cam.data.type = "ORTHO"
    cam.rotation_euler = (math.pi / 2, 0, 0)
    wide, high = across * 0.85, rows * 1.95
    if close:
        high = 0.5
        cam.location = ((across - 1) * 0.425, -20, 1.58)
    else:
        cam.location = ((across - 1) * 0.425, -20, 0.95 - (rows - 1) * 0.975)
    cam.data.ortho_scale = max(wide, high)
    sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN"))
    sun.data.energy = 3
    sun.rotation_euler = (0.8, 0.2, 0.5)
    scene.collection.objects.link(sun)
    world = bpy.data.worlds.new("World")
    scene.world = world
    world.use_nodes = True
    ground = world.node_tree.nodes.get("Background") or world.node_tree.nodes.new("ShaderNodeBackground")
    ground.inputs[0].default_value = (0.55, 0.62, 0.7, 1)
    scene.render.engine = "BLENDER_EEVEE"
    scene.view_settings.view_transform = "Standard"
    scene.render.resolution_x, scene.render.resolution_y = int(min(230 * across, 2300)), int(min(230 * across, 2300) * high / wide)
    scene.render.filepath = file
    bpy.ops.render.render(write_still=True)


args = sys.argv[sys.argv.index("--") + 1:]
file = None
if "picture" in args:
    k = args.index("picture")
    file = args[k + 1]
    del args[k:k + 2]
flags = {w for w in args if w in ("fbx", "close", "step", "round")}
words = [w for w in args if w not in flags]
names = sorted(p.stem for p in (WORK / "looks").glob("*.npz") if not words or any(w in p.stem for w in words))
if "fbx" in flags:
    (WORK / "meshes").mkdir(exist_ok=True)
    for n in names:
        export(n)
if file:
    picture(file, names, "close" in flags, 1.0 if "step" in flags else 0.0, (0, 90, 180) if "round" in flags else (0,))
