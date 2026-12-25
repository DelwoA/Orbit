"""Takes the Rocketbox models apart and puts them together again as people of Piliyandala, with the clothes that they lack: sarong, long skirt, saree,
robe, school dress, vest. people_list.py says who gets what.

Usage, from pipeline/:  uv run python unreal/people_dress.py [part of a name ...]
Before it: people_read.py. It writes data/work/unreal/people/looks/<name>.npz, which people_build.py turns into files for Unreal.

Axes as in people_read.py: metres, x to the left of the person, y backwards, z up; the person looks along -y.
"""
import json
import sys
from functools import lru_cache
from pathlib import Path

import numpy as np
from scipy import ndimage
from scipy.spatial import cKDTree

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from config import ROOT  # noqa: E402

WORK = ROOT / "data/work/unreal/people"
FULL = {"M": "Male_Adult_", "F": "Female_Adult_", "B": "Business_Male_", "N": "Medical_Female_", "P": "Police_Male_"}


def unit(a):
    return a / np.maximum(np.linalg.norm(a, axis=-1, keepdims=True), 1e-12)


def ramp(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


class Piece:
    """Triangles with their own corners' uv and normals, a material for each triangle, and weights of the bones for each point."""

    def __init__(self, v, tri, uv, n, mat, w):
        self.v, self.tri, self.uv, self.n, self.mat, self.w = v, tri, uv, n, np.asarray(mat, dtype=object), w

    def keep(self, mask):
        used, tri = np.unique(self.tri[mask], return_inverse=True)
        return Piece(self.v[used], tri.reshape(-1, 3), self.uv[mask], self.n[mask], self.mat[mask], self.w[used])

    def middle(self):
        return self.v[self.tri].mean(1)

    def moved(self, scale=1.0, shift=(0, 0, 0)):
        return Piece(self.v * scale + shift, self.tri, self.uv, self.n, self.mat, self.w)


def join(pieces):
    start = np.cumsum([0] + [len(p.v) for p in pieces])
    return Piece(np.concatenate([p.v for p in pieces]), np.concatenate([p.tri + s for p, s in zip(pieces, start)]), np.concatenate([p.uv for p in pieces]),
                 np.concatenate([p.n for p in pieces]), np.concatenate([p.mat for p in pieces]), np.concatenate([p.w for p in pieces]))


@lru_cache
def facts(name):
    return json.loads((WORK / "read" / f"{name}.json").read_text())


@lru_cache
def model(short):
    """'M08' is Male_Adult_08. Each triangle also gets the kind of its island in the picture: torso, arms, hands, legs, feet, head, hair, other."""
    from people_skin import islands
    name = FULL[short[0]] + short[1:]
    d, f = np.load(WORK / "read" / f"{name}.npz"), facts(name)
    mat = np.array([f"{name}_{f['slots'][s].split('_', 1)[1].replace('opacity', 'hair')}" for s in d["slot"]], dtype=object)
    p = Piece(d["v"].astype(float), d["tri"], d["uv"].astype(float), d["n"].astype(float), mat, d["w"].astype(float))
    bones = np.array(f["bones"])
    main = bones[p.w[p.tri].sum(1).argmax(1)]
    kind = np.full(len(p.tri), "other", dtype=object)
    for slot in np.unique(d["slot"]):
        own = np.flatnonzero(d["slot"] == slot)
        part = str(mat[own[0]]).rsplit("_", 1)[1]
        if part != "body":
            kind[own] = part
            continue
        group = islands(p.uv[own])
        for g in np.unique(group):
            t = own[group == g]
            at = np.unique(main[t], return_counts=True)
            bone = at[0][at[1].argmax()]
            foot = ("Foot" in bone or "Toe" in bone) and p.v[p.tri[t]][..., 2].max() < 0.45
            kind[t] = ("feet" if foot else "legs" if "Foot" in bone or "Toe" in bone or "Calf" in bone or "Thigh" in bone or bone == "Pelvis" else
                       "hands" if "Hand" in bone or "Finger" in bone else "arms" if "arm" in bone.lower() else "torso")
    return p, kind, d["rest"]


def take(short, *kinds):
    p, kind, _ = model(short)
    return p.keep(np.isin(kind, kinds))


def bones_of(short):
    return facts(FULL[short[0]] + short[1:])["bones"]


BONES = None                                                  # the same 80 names for everybody, set in main()


def at(name):
    return BONES.index(name)


# ---- Clothes ---------------------------------------------------------------------------------------------------------------------------

def hull(points, angles, soften=2.0):
    """How far a tight band round these points is from the middle, in each direction."""
    c = np.array([0.0, points[:, 1].mean()])
    d = np.stack([np.sin(angles), -np.cos(angles)], 1)
    support = ((points - c) @ d.T).max(0)
    # From the distance of the tangent to the distance of the curve itself: the least of all tangents that cross the ray.
    turn = np.cos(angles[:, None] - angles[None])
    r = np.where(turn > 0.05, support[None] / np.maximum(turn, 0.05), 9).min(1)
    return c, ndimage.gaussian_filter1d(r, soften, mode="wrap")


def skirt_weights(v, knee=0.50, hips=0.93):
    """Cloth round both legs: a side goes with its leg, front and back with both; it bends at the knee."""
    left = ramp(-0.13, 0.13, v[:, 0])
    body = ramp(hips - 0.20, hips + 0.05, v[:, 2])
    calf = 0.92 * (1 - ramp(knee - 0.09, knee + 0.13, v[:, 2]))
    w = np.zeros((len(v), len(BONES)))
    for side, share in (("L", left), ("R", 1 - left)):
        w[:, at(f"{side}_Thigh")] = share * (1 - body) * (1 - calf)
        w[:, at(f"{side}_Calf")] = share * (1 - body) * calf
    up = ramp(hips + 0.03, hips + 0.14, v[:, 2]) * body
    w[:, at("Pelvis")] = body - up
    w[:, at("Spine")] = up
    return w


def surface(grid, uv, mat, weights, closed=True, thick=0.0):
    """A sheet from rows of points. Its normals look away from the middle of each row unless it is open."""
    rows, cols = grid.shape[:2]
    v = grid.reshape(-1, 3)
    i, j = np.meshgrid(np.arange(rows - 1), np.arange(cols - 1), indexing="ij")
    a = (i * cols + j).ravel()
    tri = np.concatenate([np.stack([a, a + 1, a + cols + 1], 1), np.stack([a, a + cols + 1, a + cols], 1)])
    du = np.gradient(grid, axis=1)
    if closed:                                                # first and last column are the same place
        du[:, 0] = du[:, -1] = (grid[:, 1] - grid[:, -2]) / 2
    n = unit(np.cross(np.gradient(grid, axis=0), du)).reshape(-1, 3)
    out = v - np.repeat(grid.mean(1), cols, 0) if closed else None
    if closed and (n * out).sum(1).mean() < 0:
        n = -n
    g = np.cross(v[tri[:, 1]] - v[tri[:, 0]], v[tri[:, 2]] - v[tri[:, 0]])
    tri = np.where(((g * n[tri].sum(1)).sum(1) < 0)[:, None], tri[:, ::-1], tri)
    return Piece(v, tri, uv.reshape(-1, 2)[tri], n[tri], np.full(len(tri), mat, dtype=object), weights)


def skirt(body, top, hem, mat, ease=0.012, flare=0.05, pleats=0, deep=0.0, seed=0, knee=0.50, hips=0.93, wrap=0.0, tight=0.0, below=None):
    """
    A tube round hips and legs. `ease` is the room at the hips, `flare` how much wider than the legs the hem is, `pleats` how many sharp folds go down
    and `deep` how deep they are, `wrap` makes the overlap of a sarong at the front, `tight` pulls the hem in.
    `below` is the height of the hem of a shirt that hangs over it: above that the skirt stays under the shirt.
    """
    rng = np.random.default_rng(seed)
    cols, rows = 97 if pleats < 30 else 4 * pleats + 1, 26
    ang = np.linspace(0, 2 * np.pi, cols)[:-1]
    zs = top + (hem - top) * np.linspace(0, 1, rows)
    if below is not None:                                     # rows close together where it comes out from under the shirt
        zs = np.concatenate([np.linspace(top, below - 0.03, 7), np.linspace(below - 0.03, hem, rows - 6)[1:]])
    ring = []
    # Points all over the triangles: the corners alone are too far apart. Not the hands.
    a, b = np.meshgrid(np.linspace(0, 1, 7), np.linspace(0, 1, 7))
    share = np.stack([a, b, 1 - a - b], -1).reshape(-1, 3)
    legs = np.einsum("kc,tcx->tkx", share[share[:, 2] >= -1e-9], body.v[body.tri]).reshape(-1, 3)
    legs = legs[np.abs(legs[:, 0]) < 0.30]
    for z in zs:
        near = legs[np.abs(legs[:, 2] - z) < 0.035][:, :2]
        ring.append(hull(near, ang))
    c = ndimage.gaussian_filter1d(np.array([r[0] for r in ring]), 2.5, axis=0, mode="nearest")
    r = np.array([r[1] for r in ring])
    # Cloth hangs from the widest place: below it never comes closer again than a little.
    for k in range(1, rows):
        r[k] = np.maximum(r[k], r[k - 1] - (0.0035 + tight))
    r = ndimage.gaussian_filter1d(r, 1.2, axis=0, mode="nearest")
    down = ((top - zs) / (top - hem))[:, None]
    r = r + ease + flare * down ** 1.4
    # Soft folds that grow towards the hem, and pleats.
    fold = sum(rng.uniform(0.4, 1) * np.sin(k * ang + rng.uniform(0, 6.28) + rng.uniform(-1.5, 1.5) * down) for k in (3, 5, 7, 11, 13)) / 2.2
    r = r + fold * (0.002 + 0.011 * down ** 1.3) * (1 - tight * 60)
    if pleats:
        saw = np.abs(((ang * pleats / (2 * np.pi)) % 1.0) * 2 - 1)
        r = r + deep * (saw - 0.5) * ramp(0.02, 0.35, down)
    if wrap:                                                  # one edge lies over the other, a little left of the middle
        off = (ang - 0.35 + np.pi) % (2 * np.pi) - np.pi
        r = r + wrap * ((off > -0.9) & (off < 0)) * ramp(-0.95, -0.55, off) - 0.012 * np.exp(-(off / 0.05) ** 2) * down
    if below is not None:
        r = r - 0.034 * ramp(below - 0.030, below + 0.004, zs)[:, None]
    p = np.stack([c[:, None, 0] + r * np.sin(ang), c[:, None, 1] - r * np.cos(ang), np.repeat(zs[:, None], len(ang), 1)], -1)
    p[..., 2] += 0.010 * np.sin(2 * ang + 1) * down * (0 if pleats >= 30 else 1)
    p = np.concatenate([p, p[:, :1]], 1)
    round_ = np.concatenate([np.zeros((rows, 1)), np.cumsum(np.linalg.norm(np.diff(p, axis=1), axis=2), 1)], 1)
    round_ = round_ / round_[:, -1:] * round_[rows // 2, -1]
    uv = np.stack([round_, np.repeat((top - zs)[:, None], cols, 1)], -1)
    return surface(p, uv, mat, skirt_weights(p.reshape(-1, 3), knee, hips))


def nearest(body, points, count=6):
    d, i = cKDTree(body.v).query(points, k=count)
    share = 1 / np.maximum(d, 0.004) ** 2
    share /= share.sum(1, keepdims=True)
    return (body.w[i] * share[..., None]).sum(1)


def drape(body, rows, mat, off=0.012, folds=5, deep=0.006, length_uv=None, across=13, seed=0, along=48, loose=None):
    """
    A strip of cloth laid on the body. `rows`: for a few places along it the two ends of a line across it. The strip goes to the surface of the body and
    then stays `off` above it; `loose` says for each row how little it is pulled there: 1 hangs free.
    """
    rng = np.random.default_rng(seed)
    rows = np.asarray(rows, float)
    loose = np.zeros(len(rows)) if loose is None else np.asarray(loose, float)
    t = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(rows.mean(1), axis=0), axis=1))])
    s = np.linspace(0, t[-1], along)
    line = np.stack([[np.interp(s, t, ndimage.gaussian_filter1d(rows[:, e, c], 0.01)) for c in range(3)] for e in range(2)])        # end, axis, along
    line = ndimage.gaussian_filter1d(line, along / len(rows) / 3, axis=2, mode="nearest")
    free = ndimage.gaussian_filter1d(np.interp(s, t, loose), 2)
    u = np.linspace(0, 1, across)
    p = (line[0].T[:, None] * (1 - u)[None, :, None] + line[1].T[:, None] * u[None, :, None])
    tree = cKDTree(body.v)
    normal = np.zeros_like(body.v)
    np.add.at(normal, body.tri.ravel(), body.n.reshape(-1, 3))
    normal = unit(normal)
    n = None
    for _ in range(14):
        d, i = tree.query(p.reshape(-1, 3), k=8)
        share = 1 / np.maximum(d, 0.01) ** 2
        share /= share.sum(1, keepdims=True)
        n = unit((normal[i] * share[..., None]).sum(1))
        q = (body.v[i] * share[..., None]).sum(1)
        high = ((p.reshape(-1, 3) - q) * n).sum(1)
        pull = np.repeat(1 - free, across)
        push = np.where(high < off, off - high, (off - high) * 0.5 * pull)
        p = p + (n * push[:, None]).reshape(p.shape)
        p = 0.5 * p + 0.5 * ndimage.gaussian_filter(p, (1.4, 1.0, 0), mode="nearest")
    phase = rng.uniform(0, 6.28)
    wave = np.cos(u * folds * 2 * np.pi + phase + 0.4 * np.sin(s / 0.17)[:, None]) * deep * np.sin(np.pi * np.clip(u, 0.04, 0.96)) ** 0.3
    p = p + n.reshape(p.shape) * (wave + deep)[..., None]
    length = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(p.mean(1), axis=0), axis=1))])
    wide = np.linalg.norm(rows[:, 1] - rows[:, 0], axis=1).max() if length_uv is None else length_uv
    uv = np.stack([np.repeat(length[:, None], across, 1), np.repeat((u * wide)[None], along, 0)], -1)
    piece = surface(p, uv, mat, nearest(body, p.reshape(-1, 3)), closed=False)
    away = (piece.n.mean(1) * n[piece.tri].mean(1)).sum(1).mean() < 0
    if away:
        piece.n = -piece.n
        piece.tri, piece.uv, piece.n = piece.tri[:, ::-1], piece.uv[:, ::-1], piece.n[:, ::-1]
    return piece


