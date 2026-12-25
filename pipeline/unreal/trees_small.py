"""Shrubs, pots, weeds, grass, rice, water plants, and what has fallen to the ground."""
import numpy as np

from trees_broad import ONE, dress, lance, oval
from trees_leaf import tile_uv
from trees_mesh import GOLDEN, TAU, UP, Branches, Leaf, fill, heading, leaf, lumps, merge, moved, plant, unit
from trees_palms import DRY, frond

STALK = np.array([0.30, 0.36, 0.12]) * 2


def bush(p, height, half, clumps, size, count, kinds, long, c, stems=5, step=0.13, per=14, bark="bark_cracked", bark_c=(1.1, 1.05, 0.9), spread=0.10, low=-0.8, lift=0.08, tip=0.0035, thick=0.016, **more):
    """A shrub: several stems from one root, leaves from near the ground to the top."""
    heap = lumps(p.rng, clumps, (0, height - half[1], 0), half, size, 0.85, low, 0.4)
    goals = fill(p.rng, heap, per)
    at, parent = [np.array([0, -0.08, 0])], [-1]
    for k in range(stems):
        d = heading(k * TAU / stems + p.rng.uniform(-0.4, 0.4), p.rng.uniform(0.7, 1.2))
        for j in range(3):
            parent.append(0 if j == 0 else len(at) - 1)
            at.append(np.array([0, 0.02, 0]) + d * (0.4 + j) * step * 0.9 + heading(k * TAU / stems) * spread * 0.3)
    b = Branches.grow(p.rng, at, goals, step, first=1, lift=lift, wobble=0.16)
    b.parent[:len(parent)] = parent
    b.soften(1)
    b.finish(tip, 2.3, None)
    b.r = np.minimum(b.r, thick)
    b.draw(p, bark, np.asarray(bark_c) * ONE, 0.9, 0, (3, 7))
    b.middle, b.half, b.bark, b.bark_c = np.array([0, height - half[1], 0]), np.asarray(half, float), bark, bark_c
    return b, dress(p, b, kinds, count, long, c, **{"back": 3, **more})


def flowers(p, b, count, size, c, petals=5, cup=0.5, wide=0.30, centre=None, top=0.35, tile="petal", bend=0.5):
    """Single flowers at the ends of twigs, looking outwards."""
    kinds = [leaf(tile, [wide * 0.6, wide], [0.35, 0.72], mid=False, bend=q, tip=wide * 0.4) for q in (bend, bend * 1.6)]
    out = np.linalg.norm((b.at - b.middle) / b.half, axis=1)
    ends = np.nonzero(b.ends & (out > 0.62) & (b.at[:, 1] > b.middle[1] - b.half[1] * (1 - top)))[0]
    for k in p.rng.choice(ends, min(count, len(ends)), replace=False):
        axis = unit(b.at[k] - b.middle + UP * 0.25 + p.rng.normal(0, 0.15, 3))
        q = b.at[k] + axis * size * 0.45
        x = unit(np.cross(axis, [0.2, 0.3, 0.9]))
        t = np.arange(petals) / petals * TAU + p.rng.uniform(0, 1)
        o = (x * np.cos(t)[:, None] + np.cross(axis, x) * np.sin(t)[:, None]) + axis * cup
        p.leaves(kinds, np.tile(q, (petals, 1)), o, axis, size, np.asarray(c) * p.rng.uniform(0.85, 1.1), b.sway[k], 0.04, b.phase[k], count=False)
        if centre is not None:
            p.tube("fruit", [q, q + axis * size * 0.95], [size * 0.02, size * 0.035], 4, np.asarray(centre) * 2, tile="plain", sway=b.sway[k], phase=b.phase[k], cap=True)


@plant("Hibiscus")
def _(p):
    """Wada mal: dark toothed leaves, red flowers with a long yellow brush."""
    b, _ = bush(p, 2.1, (0.85, 0.95, 0.85), 16, 0.40, 2300, [leaf("leaf", [0.30, 0.25], [0.28, 0.62], fold=0.2, bend=q) for q in (0.3, 0.8)], 0.095, (0.95, 1.05, 0.9), stems=6, droop=0.3, stalk=0.25)
    flowers(p, b, 15, 0.075, (1.0, 0.045, 0.035), cup=0.55, wide=0.36, centre=(0.75, 0.25, 0.08))


@plant("HibiscusHedge")
def _(p):
    """One metre of clipped hedge along x, 1.4 m high, to stand one beside the other."""
    for x in np.linspace(-0.45, 0.45, 7):
        q = p.rng.uniform(-0.05, 0.05)
        line = [[x, -0.1, q], [x + p.rng.normal(0, 0.03), 0.4, q + p.rng.normal(0, 0.04)], [x + p.rng.normal(0, 0.05), 1.15, q + p.rng.normal(0, 0.07)]]
        p.tube("bark_cracked", line, [0.013, 0.010, 0.005], 4, (1.1, 1.05, 0.9), 0.9, sway=[0, 0.05, 0.15], phase=0.5)
    n = 3400
    face = p.rng.random(n)
    at = np.stack([p.rng.uniform(-0.52, 0.52, n), 1.38 * p.rng.beta(1.6, 1.0, n), p.rng.uniform(-0.27, 0.27, n)], 1)
    side = np.where(face < 0.40, 1.0, -1.0)
    shell = face < 0.80
    at[shell, 2] = side[shell] * (0.27 + p.rng.normal(0, 0.022, int(shell.sum())))
    top = face > 0.86
    at[top, 1] = 1.36 + p.rng.normal(0, 0.03, int(top.sum()))
    at[:, 1] = np.maximum(at[:, 1], 0.05)
    out = np.where(top[:, None], UP, np.stack([np.zeros(n), np.zeros(n) + 0.25, np.where(shell, side, np.sign(at[:, 2]))], 1))
    go = unit(p.rng.normal(0, 0.8, (n, 3)) + out * 0.35 - UP * 0.25)
    sway = 0.02 + 0.13 * at[:, 1]
    c = np.array([0.95, 1.05, 0.9]) * p.rng.normal(1, 0.17, (n, 1)).clip(0.6, 1.6)
    c[at[:, 1] > 1.28] *= [1.35, 1.25, 1.1]
    p.leaves([leaf("leaf", [0.31, 0.26], [0.28, 0.62], mid=False, bend=q) for q in (0.2, 0.6)], at, go, out + p.rng.normal(0, 0.35, (n, 3)), p.rng.uniform(0.065, 0.10, n), c, sway, 0.05)
    petals = [leaf("petal", [0.2, 0.36], [0.35, 0.72], mid=False, bend=0.6, tip=0.15)]
    for k in range(3):
        q = np.array([p.rng.uniform(-0.4, 0.4), p.rng.uniform(0.75, 1.3), p.rng.choice([-0.31, 0.31])])
        axis = unit(np.array([0, 0.2, np.sign(q[2])]))
        t = np.arange(5) / 5 * TAU
        p.leaves(petals, np.tile(q, (5, 1)), np.stack([np.cos(t), np.sin(t), np.full(5, 0.5 * np.sign(q[2]))], 1), axis, 0.07, np.array([1.0, 0.045, 0.035]), 0.15, 0.03, 0.4, count=False)
        p.tube("fruit", [q, q + axis * 0.065], [0.002, 0.004], 4, np.array([1.5, 0.5, 0.16]), tile="plain", sway=0.15, phase=0.4, cap=True)


