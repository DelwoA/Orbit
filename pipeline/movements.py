"""Put motion capture from other libraries onto the Rocketbox skeleton and write every clip as a small GLB.

Usage: python movements.py [part of a clip name]

Every library has its own bones, so nothing is copied bone by bone. For each library there is one reference pose
that its skeleton and ours can both take. A bone of ours then turns by as much as its partner has turned away from that pose.
"""
import json
import struct
import sys
from pathlib import Path

import numpy as np

from config import GAME, RAW

OUT = GAME / "assets/people/anim"
SRC = RAW / "movements"
FPS = 30
LONGEST = 60.0                                            # seconds; a longer clip means the file was misread
BASE = OUT / "m_idle_neutral_01.glb"                      # gives the skeleton and the relaxed standing pose

# Our bone: its partner in (CMU BVH, ACCAD BVH, Mesh2Motion). The thighs hang on "Spine", so that one follows the hips.
PARTNERS = {
    "Bip01": ("Hips", "Hips", "pelvis"), "Bip01 Pelvis": ("Hips", "Hips", "pelvis"), "Bip01 Spine": ("Hips", "Hips", "pelvis"),
    "Bip01 Spine1": ("Spine", "Spine", "spine_02"), "Bip01 Spine2": ("Spine1", "Spine1", "spine_03"),
    "Bip01 Neck": ("Neck1", "Neck", "neck_01"), "Bip01 Head": ("Head", "Head", "Head"),
    "Bip01 L Clavicle": ("LeftShoulder", "LeftShoulder", "clavicle_l"), "Bip01 R Clavicle": ("RightShoulder", "RightShoulder", "clavicle_r"),
    "Bip01 L UpperArm": ("LeftArm", "LeftArm", "upperarm_l"), "Bip01 R UpperArm": ("RightArm", "RightArm", "upperarm_r"),
    "Bip01 L Forearm": ("LeftForeArm", "LeftForeArm", "lowerarm_l"), "Bip01 R Forearm": ("RightForeArm", "RightForeArm", "lowerarm_r"),
    "Bip01 L Hand": ("LeftHand", "LeftHand", "hand_l"), "Bip01 R Hand": ("RightHand", "RightHand", "hand_r"),
    "Bip01 L Thigh": ("LeftUpLeg", "LeftUpLeg", "thigh_l"), "Bip01 R Thigh": ("RightUpLeg", "RightUpLeg", "thigh_r"),
    "Bip01 L Calf": ("LeftLeg", "LeftLeg", "calf_l"), "Bip01 R Calf": ("RightLeg", "RightLeg", "calf_r"),
    "Bip01 L Foot": ("LeftFoot", "LeftFoot", "foot_l"), "Bip01 R Foot": ("RightFoot", "RightFoot", "foot_r"),
    "Bip01 L Toe0": ("LeftToeBase", "LeftToeBase", "ball_l"), "Bip01 R Toe0": ("RightToeBase", "RightToeBase", "ball_r"),
}
# Bones whose direction is lined up with their partner's in the reference pose: the bone, and the one it points at.
LIMBS = {"UpperArm": "Forearm", "Forearm": "Hand", "Thigh": "Calf", "Calf": "Foot"}
CMU, ACCAD, MESH = range(3)

# name: (library, file, first second, last second, {mirror, speed, floor})
CLIPS = json.loads((Path(__file__).parent / "movements.json").read_text())


def qmul(a, b):
    ax, ay, az, aw = np.moveaxis(a, -1, 0)
    bx, by, bz, bw = np.moveaxis(b, -1, 0)
    return np.stack([aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
                     aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz], -1)


def qinv(q):
    return q * np.array([-1, -1, -1, 1.0])


def qrot(q, v):
    t = 2 * np.cross(q[..., :3], v)
    return v + q[..., 3:] * t + np.cross(q[..., :3], t)


def axis(v, angle):
    angle = np.asarray(angle, float) / 2
    return np.concatenate([np.sin(angle)[..., None] * np.asarray(v, float), np.cos(angle)[..., None]], -1)


