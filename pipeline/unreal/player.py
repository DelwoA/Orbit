"""Puts recorded movements onto the bones of Epic's mannequin, for the player of the Unreal game.

Usage, from pipeline/:
  uv run python unreal/player.py [part of a clip name ...]          writes the clips and player.json
  uv run python unreal/player.py --sheet <file.png> <clip> ...      draws clips as rows of stick figures, to look at them
Before it: fetch_movements.py, and `unreal/Scripts/python.sh player.py dump`, which writes the bones of the mannequin and Epic's own clips to
data/work/unreal/player/epic. After it: `unreal/Scripts/python.sh player.py clips` brings the result into Unreal.

The clips are worked out as in movements.py: metres, y up, facing +z. Unreal's axes are (x, z, y) * 100, which is a mirror image, so a turn
(x, y, z, w) becomes (-x, -z, -y, w).
"""
import json
import sys

import numpy as np
from player_clips import CLIPS, EPIC, MESH, ROCKET

import fetch_movements
from config import ROOT
from movements import ACCAD, BASE, CMU, FPS, OUT as ROCKET_CLIPS, PARTNERS, Glb, Motion, axis, facing, load, qinv, qmul, qrot, swing

WORK = ROOT / "data/work/unreal/player"
SIDES = {"l": "L", "r": "R"}
FINGERS = [f"{f}_0{n}" for f in ("thumb", "index", "middle", "ring", "pinky") for n in (1, 2, 3)]


def partners():
    """Bone of the mannequin: its partner in each library. The spine has five bones and is shared out in convert()."""
    rocket = {name: (*libraries, name) for name, libraries in PARTNERS.items()}
    out = {"pelvis": rocket["Bip01 Pelvis"], "spine_05": rocket["Bip01 Spine2"], "neck_01": rocket["Bip01 Neck"], "head": rocket["Bip01 Head"]}
    for s, S in SIDES.items():
        for own, bip in {"clavicle": "Clavicle", "upperarm": "UpperArm", "lowerarm": "Forearm", "hand": "Hand", "thigh": "Thigh", "calf": "Calf",
                         "foot": "Foot", "ball": "Toe0"}.items():
            out[f"{own}_{s}"] = rocket[f"Bip01 {S} {bip}"]
    return out


PAIRS = partners()
LIMBS = {"upperarm": "lowerarm", "lowerarm": "hand", "thigh": "calf", "calf": "foot"}
# The bones between the hips and the chest, and how far along each is.
SPINE = {"spine_01": 0.15, "spine_02": 0.35, "spine_03": 0.6, "spine_04": 0.85}

# How far these are from the ground when the body lies or kneels on them, metres.
THICK = {"calf_l": 0.06, "calf_r": 0.06, "hand_l": 0.03, "hand_r": 0.03, "lowerarm_l": 0.05, "lowerarm_r": 0.05, "spine_05": 0.12, "head": 0.09}

GOES_OUT = 0.55                                            # in this part of a blow the fist goes out; after it comes back to the guard


class Mannequin:
    """The bones, in the axes of movements.py."""

    def __init__(self):
        self.facts = json.loads((WORK / "epic/epic.json").read_text())
        self.names, self.parents = self.facts["bones"], self.facts["parents"]
        self.at = {n: i for i, n in enumerate(self.names)}
        self.rest_t, self.rest_r = self.ours(np.array(self.facts["local"])[None])
        self.rest = self.world(self.rest_t, self.rest_r)
        self.soft = self.epic("MM_Idle")[1][:1]               # relaxed fingers

    def ours(self, seven):
        p, q = seven[..., :3], seven[..., 3:]
        return p[..., [0, 2, 1]] / 100, np.stack([-q[..., 0], -q[..., 2], -q[..., 1], q[..., 3]], -1)

    def theirs(self, t, r):
        return np.concatenate([t[..., [0, 2, 1]] * 100, np.stack([-r[..., 0], -r[..., 2], -r[..., 1], r[..., 3]], -1)], -1)

    def epic(self, clip):
        raw = np.fromfile(WORK / "epic" / f"{clip}.f32", np.float32).reshape(self.facts["clips"][clip]["frames"], len(self.names), 7)
        return self.ours(raw.astype(float))

    def world(self, t, r):
        pos, rot = np.zeros_like(t), np.zeros_like(r)
        for i, up in enumerate(self.parents):
            pos[:, i] = t[:, i] if up < 0 else pos[:, up] + qrot(rot[:, up], t[:, i])
            rot[:, i] = r[:, i] if up < 0 else qmul(rot[:, up], r[:, i])
        return Motion(self.names, pos, rot)