def puffed(piece, by):
    """The same surface a little further out, for a vest over a shirt."""
    n = np.zeros_like(piece.v)
    np.add.at(n, piece.tri.ravel(), piece.n.reshape(-1, 3))
    return Piece(piece.v + unit(n) * by, piece.tri, piece.uv, piece.n, piece.mat, piece.w)


def metres_uv(piece):
    """Round the body and down, in metres, for cloth without a picture of its own."""
    v = piece.v[piece.tri]
    a = np.arctan2(v[..., 0], -(v[..., 1] - 0.02))
    a = a[:, :1] + (a - a[:, :1] + np.pi) % (2 * np.pi) - np.pi
    piece.uv = np.stack([a * 0.16, 1.5 - v[..., 2]], -1)
    return piece


# ---- Another build ---------------------------------------------------------------------------------------------------------------------

def reshape(piece, rest, parents, scale, longer):
    """Makes bones and the flesh round them larger or smaller. `scale`: bone or start of a name: one number or three (along each axis of the body);
    `longer`: how far a bone is from the one above it. Returns the piece and the new places of the bones."""
    n = len(BONES)
    find = lambda table, name, default: next((v for k, v in table.items() if k in name), default)
    size = np.array([np.broadcast_to(find(scale, b, 1.0), 3) for b in BONES], float)
    long = np.array([np.broadcast_to(find(longer, b, 1.0), 3) for b in BONES], float)
    old = rest[:, :3, 3]
    new = np.zeros_like(old)
    for i in range(n):
        up = BONES.index(parents[i]) if parents[i] else -1
        new[i] = (old[i] if up < 0 else old[i] - old[up]) * long[i] + (0 if up < 0 else new[up])
    v = np.zeros_like(piece.v)
    for i in range(n):
        w = piece.w[:, i:i + 1]
        if w.max() > 0:
            v += w * ((piece.v - old[i]) * size[i] + new[i])
    lift = -v[:, 2].min()
    v[:, 2] += lift
    new[:, 2] += lift
    out = rest.copy()
    out[:, :3, 3] = new
    return Piece(v, piece.tri, piece.uv, piece.n, piece.mat, piece.w), out


