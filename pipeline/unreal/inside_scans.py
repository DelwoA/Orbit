"""Blender: light copies of scanned objects from Poly Haven (CC0) that stand in the shops: fruit, bread, tyres, chairs, tools.

From the root of the repository:  unreal/Scripts/gate.sh /opt/homebrew/bin/blender -b -P pipeline/unreal/inside_scans.py [-- name ...]
Writes data/work/unreal/inside/scans/<name>.npz: v, n, uv (as in glTF, v runs down), f. Metres, y up, standing on the ground, the
middle at the origin. inside_sheets.py packs their pictures into one sheet.
"""
import sys
from pathlib import Path

import bpy
import numpy as np

ROOT = Path(__file__).resolve().parents[2]
HAVEN = ROOT / "data" / "work" / "polyhaven"
OUT = ROOT / "data" / "work" / "unreal" / "inside" / "scans"
# The most triangles each may keep. Heaps hold dozens of the small ones; their relief is in the pictures.
KEEP = dict(food_lime_01=300, food_apple_01=340, food_avocado_01=260, food_ginger_01=520, food_pomegranate_01=380, yellow_onion=420, sweet_potato=260, croissant=620, hamburger_buns=2600,
            bananas=6000, carrot_cake=4200, strawberry_chocolate_cake=7000, cement_bag=844, cardboard_box_01=1800, old_tyre=1900, plastic_crate_02=3200, plastic_monobloc_chair_01=3356,
            wicker_basket_01=7000, cross_pein_hammer=900, handsaw_wood=900, combination_wrench=900, screwdriver=700, Drill_01=3600, metal_toolbox=3600, plastic_jerrycan=2200,
            pot_enamel_01=3000, metal_jug=2200, garden_hose_wall_mounted_01=6000, small_lpg_tank=2600, rusted_wheel_rim_01=3200, stationery_supplies=9000, tea_set_01=7000)


def light(name):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(HAVEN / name / f"{name}.gltf"))
    meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    count = sum(len(p.vertices) - 2 for o in meshes for p in o.data.polygons)
    v, n, uv, f = [], [], [], []
    for o in meshes:
        if count > KEEP[name]:
            o.modifiers.new("lighter", "DECIMATE").ratio = KEEP[name] / count
        bpy.context.view_layer.update()
        mesh = o.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
        mesh.calc_loop_triangles()
        turn = np.array(o.matrix_world)
        points = np.array([q.co for q in mesh.vertices]) @ turn[:3, :3].T + turn[:3, 3]
        loops = np.array([t.loops for t in mesh.loop_triangles]).ravel()
        corner = np.array([q.vertex_index for q in mesh.loops])
        normals = np.array([q.vector for q in mesh.corner_normals]) @ np.linalg.inv(turn[:3, :3])
        layer = mesh.uv_layers.active.data
        maps = np.array([q.uv for q in layer])
        every = np.hstack([points[corner[loops]], normals[loops], maps[loops]])
        rows, back = np.unique(every.round(6), axis=0, return_inverse=True)
        f.append(back.reshape(-1, 3) + sum(len(a) for a in v))
        v.append(rows[:, [0, 2, 1]] * (1, 1, -1))
        n.append(rows[:, [3, 5, 4]] * (1, 1, -1))
        uv.append(np.column_stack([rows[:, 6], 1 - rows[:, 7]]))
        o.to_mesh_clear()
    v, n, uv, f = (np.vstack(a) for a in (v, n, uv, f))
    lo, hi = v.min(0), v.max(0)
    v -= ((lo[0] + hi[0]) / 2, lo[1], (lo[2] + hi[2]) / 2)
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
    np.savez(OUT / f"{name}.npz", v=v.astype("f4"), n=n.astype("f4"), uv=uv.astype("f4"), f=f.astype("u4"))
    print(f"ZZ {name:28} {count:7} to {len(f):6} triangles, size {np.round(hi - lo, 3)}, uv {uv.min(0).round(2)} {uv.max(0).round(2)}", flush=True)


OUT.mkdir(parents=True, exist_ok=True)
asked = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else list(KEEP)
for one in asked:
    light(one)