def slerp(a, b, u):
    d = (a * b).sum(-1, keepdims=True)
    b, d = np.where(d < 0, -b, b), np.clip(np.abs(d), 0, 1)
    angle = np.arccos(d)
    s = np.sin(angle)
    near = s < 1e-5
    s = np.where(near, 1, s)
    out = np.where(near, a * (1 - u) + b * u, a * np.sin((1 - u) * angle) / s + b * np.sin(u * angle) / s)
    return out / np.linalg.norm(out, axis=-1, keepdims=True)


def smooth(first, last, v):
    t = np.clip((v - first) / (last - first), 0, 1)
    return t * t * (3 - 2 * t)


def source(library, file, first, last):
    """The clip and the pose that its skeleton and ours can both take."""
    if library != ROCKET:
        return load(library, file, first, last)
    g = Glb(ROCKET_CLIPS / f"{file}.glb")
    m = g.world(*g.sample(np.arange(first, min(last, g.length()) + 1e-6, 1 / FPS)))
    ref = Glb(BASE)
    return m, ref.world(*ref.sample())


def convert(body, spec):
    """Local places and turns of all bones, one row for each frame, and what was taken out of the path of the hips."""
    library, file, first, last, options = spec
    if library == CMU:
        fetch_movements.cmu(file)
    m, ref = source(library, file, first, last)
    pair = {bone: p[library] for bone, p in PAIRS.items()}
    if library == MESH:
        pair |= {f"{f}_{s}": f"{f}_{s}" for f in FINGERS for s in SIDES}
    L, R = pair["thigh_l"], pair["thigh_r"]
    turn_ref = axis([0, 1, 0], -facing(ref, L, R))
    limbs = {f"{a}_{s}": f"{b}_{s}" for a, b in LIMBS.items() for s in SIDES}
    if library == MESH:
        limbs |= {f"{f}_{s}": f"{f[:-1]}{int(f[-1]) + 1}_{s}" for f in FINGERS if f[-1] != "3" for s in SIDES}
    own = {bone: body.rest.r(bone)[0] for bone in pair}
    swung = {}
    for bone in body.names:                               # parents come first
        if bone not in pair:
            continue
        carried = next((swung[b] for b, child in limbs.items() if child == bone and b in swung), None)
        name, _, s = bone.rpartition("_")
        if name in FINGERS and name.endswith("1"):
            carried = swung.get(f"hand_{s}")
        if carried is not None and not bone.startswith("foot") and not bone.startswith("calf"):
            own[bone] = qmul(carried, own[bone])          # a hand goes along with its arm; feet stay flat
        if bone in limbs:
            child = limbs[bone]
            a = body.rest.p(child)[0] - body.rest.p(bone)[0]
            if carried is not None and not bone.startswith("calf"):
                a = qrot(carried, a)
            b = qrot(turn_ref, ref.p(pair[child])[0] - ref.p(pair[bone])[0])
            more = swing(a, b)
            own[bone] = qmul(more, own[bone])
            swung[bone] = more if carried is None or bone.startswith("calf") else qmul(more, carried)
        elif carried is not None:
            swung[bone] = carried
    delta = {}
    for bone, partner in pair.items():
        d = qmul(m.r(partner), qinv(ref.r(partner)))
        delta[bone] = qmul(qmul(turn_ref, d), qinv(turn_ref))
    goal = {bone: qmul(delta[bone], own[bone]) for bone in pair}
    for bone, u in SPINE.items():
        goal[bone] = qmul(slerp(delta["pelvis"], delta["spine_05"], u), body.rest.r(bone)[0])
    if "neck_02" in body.at:
        goal["neck_02"] = qmul(slerp(delta["neck_01"], delta["head"], 0.5), body.rest.r("neck_02")[0])

    n = len(m.pos)
    leg = lambda x, a, b, c: np.linalg.norm(x.p(a)[0] - x.p(b)[0]) + np.linalg.norm(x.p(b)[0] - x.p(c)[0])
    scale = leg(body.rest, "thigh_l", "calf_l", "foot_l") / leg(ref, L, pair["calf_l"], pair["foot_l"])
    middle = lambda x: (x.p("thigh_l") + x.p("thigh_r")) / 2
    hips = qrot(turn_ref, (m.p(L) + m.p(R)) / 2) * scale
    # Ankles are not equally high above the sole in all libraries: standing upright has to give the same height of the hips.
    hips[:, 1] += middle(body.rest)[0, 1] - ((ref.p(L) + ref.p(R)) / 2)[0, 1] * scale
    t, r = np.repeat(body.rest_t, n, 0), np.repeat(body.rest_r, n, 0)
    for i, name in enumerate(body.names):
        if name.rpartition("_")[0] in FINGERS or "metacarpal" in name:
            r[:, i] = body.soft[0, i]
    turned = {}
    for i, bone in enumerate(body.names):
        up = body.parents[i]
        above = turned[up] if up >= 0 else np.tile([0, 0, 0, 1.0], (n, 1))
        if bone in goal:
            r[:, i] = qmul(qinv(above), goal[bone])
        turned[i] = qmul(above, r[:, i])
    pelvis = body.at["pelvis"]
    now = body.world(t, r)
    place = now.p("pelvis") + hips - middle(now)
    # Face +z at the start, above the origin.
    if "strike" in options:                               # a fighter stands sideways: ahead is where the blow goes
        reach = (now.p(options["strike"]) - now.p("pelvis"))[:int(n * GOES_OUT), [0, 2]]
        x, z = reach[int(np.argmax(np.linalg.norm(reach, axis=1)))]
        ahead = np.arctan2(x, z)
    else:
        ahead = facing(now, "thigh_l", "thigh_r", options.get("face", 0))
    spin = axis([0, 1, 0], -ahead + np.radians(options.get("turn", 0)))
    place = qrot(spin, place - place[0] * [1, 0, 1])
    now.rot[:, pelvis] = qmul(spin, now.rot[:, pelvis])

    way = options.get("way", "net")
    clock = np.linspace(0, 1, n)
    travel = np.zeros((n, 2))
    if way in ("net", "loop"):
        travel = (place[-1] - place[0])[[0, 2]] * (clock if way == "loop" else smooth(0, 1, clock))[:, None]
    elif way == "path":
        k = np.hanning(9) / np.hanning(9).sum()
        travel = np.stack([np.convolve(np.pad(place[:, c], 4, mode="edge"), k, "valid") for c in (0, 2)], 1)
        travel -= travel[0]
    place[:, [0, 2]] -= travel
    total = place[-1] - place[0]
    if "rise" in options:
        place[:, 1] -= total[1] * smooth(*options["rise"], clock)
    if "ahead" in options:
        place[:, 2] -= total[2] * smooth(*options["ahead"], clock)

    up = body.parents[pelvis]
    t[:, pelvis] = qrot(qinv(body.rest.rot[:1, up]), place - body.rest.pos[:1, up])
    r[:, pelvis] = qmul(qinv(body.rest.rot[:1, up]), now.rot[:, pelvis])
    floor = options.get("floor", "low")
    if floor:
        w = body.world(t, r)
        soles = np.minimum.reduce([w.p(b)[:, 1] - body.rest.p(b)[0, 1] for b in ("foot_l", "foot_r", "ball_l", "ball_r")])
        lift = -soles if floor == "each" else -np.percentile(soles, 10) * np.ones(n)
        deep = np.minimum.reduce([w.p(b)[:, 1] - r for b, r in THICK.items()]) + lift
        lift += np.maximum.reduce([np.roll(np.pad(np.maximum(-deep, 0), 3), k)[3:-3] for k in range(-3, 4)])
        t[:, pelvis] += qrot(qinv(body.rest.rot[:1, up]), np.convolve(np.pad(lift, 3, mode="edge"), np.ones(7) / 7, "valid")[:, None] * [0, 1, 0])
    if way == "loop" or options.get("loop"):
        t, r = close(t, r)
    if options.get("mirror"):
        t, r = mirror(body, t, r)
        travel = travel * [-1, 1]
    return t, r, travel


