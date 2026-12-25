"""Gives the player, and those who fight, bodies of people on the street, on the bones of Epic's mannequin, so that all of the player's movements fit them.

uv run python unreal/player_look.py                         from pipeline/, after people_dress.py and `unreal/Scripts/python.sh player.py dump`
ORBIT_PEOPLE=data/work/unreal/player unreal/Scripts/gate.sh blender -b -P pipeline/unreal/people_build.py -- fbx
unreal/Scripts/python.sh player.py look                     brings them into Unreal

Out: data/work/unreal/player/looks/<name>.npz, in the form of people_dress.py. Both figures stand with their arms down and are nearly of one size.
Each limb is turned and stretched until its joints lie on those of the mannequin. Metres, z up, the face towards -y; Unreal's y is the other way.
"""
import json

import numpy as np

from config import ROOT

PEOPLE, PLAYER = ROOT / "data/work/unreal/people", ROOT / "data/work/unreal/player"
DRIVERS = ["m_shirt_c", "m_shirt_a", "m_polo", "m_tee_a", "f_tee", "f_salwar"]           # as in OrbitPersonLook::Rider: they can be pulled out of a vehicle
BODIES = {"player_body": "m_tee_b", **{f"fighter_{look}": look for look in DRIVERS}}
FLIP = np.diag([1.0, -1.0, 1.0])
FINGERS = {0: "thumb", 1: "index", 2: "middle", 3: "ring", 4: "pinky"}


def turned(q):
    """The matrix of a turn (x, y, z, w)."""
    x, y, z, w = q / np.linalg.norm(q)
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def swing(a, b):
    """The shortest turn from direction a to direction b."""
    a, b = a / np.linalg.norm(a), b / np.linalg.norm(b)
    axis, c = np.cross(a, b), float(a @ b)
    k = np.array([[0, -axis[2], axis[1]], [axis[2], 0, -axis[0]], [-axis[1], axis[0], 0]])
    return np.eye(3) + k + k @ k / (1 + c)


def frame(along, side):
    """Three axes: along, the part of side that is square to it, and the third."""
    x = along / np.linalg.norm(along)
    y = side - x * (side @ x)
    y /= np.linalg.norm(y)
    return np.stack([x, y, np.cross(x, y)], 1)


def limb(a, a_end, b, b_end):
    """Takes the joint a to b and a_end to b_end: a turn and a stretch along the limb."""
    d = (a_end - a) / np.linalg.norm(a_end - a)
    long = np.linalg.norm(b_end - b) / np.linalg.norm(a_end - a)
    m = swing(a_end - a, b_end - b) @ (np.eye(3) + (long - 1) * np.outer(d, d))
    return m, b - m @ a


def moved(a, b):
    return np.eye(3), b - a


def moves(P, E):
    """What happens to the points of each bone of the look. P and E give the joints of the look and of the mannequin."""
    out = {"Pelvis": moved((P("L_Thigh") + P("R_Thigh")) / 2, (E("thigh_l") + E("thigh_r")) / 2), "Neck": moved(P("Neck"), E("neck_01")), "Head": moved(P("Neck"), E("neck_01"))}
    # The spine between hips and shoulders: by how much each is moved goes over from one to the other.
    chest = moved((P("L_UpperArm") + P("R_UpperArm")) / 2, (E("upperarm_l") + E("upperarm_r")) / 2)[1]
    for bone, share in (("Spine", 0.25), ("Spine1", 0.6), ("Spine2", 0.95)):
        out[bone] = np.eye(3), out["Pelvis"][1] * (1 - share) + chest * share
    for S, s in (("L", "l"), ("R", "r")):
        out[f"{S}_Clavicle"] = moved(P(f"{S}_UpperArm"), E(f"upperarm_{s}"))
        for a, a_end, b, b_end in (("UpperArm", "Forearm", "upperarm", "lowerarm"), ("Forearm", "Hand", "lowerarm", "hand"), ("Thigh", "Calf", "thigh", "calf"), ("Calf", "Foot", "calf", "foot")):
            out[f"{S}_{a}"] = limb(P(f"{S}_{a}"), P(f"{S}_{a_end}"), E(f"{b}_{s}"), E(f"{b_end}_{s}"))
        hand = frame(E(f"middle_01_{s}") - E(f"hand_{s}"), E(f"index_01_{s}") - E(f"pinky_01_{s}")) @ frame(P(f"{S}_Finger2") - P(f"{S}_Hand"), P(f"{S}_Finger1") - P(f"{S}_Finger4")).T
        size = np.linalg.norm(E(f"middle_01_{s}") - E(f"hand_{s}")) / np.linalg.norm(P(f"{S}_Finger2") - P(f"{S}_Hand"))
        out[f"{S}_Hand"] = hand * size, E(f"hand_{s}") - hand * size @ P(f"{S}_Hand")
        for n, name in FINGERS.items():
            own, epic = [f"{S}_Finger{n}", f"{S}_Finger{n}1", f"{S}_Finger{n}2"], [f"{name}_0{k}_{s}" for k in (1, 2, 3)]
            for k in (0, 1):
                # First like the hand, so that the nail stays on top, and then the rest of the way.
                a, a_end, b, b_end = P(own[k]), P(own[k + 1]), E(epic[k]), E(epic[k + 1])
                m = swing(hand @ (a_end - a), b_end - b) @ hand * (np.linalg.norm(b_end - b) / np.linalg.norm(a_end - a))
                out[own[k]] = m, b - m @ a
            m = out[own[1]][0]
            out[own[2]] = m, E(epic[2]) - m @ P(own[2])
        foot = swing((P(f"{S}_Toe0") - P(f"{S}_Foot")) * [1, 1, 0], (E(f"ball_{s}") - E(f"foot_{s}")) * [1, 1, 0])     # only round: the sole stays flat
        down = E(f"foot_{s}") - foot @ P(f"{S}_Foot")
        down[2] = 0
        out[f"{S}_Foot"] = out[f"{S}_Toe0"] = foot, down
    return out