def croton(p, c, vary=0.2):
    b, _ = bush(p, 1.25, (0.42, 0.55, 0.42), 11, 0.24, 760, [leaf("croton", [0.15, 0.17, 0.10], [0.25, 0.58, 0.82], fold=0.3, bend=q) for q in (0.5, 1.0)], 0.19, c, stems=5, step=0.12, droop=0.05, along=0.7, out=0.75, old=0,
                vary=vary, low=-0.5, lift=0.25)
    return b


@plant("Croton")
def _(p):
    """Codiaeum, the painted shrub of front gardens: leathery leaves in yellow, green and red."""
    croton(p, (1.0, 1.15, 1.0))


@plant("CrotonRed")
def _(p):
    croton(p, (1.05, 0.42, 0.8), 0.3)


@plant("Ixora")
def _(p):
    """Rath mal: a tight round shrub under heads of small orange red flowers."""
    b, _ = bush(p, 1.05, (0.50, 0.52, 0.50), 14, 0.24, 1700, oval("leaf", 0.22), 0.085, (0.95, 1.0, 0.85), stems=6, step=0.11, droop=0.05, along=0.55, out=0.75, young=((1.7, 1.2, 0.8), 0.15))
    star = leaf("petal", [0.24], [0.6], mid=False)
    out = np.linalg.norm((b.at - b.middle) / b.half, axis=1)
    ends = np.nonzero(b.ends & (out > 0.7) & (b.at[:, 1] > 0.45))[0]
    for k in p.rng.choice(ends, min(20, len(ends)), replace=False):
        axis = unit(b.at[k] - b.middle + UP * 0.4)
        n = 26
        d = unit(p.rng.normal(0, 0.62, (n, 3)) + axis)
        at = b.at[k] + axis * 0.03 + d * 0.036
        x = unit(np.cross(d, [0.3, 0.2, 0.9]))
        t = np.tile(np.arange(4) / 4 * TAU, n)
        d4 = np.repeat(d, 4, 0)
        o = np.repeat(x, 4, 0) * np.cos(t)[:, None] + np.cross(d4, np.repeat(x, 4, 0)) * np.sin(t)[:, None] + d4 * 0.2
        p.leaves(star, np.repeat(at, 4, 0), o, d4, 0.0135, np.array([1.15, 0.17, 0.05]) * p.rng.uniform(0.85, 1.15), b.sway[k], 0.03, b.phase[k], count=False)


@plant("CurryLeaf")
def _(p):
    """Karapincha, beside every kitchen: thin stems, feather leaves of small dark leaflets."""
    one = leaf("leaf", [0.22], [0.42], mid=False)
    y = np.linspace(0.12, 0.92, 7)
    twig = merge([moved(one, s * 1.0, 0.25 * q, 0.20 * (1 - 0.3 * abs(q - 0.6)), (0, q, -0.18 * q * q), (q, 1)) for q in y for s in (1, -1)] + [moved(one, 0, 0.3, 0.19, (0, 0.96, -0.17), (0.9, 1))])
    bush(p, 2.4, (0.65, 0.95, 0.65), 12, 0.36, 520, twig, 0.27, (0.82, 0.92, 0.82), stems=3, step=0.16, thick=0.022, droop=0.35, along=0.5, out=0.8, low=-0.55, lift=0.15, wide=(0.95, 1.05), up=1.0)


@plant("Cassava")
def _(p):
    """Manyokka: thin knotted stems and leaves like open hands on red stalks."""
    fingers = [moved(leaf("leaf", [0.10, 0.13], [0.35, 0.65], mid=False, bend=0.45), a, 0.1, s, at=(0.1, 1)) for a, s in ((-1.9, 0.6), (-1.15, 0.85), (-0.55, 0.97), (0, 1), (0.55, 0.97), (1.15, 0.85), (1.9, 0.6))]
    hand = merge(fingers)
    for k in range(3):
        d = heading(k * 2.2 + 0.4, 1.35)
        h = p.rng.uniform(1.5, 2.1)
        u = np.linspace(0, 1, 16)
        line = heading(k * 2.2) * 0.05 + d * (h * u)[:, None] + heading(k * 2.2 + 1.2) * (0.06 * np.sin(u * 5))[:, None]
        line[0, 1] = -0.1
        p.tube("stem", line, np.interp(u, [0, 1], [0.017, 0.008]) * (1 + 0.14 * (np.arange(16) % 2)), 6, np.outer(np.interp(u, [0, 0.6, 1], [0.34, 0.32, 0.30]), [2.0, 1.75, 0.9]), tile="plain", sway=0.45 * u ** 2, phase=k / 3)
        n = 22
        for j in range(n):
            t = 0.42 + 0.58 * j / n
            q = np.array([np.interp(t, u, line[:, i]) for i in range(3)])
            o = heading(j * GOLDEN + k, np.interp(t, [0.42, 0.9, 1], [-0.15, 0.6, 1.1]))
            long = p.rng.uniform(0.16, 0.27) * np.interp(t, [0.42, 0.8, 1], [1, 1, 0.4])
            end = q + o * long
            s = 0.45 * t ** 2
            p.tube("stem", [q, end], [0.0035, 0.0025], 3, np.array([0.40, 0.09, 0.07]) * 2, tile="plain", sway=[s, s + 0.1], phase=k / 3)
            p.leaves(hand, [end], [unit(o * [1, 0, 1] - UP * p.rng.uniform(0.2, 0.7))], [UP + o * 0.3], p.rng.uniform(0.15, 0.21) * np.interp(t, [0.42, 0.9, 1], [1, 1, 0.5]),
                     (np.array([1.02, 1.12, 0.95]) * p.rng.uniform(0.85, 1.15))[None], s + 0.1, 0.12, k / 3)


@plant("WildBush")
def _(p):
    """What grows where nobody cuts: a loose heap of stems and soft leaves."""
    kinds = [leaf("leaf", [0.24, 0.20], [0.30, 0.62], mid=False, bend=q) for q in (0.3, 0.8)]
    bush(p, 1.35, (0.95, 0.70, 0.90), 20, 0.36, 3600, kinds, 0.125, (1.2, 1.25, 0.95), stems=8, spray=(8, 0.24), spread=0.35, droop=0.25, vary=0.2, old=0.03, low=-0.9)


