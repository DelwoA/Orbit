"""What the people on the street carry and wear on their heads: umbrellas, bags, a basket, a phone, helmets, caps, and the plastic chair of a tea shop.

Usage, from pipeline/:  uv run python unreal/people_things.py [--sheet <file.png>]
Out: data/work/unreal/people/things/<name>.glb and things.json. Then unreal/Scripts/python.sh people.py materials things.

Metres, y up, z to the front of the body, x to its left. What is worn has its origin at the joint of the bone it hangs on (Head, Spine2); what is
carried has it in the hand.
"""
import json
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import kit  # noqa: E402
from config import ROOT  # noqa: E402

OUT = ROOT / "data/work/unreal/people/things"
# colour (linear), roughness, metal; own: takes the colour that the game gives to this one; weave: strands show.
SLOTS = {
    "own_cloth": dict(colour=(0.5, 0.5, 0.5), roughness=0.80, own=1, weave=0.4), "own_shine": dict(colour=(0.5, 0.5, 0.5), roughness=0.22, own=1), "own_matt": dict(colour=(0.5, 0.5, 0.5), roughness=0.55, own=1),
    "own_cane": dict(colour=(0.35, 0.21, 0.09), roughness=0.75, own=1, weave=1.0), "black": dict(colour=(0.015, 0.015, 0.016), roughness=0.55), "steel": dict(colour=(0.45, 0.45, 0.46), roughness=0.32, metallic=1),
    "wood": dict(colour=(0.13, 0.065, 0.03), roughness=0.5), "visor": dict(colour=(0.02, 0.022, 0.025), roughness=0.06), "glass": dict(colour=(0.02, 0.022, 0.03), roughness=0.08), "leaf": dict(colour=(0.07, 0.16, 0.03), roughness=0.6),
    "brass": dict(colour=(0.60, 0.42, 0.16), roughness=0.3, metallic=1), "white": dict(colour=(0.66, 0.66, 0.64), roughness=0.5), "feather_black": dict(colour=(0.010, 0.010, 0.013), roughness=0.42),
}
kit.SLOTS.update({k: (None, 1, False, None, s["colour"], s["roughness"], s.get("metallic", 0), False) for k, s in SLOTS.items()})


def shell(m, slot, centre, half, low=-1.0, front=None, rows=18, cols=36, power=2.0):
    """The upper part of an egg down to `low` (share of the height), or cut away in front: front(angle) gives the lowest share there."""
    a = np.linspace(-np.pi, np.pi, cols + 1)
    lowest = np.array([low if front is None else front(x) for x in a])
    u = np.linspace(0, 1, rows)[:, None]
    top = np.pi / 2
    t = top + (np.arcsin(np.clip(lowest, -1, 1))[None] - top) * u
    n = np.stack([np.sin(a)[None] * np.cos(t), np.sin(t), np.cos(a)[None] * np.cos(t)], -1)
    n = np.sign(n) * np.abs(n) ** (2 / power)
    v = np.asarray(centre) + n * np.asarray(half)
    m.grid(slot, v, kit.unit(n / np.asarray(half)))


def helmet(m):
    """A full helmet with the visor half up, as most people here ride."""
    c, h = (0, 0.090, 0.018), (0.132, 0.165, 0.158)
    shell(m, "own_shine", c, h, front=lambda a: 0.36 if abs(a) < 0.95 else -0.86 if abs(a) > 1.12 else np.interp(abs(a), (0.95, 1.12), (0.36, -0.86)), cols=60, rows=22)
    # The chin guard.
    a = np.linspace(-1.25, 1.25, 25)
    ring = np.array([[np.sin(x) * h[0] * 0.80, 0, np.cos(x) * h[2] * (0.80 + 0.24 * np.cos(x / 1.25 * np.pi / 2))] for x in a]) + (0, 0, c[2])
    v = np.stack([ring * (0.94, 1, 0.97) + (0, -0.058, 0), ring * (1.02, 1, 1.02) + (0, -0.035, 0), ring + (0, -0.008, 0)])
    m.grid("own_shine", v, kit.unit(np.stack([ring * (1, 0, 1)] * 3)))
    t = np.linspace(0.35, 1.0, 9)
    b = np.linspace(-1.05, 1.05, 23)
    v = np.stack([[(np.sin(x) * (h[0] + 0.006) * np.cos(y), c[1] + (h[1] + 0.006) * np.sin(y), c[2] + np.cos(x) * (h[2] + 0.006) * np.cos(y)) for x in b] for y in t])
    m.grid("visor", v, kit.unit(v - np.asarray(c)))
    m.tube("black", [(np.sin(x) * h[0] * 0.52, c[1] - 0.85 * h[1], c[2] + np.cos(x) * h[2] * 0.52) for x in np.linspace(0, 2 * np.pi, 33)[:-1]], 0.008, 6, closed=True)