def partner(bone):
    """The bones of the mannequin that carry what this one of the look carried, and how much each."""
    torso = {"Pelvis": {"pelvis": 1}, "Spine": {"spine_01": 0.4, "spine_02": 0.6}, "Spine1": {"spine_03": 0.6, "spine_04": 0.4}, "Spine2": {"spine_05": 1}, "Neck": {"neck_01": 0.6, "neck_02": 0.4}}
    if bone in torso:
        return torso[bone]
    side, _, part = bone.partition("_")
    if side not in ("L", "R") or not part:
        return {"head": 1}                                  # the face: the mannequin's head has one bone
    s = side.lower()
    if part.startswith("Finger"):
        n = part[6:]
        return {f"{FINGERS[int(n[0])]}_0{int(n[1:] or 0) + 1}_{s}": 1}
    return {f"{dict(Clavicle='clavicle', UpperArm='upperarm', Forearm='lowerarm', Hand='hand', Thigh='thigh', Calf='calf', Foot='foot', Toe0='ball')[part]}_{s}": 1}


def make(name, look):
    d = np.load(PEOPLE / "looks" / f"{look}.npz", allow_pickle=False)
    bones, rest = [str(b) for b in d["bones"]], d["rest"].astype(float)
    epic = json.loads((PLAYER / "epic/epic.json").read_text())
    names, world = epic["bones"], np.array(epic["world"])
    P = lambda n: rest[bones.index(n)][:3, 3]
    E = lambda n: FLIP @ world[names.index(n)][:3] * 0.01
    how = moves(P, E)
    w = d["w"].astype(float)
    v, n = np.zeros_like(d["v"]), np.zeros_like(d["n"])
    out = np.zeros((len(v), len(names)))
    corner = w[d["tri"]]                                    # (triangle, corner, bone)
    for k, b in enumerate(bones):
        m, t = how[b if b in how else "Head"]
        v += w[:, k, None] * (d["v"] @ m.T + t)
        n += corner[..., k, None] * (d["n"] @ np.linalg.inv(m))
        for to, share in partner(b).items():
            out[:, names.index(to)] += w[:, k] * share
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    assert np.allclose(out.sum(1), 1, atol=1e-4)
    at = np.tile(np.eye(4), (len(names), 1, 1))
    for k, row in enumerate(world):
        at[k, :3, :3] = FLIP @ turned(row[3:]) @ FLIP
        at[k, :3, 3] = FLIP @ row[:3] * 0.01
    (PLAYER / "looks").mkdir(exist_ok=True)
    np.savez(PLAYER / f"looks/{name}.npz", v=v, tri=d["tri"], uv=d["uv"], n=n, slot=d["slot"], mats=d["mats"], w=out.astype(np.float32), rest=at.astype(np.float32),
             bones=np.array(names), parents=np.array([names[p] if p >= 0 else "" for p in epic["parents"]]))
    print(f"{name}: {look} on {len(names)} bones: {len(v)} points, {v[:, 2].max():.2f} m tall, feet at {v[:, 2].min() * 100:.1f} cm")


if __name__ == "__main__":
    for name, look in BODIES.items():
        make(name, look)