def swing(a, b):
    """The shortest turn from direction a to direction b."""
    a, b = a / np.linalg.norm(a), b / np.linalg.norm(b)
    q = np.r_[np.cross(a, b), 1 + a @ b]
    return q / np.linalg.norm(q)


class Motion:
    """World positions and rotations of named joints, one row per frame."""

    def __init__(self, names, pos, rot):
        self.names, self.pos, self.rot = names, pos, rot
        self.at = {n: i for i, n in enumerate(names)}

    def p(self, name):
        return self.pos[:, self.at[name]]

    def r(self, name):
        return self.rot[:, self.at[name]]


def read_bvh(path, seconds=None):
    """`seconds` = (first, last) keeps only that part; the first frame of the file is always kept in front."""
    head, body = path.read_text().split("MOTION", 1)
    names, parents, offsets, channels, stack, end = [], [], [], [], [], False
    for line in head.splitlines():
        w = line.split()
        if not w:
            continue
        if w[0] in ("ROOT", "JOINT"):
            names.append(w[1]); parents.append(stack[-1] if stack else -1); offsets.append([0, 0, 0]); channels.append([])
        elif w[0] == "End":
            end = True
        elif w[0] == "{":
            stack.append(-2 if end else len(names) - 1)
        elif w[0] == "}":
            end = False
            stack.pop()
        elif w[0] == "OFFSET" and not end:
            offsets[-1] = [float(x) for x in w[1:4]]
        elif w[0] == "CHANNELS":
            channels[-1] = w[2:]
    lines = body.strip().splitlines()
    step = float(lines[1].split(":")[1])
    rows = lines[2:]
    if seconds:
        t = np.arange(seconds[0], min(seconds[1], (len(rows) - 1) * step) + 1e-6, 1 / FPS)
        pick = [0] + [int(round(x / step)) for x in t]
    else:
        pick = range(0, len(rows), max(1, round(1 / FPS / step)))
    data = np.array([[float(x) for x in rows[i].split()] for i in pick])
    n = len(data)
    pos, rot, c = np.zeros((n, len(names), 3)), np.zeros((n, len(names), 4)), 0
    for j, (up, off, chan) in enumerate(zip(parents, offsets, channels)):
        p, q = np.tile(np.array(off, float), (n, 1)), np.tile([0, 0, 0, 1.0], (n, 1))
        for kind in chan:
            v = data[:, c]; c += 1
            k = "XYZ".index(kind[0])
            if kind.endswith("position"):
                p[:, k] = v
            else:
                q = qmul(q, axis(np.eye(3)[k], np.radians(v)))
        pos[:, j] = p if up < 0 else pos[:, up] + qrot(rot[:, up], p)
        rot[:, j] = q if up < 0 else qmul(rot[:, up], q)
    return Motion(names, pos, rot)


