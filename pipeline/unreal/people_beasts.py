"""The animals of the street. Dogs and cattle come from the Rocketbox originals (MIT), with another build and a coat that takes any colour; crows, mynas,
egrets and cats are made here.

Usage, from pipeline/:  uv run python unreal/people_beasts.py
Before it: people_read.py. After it: people_build.py -- fbx x_dog x_cow (in Blender), then unreal/Scripts/python.sh people.py.
Out, in data/work/unreal/people: looks/x_dog.npz and x_cow.npz, textures/beast_<name>.png (grey hair; alpha: where the coat is), beasts/<name>.glb.
"""
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image
from scipy.interpolate import PchipInterpolator
from scipy.ndimage import gaussian_filter

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import kit  # noqa: E402
import people_things  # noqa: E402,F401  (its colours)
from config import ROOT  # noqa: E402

WORK = ROOT / "data/work/unreal/people"
SOURCE = ROOT / "data/work/rocketbox/Animals"
SLOTS = {
    "coat": dict(colour=(0.5, 0.5, 0.5), roughness=0.85, own=1, weave=0.7), "crow_black": dict(colour=(0.011, 0.011, 0.015), roughness=0.38), "crow_grey": dict(colour=(0.15, 0.135, 0.125), roughness=0.75),
    "myna_brown": dict(colour=(0.105, 0.052, 0.027), roughness=0.65), "myna_black": dict(colour=(0.013, 0.012, 0.012), roughness=0.45), "yellow": dict(colour=(0.62, 0.36, 0.02), roughness=0.45),
    "egret_white": dict(colour=(0.72, 0.72, 0.69), roughness=0.8), "leg_dark": dict(colour=(0.03, 0.032, 0.022), roughness=0.6), "eye": dict(colour=(0.006, 0.005, 0.004), roughness=0.05),
    "cat_eye": dict(colour=(0.30, 0.30, 0.03), roughness=0.06), "pink": dict(colour=(0.30, 0.11, 0.09), roughness=0.6),
}
kit.SLOTS.update({k: (None, 1, False, None, s["colour"], s["roughness"], s.get("metallic", 0), False) for k, s in SLOTS.items()})


def coat(file, name, keep):
    """Hair without its colour: brightness against that of the surroundings. `keep` are ellipses (x, y, rx, ry) from 0 to 1 that stay as they are."""
    a = np.asarray(Image.open(file).convert("RGB"), float) / 255
    n = len(a)
    light = (a ** 2.2) @ (0.2126, 0.7152, 0.0722)
    there = (light > 0.004).astype(float)
    wide = gaussian_filter(light * there, 14) / np.maximum(gaussian_filter(there, 14), 0.05)
    hair = np.clip((light + 0.01) / (wide + 0.01), 0.3, 2.0)
    hair = 1 + (hair - 1) * 0.8
    y, x = np.mgrid[0:n, 0:n] / n
    own = np.zeros((n, n))
    for cx, cy, rx, ry in keep:
        own = np.maximum(own, np.clip((1.25 - np.hypot((x - cx) / rx, (y - cy) / ry)) / 0.35, 0, 1))
    out = np.where(own[..., None] > 0.5, a, np.clip(hair * 0.5, 0, 1)[..., None])
    Image.fromarray((np.dstack([out, 1 - own]) * 255).round().astype("u1")).save(WORK / "textures" / f"beast_{name}.png")


def reshape(model, name, change):
    d = dict(np.load(WORK / "read" / f"{model}.npz"))
    facts = json.loads((WORK / "read" / f"{model}.json").read_text())
    bones = facts["bones"]
    rest = {b: d["rest"][k] for k, b in enumerate(bones)}
    v = change(d["v"].astype(float), d["w"], bones, rest)
    # Normals follow the new form: corners that share a point and a normal keep sharing it.
    flat = np.cross(v[d["tri"][:, 1]] - v[d["tri"][:, 0]], v[d["tri"][:, 2]] - v[d["tri"][:, 0]])
    smooth = np.zeros_like(v)
    for k in range(3):
        np.add.at(smooth, d["tri"][:, k], flat)
    smooth /= np.maximum(np.linalg.norm(smooth, axis=1, keepdims=True), 1e-9)
    np.savez_compressed(WORK / "looks" / f"{name}.npz", v=v.astype("f4"), tri=d["tri"], uv=d["uv"], n=smooth[d["tri"]].astype("f4"), slot=np.zeros(len(d["tri"]), int), w=d["w"], rest=d["rest"],
                        mats=np.array([f"beast_{name[2:]}"]), bones=np.array(bones), parents=np.array(facts["parents"]))