def hardhat(m):
    c, h = (0, 0.095, 0.015), (0.130, 0.155, 0.158)
    shell(m, "own_shine", c, h, low=0.10)
    for x in (-0.03, 0, 0.03):
        a = np.linspace(-1.2, 1.2, 13)
        m.tube("own_shine", [(x, c[1] + np.cos(t) * (h[1] - abs(x) * 0.12), c[2] + np.sin(t) * h[2]) for t in a], 0.007, 6)
    a = np.linspace(-np.pi, np.pi, 49)
    out = 0.012 + 0.055 * np.clip(np.cos(a), 0, 1) ** 2
    inner = np.stack([np.sin(a) * h[0] * 0.99, np.full(49, c[1] + 0.012), c[2] + np.cos(a) * h[2] * 0.99], -1)
    outer = np.stack([np.sin(a) * (h[0] + out), np.full(49, c[1] + 0.002), c[2] + np.cos(a) * (h[2] + out)], -1)
    m.grid("own_shine", np.stack([inner, outer]), np.tile((0, 1.0, 0), (2, 49, 1)))
    m.grid("own_shine", np.stack([outer, inner - (0, 0.012, 0)]), np.tile((0, -1.0, 0), (2, 49, 1)))


def peak(m, slot, c, h, long, y, dip):
    a = np.linspace(-0.95, 0.95, 21)
    rows = []
    for u in np.linspace(0, 1, 6):
        r = u * long * np.cos(a / 0.95 * np.pi / 2) ** 0.55
        rows.append(np.stack([np.sin(a) * h[0], y - dip * u - 0.025 * (a / 0.95) ** 2 * u * 0.6, c[2] + np.cos(a) * h[2] + r], -1))
    v = np.stack(rows)
    m.grid(slot, v, np.tile((0, 1.0, 0.1), (6, 21, 1)))
    m.grid(slot, v - (0, 0.004, 0), np.tile((0, -1.0, 0), (6, 21, 1)))


def cap(m):
    c, h = (0, 0.090, 0.008), (0.113, 0.152, 0.136)
    shell(m, "own_cloth", c, h, low=0.12, power=2.3)
    peak(m, "own_cloth", c, h, 0.075, c[1] + 0.018, 0.016)
    m.tube("own_cloth", [(0, c[1] + h[1], c[2]), (0, c[1] + h[1] + 0.006, c[2])], 0.007, 8)


def umbrella(m):
    """Up: eight ribs, the cloth hangs a little between them. The hand holds the crook."""
    top, wide, n = 0.74, 0.50, 8
    m.tube("steel", [(0, 0.02, 0), (0, top + 0.05, 0)], 0.005, 8)
    hook = [(0, 0.06, 0), (0, -0.04, 0), (0, -0.075, 0)] + [(0, -0.075 - 0.028 * np.sin(t), -0.028 + 0.028 * np.cos(t)) for t in np.linspace(0.4, np.pi, 7)]
    m.tube("wood", hook, 0.0095, 8)
    a = np.linspace(0, 2 * np.pi, n * 6 + 1)
    sag = np.abs(np.sin(a * n / 2))                                  # 0 on a rib
    rows, normals = [], []
    for u in np.linspace(0.02, 1, 10):
        r = u * wide * (1 - 0.055 * sag * u)
        y = top - 0.20 * u ** 2.1 - 0.018 * sag * np.sin(np.pi * u) + 0.012 * sag * u ** 4
        rows.append(np.stack([np.cos(a) * r, y, np.sin(a) * r], -1))
        lean = 0.42 * u ** 1.1 / wide
        normals.append(np.stack([np.cos(a) * lean * 2, np.ones_like(a), np.sin(a) * lean * 2], -1))
    m.grid("own_cloth", np.stack(rows), kit.unit(np.stack(normals)))
    for k in range(n):
        t = 2 * np.pi * k / n
        rib = [(np.cos(t) * u * wide, top - 0.20 * u ** 2.1 - 0.006, np.sin(t) * u * wide) for u in np.linspace(0.03, 1.02, 8)]
        m.tube("steel", rib, 0.0022, 5)
        m.tube("steel", [(0, top - 0.22, 0), (np.cos(t) * 0.24, top - 0.055, np.sin(t) * 0.24)], 0.002, 5)
    m.tube("steel", [(0, top - 0.24, 0), (0, top - 0.20, 0)], 0.010, 8)