class Glb:
    KIND = {5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
    WIDE = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}

    def __init__(self, path):
        raw = path.read_bytes()
        n = struct.unpack("<I", raw[12:16])[0]
        self.doc, self.bin = json.loads(raw[20:20 + n]), raw[28 + n:]
        if "EXT_meshopt_compression" in self.doc.get("extensionsUsed", []):
            raise SystemExit(f"{path.name} is compressed; fetch_movements.py unpacks these files")
        self.nodes = self.doc["nodes"]
        self.parents = [-1] * len(self.nodes)
        for i, node in enumerate(self.nodes):
            for child in node.get("children", []):
                self.parents[child] = i
        self.order = []
        todo = [i for i, up in enumerate(self.parents) if up < 0]
        while todo:
            i = todo.pop()
            self.order.append(i)
            todo += self.nodes[i].get("children", [])

    def read(self, i):
        a = self.doc["accessors"][i]
        start = self.doc["bufferViews"][a["bufferView"]].get("byteOffset", 0) + a.get("byteOffset", 0)
        wide = self.WIDE[a["type"]]
        v = np.frombuffer(self.bin, self.KIND[a["componentType"]], a["count"] * wide, start).reshape(-1, wide).astype(float)
        return np.maximum(v / 32767, -1) if a.get("normalized") else v

    def sample(self, times=None):
        """Local translation and rotation of every node at these times; without times, the pose the file rests in."""
        n = 1 if times is None else len(times)
        t = np.stack([np.tile(np.array(x.get("translation", [0, 0, 0]), float), (n, 1)) for x in self.nodes], 1)
        r = np.stack([np.tile(np.array(x.get("rotation", [0, 0, 0, 1]), float), (n, 1)) for x in self.nodes], 1)
        if times is None:
            return t, r
        anim = self.doc["animations"][0]
        for c in anim["channels"]:
            what = c["target"]["path"]
            if what == "scale":
                continue
            s = anim["samplers"][c["sampler"]]
            at, v = self.read(s["input"])[:, 0], self.read(s["output"])
            if s.get("interpolation") == "CUBICSPLINE":
                v = v[1::3]
            k = np.clip(np.searchsorted(at, times, side="right") - 1, 0, len(at) - 1)
            m = np.minimum(k + 1, len(at) - 1)
            u = np.clip((times - at[k]) / np.maximum(at[m] - at[k], 1e-9), 0, 1)[:, None]
            a, b = v[k], v[m]
            if what == "rotation":
                b = np.where((a * b).sum(1, keepdims=True) < 0, -b, b)
            out = a * (1 - u) + b * u
            if what == "rotation":
                out /= np.linalg.norm(out, axis=1, keepdims=True)
            (r if what == "rotation" else t)[:, c["target"]["node"]] = out
        return t, r

    def length(self):
        seconds = max(self.read(s["input"])[-1, 0] for s in self.doc["animations"][0]["samplers"])
        if not 0 < seconds <= LONGEST:
            raise SystemExit(f"A movement of {seconds} seconds cannot be right")
        return seconds

    def world(self, t, r):
        pos, rot, size = np.zeros_like(t), np.zeros_like(r), np.ones(len(self.nodes))
        for i in self.order:
            up, own = self.parents[i], self.nodes[i].get("scale", [1])[0]
            if up < 0:
                pos[:, i], rot[:, i], size[i] = t[:, i], r[:, i], own
            else:
                pos[:, i] = pos[:, up] + qrot(rot[:, up], t[:, i] * size[up])
                rot[:, i], size[i] = qmul(rot[:, up], r[:, i]), size[up] * own
        return Motion([x.get("name", str(i)) for i, x in enumerate(self.nodes)], pos, rot)


def facing(m, left, right, frame=0):
    """The angle around the up axis that a figure faces; 0 is +z, as our people do."""
    side = m.p(left)[frame] - m.p(right)[frame]
    return np.arctan2(-side[2], side[0])


def load(library, name, first, last):
    """The clip, and the reference pose of its library as a Motion of one frame."""
    if library == CMU:                                    # the first frame of every file is a T pose
        m = read_bvh(SRC / "cmu" / f"{name}.bvh", (first, last))
        return Motion(m.names, m.pos[1:], m.rot[1:]), Motion(m.names, m.pos[:1], m.rot[:1])
    if library == ACCAD:
        m = read_bvh(SRC / "accad" / f"{name}.bvh", (first, last))
        ref = read_bvh(SRC / "accad" / f"{name.split('_')[0]}_A1_Stand.bvh", (0.5, 0.5))
        return Motion(m.names, m.pos[1:], m.rot[1:]), Motion(ref.names, ref.pos[1:2], ref.rot[1:2])
    g = Glb(SRC / "mesh2motion" / f"{name}.glb")
    for n in g.nodes:
        if n.get("name") == "head":
            n["name"] = "Head"
    times = np.arange(first, min(last, g.length()) + 1e-6, 1 / FPS)
    return g.world(*g.sample(times)), g.world(*g.sample())