@plant("Bougainvillea")
def _(p):
    """Over a wall that stands along x with its top at 1.7 m: the root behind it (-z), long arms that fall down the street side (+z), purple paper bracts."""
    blade = [leaf("leaf", [0.32, 0.26], [0.28, 0.6], mid=False, bend=q) for q in (0.2, 0.5)]
    bract = [leaf("petal", [0.36, 0.32], [0.3, 0.62], mid=False, bend=q) for q in (0.3, 0.7)]
    root = np.array([0, -0.1, -0.32])
    crown = np.array([0, 1.30, -0.26])
    for a in range(3):                                      # old stems, twisted round each other behind the wall
        u = np.linspace(0, 1, 9)
        line = root + (crown - root) * u[:, None] + heading(a * TAU / 3 + u * 5) * 0.035
        p.tube("bark_cracked", line, np.linspace(0.028, 0.016, 9), 6, 1.1, 0.8, sway=0.05 * u, phase=0.5)
    for k in range(26):
        side = p.rng.uniform(-1.25, 1.25)
        over = p.rng.uniform(0.25, 0.62)
        fall = p.rng.uniform(0.15, 1.05)
        high = p.rng.uniform(1.80, 2.35)
        way = np.array([crown - UP * 0.15, crown + [side * 0.12, 0.12, 0], [side * 0.65, high, -0.12], [side * 0.95, high - 0.02, over * 0.55], [side * 1.1, high - 0.25 - fall * 0.4, over], [side * 1.18, high - 0.3 - fall, over + 0.02]])
        u = np.linspace(0, 1, 18)
        line = np.stack([np.interp(u, np.linspace(0, 1, 6), way[:, i]) for i in range(3)], 1)
        for _ in range(3):
            line[1:-1] = (line[:-2] + line[2:] + 2 * line[1:-1]) / 4
        line[1:] += p.rng.normal(0, 0.012, (17, 3))
        phase = p.rng.random()
        sway = 0.45 * np.clip(u - 0.35, 0, 1) ** 1.2
        p.tube("bark_cracked", line, np.interp(u, [0, 0.4, 1], [0.014, 0.008, 0.002]), 4, 1.1, 0.8, sway=sway, phase=phase)
        n = 105
        t = 0.24 + 0.76 * p.rng.random(n) ** 0.85
        at = np.stack([np.interp(t, u, line[:, i]) for i in range(3)], 1) + p.rng.normal(0, 0.045, (n, 3))
        o = unit(p.rng.normal(0, 1, (n, 3)) + [0, 0.1, 0.45])
        paper = p.rng.random(n) < np.interp(t, [0.3, 0.55, 1], [0.0, 0.35, 0.62])
        s = np.interp(t, u, sway)
        p.leaves(blade, at[~paper], o[~paper], UP * 0.6 + [0, 0, 0.7] + p.rng.normal(0, 0.4, (int((~paper).sum()), 3)), p.rng.uniform(0.05, 0.08, int((~paper).sum())),
                 np.array([1.05, 1.15, 0.9]) * p.rng.uniform(0.75, 1.25, (int((~paper).sum()), 1)), s[~paper], 0.06, phase)
        q = np.nonzero(paper)[0]
        if len(q):
            a = np.tile(np.arange(3) * TAU / 3, len(q))
            axis = unit(np.repeat(o[q], 3, 0) + [0, 0.3, 0.4])
            x = unit(np.cross(axis, [0.2, 0.9, 0.3]))
            go = x * np.cos(a)[:, None] + np.cross(axis, x) * np.sin(a)[:, None] + axis * 0.7
            p.leaves(bract, np.repeat(at[q], 3, 0), go, axis, 0.043, np.array([0.80, 0.055, 0.36]) * np.repeat(p.rng.uniform(0.75, 1.25, (len(q), 1)), 3, 0), np.repeat(s[q], 3), 0.06, phase)


def arrow(tile="big"):
    """The leaf of a taro: a heart with two long ears."""
    return [leaf(tile, [0.36, 0.40, 0.30, 0.14], [0.10, 0.34, 0.62, 0.84], fold=0.18, bend=q, rake=[-0.26, -0.05, 0, 0]) for q in (0.4, 0.9)]


@plant("Habarala")
def _(p):
    """Alocasia, by every drain and kitchen well: great arrow leaves on thick stalks."""
    blades = arrow()
    for k in range(9):
        a = k / 8
        turn = k * GOLDEN
        rise = np.interp(a, [0, 1], [1.45, 0.75])
        long = np.interp(a, [0, 0.3, 1], [0.7, 1.05, 0.75]) * p.rng.uniform(0.85, 1.1)
        d, flat = heading(turn, rise), heading(turn)
        foot = flat * 0.05
        end = foot + d * long + flat * 0.10
        p.tube("stem", [foot - UP * 0.08, foot + d * long * 0.5, end], [0.026, 0.016, 0.009], 6, np.array([0.30, 0.42, 0.13]) * 2, tile="plain", sway=[0, 0.12, 0.35], phase=a)
        p.leaves(blades, [end], [unit(flat - UP * 0.75)], [UP * 0.8 + flat * 0.5], np.interp(a, [0, 0.3, 1], [0.42, 0.62, 0.5]), (np.array([0.98, 1.15, 0.95]) * p.rng.uniform(0.9, 1.12))[None], 0.35, 0.3, a)


def fern(p, at, fronds, long, c=(1.25, 1.35, 1.0), rise=(1.35, 0.45), bend=(1.0, 1.7), sway=0.05, pairs=15, wide=0.16):
    strip = [leaf("pinna", [], [], foot=0.12, tip=0.03, mid=False, bend=q) for q in (0.2, 0.7)]
    for k in range(fronds):
        a = k / max(fronds - 1, 1)
        turn = k * GOLDEN + p.rng.normal(0, 0.2)
        t = np.linspace(0, 1, 9)
        way = heading(turn, np.interp(a, [0, 1], rise) - np.interp(a, [0, 1], bend) * t ** 1.2)
        size = long * p.rng.uniform(0.75, 1.1)
        line = np.asarray(at) + np.concatenate([[np.zeros(3)], np.cumsum(way[1:] * size / 8, 0)])
        phase = p.rng.random()
        p.tube("stem", line, np.linspace(0.004, 0.001, 9), 3, np.array([0.24, 0.26, 0.09]) * 2, tile="plain", sway=sway + 0.3 * t, phase=phase)
        s = np.repeat(0.14 + 0.86 * (np.arange(pairs) + 0.5) / pairs, 2)
        hand = np.tile([1.0, -1.0], pairs)
        T = unit(np.stack([np.interp(s, t, way[:, i]) for i in range(3)], 1))
        S = np.array([-np.sin(turn), 0, np.cos(turn)])
        N = np.cross(S, T)
        N = np.where(N[:, 1:2] < 0, -N, N)
        p.leaves(strip, np.stack([np.interp(s, t, line[:, i]) for i in range(3)], 1), S * hand[:, None] + T * 0.35 - UP * 0.15, N, size * wide * 1.6 * np.interp(s, [0.14, 0.4, 1], [0.75, 1, 0.12]),
                 np.asarray(c) * p.rng.uniform(0.85, 1.15), sway + 0.3 * s, 0.06, phase, wide=1.1)


@plant("FernClump")
def _(p):
    fern(p, (0, 0, 0), 15, 0.62)


# ---------------------------------------------------------------- pots

def pot(p, kind, r, h, c):
    """Turned clay, a cement urn, a plastic pot or an old paint tin; soil a little below the rim."""
    line = dict(clay=[(0.68, 0), (0.98, 0.80), (1.0, 0.82), (1.08, 0.83), (1.08, 1.0), (0.96, 1.0), (0.93, 0.86)], cement=[(0.75, 0), (0.75, 0.10), (0.48, 0.18), (0.48, 0.25), (0.90, 0.55), (1.0, 0.82), (1.12, 0.94), (1.12, 1.0), (0.95, 1.0), (0.90, 0.88)],
                plastic=[(0.76, 0), (0.98, 0.90), (1.05, 0.91), (1.05, 1.0), (0.98, 1.0), (0.93, 0.88)], tin=[(1.0, 0), (1.0, 0.33), (1.02, 0.35), (1.0, 0.37), (1.0, 0.95), (1.02, 1.0), (0.97, 1.0), (0.97, 0.85)])[kind]
    q = np.array(line) * [r, h]
    n = 18
    a = np.arange(n + 1) / n * TAU
    seg = np.stack([q[:-1], q[1:]], 1)
    for s0, s1 in seg:                                      # each step its own normals: the edges of a pot are sharp
        v = np.concatenate([np.stack([np.cos(a) * s[0], np.full(n + 1, s[1]), np.sin(a) * s[0]], 1) for s in (s0, s1)])
        d = s1 - s0
        nn = unit(np.array([d[1], -d[0]]))
        nv = np.concatenate([np.stack([np.cos(a) * nn[0], np.full(n + 1, nn[1]), np.sin(a) * nn[0]], 1)] * 2)
        i = np.arange(n)
        f = np.concatenate([np.stack([i, i + 1, i + n + 2], 1), np.stack([i, i + n + 2, i + n + 1], 1)])
        g = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]])
        f = np.where(((g * nv[f[:, 0]]).sum(1) < 0)[:, None], f[:, ::-1], f)
        p.add("pot", v, f, nv, tile_uv("skin", np.tile(a / TAU, 2), np.repeat([s0[1] / h, s1[1] / h], n + 1)), np.asarray(c) * 2)
    y = q[-1][1]
    ring = np.stack([np.cos(a[:-1]) * q[-1][0], np.full(n, y), np.sin(a[:-1]) * q[-1][0]], 1)
    p.add("fruit", np.vstack([[0, y + 0.01, 0], ring]), [(0, (k + 1) % n + 1, k + 1) for k in range(n)], np.tile(UP, (n + 1, 1)),
          tile_uv("dry", 0.5 + np.r_[0, np.cos(a[:-1])] * 0.4, 0.5 + np.r_[0, np.sin(a[:-1])] * 0.4), 0.45)
    return y