def umbrella_shut(m):
    m.tube("wood", [(0, 0.05, 0), (0, -0.05, 0)] + [(0, 0.05 + 0.026 * np.sin(t), -0.026 + 0.026 * np.cos(t)) for t in np.linspace(0.4, np.pi, 7)][:0], 0.010, 8)
    a = np.linspace(0, 2 * np.pi, 33)
    rows = []
    for y, r in ((-0.05, 0.012), (-0.08, 0.030), (-0.30, 0.034), (-0.55, 0.020), (-0.62, 0.007)):
        q = r * (1 + 0.16 * np.sin(a * 8 + y * 9))
        rows.append(np.stack([np.cos(a) * q, np.full(33, y), np.sin(a) * q], -1))
    v = np.stack(rows)
    m.grid("own_cloth", v, kit.unit(v * (1, 0, 1)))
    m.tube("steel", [(0, -0.60, 0), (0, -0.67, 0)], 0.004, 6)


def pouch(m, slot, wide, high, deep, y, rows=9, cols=33, power=2.6, folds=0.0):
    """A soft bag: rounded across, fuller below."""
    a = np.linspace(0, 2 * np.pi, cols)
    q = lambda t, p: np.sign(t) * np.abs(t) ** (2 / p)
    out, r = [], np.random.default_rng(5)
    ripple = r.normal(size=(rows, cols))
    ripple[:, -1] = ripple[:, 0]
    for k, u in enumerate(np.linspace(0, 1, rows)):
        s = np.sin(np.clip(u * 1.25, 0, 1) * np.pi / 2) ** 0.45 * (1 - 0.10 * u) if u < 1 else 0.90
        d = (0.55 + 0.45 * np.cos(u * np.pi / 2)) if u > 0.3 else 1
        e = 1 + folds * ripple[k] * np.sin(np.pi * u)
        out.append(np.stack([q(np.cos(a), power) * wide / 2 * max(s, 0.3) * e, np.full(cols, y + high * u), q(np.sin(a), power) * deep / 2 * max(s, 0.3) * d * e], -1))
    v = np.stack(out)
    n = np.cross(np.gradient(v, axis=1), np.gradient(v, axis=0))
    n = kit.unit(n)
    n *= np.sign((n * (v * (1, 0, 1))).sum(-1, keepdims=True) + 1e-9)
    n[:, -1] = n[:, 0] = kit.unit(n[:, -1] + n[:, 0])
    m.grid(slot, v, n)
    m.grid(slot, np.stack([v[0], v[0] * (0.01, 1, 0.01)]), np.tile((0, -1.0, 0), (2, cols, 1)))
    return v


def handbag(m):
    pouch(m, "own_matt", 0.27, 0.19, 0.095, -0.36)
    for z in (-0.028, 0.028):
        t = np.linspace(0, np.pi, 13)
        m.tube("own_matt", [(np.cos(x) * 0.075, -0.19 + np.sin(x) * 0.195, z * (1 - np.sin(x))) for x in t], 0.0055, 6)
    m.box("brass", -0.02, -0.225, 0.041, 0.02, -0.205, 0.047, 0.002)


def shopping(m):
    """A thin plastic bag with something heavy in it."""
    v = pouch(m, "own_matt", 0.25, 0.27, 0.15, -0.40, rows=12, cols=41, power=2.2, folds=0.05)
    top = v[-1]
    for side in (-1, 1):
        ring = np.array([(side * 0.055 + 0.03 * np.cos(t), -0.13, 0.03 * np.sin(t)) for t in np.linspace(0, 2 * np.pi, 9)])
        m.tube("own_matt", [(side * 0.075, top[0][1] - 0.01, 0), (side * 0.045, -0.07, 0), (side * 0.012, 0.0, 0)], 0.012, 6)
        del ring


def basket(m):
    """Woven, on the arm, with greens in it."""
    a = np.linspace(0, 2 * np.pi, 49)
    rows = [(0.02, -0.33), (0.115, -0.33), (0.135, -0.27), (0.160, -0.17), (0.165, -0.15)]
    out = []
    for r, y in rows:
        ripple = 1 + 0.018 * np.sin(a * 24)
        out.append(np.stack([np.cos(a) * r * ripple * 1.1, np.full(49, y), np.sin(a) * r * ripple * 0.82], -1))
    v = np.stack(out)
    m.grid("own_cane", v, kit.unit(v * (1, 0, 1) - (0, 0.05, 0)))
    m.tube("own_cane", [tuple(p) for p in out[-1][:-1]], 0.008, 6, closed=True)
    m.tube("own_cane", [(np.cos(t) * 0.175, -0.15 + np.sin(t) * 0.14, 0) for t in np.linspace(0, np.pi, 15)], 0.008, 6)
    r = np.random.default_rng(3)
    for _ in range(26):
        x, z, t, s = r.uniform(-0.12, 0.12), r.uniform(-0.08, 0.08), r.uniform(0, np.pi), r.uniform(0.05, 0.10)
        c, d = np.array((x, -0.165 + r.uniform(0, 0.03), z)), np.array((np.cos(t), r.uniform(0.2, 0.9), np.sin(t))) * s
        w = kit.unit(np.cross(d, (0, 1, 0))) * s * 0.35
        g = np.stack([np.stack([c, c]), np.stack([c + d * 0.5 - w, c + d * 0.5 + w]), np.stack([c + d, c + d])])
        m.grid("leaf", g, np.tile(kit.unit(np.cross(w, d) * np.sign(np.cross(w, d)[1])), (3, 2, 1)))