def close(t, r, frames=8):
    """Makes the last frames run into the first one, so that the clip can go round."""
    n = len(t)
    frames = min(frames, n // 3)
    u = np.zeros(n)
    u[n - frames:] = smooth(0, 1, np.arange(1, frames + 1) / frames)
    gap = qmul(r[:1], qinv(r[-1:]))
    still = np.zeros_like(gap)
    still[..., 3] = 1
    return t + (t[:1] - t[-1:]) * u[:, None, None], qmul(slerp(np.broadcast_to(still, r.shape), np.broadcast_to(gap, r.shape), u[:, None, None]), r)


def mirror(body, t, r):
    now, flip = body.world(t, r), np.array([1, -1, -1, 1.0])
    swap = [body.at[n[:-1] + ("r" if n.endswith("_l") else "l")] if n.endswith(("_l", "_r")) else i for i, n in enumerate(body.names)]
    out_t, out_r, turned = t.copy(), r.copy(), {}
    for i, up in enumerate(body.parents):
        delta = qmul(now.rot[:, swap[i]], qinv(body.rest.rot[:, swap[i]])) * flip
        turned[i] = qmul(delta, body.rest.rot[:1, i])
        out_r[:, i] = qmul(qinv(turned[up]), turned[i]) if up >= 0 else turned[i]
    pelvis = body.at["pelvis"]
    up = body.parents[pelvis]
    place = (now.pos[:, pelvis] * [-1, 1, 1]) - body.rest.pos[:1, up]
    out_t[:, pelvis] = qrot(qinv(body.rest.rot[:1, up]), place)
    return out_t, out_r


# ---- What the game has to know about a clip --------------------------------------------------------------------------------------------

def gait(body, m, travel):
    """How fast a step cycle goes over the ground, and when each foot stands: (start, how long) as parts of the clip. `travel` is the path that was
    taken out, or the way the root bone goes in Epic's clips."""
    n = len(m.pos)
    seconds = (n - 1) / FPS
    ball = {s: m.p(f"ball_{s}") for s in SIDES}
    low = {s: b[:, 1] - np.percentile(b[:, 1], 5) for s, b in ball.items()}
    if np.linalg.norm(travel[-1] - travel[0]) < 0.05:     # recorded on the spot: the foot on the ground says how fast
        speeds = []
        for s in SIDES:
            v = np.gradient(ball[s][:, [0, 2]], 1 / FPS, axis=0)
            speeds.append(np.median(v[low[s] < 0.025], axis=0))
        speed = -np.mean(speeds, axis=0)
        path = np.arange(n)[:, None] / FPS * speed
    else:
        path = travel
        speed = (travel[-1] - travel[0]) / seconds
    fast = np.linalg.norm(speed)
    out = {"speed": round(float(fast) * 100, 1), "way": round(float(np.degrees(np.arctan2(-speed[0], speed[1]))), 1)}
    for s, key in (("l", "left"), ("r", "right")):
        foot = ball[s][:, [0, 2]] + path
        v = np.linalg.norm(np.gradient(foot, 1 / FPS, axis=0), axis=1)
        down = ((low[s] < 0.03) & (v < max(0.35 * fast, 0.3)))[:-1]
        if not down.any() or down.all():
            out[key] = [0, 0]
            continue
        starts = [i for i in range(len(down)) if down[i] and not down[i - 1]]
        lengths = []
        for i in starts:
            k = 0
            while down[(i + k) % len(down)] and k < len(down):
                k += 1
            lengths.append(k)
        best = int(np.argmax(lengths))
        out[key] = [round(starts[best] / len(down), 3), round(lengths[best] / len(down), 3)]
        out.setdefault("cycles", sum(q >= 0.5 * max(lengths) for q in lengths))
    return out


def blow(body, m, travel, bone):
    """When a blow is furthest ahead, how far that is, and how high."""
    at = m.p(bone) + np.stack([travel[:, 0], np.zeros(len(travel)), travel[:, 1]], 1)
    k = int(np.argmax(at[:int(len(at) * GOES_OUT), 2]))
    return {"lands": round(k / FPS, 3), "reach": round(float(at[k, 2]) * 100, 1), "high": round(float(at[k, 1]) * 100, 1), "bone": bone}


LOOPS = ("stroll", "walk", "limp", "sprint", "guard", "hang", "climb_wall", "swim", "tread_water", "drive", "idle", "stand", "fall")

EIGHT = [name for name in EPIC if name.startswith(("jog_", "run_"))]


def facts(body, name, t, r, travel, options):
    m = body.world(t, r)
    out = {"seconds": round((len(t) - 1) / FPS, 4), "loop": name in LOOPS or name in EIGHT}
    if name in ("stroll", "walk", "limp", "sprint") or name in EIGHT:
        out |= gait(body, m, travel)
    if options.get("way") == "path":
        out["travel"] = [[round(float(z) * 100, 1), round(float(-x) * 100, 1)] for x, z in travel]           # ahead, to the right, centimetres
    if name.startswith("get_up"):                        # which way the head lies from the hips at the start: degrees, 90 is right
        x, _, z = (m.p("head") - m.p("pelvis"))[0]
        out["way"] = round(float(np.degrees(np.arctan2(-x, z))), 1)
    if options.get("seat"):                               # where the hips are in each frame: the game puts them on a seat
        h = m.p("pelvis") * 100
        out["hips"] = [[round(float(z), 1), round(float(-x), 1), round(float(y), 1)] for x, y, z in h]
    if "strike" in options:
        out |= blow(body, m, travel, options["strike"])
    return out


# The middle of each grip of a handlebar and a point nearer the middle of the vehicle, measured on the models: `bars` in vehicles.json is up to 5 cm away.
GRIPS = {
    "tuktuk": {"right": [[0.313, 1.008, -0.857], [0.258, 1.008, -0.865]], "left": [[-0.313, 1.008, -0.857], [-0.258, 1.008, -0.865]]},
    "pulsar": {"right": [[0.333, 1.020, -0.332], [0.288, 1.020, -0.353]], "left": [[-0.333, 1.020, -0.332], [-0.288, 1.020, -0.353]]},
    "scooter": {"right": [[0.290, 1.031, -0.322], [0.250, 1.034, -0.341]], "left": [[-0.300, 1.003, -0.282], [-0.258, 1.013, -0.305]]},
}


def seats():
    """Of each vehicle what a hand or a foot looks for, from vehicles.json: metres, x right, y up, the nose at -z."""
    listed = json.loads((WORK.parent / "vehicles/vehicles.json").read_text())["vehicles"]
    out = {}
    for name, v in listed.items():
        door = v["parts"].get("door_fr", {})
        out[name] = {k: q for k, q in {"handle": door.get("handle"), "hinge": door.get("pivot"), "pegs": v.get("pegs")}.items() if q}
        for side, (middle, inner) in GRIPS.get(name, {}).items():
            out[name] |= {f"bars_{side}": middle, f"bars_{side}_in": inner}
    return out


def main(words):
    body = Mannequin()
    target = WORK / "clips"
    target.mkdir(parents=True, exist_ok=True)
    table = WORK / "player.json"
    all_facts = json.loads(table.read_text()) if table.exists() else {"bones": body.names, "fps": FPS, "clips": {}}
    for name, spec in CLIPS.items():
        if words and not any(w in name for w in words):
            continue
        t, r, travel = convert(body, spec)
        body.theirs(t, r).astype("<f4").tofile(target / f"{name}.f32")
        all_facts["clips"][name] = {"asset": f"/Game/Player/{name}.{name}"} | facts(body, name, t, r, travel, spec[4])
        print(name, {k: v for k, v in all_facts["clips"][name].items() if k not in ("asset", "travel", "hips")})
    for name, epic in EPIC.items():
        if words and not any(w in name for w in words):
            continue
        t, r = body.epic(epic)
        root = t[:, body.at["root"]]
        travel = root[:, [0, 2]] - root[0, [0, 2]]
        still = t.copy()
        still[:, body.at["root"]] = [0, 0, 0]
        all_facts["clips"][name] = {"asset": body.facts["clips"][epic]["path"]} | facts(body, name, still, r, travel, {})
        print(name, {k: v for k, v in all_facts["clips"][name].items() if k != "asset"})
    all_facts["clips"] = {k: v for k, v in all_facts["clips"].items() if k in CLIPS or k in EPIC}
    all_facts["vehicles"] = seats()
    table.write_text(json.dumps(all_facts))


# ---- Pictures --------------------------------------------------------------------------------------------------------------------------

BONES = [("pelvis", "spine_03", 9, 0), ("spine_03", "spine_05", 11, 0), ("spine_05", "neck_01", 6, 0), ("neck_01", "head", 5, 0)] + [
    (f"{a}_{s}", f"{b}_{s}", w, k) for k, s in ((1, "l"), (2, "r"))
    for a, b, w in (("clavicle", "upperarm", 4), ("upperarm", "lowerarm", 5), ("lowerarm", "hand", 4), ("hand", "middle_02", 4), ("thigh", "calf", 7), ("calf", "foot", 5), ("foot", "ball", 4))]


def sheet(path, names, count=12):
    """Two rows for each clip: from the side (it faces right) and from the front. Left limbs are red, right ones blue."""
    from PIL import Image, ImageDraw
    body = Mannequin()
    cell, high, zoom = 150, 230, 95
    picture = Image.new("RGB", (cell * count, 2 * high * len(names)), "white")
    draw = ImageDraw.Draw(picture)
    colours = ("#555555", "#d03a2a", "#2a62d0")
    for row, name in enumerate(names):
        if name in EPIC:
            t, r = body.epic(EPIC[name])
        elif name in CLIPS:
            t, r, _ = convert(body, CLIPS[name])
        else:                                             # any recording: library:file:first:last
            library, file, first, last = name.split(":")
            t, r, _ = convert(body, ({"cmu": CMU, "accad": ACCAD, "mesh": MESH, "rocket": ROCKET}[library], file, float(first), float(last), {"floor": None}))
        m = body.world(t, r)
        for c in range(count):
            f = round(c * (len(t) - 1) / (count - 1))
            for view in range(2):
                left, floor = c * cell + cell / 2, (2 * row + view) * high + high - 25
                flat = (lambda p: (left + p[2] * zoom, floor - p[1] * zoom)) if view == 0 else (lambda p: (left + p[0] * zoom, floor - p[1] * zoom))
                draw.line([(c * cell, floor), ((c + 1) * cell, floor)], fill="#bbbbbb")
                for a, b, w, k in sorted(BONES, key=lambda q: m.p(q[0])[f][0 if view == 0 else 2]):
                    pa, pb = flat(m.p(a)[f]), flat(m.p(b)[f])
                    draw.line([pa, pb], fill=colours[k], width=w)
                    draw.ellipse([pb[0] - w / 2, pb[1] - w / 2, pb[0] + w / 2, pb[1] + w / 2], fill=colours[k])
                hx, hy = flat(m.p("head")[f] + [0, 0.08, 0])
                draw.ellipse([hx - 9, hy - 11, hx + 9, hy + 11], outline="#555555", width=3)
            draw.text((c * cell + 4, 2 * row * high + 4), f"{name if c == 0 else ''} {f / FPS:.2f}", fill="black")
    picture.save(path)


if __name__ == "__main__":
    if sys.argv[1:2] == ["--sheet"]:
        sheet(sys.argv[2], sys.argv[3:])
    else:
        main(sys.argv[1:])