CLAY, CEMENT, WHITE, BLACK = (0.40, 0.155, 0.075), (0.42, 0.40, 0.36), (0.72, 0.71, 0.67), (0.03, 0.03, 0.03)


@plant("PotAnthurium")
def _(p):
    """Glossy hearts, and red ones with a yellow finger."""
    y = pot(p, "clay", 0.13, 0.23, CLAY)
    heart = [leaf("heart", [0.33, 0.37, 0.22], [0.10, 0.36, 0.72], fold=0.15, bend=q, rake=[-0.18, -0.03, 0]) for q in (0.35, 0.8)]
    wax = [leaf("petal", [0.36, 0.40, 0.22], [0.10, 0.36, 0.72], fold=0.12, bend=q, rake=[-0.18, -0.03, 0]) for q in (0.2, 0.4)]
    for k in range(19):
        red = k % 4 == 3
        d = heading(k * GOLDEN, np.interp(k, [0, 18], [1.35, 0.45]) + (0.15 if red else 0))
        end = np.array([0, y, 0]) + d * p.rng.uniform(0.22, 0.36) * (1.2 if red else 1)
        p.tube("stem", [[0, y, 0] + heading(k * GOLDEN) * 0.02, end], [0.004, 0.003], 4, STALK, tile="plain", sway=[0.02, 0.25], phase=k / 19)
        flat = heading(k * GOLDEN)
        p.leaves(wax if red else heart, [end], [unit(flat - UP * (0.1 if red else 0.55))], [UP + flat * (0.9 if red else 0.4)], 0.085 if red else p.rng.uniform(0.14, 0.20), (np.array([0.78, 0.03, 0.03]) if red else np.array([0.85, 1.0, 0.9]))[None], 0.25, 0.1, k / 19)
        if red:
            p.tube("fruit", [end, end + unit(flat * 0.6 + UP * 0.8) * 0.055], [0.005, 0.002], 5, np.array([0.80, 0.55, 0.12]) * 2, tile="plain", sway=0.26, phase=k / 19, cap=True)


@plant("PotFern")
def _(p):
    y = pot(p, "cement", 0.17, 0.32, CEMENT)
    fern(p, (0, y, 0), 26, 0.50, rise=(1.3, 0.55), bend=(1.4, 2.3), pairs=16, wide=0.10)


@plant("PotCroton")
def _(p):
    y = pot(p, "clay", 0.16, 0.28, CLAY)
    kinds = [leaf("croton", [0.13, 0.15, 0.09], [0.25, 0.58, 0.82], fold=0.3, bend=q) for q in (0.5, 1.1)]
    for k in range(4):
        d = heading(k * 1.6, 1.25)
        top = np.array([0, y, 0]) + d * p.rng.uniform(0.32, 0.5)
        p.tube("stem", [[0, y - 0.02, 0], top], [0.008, 0.005], 5, np.array([0.28, 0.22, 0.14]) * 2, tile="plain", sway=[0.01, 0.2], phase=k / 4)
        n = 17
        t = np.linspace(0.25, 1, n)
        o = heading(np.arange(n) * GOLDEN + k, np.interp(t, [0.25, 1], [0.05, 1.0]))
        p.leaves(kinds, np.array([0, y, 0]) * (1 - t[:, None]) + top * t[:, None], o, UP + o * 0.2, p.rng.uniform(0.15, 0.22, n), np.array([1.0, 1.1, 1.0]) * p.rng.uniform(0.75, 1.25, (n, 1)), 0.2 * t, 0.12, k / 4)


@plant("PotPalm")
def _(p):
    """A small feather palm with several thin stems, by the front door."""
    y = pot(p, "plastic", 0.19, 0.30, BLACK)
    blades = [leaf("palm", [0.030, 0.026], [0.25, 0.66], fold=-0.3, bend=q) for q in (0.3, 0.7)]
    for k in range(13):
        turn = k * GOLDEN
        frond(p, np.array([0, y, 0]) + heading(turn) * 0.05, turn, np.interp(k, [0, 12], [1.45, 0.95]), p.rng.uniform(0.8, 1.2), np.interp(k, [0, 12], [0.6, 1.4]), 22, 0.27, blades, c=np.array([1.15, 1.12, 0.95]),
              v=0.45, droop=0.15, bare=0.32, rib=0.006, rib_c=(0.42, 0.40, 0.10), sway=(0.02, 0.5), flutter=0.1)


@plant("PotSnake")
def _(p):
    """Sansevieria in a paint tin, as in front of tea stalls."""
    y = pot(p, "tin", 0.115, 0.23, WHITE)
    for k in range(15):
        d = heading(k * GOLDEN, p.rng.uniform(1.25, 1.5))
        q = leaf("blade", [0.052, 0.058, 0.040], [0.15, 0.5, 0.82], fold=0.45, bend=0.12, foot=0.035, twist=p.rng.uniform(-0.7, 0.7))
        at = np.array([0, y - 0.01, 0]) + heading(k * GOLDEN) * 0.055 * np.sqrt(k / 15)
        p.leaves(q, [at], [d], [heading(p.rng.uniform(0, TAU))], p.rng.uniform(0.35, 0.62), np.array([[0.75, 0.80, 1.1]]) * p.rng.uniform(0.8, 1.15), 0.0, 0.10, k / 15, wide=1.0)


# ---------------------------------------------------------------- weeds and grass

def tuft(p, n, radius, long, kinds, lean, c=(1, 1, 1), vary=0.18, dry=0.06, power=0.6, sway=0.55, at=None):
    """Blades from the ground, the outer ones lower. A patch grows closer in its middle."""
    a = p.rng.uniform(0, TAU, n)
    r = radius * p.rng.random(n) ** power
    foot = np.stack([np.cos(a) * r, np.full(n, -0.01), np.sin(a) * r], 1) + (0 if at is None else np.asarray(at, float))
    b = a + p.rng.normal(0, 0.9, n)
    o = heading(b)
    tilt = p.rng.uniform(lean[0], lean[1], n) * (0.45 + 0.55 * r / max(radius, 1e-6))
    size = p.rng.uniform(long[0], long[1], n) * (1.12 - 0.35 * r / max(radius, 1e-6))
    colour = np.asarray(c) * p.rng.normal(1, vary, (n, 1)).clip(0.55, 1.6)
    old = p.rng.random(n) < dry
    colour[old] = np.array([2.9, 1.75, 2.2]) * p.rng.uniform(0.6, 1.1, (int(old.sum()), 1))
    p.leaves(kinds, foot, UP * np.cos(tilt)[:, None] + o * np.sin(tilt)[:, None], -o + UP * 0.15, size, colour, 0.0, sway * size / long[1], None)
    return foot, o, tilt, size