def convert(name, spec):
    library, source, first, last, *more = spec
    more = more[0] if more else {}
    base = Glb(BASE)
    # Pose shared by both skeletons: arms out for the libraries that offer a T pose, standing relaxed for the other one.
    rest_t, rest_r = base.sample(np.array([0.0]))
    if library != ACCAD:
        rest_t, rest_r = base.sample()
    ours = base.world(rest_t, rest_r)
    m, ref = load(library, source, first, last)
    pair = {b: p[library] for b, p in PARTNERS.items()}
    L, R = pair["Bip01 L Thigh"], pair["Bip01 R Thigh"]
    turn_ref = axis([0, 1, 0], -facing(ref, L, R))
    turn_ours = axis([0, 1, 0], -facing(ours, "Bip01 L Thigh", "Bip01 R Thigh"))
    goal = {}
    for bone, partner in pair.items():
        delta = qmul(m.r(partner), qinv(ref.r(partner)))           # how far it turned away from the reference pose
        delta = qmul(qmul(turn_ref, delta), qinv(turn_ref))
        own = qmul(turn_ours, ours.r(bone)[0])
        for part, points_at in LIMBS.items():
            if bone.endswith(part):
                next_bone = bone.replace(part, points_at)
                a = qrot(turn_ours, ours.p(next_bone)[0] - ours.p(bone)[0])
                b = qrot(turn_ref, ref.p(pair[next_bone])[0] - ref.p(partner)[0])
                own = qmul(swing(a, b), own)
        goal[bone] = qmul(delta, own)
    n = len(m.pos)
    ids = {x.get("name"): i for i, x in enumerate(base.nodes)}
    # Hips: the same path, scaled by the length of the legs.
    leg = lambda x, a, b, c: np.linalg.norm(x.p(a)[0] - x.p(b)[0]) + np.linalg.norm(x.p(b)[0] - x.p(c)[0])
    scale = leg(ours, "Bip01 L Thigh", "Bip01 L Calf", "Bip01 L Foot") / leg(ref, L, pair["Bip01 L Calf"], pair["Bip01 L Foot"])
    hips = qrot(turn_ref, (m.p(L) + m.p(R)) / 2) * scale
    t, r = np.repeat(rest_t, n, 0), np.repeat(rest_r, n, 0)
    if library != ACCAD:                                  # fingers and face from the relaxed pose
        soft_t, soft_r = base.sample(np.array([0.0]))
        for i, x in enumerate(base.nodes):
            if x.get("name") not in PARTNERS:
                t[:, i], r[:, i] = soft_t[0, i], soft_r[0, i]
    root = ids["Bip01"]
    world_rot = {}
    for i in base.order:
        bone, up = base.nodes[i].get("name"), base.parents[i]
        above = world_rot[up] if up >= 0 else np.tile([0, 0, 0, 1.0], (n, 1))
        if bone in goal:
            r[:, i] = qmul(qinv(above), goal[bone])
        world_rot[i] = qmul(above, r[:, i])
    t[:, root] = 0
    now = base.world(t, r)
    t[:, root] = hips - (now.p("Bip01 L Thigh") + now.p("Bip01 R Thigh")) / 2
    # Turn the start towards +z and put it on the origin.
    now = base.world(t, r)
    spin = axis([0, 1, 0], -facing(now, "Bip01 L Thigh", "Bip01 R Thigh", more.get("face", 0)) + np.radians(more.get("turn", 0)))
    origin = now.p("Bip01")[more.get("face", 0)] * [1, 0, 1]
    t[:, root] = qrot(spin, t[:, root] - origin)
    r[:, root] = qmul(spin, r[:, root])
    # Stand on the ground: the soles of the reference pose are at zero, so nothing may sink below it.
    if more.get("floor", True):
        now = base.world(t, r)
        soles = np.minimum.reduce([now.p(b)[:, 1] - ours.p(b)[0, 1] for b in ("Bip01 L Foot", "Bip01 R Foot", "Bip01 L Toe0", "Bip01 R Toe0")])
        if more.get("floor") == "feet":                   # keeps one foot down at all times
            lift = -soles
        else:
            lift = -np.percentile(soles, 10) * np.ones(n)
        k = np.ones(7) / 7
        t[:, root, 1] += np.convolve(np.pad(lift, 3, mode="edge"), k, "valid")
    if more.get("mirror"):
        t, r = mirror(base, t, r)
    write(base, t, r, OUT / f"{name}.glb", FPS * more.get("speed", 1.0))
    return base.world(t, r)


