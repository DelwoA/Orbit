"""The player's movements. Run it with Scripts/python.sh player.py [dump] [clips]; without a word it does "clips".

dump   writes the bones of Epic's mannequin and the movements that come with it to data/work/unreal/player/epic, for pipeline/unreal/player.py.
       Those files are Epic's content: they stay on this Mac and never go into the repository.
clips  makes an AnimSequence in /Game/Player from each file that pipeline/unreal/player.py wrote, and copies player.json next to the map.
"""
import array
import json
import shutil
import sys

import unreal

import orbit_content as oc
from orbit_content import REPO, WORK

SOURCE = WORK / "player"
SKELETON = "/Game/Characters/Mannequins/Meshes/SK_Mannequin"
ANIMS = "/Game/Characters/Mannequins/Anims"
FPS = 30
# Folders of the mannequin whose movements are looked at. The rifle and pistol ones are of no use to somebody with empty hands.
FOLDERS = ("Unarmed", "Death", "Rifle/HitReact")
pose_of = unreal.AnimPoseExtensions
WORLD, LOCAL = unreal.AnimPoseSpaces.WORLD, unreal.AnimPoseSpaces.LOCAL


def numbers(t):
    p, q, s = t.translation, t.rotation, t.scale3d
    return [p.x, p.y, p.z, q.x, q.y, q.z, q.w], [s.x, s.y, s.z]


def dump():
    out = SOURCE / "epic"
    out.mkdir(parents=True, exist_ok=True)
    skeleton = oc.assets.load_asset(SKELETON)
    rest = pose_of.get_reference_pose(skeleton)
    names = [str(n) for n in pose_of.get_bone_names(rest)]
    local = [numbers(pose_of.get_ref_bone_pose(rest, n, LOCAL)) for n in names]
    world = [numbers(pose_of.get_ref_bone_pose(rest, n, WORLD)) for n in names]
    facts = {"bones": names, "local": [a for a, _ in local], "scale": [s for _, s in local], "world": [a for a, _ in world], "clips": {}}
    how = unreal.AnimPoseEvaluationOptions()
    library = unreal.AnimationLibrary
    idle = oc.assets.load_asset(f"{ANIMS}/Unarmed/MM_Idle")
    paths = [[str(b) for b in library.find_bone_path_to_root(idle, n)] for n in names]
    facts["parents"] = [names.index(p[1]) if len(p) > 1 else -1 for p in paths]
    for folder in FOLDERS:
        for path in sorted(oc.assets.list_assets(f"{ANIMS}/{folder}", recursive=True)):
            clip = oc.assets.load_asset(path)
            if not isinstance(clip, unreal.AnimSequence):
                continue
            name = path.split(".")[-1]
            seconds = clip.get_play_length()
            frames = max(2, round(seconds * FPS) + 1)
            data = array.array("f")
            for k in range(frames):
                pose = pose_of.get_anim_pose_at_time(clip, min(k / FPS, seconds), how)
                for bone in names:
                    data.extend(numbers(pose_of.get_bone_pose(pose, bone, LOCAL))[0])
            (out / f"{name}.f32").write_bytes(data.tobytes())
            facts["clips"][name] = {"path": path, "seconds": seconds, "frames": frames, "additive": str(clip.get_editor_property("additive_anim_type"))}
            unreal.log(f"{name}: {seconds:.2f} s")
    (out / "epic.json").write_text(json.dumps(facts))


def clips():
    skeleton = oc.assets.load_asset(SKELETON)
    facts = json.loads((SOURCE / "player.json").read_text())
    made = 0
    for name, clip in facts["clips"].items():
        file = SOURCE / "clips" / f"{name}.f32"
        path = clip["asset"].split(".")[0]
        if not path.startswith("/Game/Player/") or oc.unchanged(path, file):
            continue
        asset = unreal.OrbitClip.make_clip(str(file), path, skeleton, facts["bones"], facts["fps"])
        if not asset:
            raise RuntimeError(f"{name} was not made")
        oc.made_from(asset, file)
        oc.assets.save_loaded_asset(asset)
        made += 1
    shutil.copy(SOURCE / "player.json", REPO / "unreal" / "Content" / "World" / "player.json")
    unreal.log(f"player: {made} of {len(facts['clips'])} movements made")


words = sys.argv[1:] or ["clips"]
if "dump" in words:
    dump()
if "clips" in words:
    clips()