BLADE2 = [leaf("blade", [0.022], [0.35], mid=False)]
BLADE4 = [leaf("blade", [0.017, 0.013], [0.25, 0.65], mid=False, bend=q) for q in (0.5, 1.1, 1.7)]


@plant("GrassShort")
def _(p):
    """A mat half a metre wide, as cattle and feet leave it."""
    tuft(p, 150, 0.30, (0.045, 0.11), [leaf("blade", [0.035], [0.35], mid=False)], (0.1, 0.9), c=(0.95, 1.0, 0.85))


@plant("GrassMid")
def _(p):
    tuft(p, 95, 0.24, (0.14, 0.30), BLADE4, (0.05, 0.65), c=(0.95, 1.02, 0.85))


@plant("GrassTall")
def _(p):
    """Up to the knee, with thin seed heads."""
    tuft(p, 70, 0.17, (0.35, 0.72), BLADE4, (0.03, 0.50), c=(0.95, 1.0, 0.85), dry=0.12)
    seed = leaf("blade", [0.035], [0.4], mid=False)
    for k in range(7):
        o = heading(p.rng.uniform(0, TAU), 1.35)
        q = heading(p.rng.uniform(0, TAU)) * 0.08
        h = p.rng.uniform(0.6, 0.85)
        p.tube("stem", [q, q + o * h], [0.0016, 0.0009], 3, np.array([0.36, 0.33, 0.13]) * 2, tile="plain", sway=[0, 0.6], phase=k / 7)
        n = 10
        t = np.linspace(0.78, 1, n)
        p.leaves(seed, q + o * (h * t)[:, None], unit(o + heading(np.arange(n) * 2.4) * 0.45), UP, 0.035, np.array([1.9, 1.35, 1.6]), 0.55, 0.05, k / 7, count=False)


@plant("GuineaGrass")
def _(p):
    """Panicum maximum, the high grass on the edges of paddies and empty plots: a head higher than a child."""
    kinds = [leaf("blade", [0.013, 0.014, 0.008], [0.2, 0.5, 0.8], fold=0.35, bend=q) for q in (0.6, 1.3, 2.0)]
    tuft(p, 170, 0.30, (0.75, 1.55), kinds, (0.05, 0.62), c=(0.98, 1.05, 0.9), dry=0.10, sway=0.75)
    seed = leaf("blade", [0.030], [0.4], mid=False)
    for k in range(9):
        turn = p.rng.uniform(0, TAU)
        o, q, h = heading(turn, p.rng.uniform(1.2, 1.45)), heading(turn) * 0.14, p.rng.uniform(1.45, 2.0)
        p.tube("stem", [q, q + o * h * 0.5, q + o * h + heading(turn) * 0.08], [0.004, 0.003, 0.0012], 4, np.array([0.34, 0.36, 0.14]) * 2, tile="plain", sway=[0, 0.25, 0.8], phase=k / 9)
        n = 34
        t = np.linspace(0.80, 1, n)
        go = unit(o * 0.7 + heading(np.arange(n) * GOLDEN) * 0.8)
        p.leaves(seed, q + o * (h * t)[:, None] + heading(turn) * 0.07 * ((t - 0.5) * 2)[:, None], go, UP, p.rng.uniform(0.05, 0.16, n), np.array([1.6, 1.2, 1.7]) * p.rng.uniform(0.8, 1.2, (n, 1)), 0.75, 0.08, k / 9, wide=0.6, count=False)


@plant("WeedBroad")
def _(p):
    """Low broad leaves at the foot of walls and beside drains."""
    kinds = oval("leaf", 0.27)
    for k in range(9):
        turn, h = p.rng.uniform(0, TAU), p.rng.uniform(0.10, 0.28)
        foot = heading(turn) * 0.17 * p.rng.random() ** 0.5
        top = foot + heading(turn, 1.2) * h
        p.tube("stem", [foot - UP * 0.02, top], [0.003, 0.002], 3, STALK * 0.9, tile="plain", sway=[0, 0.3], phase=k / 9)
        n = 9
        t = np.linspace(0.2, 1, n)
        o = heading(np.arange(n) * GOLDEN * 1.0 + k, np.interp(t, [0.2, 1], [0.05, 0.75]))
        p.leaves(kinds, foot + (top - foot) * t[:, None], o, UP + o * 0.1, p.rng.uniform(0.045, 0.085, n) * np.interp(t, [0.2, 0.7, 1], [1.1, 1, 0.55]), np.array([1.08, 1.2, 0.95]) * p.rng.uniform(0.8, 1.2, (n, 1)), 0.3 * t, 0.1, k / 9)


@plant("WeedTall")
def _(p):
    """Thin weeds of 60 cm with small yellow and white flowers."""
    kinds = lance("leaf", 0.19)
    petals = leaf("petal", [0.24], [0.6], mid=False, tip=0.12)
    for k in range(8):
        turn, h = k * GOLDEN, p.rng.uniform(0.35, 0.68)
        foot = heading(turn) * 0.13 * np.sqrt(k / 8)
        top = foot + heading(turn, p.rng.uniform(1.2, 1.5)) * h
        p.tube("stem", [foot - UP * 0.02, (foot + top) / 2 + heading(turn + 1) * 0.01, top], [0.004, 0.003, 0.0015], 4, STALK * [1.1, 0.9, 0.9], tile="plain", sway=[0, 0.12, 0.45], phase=k / 8)
        n = 15
        t = np.linspace(0.12, 0.96, n)
        o = heading(np.arange(n) * GOLDEN + k, 0.35)
        p.leaves(kinds, foot + (top - foot) * t[:, None], o, UP + o * 0.1, p.rng.uniform(0.07, 0.12, n) * (1.15 - 0.7 * t), np.array([1.08, 1.15, 0.95]) * p.rng.uniform(0.8, 1.2, (n, 1)), 0.45 * t ** 2, 0.1, k / 8)
        a = np.arange(8) / 8 * TAU
        c = np.array([1.25, 0.85, 0.04] if k % 3 else [1.25, 1.25, 1.2])
        p.leaves(petals, np.tile(top, (8, 1)), heading(a, 0.25), UP, 0.013, c, 0.45, 0.02, k / 8, count=False)
        p.ball("fruit", top + UP * 0.002, 0.004, np.array([0.70, 0.40, 0.03]) * 2, squash=0.6, sway=0.45, phase=k / 8, rings=3, sides=5)


