"""Writes the original Rocketbox models as plain tables, for people_dress.py and people_textures.py. Runs in Blender:

unreal/Scripts/gate.sh /opt/homebrew/bin/blender -b -P pipeline/unreal/people_read.py -- [part of a name ...]

One .npz for each model in data/work/unreal/people/read: metres, x to the left of the person, y backwards, z up, as Blender has them. The person
looks along -y. Bone names have "_" for each blank and no "Bip01" in front.
"""
import glob
import json
import sys
from pathlib import Path

import bpy
import numpy as np

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "data/work/rocketbox"
OUT = ROOT / "data/work/unreal/people/read"


def clean(name):
    for start in ("Bip01 ", "cow ", "beagle "):
        name = name.removeprefix(start)
    return name.replace(" ", "_")


def read(file):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=str(file))
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    obj = next(o for o in bpy.data.objects if o.type == "MESH")
    arm.data.pose_position = "REST"
    bpy.context.view_layer.update()
    mesh = obj.data
    mesh.calc_loop_triangles()
    m = np.array(obj.matrix_world)
    v = np.array([p.co for p in mesh.vertices]) @ m[:3, :3].T + m[:3, 3]
    turn = m[:3, :3] / np.linalg.norm(m[:3, :3], axis=0)
    loops = np.array([t.loops for t in mesh.loop_triangles])
    tri = np.array([t.vertices for t in mesh.loop_triangles])
    slot = np.array([t.material_index for t in mesh.loop_triangles])
    normals = np.array([n.vector for n in mesh.corner_normals])[loops] @ turn.T
    uv = np.array([d.uv for d in mesh.uv_layers[0].data])[loops]
    bones = [clean(b.name) for b in arm.data.bones]
    parents = [clean(b.parent.name) if b.parent else "" for b in arm.data.bones]
    rest = np.array([np.array(arm.matrix_world @ b.matrix_local) for b in arm.data.bones])
    rest[:, :3, :3] /= np.linalg.norm(rest[:, :3, :3], axis=1, keepdims=True)
    weights = np.zeros((len(v), len(bones)), np.float32)
    group = {g.index: clean(g.name) for g in obj.vertex_groups}
    for i, p in enumerate(mesh.vertices):
        for g in p.groups:
            if group[g.group] in bones:
                weights[i, bones.index(group[g.group])] += g.weight
    weights /= np.maximum(weights.sum(1, keepdims=True), 1e-6)
    np.savez_compressed(OUT / f"{file.stem}.npz", v=v, tri=tri, uv=uv, n=normals, slot=slot, w=weights, rest=rest)
    (OUT / f"{file.stem}.json").write_text(json.dumps({"bones": bones, "parents": parents, "slots": [s.split(".")[0] for s in mesh.materials.keys()]}))
    print("read", file.stem, len(v), len(tri))


words = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUT.mkdir(parents=True, exist_ok=True)
for f in sorted(glob.glob(str(SOURCE / "Avatars/*/*/Export/*.fbx")) + glob.glob(str(SOURCE / "Animals/*/Export/*.fbx"))):
    if not words or any(w.lower() in f.lower() for w in words):
        read(Path(f))