def schoolbag(m):
    """On the back: origin in the spine, between the shoulders. Straps go over both shoulders."""
    a, z = np.linspace(-1, 1, 15), -0.155
    pouched = np.array([[(x * 0.15, 0.10 - 0.40 * u, z - (0.045 + 0.075 * np.sin(np.pi * np.clip(u * 0.85 + 0.12, 0, 1))) * (1 - abs(x) ** 4) ** 0.5) for x in a] for u in np.linspace(0, 1, 13)])
    n = np.cross(np.gradient(pouched, axis=1), np.gradient(pouched, axis=0))
    n = kit.unit(n) * np.sign(kit.unit(n)[..., 2:3] * -1)
    m.grid("own_cloth", pouched, n)
    m.box("own_cloth", -0.145, -0.29, z - 0.045, 0.145, 0.09, z + 0.02, 0.02)
    m.box("own_cloth", -0.10, -0.26, z - 0.150, 0.10, -0.08, z - 0.09, 0.02)
    m.tube("black", [(-0.13, 0.03, z - 0.075), (0, 0.075, z - 0.085), (0.13, 0.03, z - 0.075)], 0.004, 6)
    for s in (-1, 1):
        path = [(s * 0.085, 0.07, z + 0.02), (s * 0.10, 0.165, -0.07), (s * 0.105, 0.19, 0.0), (s * 0.115, 0.155, 0.070), (s * 0.125, 0.04, 0.115), (s * 0.150, -0.10, 0.090), (s * 0.165, -0.19, 0.0), (s * 0.12, -0.22, z + 0.01)]
        fine = np.array([np.interp(np.linspace(0, 7, 29), range(8), [p[k] for p in path]) for k in range(3)]).T
        ring = np.array([(-0.020, -0.003), (0.020, -0.003), (0.020, 0.003), (-0.020, 0.003)])
        m.sweep("own_cloth", fine, ring)


def phone(m):
    """In the space of the hand: x along the fingers, on the side of the palm."""
    m.box("black", -0.035, -0.038, -0.004, 0.115, 0.038, 0.004, 0.003)
    m.box("glass", -0.030, -0.034, 0.0035, 0.110, 0.034, 0.0048, 0.0005)


def chair(m):
    """The moulded plastic chair of every tea shop, 0.45 m to the seat. The hips of the one who sits are over the origin."""
    seat, z0 = 0.44, 0.05
    m.box("own_matt", -0.215, seat - 0.022, z0 - 0.20, 0.215, seat, z0 + 0.22, 0.012)
    for x in (-0.19, 0.19):
        m.bar("own_matt", (x * 1.12, 0, z0 + 0.23), (x, seat, z0 + 0.18), 0.045, 0.035, 0.008)
        m.bar("own_matt", (x * 1.10, 0, z0 - 0.27), (x * 0.97, seat, z0 - 0.18), 0.045, 0.035, 0.008)
        m.bar("own_matt", (x * 0.97, seat, z0 - 0.18), (x * 0.88, 0.86, z0 - 0.27), 0.045, 0.028, 0.008)
        m.tube("own_matt", [(x * 1.13, seat - 0.01, z0 + 0.17), (x * 1.20, 0.60, z0 + 0.17), (x * 1.18, 0.635, z0 + 0.10), (x * 1.10, 0.645, z0 - 0.10), (x * 0.95, 0.645, z0 - 0.215)], 0.017, 8)
    for k in range(5):
        x = -0.13 + 0.065 * k
        m.bar("own_matt", (x, seat, z0 - 0.185), (x * 0.95, 0.84, z0 - 0.265), 0.036, 0.010, 0.003)
    m.box("own_matt", -0.17, 0.82, z0 - 0.285, 0.17, 0.875, z0 - 0.255, 0.012)


THINGS = (helmet, hardhat, cap, umbrella, umbrella_shut, handbag, shopping, basket, schoolbag, phone, chair)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    names = []
    for make in THINGS:
        m = kit.Mesh(make.__name__)
        make(m)
        facts = kit.write_glb(OUT / f"{make.__name__}.glb", make.__name__, m)
        names.append(make.__name__)
        print(make.__name__, facts)
    (OUT.parent / "things.json").write_text(json.dumps({"things": names, "slots": SLOTS}, indent=1))


if __name__ == "__main__":
    main()
