"""Puts the recorded movements onto the bones that the people have in Unreal, and makes the few poses that nobody recorded.

Usage, from pipeline/:  uv run python unreal/people_clips.py [--sheet <file.png>] [part of a clip name ...]
Before it: fetch_movements.py and movements.py (or the clips in game/assets/people/anim), and `unreal/Scripts/python.sh people.py meshes`, which writes the
bones as Unreal has them to data/work/unreal/people/bones.json. After it: `unreal/Scripts/python.sh people.py clips`.

Everything is worked out in the axes of movements.py: metres, y up, facing +z. Unreal's are (x, z, y) * 100, a mirror image; see player.py.
"""
import json
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from config import ROOT  # noqa: E402
from movements import FPS, OUT as SOURCE, Glb, Motion, axis, qinv, qmul, qrot, swing  # noqa: E402

WORK = ROOT / "data/work/unreal/people"
HIPS = 0.895                                                  # how high the hips of the man stand; every clip is brought to it
FIRST = "m_shirt_a"                                           # its bones are those of the Skeleton in Unreal

# Clip: (file, what happens to it). "gait": goes round with the left foot down at 0, without its way over the ground. "loop": goes round.
# "once": is played once, its way goes to people.json. "still": the first frame alone.
CLIPS = {
    **{n: (n, "gait") for n in ("m_walk_neutral_01", "m_walk_neutral_02", "m_walk_cool_01", "m_walk_stroll_01", "m_walk_fast_01", "m_walk_bruised", "m_run_slow_01", "m_run_neutral",
                                "m_run_fast_01", "f_walk_neutral_01", "f_walk_neutral_02", "f_walk_stroll_01", "f_walk_fast_01", "f_run_neutral", "f_run_fast_01")},
    **{n: (n, "loop") for n in ("m_idle_neutral_01", "m_idle_neutral_04", "m_idle_look_around_01", "m_idle_nervous_01", "m_idle_angry_01", "f_idle_neutral_01", "f_idle_nervous_01",
                                "f_idle_angry_01", "m_gestic_talk_neutral_01", "m_gestic_listen_neutral_01", "m_gestic_talk_angry_01", "m_gestic_talk_angry_02", "f_gestic_talk_neutral_01",
                                "f_gestic_talk_angry_01", "m_cell_phone_talk_01", "m_cell_phone_textmessage", "f_cell_phone_textmessage", "m_sit_chair_idle_neutral_01",
                                "f_sit_chair_idle_neutral_01", "m_crouch_idle", "f_crouch_idle", "guard")},
    **{n: (n, "once") for n in ("jab", "cross", "hook", "hit_chest", "hit_head", "get_up_back", "get_up_front")},
}


class Bones:
    """The bones as Unreal has them, in the axes of movements.py."""

    def __init__(self):
        facts = json.loads((WORK / "bones.json").read_text())
        self.names, self.parents = facts["bones"], facts["parents"]
        self.at = {n: i for i, n in enumerate(self.names)}
        seven = np.array(facts["local"], float)[None]
        self.rest_t = seven[..., [0, 2, 1]] / 100
        self.rest_r = np.stack([-seven[..., 3], -seven[..., 5], -seven[..., 4], seven[..., 6]], -1)
        self.rest = self.world(self.rest_t, self.rest_r)
        # A bone of the recordings and the same bone in Unreal are turned against each other by a fixed amount.
        d = np.load(WORK / "looks" / f"{FIRST}.npz")
        self.twist = {}
        for b, m in zip([str(x) for x in d["bones"]], d["rest"]):
            own = np.array([[1, 0, 0], [0, 0, 1], [0, -1, 0]]) @ m[:3, :3]
            self.twist[b] = qmul(qinv(quaternion(own)), self.rest.r(b)[0])

    def world(self, t, r):
        pos, rot = np.zeros_like(t), np.zeros_like(r)
        for i, up in enumerate(self.parents):
            pos[:, i] = t[:, i] if up < 0 else pos[:, up] + qrot(rot[:, up], t[:, i])
            rot[:, i] = r[:, i] if up < 0 else qmul(rot[:, up], r[:, i])
        return Motion(self.names, pos, rot)

    def local(self, goal, hips):
        """Local places and turns from the turns in the world. Bones without a goal keep their resting pose."""
        n = len(hips)
        t, r, turned = np.repeat(self.rest_t, n, 0), np.repeat(self.rest_r, n, 0), {}
        for i, b in enumerate(self.names):
            up = self.parents[i]
            above = turned[up] if up >= 0 else np.tile([0, 0, 0, 1.0], (n, 1))
            if b in goal:
                r[:, i] = qmul(qinv(above), goal[b])
            turned[i] = qmul(above, r[:, i])
        k = self.at["Pelvis"]
        root = self.parents[k]
        t[:, k] = qrot(qinv(self.rest.rot[:, root]), hips - self.rest.pos[:, root])
        return t, r