def child(piece, rest, head=1.24):
    """The proportions of somebody of about ten: a larger head, shorter legs and arms, narrower shoulders. The game then makes the whole body smaller."""
    parents = facts(FULL["M"] + "08")["parents"]
    face = [b for i, b in enumerate(BONES) if parents[i] == "Head" or b.startswith(("M", "LMouth", "RMouth"))]
    scale = {b: head for b in face} | {"Head": head, "Neck": (0.96, 0.96, 1), "Hand": 1.03, "Finger": 1.03, "Clavicle": 0.94, "UpperArm": 0.93, "Forearm": 0.93,
                                       "Spine": (0.95, 0.97, 1), "Foot": 1.05, "Toe": 1.05, "Thigh": (0.93, 0.93, 0.95), "Calf": (0.95, 0.95, 0.95)}
    longer = {b: head for b in face} | {"Clavicle": (0.94, 1, 1), "UpperArm": 0.93, "Forearm": 0.93, "Hand": 0.93, "Finger": 1.03, "Thigh": (0.93, 1, 1), "Calf": 0.95, "Foot": 0.95, "Toe": 1.05}
    return reshape(piece, rest, parents, scale, longer)


def main(words):
    global BONES
    from people_list import LOOKS
    BONES = bones_of("M08")
    out = WORK / "looks"
    out.mkdir(exist_ok=True)
    table = {}
    for name, make in LOOKS.items():
        if words and not any(w in name for w in words):
            continue
        piece, rest = make()
        piece.w[piece.w < 0.01] = 0
        piece.w /= piece.w.sum(1, keepdims=True)
        mats = sorted(set(piece.mat))
        np.savez_compressed(out / f"{name}.npz", v=piece.v, tri=piece.tri, uv=piece.uv, n=piece.n, slot=np.array([mats.index(m) for m in piece.mat]), w=piece.w.astype(np.float32),
                            rest=rest, mats=np.array(mats, dtype=str), bones=np.array(BONES), parents=np.array(facts(FULL["M"] + "08")["parents"]))
        table[name] = mats
        print(f"{name:18} {len(piece.tri):6} triangles  {', '.join(mats)}", flush=True)


if __name__ == "__main__":
    sys.modules["people_dress"] = sys.modules["__main__"]     # people_list imports this file by its name
    main(sys.argv[1:])
