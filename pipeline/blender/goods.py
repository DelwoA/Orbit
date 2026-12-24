"""Blender: take the Poly Haven objects one by one, make a light version of each and photograph it on a transparent background.

Usage: blender -b -P goods.py -- <poly haven folder> <output folder> <part> <parts>
Writes <name>.blend (one object, standing on the ground, facing -y), <name>.png and <name>.txt (size in metres and triangles).
"""
import glob
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector

SRC, OUT, PART, PARTS = sys.argv[sys.argv.index("--") + 1:]
PLANTS = ("island_tree", "jacaranda", "shrub_0", "pachira", "tree_small", "large_iron_gate", "grass_", "fern_", "weed_", "nettle", "anthurium", "street_lamp",
          "periwinkle", "concrete_road", "dry_branches")
MOST = 9000                                                  # triangles kept at most


def bounds(objects):
    p = [o.matrix_world @ Vector(c) for o in objects for c in o.bound_box]
    return Vector([min(q[k] for q in p) for k in range(3)]), Vector([max(q[k] for q in p) for k in range(3)])


def one(name):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=os.path.abspath(f"{SRC}/{name}/{name}.gltf"))
    meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    bpy.ops.object.select_all(action="DESELECT")
    for o in meshes:
        o.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    bpy.ops.object.parent_clear(type="CLEAR_KEEP_TRANSFORM")
    if len(meshes) > 1:
        bpy.ops.object.join()
    thing = bpy.context.view_layer.objects.active
    thing.data.transform(thing.matrix_world)
    thing.matrix_world = Matrix()
    for o in [o for o in bpy.data.objects if o != thing]:
        bpy.data.objects.remove(o)
    lo, hi = bounds([thing])
    thing.data.transform(Matrix.Translation(-Vector(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, lo.z))))
    count = sum(len(p.vertices) - 2 for p in thing.data.polygons)
    if count > MOST:
        m = thing.modifiers.new("less", "DECIMATE")
        m.ratio = MOST / count
        bpy.ops.object.modifier_apply(modifier="less")
    thing.name = thing.data.name = name
    for im in bpy.data.images:
        if im.size[0] > 512:
            im.scale(512, 512)
        if im.size[0]:
            im.pack()
    size = hi - lo
    bpy.data.libraries.write(f"{OUT}/{name}.blend", {thing}, fake_user=True)
    kept = sum(len(p.vertices) - 2 for p in thing.data.polygons)
    with open(f"{OUT}/{name}.txt", "w") as f:
        f.write(f"{size.x:.3f} {size.y:.3f} {size.z:.3f} {kept} {count} {len(thing.data.materials)}\n")
    photograph(size, name)


def photograph(size, name):
    sc = bpy.context.scene
    cam = bpy.data.objects.new("eye", bpy.data.cameras.new("eye"))
    sc.collection.objects.link(cam)
    sc.camera = cam
    cam.data.lens = 85
    middle = Vector((0, 0, size.z / 2))
    way = Vector((0.55, -1.0, 0.42)).normalized()
    far = size.length * 2.65
    cam.location = middle + way * far
    cam.rotation_euler = (middle - cam.location).to_track_quat("-Z", "Y").to_euler()
    cam.data.clip_end = far * 4
    cam.data.clip_start = far * 0.05
    for at, power, wide in (((-1.2, -1.6, 2.0), 11, 1.2), ((2.0, -0.6, 1.0), 4, 1.6), ((0.3, 1.8, 1.6), 6, 1.0)):
        lamp = bpy.data.objects.new("lamp", bpy.data.lights.new("lamp", "AREA"))
        sc.collection.objects.link(lamp)
        lamp.location = middle + Vector(at) * size.length
        lamp.data.size = wide * size.length
        lamp.data.energy = power * size.length ** 2 * 4
        lamp.rotation_euler = (middle - lamp.location).to_track_quat("-Z", "Y").to_euler()
    sc.world = bpy.data.worlds.new("w")
    sc.world.use_nodes = True
    sc.world.node_tree.nodes["Background"].inputs[0].default_value = (0.8, 0.85, 0.9, 1)
    sc.world.node_tree.nodes["Background"].inputs[1].default_value = 0.45
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"                                  # the graphics chip version needs 6 GB of memory
    sc.render.threads_mode = "FIXED"
    sc.render.threads = 5
    sc.cycles.samples = 24
    sc.cycles.use_denoising = True
    sc.render.film_transparent = True
    sc.render.resolution_x = sc.render.resolution_y = 384
    sc.view_settings.view_transform = "Standard"
    sc.render.filepath = os.path.abspath(f"{OUT}/{name}.png")
    bpy.ops.render.render(write_still=True)


names = sorted(os.path.basename(os.path.dirname(f)) for f in glob.glob(f"{SRC}/*/*.gltf"))
names = [n for n in names if not n.startswith(PLANTS) and not os.path.exists(f"{OUT}/{n}.png")]
for name in names[int(PART)::int(PARTS)]:
    try:
        one(name)
    except Exception as err:                                 # one broken download must not stop the others
        print("ZZ", name, "failed:", err, flush=True)
print("ZZ done", len(names[int(PART)::int(PARTS)]), flush=True)
