"""Blender: export Rocketbox characters, their animations and animals as GLB.

Usage: blender -b -P people.py -- <rocketbox folder> <prepared textures> <output folder> avatars|anims|animals
"""
import glob
import os
import sys

import bpy

SRC, TEX, OUT, WHAT = sys.argv[sys.argv.index("--") + 1:]


def fresh(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.wm.fbx_import(filepath=path)


def material(mat, color, normal=None, alpha=False, rough=0.75):
    mat.use_nodes = True
    t = mat.node_tree
    t.nodes.clear()
    out, b = t.nodes.new("ShaderNodeOutputMaterial"), t.nodes.new("ShaderNodeBsdfPrincipled")
    t.links.new(b.outputs[0], out.inputs[0])
    b.inputs["Roughness"].default_value = rough
    c = t.nodes.new("ShaderNodeTexImage")
    c.image = bpy.data.images.load(color)
    t.links.new(c.outputs["Color"], b.inputs["Base Color"])
    if alpha:
        t.links.new(c.outputs["Alpha"], b.inputs["Alpha"])
    if normal:
        n, m = t.nodes.new("ShaderNodeTexImage"), t.nodes.new("ShaderNodeNormalMap")
        n.image = bpy.data.images.load(normal)
        n.image.colorspace_settings.name = "Non-Color"
        t.links.new(n.outputs["Color"], m.inputs["Color"])
        t.links.new(m.outputs["Normal"], b.inputs["Normal"])


def export(path, animations):
    bpy.ops.object.select_all(action="DESELECT")
    for o in bpy.context.scene.objects:
        o.select_set(o.type in ("MESH", "ARMATURE"))
    bpy.ops.export_scene.gltf(filepath=path, use_selection=True, export_animations=animations, export_yup=True,
                              export_animation_mode="ACTIVE_ACTIONS", export_force_sampling=True, export_tangents=False)
    print("ZZ", os.path.basename(path), os.path.getsize(path) // 1000, "KB", flush=True)


def keep_only_mesh_and_rig():
    for o in [o for o in bpy.context.scene.objects if o.type == "EMPTY"]:
        bpy.data.objects.remove(o)


if WHAT == "avatars":
    for fbx in sorted(glob.glob(f"{SRC}/Avatars/*/*/Export/*.fbx")):
        name = os.path.basename(fbx)[:-4]
        t = f"{TEX}/{name}"
        fresh(fbx)
        for m in bpy.data.materials:
            if m.name.endswith("body"):
                material(m, f"{t}/body.jpg", f"{t}/body_normal.jpg", rough=0.82)
            elif m.name.endswith("head"):
                material(m, f"{t}/head.jpg", f"{t}/head_normal.jpg", rough=0.62)
            elif os.path.exists(f"{t}/hair.png"):
                material(m, f"{t}/hair.png", alpha=True, rough=0.6)
        keep_only_mesh_and_rig()
        export(f"{OUT}/{name.lower()}.glb", False)
elif WHAT == "anims":
    for fbx in sorted(glob.glob(f"{SRC}/Animations/*/*.fbx")):
        name = os.path.basename(fbx).replace(".max.fbx", "")
        fresh(fbx)
        keep_only_mesh_and_rig()
        for o in [o for o in bpy.context.scene.objects if o.type == "MESH"]:
            bpy.data.objects.remove(o)
        s, e = bpy.data.actions[0].frame_range
        bpy.context.scene.frame_start, bpy.context.scene.frame_end = int(s), int(e)
        export(f"{OUT}/{name}.glb", True)
else:
    for fbx in sorted(glob.glob(f"{SRC}/Animals/*/Export/*.fbx")):
        name = os.path.basename(fbx)[:-4]
        fresh(fbx)
        color = glob.glob(f"{SRC}/Animals/{name}/Textures/*_color.tga")[0]
        for m in bpy.data.materials:
            material(m, color, rough=0.85)
        print("ZZ actions", [(a.name, a.frame_range[:]) for a in bpy.data.actions])
        keep_only_mesh_and_rig()
        export(f"{OUT}/{name.lower()}.glb", bool(bpy.data.actions))