@plant("Mimosa")
def _(p):
    """Nidikumba, the plant that sleeps when touched: creeping stems, feather leaves, pink balls."""
    strip = leaf("pinna", [], [], foot=0.13, tip=0.11, mid=False, bend=0.2)
    hand = merge([moved(strip, a, 0.1, 1.0) for a in (-0.6, -0.2, 0.2, 0.6)])
    hair = leaf("petal", [0.05], [0.5], mid=False)
    for k in range(9):
        turn = k * GOLDEN
        u = np.linspace(0, 1, 8)
        line = heading(turn) * (0.42 * u)[:, None] + heading(turn + 1.4) * (0.05 * np.sin(u * 4))[:, None] + UP * (0.03 + 0.09 * np.sin(u * 2.6))[:, None]
        line[0, 1] = -0.02
        p.tube("stem", line, np.linspace(0.003, 0.0015, 8), 4, np.array([0.33, 0.14, 0.09]) * 2, tile="plain", sway=0.15 * u, phase=k / 9)
        n = 13
        t = np.linspace(0.1, 1, n)
        o = heading(turn + np.tile([1.1, -1.1], n)[:n] + p.rng.normal(0, 0.2, n), 0.45)
        at = np.stack([np.interp(t, u, line[:, i]) for i in range(3)], 1)
        p.leaves(hand, at + o * 0.03, o, UP, p.rng.uniform(0.045, 0.065, n), np.array([1.15, 1.2, 1.0]) * p.rng.uniform(0.85, 1.15, (n, 1)), 0.15 * t, 0.1, k / 9)
        if k % 2 == 0:
            q = at[-3] + UP * 0.05
            p.tube("stem", [at[-3], q], [0.001, 0.001], 3, STALK, tile="plain", sway=0.15, phase=k / 9)
            d = unit(p.rng.normal(size=(34, 3)))
            p.leaves(hair, np.tile(q, (34, 1)), d, UP, 0.010, np.array([1.05, 0.36, 0.72]), 0.17, 0.02, k / 9, wide=1.6, count=False)


# ---------------------------------------------------------------- paddies

ROWS, GAP = 20, 0.20                                        # hills in a square of 4 m


def rice(p, blades, long, lean, kinds, c, dry, heads=0, vary=0.12):
    x, z = np.meshgrid((np.arange(ROWS) + 0.5) * GAP - 2, (np.arange(ROWS) + 0.5) * GAP - 2)
    hills = np.stack([x.ravel(), np.zeros(ROWS * ROWS), z.ravel()], 1) + p.rng.normal(0, 0.012, (ROWS * ROWS, 3)) * [1, 0, 1]
    n = len(hills)
    size = p.rng.normal(1, 0.10, n).clip(0.7, 1.25)
    k = np.repeat(np.arange(n), blades)
    a = p.rng.uniform(0, TAU, len(k))
    tilt = p.rng.uniform(lean[0], lean[1], len(k))
    o = heading(a)
    foot = hills[k] + o * 0.018 - UP * 0.05
    tone = p.rng.normal(1, 0.06, n)[k] * p.rng.normal(1, vary, len(k))
    colour = np.asarray(c) * tone[:, None]
    old = p.rng.random(len(k)) < dry
    colour[old] = np.array([3.0, 1.75, 2.0]) * tone[old][:, None]
    s = p.rng.uniform(long[0], long[1], len(k)) * size[k]
    p.leaves(kinds, foot, UP * np.cos(tilt)[:, None] + o * np.sin(tilt)[:, None], -o, s, colour, 0.0, 0.8, p.rng.random(n)[k])
    if heads:
        k = np.repeat(np.arange(n), heads)
        a = p.rng.uniform(0, TAU, len(k))
        o = heading(a)
        tilt = p.rng.uniform(0.05, 0.35, len(k))
        d = UP * np.cos(tilt)[:, None] + o * np.sin(tilt)[:, None]
        h, phase = p.rng.uniform(0.50, 0.66, len(k)) * size[k], p.rng.random(n)[k]
        straw = leaf("petal", [], [], foot=0.004, tip=0.003, mid=False)
        p.leaves(straw, hills[k], d, -o, h, np.array([0.36, 0.33, 0.11]), 0.0, 0.7, phase)
        ear = [leaf("petal", [0.085, 0.070], [0.30, 0.68], mid=False, foot=0.02, bend=q) for q in (1.4, 2.2)]
        p.leaves(ear, hills[k] + d * h[:, None], d, -o, p.rng.uniform(0.17, 0.25, len(k)), np.array([0.52, 0.41, 0.14]) * p.rng.uniform(0.8, 1.15, (len(k), 1)), 0.7, 0.2, phase)


@plant("RiceYoung")
def _(p):
    """A few weeks after planting: thin green hills over water. All rice is a square of 4 m with its rows along x."""
    rice(p, 8, (0.16, 0.32), (0.05, 0.55), [leaf("blade", [0.017], [0.35], mid=False, bend=0.0), BLADE4[0]], (1.35, 1.45, 0.9), 0.0)


@plant("RiceGreen")
def _(p):
    rice(p, 15, (0.45, 0.78), (0.04, 0.42), [leaf("blade", [0.011, 0.009], [0.25, 0.65], mid=False, bend=q) for q in (0.3, 0.8)], (1.05, 1.22, 0.8), 0.02)


@plant("RiceRipe")
def _(p):
    """Ready to cut: yellow, bent under the ears."""
    rice(p, 12, (0.48, 0.75), (0.05, 0.60), [leaf("blade", [0.011, 0.009], [0.25, 0.65], mid=False, bend=q) for q in (0.6, 1.3)], (2.4, 1.65, 1.05), 0.35, heads=4)


# ---------------------------------------------------------------- water

def pad(cut=0.10, dish=0.10, n=14, wave=0.03):
    """A round leaf held by its middle. cut: how wide it is open from the edge to the middle. dish: how deep it is."""
    a = np.linspace(cut, TAU - cut, n + 1) + np.pi / 2
    w = wave * np.sin(a * 5 + 1)
    inner = np.stack([np.cos(a) * 0.5, np.sin(a) * 0.5, np.full(n + 1, -dish * 0.6)], 1)
    outer = np.stack([np.cos(a), np.sin(a), w], 1)
    v = np.vstack([[0, 0, -dish], inner, outer])
    i = np.arange(n)
    f = np.concatenate([np.stack([np.zeros(n, int), i + 1, i + 2], 1), np.stack([i + 1, i + n + 2, i + n + 3], 1), np.stack([i + 1, i + n + 3, i + 2], 1)])
    return Leaf(v, f, tile_uv("round", 0.5 + v[:, 0] * 0.49, 0.5 + v[:, 1] * 0.49), np.r_[0.5, np.full(n + 1, 0.7), np.full(n + 1, 1.0)])


def lotus_flower(p, at, axis, size, c, open_=1.0, sway=0.3, phase=0.5):
    petal = [leaf("petal", [0.17, 0.27, 0.17], [0.25, 0.58, 0.85], fold=0.35, bend=q) for q in (-0.7, -0.4)]
    x = unit(np.cross(axis, [0.2, 0.3, 0.9]))
    for ring, (count, lift) in enumerate(((8, 0.35), (7, 0.8), (5, 1.4))):
        t = np.arange(count) / count * TAU + ring * 0.4
        o = (x * np.cos(t)[:, None] + np.cross(axis, x) * np.sin(t)[:, None]) + axis * (lift + (1 - open_) * 2.5)
        p.leaves(petal, at + unit(o) * 0.01, o, axis - o * 0.2, size * (1 - 0.08 * ring), np.asarray(c) * (1 + 0.1 * ring), sway, 0.03, phase, count=False)
    if open_ > 0.5:
        p.tube("fruit", [at, at + axis * size * 0.32], [size * 0.10, size * 0.17], 9, np.array([0.55, 0.50, 0.08]) * 2, tile="plain", sway=sway, phase=phase, cap=True)