def village_dog(v, w, bones, rest):
    """Lean, with short ears that stand and tip over, and a thinner neck: not a beagle."""
    ears = w[:, bones.index("EarR")] + w[:, bones.index("Ear_L")]
    out = v.copy()
    # The ears go up instead of down, and are half as long.
    for bone, side in (("Ear_L", 1), ("EarR", -1)):
        k, p = w[:, bones.index(bone)][:, None], rest[bone][:3, 3]
        q = v - p
        down = np.clip(-q[:, 2:3], 0, 1)
        up = np.column_stack([q[:, 0] * 0.55 + side * down[:, 0] * 0.12, q[:, 1] * 0.55 + down[:, 0] * 0.10, down[:, 0] * 0.62 + np.clip(q[:, 2], 0, 1)]) + p + (-side * 0.012, 0.0, 0.004)
        out = out * (1 - k) + up * k
    x, y, z = out.T
    trunk = np.exp(-((y - 0.05) / 0.16) ** 2) * (1 - np.clip(ears, 0, 1))
    belly = trunk * np.clip((0.36 - z) / 0.12, 0, 1) * np.clip((z - 0.16) / 0.06, 0, 1)
    out[:, 2] = z + belly * 0.050 * np.clip((y + 0.10) / 0.2, 0, 1)
    out[:, 0] = x * (1 - 0.16 * trunk)
    return out


def village_cow(v, w, bones, rest):
    """Small and bony, with the hump and the hanging skin at the throat of the cattle here."""
    x, y, z = v.T
    out = v.copy()
    hump = np.exp(-((y + 0.62) / 0.24) ** 2 - (x / 0.19) ** 2) * np.clip((z - 1.06) / 0.16, 0, 1)      # wide enough to take several points along
    out[:, 2] += hump * 0.12
    under = np.exp(-((y + 0.95) / 0.22) ** 2 - (x / 0.07) ** 2) * np.clip((0.95 - z) / 0.15, 0, 1) * np.clip((z - 0.55) / 0.1, 0, 1)
    out[:, 2] -= under * 0.08
    trunk = np.exp(-((y - 0.0) / 0.42) ** 2)
    out[:, 0] = x * (1 - 0.13 * trunk)
    out[:, 2] += trunk * np.clip((0.75 - z) / 0.2, 0, 1) * np.clip((z - 0.42) / 0.1, 0, 1) * 0.07
    return out


# ---- Birds and cats: bodies drawn through rings. y up, z ahead. ---------------------------------------------------------------------------

def body(m, slot, rows, cols=20, fine=36):
    """rows: z, y, half its width, half its height. The surface goes smoothly through all of them."""
    r = np.asarray(rows, float)
    t = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(r[:, :2], axis=0), axis=1) + 1e-4)])
    p = PchipInterpolator(t, r)(np.linspace(0, t[-1], fine))
    a = np.linspace(0, 2 * np.pi, cols + 1)
    d = kit.unit(np.gradient(p[:, :2], axis=0))
    v = np.stack([np.stack([np.cos(a) * w, y + np.sin(a) * h * dz, z - np.sin(a) * h * dy], -1) for (z, y, w, h), (dz, dy) in zip(p, d)])
    n = np.cross(np.gradient(v, axis=1), np.gradient(v, axis=0))
    out = v - np.stack([np.zeros(fine), p[:, 1], p[:, 0]], -1)[:, None]
    n = kit.unit(n + 1e-12) * np.sign((n * out).sum(-1, keepdims=True) + 1e-12)
    n[:, 0] = n[:, -1] = kit.unit(n[:, 0] + n[:, -1] + 1e-12)
    m.grid(slot, v, n)