def mirror(base, t, r):
    """Swap left and right by reflecting the world pose at x = 0."""
    now = base.world(t, r)
    names = [x.get("name", "") for x in base.nodes]
    other = [names.index(x.replace(" L ", " # ").replace(" R ", " L ").replace(" # ", " R ")) if (" L " in x or " R " in x) else i for i, x in enumerate(names)]
    still = base.world(*base.sample())
    flip = np.array([1, -1, -1, 1.0])
    out_t, out_r, world_rot = t.copy(), r.copy(), {}
    for i in base.order:
        up = base.parents[i]
        above = world_rot[up] if up >= 0 else np.tile([0, 0, 0, 1.0], (len(t), 1))
        # the turn away from the resting pose, reflected, applied to the partner's resting pose
        delta = qmul(now.rot[:, other[i]], qinv(still.rot[:, other[i]])) * flip
        world_rot[i] = qmul(delta, still.rot[0, i])
        out_r[:, i] = qmul(qinv(above), world_rot[i])
    root = names.index("Bip01")
    out_t[:, root] = t[:, root] * [-1, 1, 1]
    return out_t, out_r


def write(base, t, r, path, fps):
    """Keep only the tracks the game reads: every bone's rotation and where the hips are."""
    doc = {"asset": {"version": "2.0", "generator": "Orbit movements.py"}, "scene": 0, "scenes": [{"nodes": [i for i, up in enumerate(base.parents) if up < 0]}],
           "nodes": base.nodes, "accessors": [], "bufferViews": [], "animations": [{"name": path.stem, "channels": [], "samplers": []}]}
    data = b""

    def add(v, kind):
        nonlocal data
        raw = v.astype("<f4").tobytes()
        doc["bufferViews"].append({"buffer": 0, "byteOffset": len(data), "byteLength": len(raw)})
        a = {"bufferView": len(doc["bufferViews"]) - 1, "componentType": 5126, "count": len(v), "type": kind}
        if kind == "SCALAR":
            a |= {"min": [float(v.min())], "max": [float(v.max())]}
        doc["accessors"].append(a)
        data += raw
        return len(doc["accessors"]) - 1

    if "skins" in base.doc:
        doc["skins"] = [{k: v for k, v in s.items() if k != "inverseBindMatrices"} for s in base.doc["skins"]]
    clock = add(np.arange(len(t)) / fps, "SCALAR")
    anim = doc["animations"][0]
    for i, x in enumerate(base.nodes):
        name = x.get("name", "")
        if not name.startswith("Bip01") or name.endswith("Nub"):
            continue
        tracks = [("rotation", r[:, i], "VEC4")] + ([("translation", t[:, i], "VEC3")] if name == "Bip01" else [])
        for what, v, kind in tracks:
            if what == "rotation":                        # neighbouring keys on the same side, so nothing spins the long way round
                sign = np.where((v[1:] * v[:-1]).sum(1) < 0, -1, 1)
                v = v * np.r_[1, np.cumprod(sign)][:, None]
                if np.abs(v - v[0]).max() < 1e-4:
                    v = v[:1]
            keys = clock if len(v) == len(t) else add(np.zeros(1), "SCALAR")
            anim["samplers"].append({"input": keys, "output": add(v, kind), "interpolation": "LINEAR"})
            anim["channels"].append({"sampler": len(anim["samplers"]) - 1, "target": {"node": i, "path": what}})
    doc["buffers"] = [{"byteLength": len(data)}]
    text = json.dumps(doc, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    path.write_bytes(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(data)) + struct.pack("<I4s", len(text), b"JSON") + text
                     + struct.pack("<I4s", len(data), b"BIN\0") + data)


if __name__ == "__main__":
    for clip, spec in CLIPS.items():
        if len(sys.argv) < 2 or sys.argv[1] in clip:
            now = convert(clip, spec)
            print(f"{clip:24s} {len(now.pos) / FPS:5.2f} s")