def quaternion(m):
    from scipy.spatial.transform import Rotation
    return Rotation.from_matrix(m).as_quat()


def slerp(a, b, u):
    b = np.where((a * b).sum(-1, keepdims=True) < 0, -b, b)
    q = a * (1 - u) + b * u
    return q / np.linalg.norm(q, axis=-1, keepdims=True)


def recorded(bones, file):
    g = Glb(SOURCE / f"{file}.glb")
    m = g.world(*g.sample(np.arange(0, g.length() + 1e-6, 1 / FPS)))
    ref = g.world(*g.sample())
    goal = {}
    for b in bones.twist:
        name = "Bip01 " + b.replace("_", " ")
        if name in m.at:
            goal[b] = qmul(m.r(name), bones.twist[b])
    hips = m.p("Bip01 Pelvis") * HIPS / ref.p("Bip01 Pelvis")[0, 1]
    spin = axis([0, 1, 0], -heading(m)[0])
    return {b: qmul(spin, q) for b, q in goal.items()}, qrot(spin, hips - hips[0] * [1, 0, 1])


def heading(m):
    side = m.p("Bip01 L Thigh") - m.p("Bip01 R Thigh")
    return np.arctan2(-side[:, 2], side[:, 0])


def close(t, r, frames=8):
    n = len(t)
    frames = min(frames, n // 3)
    u = np.zeros(n)
    u[n - frames:] = np.linspace(0, 1, frames + 1)[1:]
    u = (u * u * (3 - 2 * u))[:, None, None]
    return t + (t[:1] - t[-1:]) * u, slerp(r, qmul(qmul(r[:1], qinv(r[-1:])), r), u)


# The hips of these recordings stay at the height of somebody who stands: here the feet decide. And seconds cut off at both ends, where the hand
# is still on its way to the phone.
ON_FEET = ("sit_chair", "crouch")
CUT = {"m_cell_phone_talk_01": (5, 5), "m_cell_phone_textmessage": (4, 5), "f_cell_phone_textmessage": (3, 4)}


def on_feet(bones, t, r):
    """Brings the lower foot to the ground, by the average over the clip."""
    low = lambda m: np.minimum(m.p("L_Toe0")[:, 1], m.p("R_Toe0")[:, 1])
    k = bones.at["Pelvis"]
    down = np.median(low(bones.world(t, r))) - low(bones.rest)[0]
    t = t.copy()
    t[:, k] -= qrot(qinv(bones.rest.rot[:, bones.parents[k]]), np.array([[0, down, 0]]))
    return t, r


def convert(bones, name):
    file, way = CLIPS[name]
    goal, hips = recorded(bones, file)
    if name in CUT:
        a, b = (round(x * FPS) for x in CUT[name])
        goal, hips = {k: q[a:-b] for k, q in goal.items()}, hips[a:-b]
    n = len(hips)
    facts = {"loop": way in ("gait", "loop")}
    travel = np.zeros((n, 2))
    if way == "gait":
        # Turning a little on the way is taken out as well as the way itself.
        travel = (hips[-1] - hips[0])[[0, 2]] * np.linspace(0, 1, n)[:, None]
        far = np.linalg.norm(travel[-1])
        spin = axis([0, 1, 0], -np.arctan2(travel[-1][0], travel[-1][1]))
        hips[:, [0, 2]] -= travel
        hips = qrot(spin, hips - hips.mean(0) * [1, 0, 1])
        goal = {b: qmul(spin, q) for b, q in goal.items()}
    elif way == "loop":
        hips = hips - (hips.mean(0) * [1, 0, 1])
    else:
        travel = hips[:, [0, 2]].copy()
        hips = hips * [0, 1, 0]
        facts["travel"] = [[round(float(z) * 100, 1), round(float(-x) * 100, 1)] for x, z in travel]           # ahead, to the right, centimetres
    t, r = bones.local(goal, hips)
    if way in ("gait", "loop"):
        t, r = close(t, r, 5 if way == "gait" else 10)
    if any(w in name for w in ON_FEET):
        t, r = on_feet(bones, t, r)
    if way == "gait":
        m = bones.world(t, r)
        seconds = (n - 1) / FPS
        foot = m.p("L_Toe0")
        # The left foot is down first where it is low and as far ahead as it gets.
        low = foot[:-1, 1] - foot[:-1, 1].min()
        heel = m.p("L_Foot")[:-1]
        landed = int(np.argmax(heel[:, 2] - 4 * np.maximum(heel[:, 1] - heel[:, 1].min(), 0) - low))
        t = np.concatenate([np.roll(t[:-1], -landed, 0), np.roll(t[:-1], -landed, 0)[:1]])
        r = np.concatenate([np.roll(r[:-1], -landed, 0), np.roll(r[:-1], -landed, 0)[:1]])
        facts["speed"] = round(float(far / seconds) * 100, 1)
    if name.startswith("get_up"):
        m = bones.world(t, r)
        x, _, z = (m.p("Head") - m.p("Pelvis"))[0]
        facts["way"] = round(float(np.degrees(np.arctan2(-x, z))), 1)                                         # where the head lies from the hips: degrees, 90 is right
    return t, r, facts


# ---- Poses that nobody recorded ----------------------------------------------------------------------------------------------------------

def bend(bones, t, r, aims, fist=()):
    """Turns arms and legs so that they point along the given directions: bone: (the bone it points at, direction). x is to the left, y up, z ahead."""
    m = bones.world(t, r)
    goal = {b: m.r(b).copy() for b in bones.names}
    for b, (tip, to) in aims.items():
        now = bones.world(*bones.local(goal, m.p("Pelvis")))
        q = swing((now.p(tip) - now.p(b))[0], np.asarray(to, float))
        below = [b]
        for c in bones.names[bones.at[b] + 1:]:
            if bones.names[bones.parents[bones.at[c]]] in below:
                below.append(c)
        for c in below:
            goal[c] = qmul(q, goal[c])
    t, r = bones.local(goal, m.p("Pelvis"))
    for side, share in fist:
        for i, b in enumerate(bones.names):
            if b.startswith(f"{side}_Finger") and not b.startswith(f"{side}_Finger0"):
                r[:, i] = qmul(r[:, i], axis([0, 0, 1.0], FIST * share))
    return t, r


FIST = -1.1


def twisted(bones, t, r, bone, direction, angle):
    """Turns a bone and all below it round a line in the world."""
    m = bones.world(t, r)
    i = bones.at[bone]
    up = m.rot[:, bones.parents[i]]
    r = r.copy()
    r[:, i] = qmul(qinv(up), qmul(axis(np.asarray(direction, float), np.radians(angle)), m.rot[:, i]))
    return t, r


def poses(bones, clips):
    """One frame each. The arm_ ones are for one arm alone, on top of whatever the body does."""
    first = lambda n: (clips[n][0][:1].copy(), clips[n][1][:1].copy())
    stand, sit = first("m_idle_neutral_01"), first("m_sit_chair_idle_neutral_01")
    out = {}
    # The forearm goes up in front of the chest and holds the handle of an umbrella.
    out["arm_umbrella"] = bend(bones, *stand, {"R_UpperArm": ("R_Forearm", (-0.22, -0.93, 0.22)), "R_Forearm": ("R_Hand", (0.10, 0.62, 0.78)), "R_Hand": ("R_Finger2", (0.25, 0.75, 0.6))}, [("R", 1.0)])
    out["arm_bag"] = bend(bones, *stand, {"L_UpperArm": ("L_Forearm", (0.17, -0.98, 0.0)), "L_Forearm": ("L_Hand", (0.10, -0.97, 0.16)), "L_Hand": ("L_Finger2", (0.03, -0.99, 0.05))}, [("L", 1.0)])
    out["arm_basket"] = bend(bones, *stand, {"L_UpperArm": ("L_Forearm", (0.30, -0.93, 0.05)), "L_Forearm": ("L_Hand", (-0.25, 0.10, 0.96)), "L_Hand": ("L_Finger2", (-0.4, 0.0, 0.9))}, [("L", 0.7)])
    out["hands_up"] = bend(bones, *stand, {"L_UpperArm": ("L_Forearm", (0.86, 0.02, 0.28)), "L_Forearm": ("L_Hand", (0.12, 0.97, 0.12)), "L_Hand": ("L_Finger2", (0.05, 0.99, 0.0)),
                                           "R_UpperArm": ("R_Forearm", (-0.86, 0.02, 0.28)), "R_Forearm": ("R_Hand", (-0.12, 0.97, 0.12)), "R_Hand": ("R_Finger2", (-0.05, 0.99, 0.0))})
    out["cower"] = bend(bones, *first("m_crouch_idle"), {"L_UpperArm": ("L_Forearm", (0.35, 0.35, 0.86)), "L_Forearm": ("L_Hand", (-0.45, 0.80, -0.35)), "R_UpperArm": ("R_Forearm", (-0.35, 0.35, 0.86)),
                                                         "R_Forearm": ("R_Hand", (0.45, 0.80, -0.35))})
    legs = lambda out_, knee, shin: {"L_Thigh": ("L_Calf", (out_, knee, 1)), "L_Calf": ("L_Foot", (0, -1, shin)), "R_Thigh": ("R_Calf", (-out_, knee, 1)), "R_Calf": ("R_Foot", (0, -1, shin))}
    arms = lambda wide, a, b, c, d: {"L_UpperArm": ("L_Forearm", (wide, a, b)), "L_Forearm": ("L_Hand", (0.02, c, d)), "R_UpperArm": ("R_Forearm", (-wide, a, b)), "R_Forearm": ("R_Hand", (-0.02, c, d))}
    grip = [("L", 0.8), ("R", 0.8)]
    out["seat_car"] = bend(bones, *sit, {**legs(0.16, 0.10, 0.75), **arms(0.28, -0.86, 0.42, 0.42, 0.90)}, grip)
    out["seat_bus"] = bend(bones, *sit, {**legs(0.18, -0.10, 0.35), **arms(0.42, -0.72, 0.55, 0.10, 0.99)}, grip)
    out["seat_tuk"] = bend(bones, *sit, {**legs(0.26, -0.05, 0.10), **arms(0.36, -0.72, 0.58, 0.05, 1.0)}, grip)
    out["seat_bike"] = twisted(bones, *bend(bones, *sit, {**legs(0.30, -0.42, -0.55), **arms(0.30, -0.70, 0.65, -0.02, 1.0)}, grip), "Spine1", (1, 0, 0), 10)
    out["seat_scooter"] = bend(bones, *sit, {**legs(0.16, -0.22, 0.12), **arms(0.28, -0.80, 0.52, 0.12, 0.99)}, grip)
    out["seat_pillion"] = bend(bones, *sit, {**legs(0.34, -0.28, -0.30), "L_UpperArm": ("L_Forearm", (0.15, -0.95, 0.25)), "L_Forearm": ("L_Hand", (-0.30, -0.35, 0.88)),
                                             "R_UpperArm": ("R_Forearm", (-0.15, -0.95, 0.25)), "R_Forearm": ("R_Hand", (0.30, -0.35, 0.88))})
    return out


def moved(bones):
    """The bones of the body. Those of the face stay as each head has them."""
    return [i for i, b in enumerate(bones.names) if b in ("Pelvis", "Neck", "Head") or b.startswith(("Spine", "L_", "R_"))]


def write(bones, name, t, r):
    t, r = t[:, moved(bones)], r[:, moved(bones)]
    seven = np.concatenate([t[..., [0, 2, 1]] * 100, np.stack([-r[..., 0], -r[..., 2], -r[..., 1], r[..., 3]], -1)], -1)
    if len(seven) == 1:
        seven = np.repeat(seven, 2, 0)                        # Unreal wants two frames
    seven.astype("<f4").tofile(WORK / "clips" / f"{name}.f32")


def sheet(path, bones, clips, names, count=8):
    """From the side (it faces right) and from the front, as player.py draws them. Left limbs are red, right ones blue."""
    from PIL import Image, ImageDraw
    lines = [("Pelvis", "Spine1", 9, 0), ("Spine1", "Spine2", 10, 0), ("Spine2", "Neck", 7, 0), ("Neck", "Head", 5, 0)] + [
        (f"{s}_{a}", f"{s}_{b}", w, k) for k, s in ((1, "L"), (2, "R")) for a, b, w in (("UpperArm", "Forearm", 5), ("Forearm", "Hand", 4), ("Hand", "Finger2", 4), ("Finger2", "Finger22", 2),
                                                                                         ("Thigh", "Calf", 7), ("Calf", "Foot", 5), ("Foot", "Toe0", 4))]
    cell, high, zoom, columns = 120, 215, 95, 2
    picture = Image.new("RGB", (cell * count * columns, 2 * high * ((len(names) + 1) // columns)), "white")
    draw = ImageDraw.Draw(picture)
    for k, name in enumerate(names):
        t, r = clips[name][:2]
        m = bones.world(t, r)
        for c in range(count):
            f = round(c * (len(t) - 1) / (count - 1))
            for view in range(2):
                left, floor = (k % columns) * cell * count + c * cell + cell / 2, (2 * (k // columns) + view) * high + high - 20
                flat = (lambda p: (left + p[2] * zoom, floor - p[1] * zoom)) if view == 0 else (lambda p: (left + p[0] * zoom, floor - p[1] * zoom))
                draw.line([(left - cell / 2, floor), (left + cell / 2, floor)], fill="#bbbbbb")
                for a, b, w, col in lines:
                    draw.line([flat(m.p(a)[f]), flat(m.p(b)[f])], fill=("#555555", "#d03a2a", "#2a62d0")[col], width=w)
                hx, hy = flat(m.p("Head")[f] + [0, 0.08, 0])
                draw.ellipse([hx - 9, hy - 11, hx + 9, hy + 11], outline="#555555", width=3)
        draw.text(((k % columns) * cell * count + 4, 2 * (k // columns) * high + 4), name, fill="black")
    picture.save(path)


def main(args):
    drawing = args[1] if args[:1] == ["--sheet"] else None
    words = args[2:] if drawing else args
    bones = Bones()
    (WORK / "clips").mkdir(parents=True, exist_ok=True)
    clips = {name: convert(bones, name) for name in CLIPS}
    for name, (t, r) in poses(bones, clips).items():
        clips[name] = (t, r, {"loop": True})
    table = {}
    for name, (t, r, facts) in clips.items():
        write(bones, name, t, r)
        table[name] = {"seconds": round(max(len(t) - 1, 1) / FPS, 4), "hips": round(float(bones.world(t[:1], r[:1]).p("Pelvis")[0, 1]) * 100, 1), **facts}
        if not words or any(w in name for w in words):
            print(name, {k: v for k, v in table[name].items() if k != "travel"})
    (WORK / "clips.json").write_text(json.dumps({"bones": [bones.names[i] for i in moved(bones)], "fps": FPS, "clips": table}))
    if drawing:
        sheet(drawing, bones, clips, [n for n in clips if not words or any(w in n for w in words)])


if __name__ == "__main__":
    main(sys.argv[1:])