@plant("Lotus")
def _(p):
    """Nelum: great pads above the water on rough stalks, some afloat, pink flowers that stand higher still."""
    high, low = [pad(0, d, wave=0.06) for d in (0.10, 0.22)], pad(0, 0.02, wave=0.015)
    for k in range(11):
        r = 0.95 * np.sqrt((k + 0.4) / 11)
        q = heading(k * GOLDEN) * r
        h = p.rng.uniform(0.28, 0.75)
        end = q + UP * h + heading(p.rng.uniform(0, TAU)) * 0.06
        p.tube("stem", [q - UP * 0.35, end], [0.006, 0.005], 4, np.array([0.30, 0.36, 0.14]) * 2, tile="plain", sway=[0, 0.4], phase=k / 11)
        p.leaves(high, [end + UP * 0.02], [heading(p.rng.uniform(0, TAU))], [UP + p.rng.normal(0, 0.22, 3)], p.rng.uniform(0.19, 0.30), np.array([[0.90, 1.12, 1.15]]) * p.rng.uniform(0.85, 1.15), 0.4, 0.05, k / 11)
    for k in range(7):
        q = heading(k * GOLDEN + 1.0) * (0.35 + 0.95 * np.sqrt((k + 0.5) / 7))
        p.leaves(low, [q + UP * (0.008 + 0.003 * k)], [heading(p.rng.uniform(0, TAU))], [UP], p.rng.uniform(0.16, 0.26), np.array([[1.0, 1.15, 1.0]]) * p.rng.uniform(0.8, 1.1), 0.0, 0.02, k / 7)
    for k, open_ in enumerate((1.0, 0.8, 0.12)):
        q = heading(k * 2.3 + 0.5) * 0.55
        end = q + UP * (0.80 + 0.08 * k)
        p.tube("stem", [q - UP * 0.35, end], [0.005, 0.005], 4, np.array([0.30, 0.36, 0.14]) * 2, tile="plain", sway=[0, 0.5], phase=k / 3)
        lotus_flower(p, end, UP, 0.115, (1.15, 0.52, 0.68), open_, 0.5, k / 3)


@plant("LilyPads")
def _(p):
    """Manel and olu: split pads flat on the water, star flowers in pale blue and white."""
    flat = pad(0.13, 0.01, wave=0.012)
    for k in range(17):
        q = heading(k * GOLDEN) * (1.0 * np.sqrt((k + 0.3) / 17))
        red = p.rng.random() < 0.25
        p.leaves(flat, [q + UP * (0.006 + 0.0025 * (k % 5))], [heading(k * GOLDEN)], [UP + p.rng.normal(0, 0.015, 3)], p.rng.uniform(0.085, 0.15), np.array([[1.4, 0.85, 1.0] if red else [1.02, 1.1, 0.9]]) * p.rng.uniform(0.85, 1.15), 0.0, 0.02, k / 17)
    for k in range(3):
        q = heading(k * 2.1 + 0.3) * 0.5 + UP * 0.10
        p.tube("stem", [q - UP * 0.3, q], [0.003, 0.003], 4, np.array([0.30, 0.22, 0.14]) * 2, tile="plain", sway=[0, 0.1], phase=k / 3)
        star = leaf("petal", [0.15], [0.45], fold=0.3, bend=-0.3)
        for ring in range(2):
            t = np.arange(7) / 7 * TAU + ring * 0.45
            p.leaves(star, np.tile(q, (7, 1)), heading(t, 0.45 + 0.5 * ring), UP, 0.062, np.array([0.62, 0.68, 1.30] if k else [1.3, 1.3, 1.28]), 0.1, 0.02, k / 3, count=False)
        p.ball("fruit", q + UP * 0.012, 0.011, np.array([0.75, 0.50, 0.04]) * 2, sway=0.1, phase=k / 3, rings=3, sides=6)