def fan(m, slot, root, spread, long, wide, up=0.0, feathers=7):
    """A tail: flat feathers from one place, one over the other."""
    for k in range(feathers):
        t = (k / (feathers - 1) - 0.5) * spread
        d = np.array((np.sin(t), up, -np.cos(t)))
        s = kit.unit(np.cross(d, (0, 1.0, 0))) * wide / 2
        c = np.asarray(root) + (0, 0.0012 * (feathers // 2 - abs(k - feathers // 2)), 0)
        g = np.stack([np.stack([c - s * 0.5, c + s * 0.5]), np.stack([c + d * long * 0.6 - s, c + d * long * 0.6 + s]), np.stack([c + d * long * 0.95 - s * 0.9, c + d * long * 0.95 + s * 0.9]),
                      np.stack([c + d * long - s * 0.35, c + d * long + s * 0.35])])
        m.grid(slot, g, np.tile((0, 1.0, 0), (4, 2, 1)))


def wing(m, long, wide, cover, flight, tip=None, patch=None, feathers=17):
    """The left wing stretched along +x from the shoulder. Cover: the front part; flight: the long feathers."""
    for k in range(feathers):
        u = k / (feathers - 1)
        root = np.array((long * (0.06 + 0.56 * u), 0.0025 * np.sin(u * 3), wide * 0.16 * (1 - u)))
        t = np.radians(4 + 78 * u ** 2.2)
        d = np.array((np.sin(t), 0, -np.cos(t)))
        far = (wide * 0.95 if u < 0.55 else wide * 0.95 + (long * 0.46 - wide * 0.95) * ((u - 0.55) / 0.45) ** 0.8)
        s = np.array((np.cos(t), 0, np.sin(t))) * wide * 0.10
        slot = patch if patch and 0.52 < u < 0.86 else flight
        g = lambda f0, f1: np.stack([np.stack([root + d * far * f - s * w, root + d * far * f + s * w]) for f, w in ((f0, 0.9), ((f0 + f1) / 2, 1.0), (f1 * 0.93 + f0 * 0.07, 0.9), (f1, 0.25))])
        if patch and slot == patch:
            m.grid(patch, g(0.0, 0.55), np.tile((0, 1.0, 0), (4, 2, 1)))
            m.grid(flight, g(0.5, 1.0) - (0, 0.0006, 0), np.tile((0, 1.0, 0), (4, 2, 1)))
        else:
            m.grid(tip if tip and u > 0.7 else slot, g(0.0, 1.0), np.tile((0, 1.0, 0), (4, 2, 1)))
    # The arm in front of the feathers is thick and rounded.
    path = np.array([(0, 0, wide * 0.05), (long * 0.18, 0.004, wide * 0.18), (long * 0.38, 0.005, wide * 0.17), (long * 0.55, 0.003, wide * 0.08), (long * 0.66, 0.0, -wide * 0.02)])
    a = np.linspace(0, 2 * np.pi, 13)
    rows = [np.stack([np.full(13, p[0]), p[1] + np.sin(a) * h, p[2] - wide * 0.14 + np.cos(a) * w], -1) for p, h, w in zip(path, (0.10, 0.085, 0.06, 0.04, 0.01), (0.30, 0.30, 0.25, 0.17, 0.05)) for h, w in ((h * wide, w * wide),)]
    v = np.stack(rows)
    n = kit.unit(np.stack([np.zeros_like(v[..., 0]), np.tile(np.sin(a), (5, 1)), np.tile(np.cos(a) * 0.3, (5, 1))], -1))
    m.grid(cover, v, n)


def folded(m, slot, half, y, z0, z1, high, tip=None):
    """A wing at rest: a shield on each side that ends in a point over the tail."""
    for s in (-1, 1):
        rows = []
        for u in np.linspace(0, 1, 12):
            z = z0 + (z1 - z0) * u
            h = high * (np.sin(np.pi * min(u * 1.35 + 0.12, 1.0) ** 0.8) * 0.85 + 0.15) * (1 - u ** 4 * 0.9)
            w = half * (1 - 0.75 * u ** 1.6)
            c = y - 0.30 * high * u
            a = np.linspace(-1, 1, 7)
            rows.append(np.stack([s * (w + 0.006 * (1 - a ** 2) * (1 - u * 0.6)), c + a * h / 2, np.full(7, z)], -1))
        v = np.stack(rows)
        m.grid(slot, v, kit.unit(np.stack([np.full(v.shape[:2], s * 1.0), np.tile(np.linspace(-0.5, 0.8, 7), (12, 1)), np.zeros(v.shape[:2])], -1)))


def leg(m, slot, x, y, z, foot, r=0.0028, back=0.012):
    knee = (x, y * 0.52, z - back)
    m.tube(slot, [(x, y, z), knee], r * 1.15, 6)
    m.tube(slot, [knee, (x, 0.004, z)], r, 6)
    for t in (-0.45, 0, 0.45, np.pi):
        m.tube(slot, [(x, 0.004, z), (x + np.sin(t) * foot, 0.003, z + np.cos(t) * foot * (0.7 if t == np.pi else 1))], r * 0.8, 5)


def eyes(m, slot, x, y, z, r):
    for s in (-1, 1):
        with m.at(s * x, y, z):
            m.lathe(slot, [(0, -r), (r * 0.7, -r * 0.7), (r, 0), (r * 0.7, r * 0.7), (0, r)], 10)


def crow(m, flying=False):
    lift = 0.0 if flying else 0.145
    body(m, "crow_grey", [(-0.115, lift - 0.012, 0.018, 0.012), (-0.06, lift - 0.012, 0.040, 0.036), (0.01, lift - 0.004, 0.052, 0.050), (0.07, lift + 0.026, 0.045, 0.045), (0.105, lift + 0.056, 0.032, 0.034)])
    body(m, "crow_black", [(0.092, lift + 0.055, 0.010, 0.014), (0.104, lift + 0.064, 0.028, 0.030), (0.130, lift + 0.074, 0.027, 0.028), (0.150, lift + 0.073, 0.017, 0.018), (0.158, lift + 0.070, 0.009, 0.012), (0.185, lift + 0.066, 0.0065, 0.009), (0.208, lift + 0.055, 0.002, 0.003)])
    eyes(m, "eye", 0.0245, lift + 0.080, 0.134, 0.0045)
    fan(m, "crow_black", (0, lift - 0.010, -0.075), 0.45 if flying else 0.16, 0.165, 0.030, -0.05)
    if flying:
        return
    folded(m, "crow_black", 0.047, lift + 0.012, 0.055, -0.185, 0.066)
    for s in (-1, 1):
        body(m, "crow_black", [(-0.012 + 0.0001 * k, y, w, w) for k, (y, w) in enumerate(((lift - 0.03, 0.016), (lift - 0.055, 0.010), (lift - 0.07, 0.004)))]) if False else None
        leg(m, "crow_black", s * 0.022, lift - 0.030, 0.002, 0.030)


def crow_wing(m):
    wing(m, 0.40, 0.15, "crow_black", "crow_black")


def myna(m, flying=False):
    lift = 0.0 if flying else 0.092
    body(m, "myna_brown", [(-0.070, lift - 0.008, 0.012, 0.009), (-0.035, lift - 0.008, 0.028, 0.026), (0.005, lift, 0.035, 0.034), (0.040, lift + 0.020, 0.028, 0.028), (0.058, lift + 0.036, 0.017, 0.019)])
    body(m, "myna_black", [(0.050, lift + 0.034, 0.008, 0.010), (0.060, lift + 0.042, 0.019, 0.020), (0.076, lift + 0.049, 0.018, 0.018), (0.088, lift + 0.048, 0.010, 0.011)])
    body(m, "yellow", [(0.086, lift + 0.047, 0.006, 0.008), (0.098, lift + 0.045, 0.004, 0.0055), (0.110, lift + 0.041, 0.001, 0.0015)])
    for s in (-1, 1):
        with m.at(s * 0.0165, lift + 0.052, 0.079):
            m.lathe("yellow", [(0, -0.0045), (0.005, 0), (0, 0.0045)], 8)
    eyes(m, "eye", 0.0195, lift + 0.053, 0.080, 0.0026)
    fan(m, "myna_black", (0, lift - 0.008, -0.045), 0.6 if flying else 0.18, 0.085, 0.020, -0.05)
    if flying:
        return
    folded(m, "myna_brown", 0.032, lift + 0.006, 0.034, -0.095, 0.040)
    for s in (-1, 1):
        leg(m, "yellow", s * 0.015, lift - 0.020, 0.0, 0.020, 0.0021, 0.008)


def myna_wing(m):
    wing(m, 0.205, 0.085, "myna_brown", "myna_black", patch="egret_white")


def egret(m, flying=False):
    lift = 0.0 if flying else 0.27
    if flying:
        neck = [(0.09, lift + 0.03, 0.024, 0.026), (0.12, lift + 0.055, 0.016, 0.022), (0.135, lift + 0.078, 0.015, 0.018), (0.165, lift + 0.082, 0.018, 0.018), (0.188, lift + 0.078, 0.009, 0.010)]
        beak = (0.186, lift + 0.078)
    else:
        neck = [(0.085, lift + 0.03, 0.026, 0.030), (0.105, lift + 0.085, 0.015, 0.018), (0.085, lift + 0.135, 0.012, 0.014), (0.090, lift + 0.180, 0.013, 0.014), (0.115, lift + 0.200, 0.017, 0.016), (0.140, lift + 0.196, 0.008, 0.009)]
        beak = (0.138, lift + 0.196)
    body(m, "egret_white", [(-0.14, lift - 0.030, 0.012, 0.008), (-0.08, lift - 0.022, 0.036, 0.032), (0.0, lift, 0.050, 0.050), (0.06, lift + 0.015, 0.042, 0.044), (0.10, lift + 0.035, 0.018, 0.022)])
    body(m, "egret_white", neck, fine=44)
    z, y = beak
    body(m, "yellow", [(z - 0.004, y, 0.007, 0.008), (z + 0.025, y - 0.004, 0.0045, 0.0055), (z + 0.062, y - 0.012, 0.0012, 0.0015)])
    eyes(m, "eye", 0.0145, y + 0.006, z - 0.018, 0.0032)
    fan(m, "egret_white", (0, lift - 0.024, -0.09), 0.4, 0.10, 0.028, -0.12)
    if flying:
        for s in (-1, 1):
            m.tube("leg_dark", [(s * 0.012, lift - 0.03, -0.09), (s * 0.012, lift - 0.045, -0.28)], 0.0035, 6)
        return
    folded(m, "egret_white", 0.046, lift + 0.010, 0.06, -0.165, 0.070)
    for s in (-1, 1):
        leg(m, "leg_dark", s * 0.020, lift - 0.035, 0.0, 0.045, 0.0036, 0.020)


def egret_wing(m):
    wing(m, 0.43, 0.17, "egret_white", "egret_white")


def cat(m):
    """Sits on a wall with the tail hanging down behind it. One coat colour, white at the chest."""
    body(m, "coat", [(-0.115, 0.030, 0.050, 0.030), (-0.105, 0.075, 0.070, 0.072), (-0.055, 0.135, 0.066, 0.074), (0.0, 0.200, 0.053, 0.058), (0.030, 0.250, 0.040, 0.042), (0.045, 0.285, 0.034, 0.034)], fine=44)
    body(m, "white", [(0.020, 0.100, 0.022, 0.026), (0.052, 0.170, 0.028, 0.022), (0.060, 0.215, 0.022, 0.018), (0.055, 0.245, 0.010, 0.008)])
    body(m, "coat", [(0.012, 0.305, 0.020, 0.020), (0.028, 0.312, 0.044, 0.040), (0.058, 0.312, 0.046, 0.040), (0.082, 0.303, 0.031, 0.027), (0.096, 0.297, 0.018, 0.016), (0.103, 0.295, 0.006, 0.006)], fine=30)
    m.box("pink", -0.005, 0.299, 0.098, 0.005, 0.305, 0.105, 0.002)
    eyes(m, "cat_eye", 0.021, 0.318, 0.083, 0.0085)
    eyes(m, "eye", 0.0215, 0.318, 0.0885, 0.0050)
    for s in (-1, 1):
        t = np.array([(s * 0.012, 0.345, 0.045), (s * 0.044, 0.332, 0.040), (s * 0.034, 0.388, 0.040)])
        for slot, z in (("coat", -0.006), ("pink", 0.0015)):
            g = np.stack([np.stack([t[0], t[1]]), np.stack([(t[0] + t[2]) / 2, (t[1] + t[2]) / 2]), np.stack([t[2], t[2]])]) + (0, 0, z)
            m.grid(slot, g, np.tile((0, 0, 1.0 if z > 0 else -1.0), (3, 2, 1)))
        body(m, "coat", [(0.045, 0.190, 0.010, 0.010), (0.056, 0.130, 0.018, 0.018), (0.058, 0.070, 0.015, 0.015), (0.058, 0.024, 0.014, 0.013), (0.072, 0.013, 0.017, 0.012), (0.088, 0.010, 0.008, 0.007)]) if s else None
        with m.at(s * 0.028, 0, 0):
            body(m, "coat", [(0.036, 0.190, 0.010, 0.012), (0.052, 0.130, 0.018, 0.018), (0.056, 0.070, 0.015, 0.015), (0.057, 0.026, 0.014, 0.013), (0.074, 0.013, 0.017, 0.012), (0.092, 0.010, 0.008, 0.006)])
            body(m, "coat", [(-0.075, 0.055, 0.045, 0.050), (-0.030, 0.050, 0.048, 0.052), (0.010, 0.030, 0.034, 0.030), (0.040, 0.013, 0.020, 0.013), (0.056, 0.010, 0.008, 0.006)])
    m.tube("coat", [(0, 0.045, -0.12), (0.012, 0.035, -0.165), (0.020, -0.01, -0.185), (0.020, -0.09, -0.182), (0.010, -0.16, -0.172), (-0.012, -0.20, -0.180)], 0.014, 10)


BEASTS = dict(crow=crow, crow_fly=lambda m: crow(m, True), crow_wing=crow_wing, myna=myna, myna_fly=lambda m: myna(m, True), myna_wing=myna_wing, egret=egret, egret_fly=lambda m: egret(m, True),
              egret_wing=egret_wing, cat=cat)


def main():
    coat(SOURCE / "Dog_Beagle_01/Textures/beagle_color.tga", "dog", [(0.390, 0.105, 0.014, 0.022), (0.611, 0.105, 0.014, 0.022), (0.345, 0.020, 0.026, 0.030), (0.655, 0.020, 0.026, 0.030), (0.50, 0.895, 0.085, 0.115)])
    coat(SOURCE / "Cow_Brown_01/Textures/cow_brown_color.tga", "cow", [(0.125, 0.439, 0.016, 0.014), (0.125, 0.561, 0.016, 0.014), (0.055, 0.50, 0.06, 0.05), (0.92, 0.24, 0.07, 0.08), (0.92, 0.76, 0.07, 0.08)])
    reshape("Dog_Beagle_01", "x_dog", village_dog)
    reshape("Cow_Brown_01", "x_cow", village_cow)
    out = WORK / "beasts"
    out.mkdir(exist_ok=True)
    for name, make in BEASTS.items():
        m = kit.Mesh(name)
        make(m)
        facts = kit.write_glb(out / f"{name}.glb", name, m)
        print(name, facts["triangles"], facts["lo"], facts["hi"])
    (WORK / "beasts.json").write_text(json.dumps({"things": list(BEASTS), "slots": {**people_things.SLOTS, **SLOTS}}, indent=1))


if __name__ == "__main__":
    main()