@plant("WaterHyacinth")
def _(p):
    """Japan jabara, which closes canals: tight rosettes of shining round leaves on swollen stalks, pale purple spikes."""
    blade = [leaf("round", [0.40, 0.47, 0.30], [0.16, 0.48, 0.82], fold=0.3, bend=q, v0=0.25, v1=0.75) for q in (-0.3, 0.3)]
    for k in range(20):
        mid = heading(k * GOLDEN) * (0.62 * np.sqrt((k + 0.3) / 20)) + UP * p.rng.uniform(-0.01, 0.02)
        size = p.rng.uniform(0.75, 1.2)
        n = 8
        for j in range(n):
            a = j / (n - 1)
            d = heading(j * GOLDEN + k, np.interp(a, [0, 1], [1.4, 0.45]))
            long = 0.17 * size * np.interp(a, [0, 1], [1.15, 0.75])
            end = mid + d * long
            u = np.array([0, 0.25, 0.5, 1.0])
            p.tube("stem", mid + d * (long * u)[:, None], np.array([0.007, 0.014, 0.011, 0.004]) * size, 6, np.array([0.30, 0.42, 0.10]) * 2, tile="plain", sway=0.12 * u, phase=k / 20)
            p.leaves(blade, [end], [d * 0.8 + UP * 0.25], [UP * 0.7 - d * 0.5], 0.10 * size * p.rng.uniform(0.85, 1.15), np.array([[0.82, 1.15, 0.75]]) * p.rng.uniform(0.82, 1.18), 0.12, 0.06, k / 20)
        if k % 6 == 1:
            top = mid + UP * 0.30 * size
            p.tube("stem", [mid, top], [0.004, 0.003], 4, np.array([0.30, 0.40, 0.12]) * 2, tile="plain", sway=[0, 0.25], phase=k / 20)
            petals = leaf("petal", [0.30, 0.28], [0.35, 0.65], mid=False, bend=0.5)
            m = 42
            t = np.repeat(np.linspace(0.62, 1.05, m // 6), 6)
            o = heading(np.arange(m) * TAU / 6 + t * 9, 0.35)
            p.leaves(petals, mid + (top - mid) * t[:, None] + o * 0.008, o, UP, 0.030, np.array([0.78, 0.55, 1.15]) * p.rng.uniform(0.9, 1.1, (m, 1)), 0.25, 0.03, k / 20, count=False)


@plant("Reeds")
def _(p):
    """Typha, hambu pan: stiff upright blades in shallow water, brown clubs."""
    kinds = [leaf("blade", [0.0075, 0.0085, 0.006], [0.2, 0.5, 0.8], fold=0.4, bend=q, foot=0.006) for q in (0.15, 0.5, 1.0)]
    tuft(p, 105, 0.42, (1.15, 2.05), kinds, (0.02, 0.24), c=(0.92, 1.05, 0.95), dry=0.09, sway=0.7)
    for k in range(6):
        q = heading(k * GOLDEN) * 0.32 * np.sqrt(k / 6)
        o, h = heading(p.rng.uniform(0, TAU), 1.48), p.rng.uniform(1.55, 1.95)
        p.tube("stem", [q - UP * 0.1, q + o * h], [0.005, 0.003], 4, np.array([0.34, 0.36, 0.14]) * 2, tile="plain", sway=[0, 0.65], phase=k / 6)
        u = np.array([0, 0.04, 0.5, 0.96, 1.0])
        p.tube("fruit", q + o * (h * 0.86 + 0.17 * u)[:, None], np.array([0.003, 0.012, 0.0135, 0.012, 0.003]), 8, np.array([0.16, 0.075, 0.035]) * 2, tile="skin", sway=0.62, phase=k / 6)


# ---------------------------------------------------------------- on walls and roofs

@plant("WallFig")
def _(p):
    """A young bo tree that a bird has sown on a wall or in a gutter."""
    heart = [leaf("heart", [0.31, 0.36, 0.20, 0.035], [0.10, 0.30, 0.56, 0.74], fold=0.15, bend=q, rake=[-0.10, -0.03, 0, 0]) for q in (0.3, 0.7)]
    for k in range(3):
        d = heading(k * 2.2, [1.4, 0.9, 1.05][k])
        h = (0.52, 0.32, 0.38)[k]
        u = np.linspace(0, 1, 6)
        line = d * (h * u)[:, None] + UP * (0.10 * u ** 2)[:, None]
        p.tube("bark_smooth", line, np.linspace(0.009, 0.003, 6), 5, (1.1, 1.0, 0.9), 0.6, sway=0.4 * u ** 1.5, phase=k / 3)
        n = 10
        t = np.linspace(0.25, 1, n)
        o = heading(np.arange(n) * GOLDEN + k, 0.3)
        at = np.stack([np.interp(t, u, line[:, i]) for i in range(3)], 1)
        p.leaves(heart, at + o * 0.03, o * 0.8 - UP * 0.4, UP + o * 0.4, p.rng.uniform(0.07, 0.12, n), np.array([1.2, 1.3, 1.0]) * p.rng.uniform(0.8, 1.2, (n, 1)), 0.4 * t, 0.2, k / 3)
    for k in range(6):                                      # roots that run down the face of the wall
        x = p.rng.uniform(-0.05, 0.05)
        u = np.linspace(0, 1, 5)
        p.tube("bark_smooth", np.stack([x + p.rng.uniform(-0.2, 0.2) * u, -0.5 * u * p.rng.uniform(0.4, 1), 0.006 + 0.0 * u], 1), np.linspace(0.006, 0.0015, 5), 4, (1.0, 0.95, 0.85), 0.6)


@plant("WallFern")
def _(p):
    """Small ferns and cushions of moss in a joint."""
    for k in range(4):
        fern(p, (p.rng.uniform(-0.12, 0.12), 0, p.rng.uniform(-0.02, 0.03)), 6, p.rng.uniform(0.10, 0.19), rise=(1.2, 0.2), bend=(0.9, 1.6), sway=0.0, pairs=8, wide=0.17)
    for k in range(9):
        p.ball("fruit", [p.rng.uniform(-0.2, 0.2), 0.0, p.rng.uniform(-0.04, 0.05)], p.rng.uniform(0.012, 0.028), np.array([0.10, 0.15, 0.025]) * 2 * p.rng.uniform(0.7, 1.3), squash=0.5, rings=4, sides=8, bump=0.12)


# ---------------------------------------------------------------- on the ground

def litter(p, n, radius, kinds, long, green=0.12, yellow=0.25):
    a, r = p.rng.uniform(0, TAU, n), radius * np.sqrt(p.rng.random(n))
    at = np.stack([np.cos(a) * r, p.rng.uniform(0.004, 0.022, n), np.sin(a) * r], 1)
    roll = p.rng.random(n)
    for lo, hi, tile, c in ((0, green, "leaf", (1.0, 1.0, 1.0)), (green, green + yellow, "leaf", (4.6, 2.35, 1.3)), (green + yellow, 2, "dry", (1.0, 1.0, 1.0))):
        k = np.nonzero((roll >= lo) & (roll < hi))[0]
        if len(k):
            p.leaves(kinds(tile), at[k], heading(p.rng.uniform(0, TAU, len(k)), p.rng.uniform(-0.05, 0.12, len(k))), UP + p.rng.normal(0, 0.22, (len(k), 3)), p.rng.uniform(long[0], long[1], len(k)), np.asarray(c) * p.rng.uniform(0.65, 1.25, (len(k), 1)), 0, 0, None)


@plant("LeavesFallen")
def _(p):
    """Leaves of a mango or a wild tree, on a round of 1.6 m."""
    litter(p, 95, 0.8, lambda t: [leaf(t, [0.15, 0.14], [0.28, 0.62], fold=f, bend=q) for f, q in ((0.5, -0.5), (0.25, 0.3), (0.9, -1.0))], (0.09, 0.19))


@plant("LeavesJak")
def _(p):
    """The large leaves under jak and breadfruit, many of them orange yellow."""
    litter(p, 60, 0.8, lambda t: [leaf(t, [0.21, 0.26], [0.26, 0.62], fold=f, bend=q) for f, q in ((0.4, -0.4), (0.2, 0.3), (0.8, -0.9))], (0.14, 0.23), 0.05, 0.38)


@plant("FrondFallen")
def _(p):
    """A dead coconut frond as it came down."""
    dead = [leaf("drypalm", [0.018, 0.012], [0.2, 0.6], fold=-0.8, bend=b, twist=w) for b, w in ((0.1, 0.5), (0.3, -0.7))]
    frond(p, (0, 0.05, -2.1), np.pi / 2, 0.02, 4.3, 0.03, 70, 0.85, dead, c=DRY, v=-0.03, droop=0.03, rib=0.022, rib_c=(0.27, 0.18, 0.10), keep=0.85, ragged=0.25, sway=(0, 0), flutter=0, angle=(62, 20))
    for v, *_ in p.slots["leaf"]:
        v[:, 1] = np.maximum(v[:, 1], 0.004 + 0.02 * p.rng.random(len(v)))


@plant("CoconutFallen")
def _(p):
    p.ball("fruit", (0, 0.10, 0), 0.10, np.array([0.21, 0.125, 0.06]) * 2, squash=1.25, rings=9, sides=12, bump=0.02, axis=(1, 0.15, 0.2))


@plant("Husks")
def _(p):
    """Halves of coconut husks, thrown in a heap or laid round a tree."""
    for k in range(13):
        r = 0.42 * np.sqrt((k + 0.4) / 13)
        q = heading(k * GOLDEN) * r + UP * (0.05 + 0.10 * (1 - r / 0.42))
        size = p.rng.uniform(0.075, 0.10)
        a = np.linspace(0, np.pi, 7)
        b = np.linspace(0, np.pi, 6)
        x, y = unit(heading(p.rng.uniform(0, TAU), p.rng.uniform(-0.5, 0.5))), unit(UP + p.rng.normal(0, 0.55, 3))
        y = unit(y - x * (x @ y)) * (1 if p.rng.random() < 0.55 else -1)
        z = np.cross(x, y)
        for shell, tone, flip in ((1.0, (0.22, 0.14, 0.075), 1), (0.62, (0.38, 0.26, 0.15), -1)):
            v = q + (x * (np.cos(a)[:, None, None] * 1.3) + y * -(np.sin(a)[:, None, None] * np.sin(b)[None, :, None]) + z * (np.sin(a)[:, None, None] * np.cos(b)[None, :, None])) * size * shell
            n = unit(v - q) * flip
            i, j = np.meshgrid(np.arange(6), np.arange(5), indexing="ij")
            m = (i * 6 + j).ravel()
            f = np.concatenate([np.stack([m, m + 1, m + 7], 1), np.stack([m, m + 7, m + 6], 1)])
            fv = v.reshape(-1, 3)
            g = np.cross(fv[f[:, 1]] - fv[f[:, 0]], fv[f[:, 2]] - fv[f[:, 0]])
            keep = np.linalg.norm(g, axis=1) > 1e-9
            f, g = f[keep], g[keep]
            f = np.where(((g * n.reshape(-1, 3)[f].sum(1)).sum(1) < 0)[:, None], f[:, ::-1], f)
            p.add("fruit", fv, f, n.reshape(-1, 3), tile_uv("drypalm", np.tile(np.linspace(0, 1, 6), 7), np.repeat(np.linspace(0, 1, 7), 6)).reshape(-1, 2), np.array(tone) * 2 * [2.1, 2.8, 4.2] * p.rng.uniform(0.6, 1.1))
