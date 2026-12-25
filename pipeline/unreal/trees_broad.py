"""Broad-leaved trees. Each one is a crown of clumps that branches grow into, with the leaves of its kind on the last twigs."""
import numpy as np

from trees_leaf import tile_uv
from trees_mesh import GOLDEN, TAU, UP, Branches, Leaf, Plant, fill, heading, leaf, light, lumps, merge, moved, plant, shoots, unit

ONE = np.array([1.0, 1.0, 1.0])


def crown(p, height, stem, half, clumps, size, trunk, bark, bark_c=1.0, step=0.42, per=26, low=-0.5, flat=0.8, inside=0.35, first=None, lean=0.0, lift=0.02, wobble=0.14, sag=0.0, tip=0.007,
          power=2.35, foot=(0.45, 0.35), flute=None, middle=None, metres=1.8, thin=0.0, fork=None, sides=(3, 14)):
    """The wood. stem: height of the bare trunk. half: half widths of the crown (x, y, z). Gives the branches."""
    n = max(4, int(stem / step))
    t = np.linspace(0, 1, n)
    a = p.rng.uniform(0, TAU)
    way = np.stack([np.cos(a) * lean * t ** 1.5 + 0.05 * np.sin(t * 5 + a), stem * t, np.sin(a) * lean * t ** 1.5 + 0.05 * np.cos(t * 4)], 1)
    way[:, [0, 2]] -= way[0, [0, 2]]
    centre = np.array([way[-1, 0], height - half[1], way[-1, 2]]) if middle is None else np.asarray(middle, float)
    heap = lumps(p.rng, clumps, centre, half, size, flat, low, inside)
    b = Branches.grow(p.rng, way, fill(p.rng, heap, per), step, first=first, lift=lift, wobble=wobble)
    b.soften(2)
    if sag:
        b.sag(sag)
    b.finish(tip, power, trunk)
    b.draw(p, bark, np.asarray(bark_c) * ONE, metres, thin, sides, foot=lambda y: 1 + foot[0] * np.exp(-np.maximum(y, 0) / foot[1]), flute=flute)
    b.middle, b.half, b.bark, b.bark_c = centre, np.asarray(half, float), bark, bark_c
    return b


def sprays(p, b, count, each, long, back, lift):
    """Twigs from the last points of every branch out into the crown, and the places for `each` leaves on every one of them. As shoots()."""
    who = np.nonzero((b.back <= back) & (b.parent >= 0))[0]
    out = unit((b.at[who] - b.middle) / b.half)
    shell = np.linalg.norm((b.at[who] - b.middle) / b.half, axis=1)
    k = p.rng.choice(len(who), max(1, count // each), p=(w := 0.35 + np.clip(shell, 0, 1) ** 2) / w.sum())
    i, m = who[k], len(k)
    foot = b.at[b.parent[i]] + (b.at[i] - b.at[b.parent[i]]) * p.rng.random((m, 1))
    d = unit(b.dir[i] * 0.35 + unit(p.rng.normal(size=(m, 3))) * 0.85 + out[k] * 0.55 + UP * lift)
    far = long * p.rng.uniform(0.45, 1.2, m)
    x = unit(np.cross(d, [0.31, 0.2, 0.93]))
    z = np.cross(d, x)
    a = np.arange(3) * TAU / 3
    ring = x[:, None] * np.cos(a)[None, :, None] + z[:, None] * np.sin(a)[None, :, None]
    v = np.concatenate([foot[:, None] + ring * 0.0055, (foot + d * far[:, None])[:, None]], 1)
    f = np.array([(0, 3, 1), (1, 3, 2), (2, 3, 0)])[None] + np.arange(m)[:, None, None] * 4
    g = np.cross(v[:, 3] - v[:, 0], v[:, 1] - v[:, 0])
    f = np.where(((g * ring[:, 0]).sum(1) < 0)[:, None, None], f[..., ::-1], f)
    sway, phase = b.sway[i], b.phase[i]
    p.add(b.bark, v.reshape(-1, 3), f.reshape(-1, 3), np.concatenate([ring, d[:, None]], 1).reshape(-1, 3), np.tile([(0, 0), (0.02, 0), (0.04, 0), (0.02, 0.3)], (m, 1)), np.asarray(b.bark_c) * ONE * [0.75, 0.95, 0.6],
          (sway[:, None] + [0, 0, 0, 0.08]).ravel(), np.repeat(phase, 4))
    t = 0.22 + 0.78 * (np.arange(each)[None] + p.rng.uniform(0.2, 0.9, (m, each))) / each
    turn = np.arange(each)[None] * GOLDEN + p.rng.uniform(0, TAU, (m, 1))
    side = x[:, None] * np.cos(turn)[..., None] + z[:, None] * np.sin(turn)[..., None]
    at = foot[:, None] + d[:, None] * (far[:, None] * t)[..., None]
    flat = lambda q: np.repeat(q, each, 0)
    return at.reshape(-1, 3), flat(d), side.reshape(-1, 3), t.ravel(), flat(sway) + 0.08 * t.ravel(), flat(phase)


def dress(p, b, kinds, count, size, c, back=2, spray=None, lift=0.15, along=0.35, out=0.9, droop=0.25, spread=0.12, up=0.8, loose=0.28, vary=0.14, young=None, old=0.02, wide=(0.9, 1.1), flutter=0.10, stalk=0.0, ends=0.0):
    """Leaves on the twigs. along, out: how much a leaf follows its twig or leaves it. droop: how it hangs. up: how much the upper sides look
    at the sky. young: colour of new leaves at the tips, on some branches only. ends: how strongly the leaves crowd at the tips. spray: how many
    leaves stand on each twig, and how long the twigs are; without it the leaves stand on the branches themselves."""
    if spray:
        at, d, side, near, sway, phase = sprays(p, b, count, *spray, back, lift)
    else:
        nodes = int(((b.back <= back) & (b.parent >= 0)).sum())
        at, d, side, near, sway, phase = shoots(b, max(1, round(count / max(nodes, 1))), back, rng=p.rng)
    if ends:
        ok = p.rng.random(len(at)) < near ** ends * 1.6
        at, d, side, near, sway, phase = (q[ok] for q in (at, d, side, near, sway, phase))
    go = unit(d * along + side * out - UP * (droop * p.rng.uniform(0.6, 1.4, len(at)))[:, None] + p.rng.normal(0, spread, (len(at), 3)))
    outward = unit((at - b.middle) / b.half)
    top = UP * up + outward * 0.45 + d * 0.25 + p.rng.normal(0, loose, (len(at), 3))
    colour = np.asarray(c) * p.rng.normal(1, vary, (len(at), 1)).clip(0.6, 1.5) * np.array([1, 1, 1]) * (1 + p.rng.normal(0, 0.05, (len(at), 3)))
    if young is not None:
        lot = np.modf(np.abs(np.sin(phase * 91.7)) * 43.1)[0] < young[1]
        k = (lot & (near > 0.45))[:, None]
        colour = np.where(k, np.asarray(young[0]) * p.rng.uniform(0.85, 1.15, (len(at), 1)), colour)
    dying = p.rng.random(len(at)) < old
    colour[dying] = np.array([3.4, 1.9, 0.9]) * p.rng.uniform(0.7, 1.1, (int(dying.sum()), 1))
    s = size * p.rng.uniform(0.72, 1.18, len(at))
    p.leaves(kinds, at + go * stalk * s[:, None], go, top, s, np.clip(colour, 0.05, 6), sway, flutter, phase, wide=p.rng.uniform(*wide, len(at)))
    return at, d, near, sway, phase


def wood_of(b, count=7, c=1.0):
    """The trunk and the thickest branches as short lines, for the light version."""
    out, first = [], [0]
    lines = []
    while first:
        i = first.pop()
        line = [i] if b.parent[i] < 0 else [b.parent[i], i]
        while b.kids[line[-1]]:
            k = sorted(b.kids[line[-1]], key=lambda q: -b.r[q])
            first += k[1:]
            line.append(k[0])
        lines.append(line)
    lines.sort(key=lambda q: -b.r[q[min(1, len(q) - 1)]] - (9 if q[0] == 0 else 0))
    for line in lines[:count]:
        k = np.unique(np.linspace(0, max(1, int(len(line) * 0.75)), 4 if line[0] == 0 else 3).round().astype(int).clip(0, len(line) - 1))
        if len(k) > 1:
            out.append((b.at[np.array(line)[k]], np.maximum(b.r[np.array(line)[k]], 0.02) * (1.15 if line[0] == 0 else 1), b.bark, np.asarray(b.bark_c) * c * ONE))
    return out


def fruit(p, b, places, count, r, c, squash=1.2, stalk=0.12, tile="skin", bump=0.0, rings=6, sides=8, group=1):
    """Hangs fruit from places on the twigs."""
    at, d, near, sway, phase = places
    lower = np.nonzero((np.hypot(at[:, 0] - b.middle[0], at[:, 2] - b.middle[2]) > b.half[0] * 0.5) & (at[:, 1] < b.middle[1] + b.half[1] * 0.5))[0]
    for k in p.rng.choice(lower, min(count, len(lower)), replace=False):
        for j in range(group):
            q = at[k] + p.rng.normal(0, r * 0.9, 3) * (group > 1)
            low = q - UP * stalk * p.rng.uniform(0.7, 1.2)
            p.tube("stem", [at[k], (q + low) / 2, low], [0.005, 0.004, 0.004], 3, np.array([0.3, 0.32, 0.1]) * 2, tile="plain", sway=sway[k], phase=phase[k])
            p.ball("fruit", low - UP * r * squash * 0.9, r * p.rng.uniform(0.85, 1.1), np.asarray(c) * 2 * p.rng.uniform(0.85, 1.12), tile, squash, sway[k], phase[k], rings, sides, bump)


# Shapes of leaves: half widths at places along the leaf.
def oval(tile, w, bends=(0.2, 0.55), fold=0.22, **k):
    return [leaf(tile, [w * 0.82, w], [0.26, 0.62], fold=f, bend=b, **k) for b in bends for f in (fold, fold * 1.8)]


def lance(tile, w, bends=(0.35, 0.8), fold=0.25, **k):
    return [leaf(tile, [w, w * 0.92], [0.28, 0.62], fold=f, bend=b, **k) for b in bends for f in (fold, fold * 1.6)]


def flat_lance(tile, w, bends=(0.35, 0.8)):
    return [leaf(tile, [w, w * 0.9], [0.26, 0.64], mid=False, bend=b) for b in bends]


def flat_oval(tile, w, bends=(0.2, 0.6)):
    """Four triangles, for trees with very many leaves."""
    return [leaf(tile, [w * 0.85, w * 0.95], [0.25, 0.64], mid=False, bend=b) for b in bends]


# ---------------------------------------------------------------- the trees of gardens

def jak(p, height, stem, half, clumps, trunk, leaves, fruits, lean=0.1, step=0.42):
    """Artocarpus heterophyllus, kos: a dense dark dome, stiff glossy leaves, and fruit up to half a metre long on the trunk and the thick branches."""
    b = crown(p, height, stem, half, clumps, half[0] * 0.44, trunk, "bark_smooth", (0.78, 0.76, 0.72), low=-0.62, lean=lean, first=3, per=30, inside=0.35, step=step)
    dress(p, b, flat_oval("leaf", 0.27), leaves, 0.255, (1.02, 1.12, 1.0), back=3, spray=(8, 0.35 + half[0] * 0.10), along=0.55, out=0.75, droop=0.05, up=0.7, old=0.012, vary=0.18)
    thick = np.nonzero((b.r > trunk * 0.33) & (b.at[:, 1] > 0.7))[0]
    for k in p.rng.choice(thick, min(fruits, len(thick)), replace=False):
        a = heading(p.rng.uniform(0, TAU))
        at = b.at[k] + a * b.r[k]
        r = p.rng.uniform(0.09, 0.15)
        low = at + a * (r + 0.03) - UP * 0.16
        p.tube("stem", [at - a * 0.03, at + a * 0.08, low], [0.022, 0.018, 0.014], 5, np.array([0.28, 0.30, 0.09]) * 2, tile="plain", sway=b.sway[k])
        p.ball("fruit", low - UP * r * 1.5, r, np.array([0.34, 0.36, 0.055]) * 2 * p.rng.uniform(0.75, 1.15), squash=p.rng.uniform(1.4, 1.75), sway=b.sway[k], rings=15, sides=17, bump=0.055)
    return b


@plant("Jak", trunk=0.27, light=True)
def _(p):
    b = jak(p, 11.5, 2.6, (3.9, 4.6, 3.8), 46, 0.27, 15500, 11)
    return light("JakFar", p, 42, wood_of(b), dark=0.72)


@plant("JakYoung", trunk=0.13, light=True)
def _(p):
    b = jak(p, 7.2, 1.7, (2.2, 2.8, 2.2), 34, 0.13, 10500, 3, 0.15, 0.27)
    return light("JakYoungFar", p, 28, wood_of(b, 4), dark=0.72)


MANGO_YOUNG = ((2.6, 1.05, 1.1), 0.16)


def mango(p, height, stem, half, clumps, trunk, count, fruits, step=0.42):
    """Mangifera indica: a heavy round crown, long leaves that hang in tufts, new ones copper red."""
    b = crown(p, height, stem, half, clumps, half[0] * 0.42, trunk, "bark_cracked", low=-0.7, first=3, per=26, lean=0.2, sag=0.012, inside=0.35, step=step)
    places = dress(p, b, flat_lance("leaf", 0.13), count, 0.31, (1.02, 1.12, 1.0), back=3, spray=(9, 0.32 + half[0] * 0.075), along=0.55, out=0.75, droop=0.5, up=0.65, young=MANGO_YOUNG, old=0.012, vary=0.17)
    fruit(p, b, places, fruits, 0.042, (0.26, 0.34, 0.06), squash=1.35, stalk=0.28, group=2)
    return b


@plant("Mango", trunk=0.32, light=True)
def _(p):
    b = mango(p, 10.0, 2.1, (4.7, 4.2, 4.6), 54, 0.32, 21000, 34)
    return light("MangoFar", p, 46, wood_of(b), dark=0.72)


@plant("MangoYoung", trunk=0.12, light=True)
def _(p):
    b = mango(p, 5.6, 1.4, (2.3, 2.2, 2.3), 36, 0.12, 11500, 14, 0.27)
    return light("MangoYoungFar", p, 26, wood_of(b, 4), dark=0.72)


@plant("Breadfruit", trunk=0.21, light=True)
def _(p):
    """Artocarpus altilis, del: an open crown of very large leaves cut into fingers, round green fruit."""
    b = crown(p, 10.5, 2.9, (3.3, 4.1, 3.3), 26, 1.25, 0.21, "bark_smooth", (0.9, 0.88, 0.82), step=0.5, low=-0.7, first=4, per=9, lift=0.10)
    y = np.array([0.16, 0.27, 0.33, 0.45, 0.51, 0.64, 0.69, 0.80, 0.84])
    w = np.array([0.10, 0.24, 0.11, 0.33, 0.13, 0.33, 0.12, 0.21, 0.09])
    lobed = [leaf("big", w, y, fold=f, bend=q, rake=np.where(w > 0.15, 0.10, -0.01)) for f, q in ((0.15, 0.35), (0.3, 0.8), (0.1, 1.1))]
    places = dress(p, b, lobed, 2300, 0.62, (1.15, 1.22, 1.05), back=2, spray=(6, 0.45), along=0.75, out=0.70, droop=0.12, up=0.8, old=0.03, wide=(0.9, 1.05), stalk=0.05)
    fruit(p, b, places, 16, 0.085, (0.24, 0.36, 0.07), squash=1.1, stalk=0.08, rings=9, sides=11, bump=0.02)
    return light("BreadfruitFar", p, 34, wood_of(b, 6), dark=0.70)


@plant("Rambutan", trunk=0.14, light=True)
def _(p):
    """Nephelium lappaceum: low and round, with bunches of hairy red fruit."""
    b = crown(p, 6.4, 1.2, (2.9, 2.6, 2.9), 30, 1.15, 0.14, "bark_cracked", step=0.32, low=-0.75, first=2, per=22, sag=0.02)
    places = dress(p, b, flat_oval("leaf", 0.22), 11000, 0.215, (1.12, 1.2, 1.0), back=3, spray=(8, 0.45), along=0.5, out=0.8, droop=0.3, up=0.75, old=0.015, vary=0.17)
    hairs = leaf("petal", [0.10], [0.2], mid=False)
    at, d, near, sway, phase = places
    r = np.hypot((at[:, 0] - b.middle[0]) / 2.9, (at[:, 2] - b.middle[2]) / 2.9)
    for k in p.rng.choice(np.nonzero(r > 0.72)[0], 26, replace=False):
        for j in range(6):
            q = at[k] + p.rng.normal(0, 0.05, 3) - UP * (0.10 + 0.03 * j)
            c = np.array([0.52, 0.045, 0.02]) * p.rng.uniform(0.75, 1.2)
            p.ball("fruit", q, 0.021, c * 2, squash=1.15, sway=sway[k], phase=phase[k], rings=4, sides=6)
            o = heading(p.rng.uniform(0, TAU, 16), p.rng.uniform(-1.3, 1.3, 16))
            p.leaves(hairs, q + o * 0.019, o, UP, 0.016, c * 2.0, sway[k], 0, phase[k], count=False)
    return light("RambutanFar", p, 32, wood_of(b, 4), dark=0.74)


@plant("Jambu", trunk=0.12, light=True)
def _(p):
    """Syzygium: a narrow dense cone of large leaves, pink bells of fruit close to the twigs."""
    b = crown(p, 6.8, 1.0, (1.9, 3.0, 1.9), 30, 0.95, 0.12, "bark_cracked", (1.1, 1.0, 0.95), step=0.28, low=-0.85, first=2, per=20, lift=0.05)
    places = dress(p, b, flat_oval("leaf", 0.20, (0.3, 0.7)), 8600, 0.25, (1.15, 1.22, 1.02), back=3, spray=(8, 0.42), along=0.45, out=0.8, droop=0.35, up=0.7, young=((1.9, 1.5, 0.9), 0.14), old=0.012)
    fruit(p, b, places, 40, 0.030, (0.62, 0.10, 0.09), squash=1.25, stalk=0.05, group=3)
    return light("JambuFar", p, 26, wood_of(b, 3), dark=0.74)


@plant("Papaya", trunk=0.09, light=True)
def _(p):
    """Carica papaya: one soft trunk full of leaf scars, a tuft of great cut leaves on long stalks, the fruit pressed against the stem."""
    h = 3.6
    t = np.linspace(0, 1, 46)
    line = np.stack([0.18 * t ** 2, h * t, 0.05 * np.sin(t * 5)], 1)
    line[0, 1] = -0.2
    scars = 1 + 0.05 * (np.arange(46) % 2)[:, None] + p.rng.normal(0, 0.015, (46, 11))
    p.tube("bark_smooth", line, np.interp(t, [0, 0.06, 0.6, 1], [0.12, 0.09, 0.075, 0.05]), 11, np.outer(np.interp(t, [0, 0.8, 1], [0.95, 1.0, 0.9]), [1.05, 1.08, 0.85]), 1.2, sway=0.3 * t ** 2, phase=0.5, shape=scars)
    top = line[-1]
    fingers = []
    for a in np.radians([-150, -105, -62, -30, 0, 30, 62, 105, 150]):
        one = leaf("big", [0.09, 0.19, 0.08, 0.15, 0.06], [0.30, 0.46, 0.56, 0.72, 0.84], fold=0.15, bend=0.25, rake=[0, 0.07, 0, 0.06, 0])
        fingers.append(moved(one, a, 0.25 * abs(np.sin(a / 2)), 0.5 if abs(a) < 2.0 else 0.36, at=(0.1, 1)))
    hand = merge(fingers)
    for k in range(24):
        a = k / 23
        turn = k * GOLDEN
        d = heading(turn, np.interp(a, [0, 0.3, 1], [1.3, 0.75, -0.15]))
        long = np.interp(a, [0, 0.3, 1], [0.25, 0.75, 0.85])
        foot = top - UP * (0.38 * a)
        end = foot + d * long - UP * 0.10 * long
        sway = 0.32 + 0.25 * a
        p.tube("stem", [foot, (foot + end) / 2 + UP * 0.03, end], [0.014, 0.010, 0.007], 5, np.array([0.36, 0.40, 0.14]) * 2, tile="plain", sway=[0.3, 0.4, sway], phase=a)
        c = np.array([1.02, 1.08, 0.95]) if a < 0.9 else np.array([2.6, 1.7, 0.9])
        p.leaves(hand, [end], [unit(d * np.array([1, 0.2, 1]) - UP * np.interp(a, [0, 1], [-0.4, 0.55]))], [UP + d * 0.3], 0.86 * np.interp(a, [0, 0.25, 1], [0.35, 1, 1]), c[None], sway, 0.2, a)
    for k in range(15):
        d = heading(k * GOLDEN)
        y = 0.45 + 0.62 * (k / 15)
        r = np.interp(k, [0, 14], [0.05, 0.088])
        p.ball("fruit", top - UP * y + d * (0.07 + r * 0.8), r, np.array([0.17, 0.30, 0.05] if k < 13 else [0.60, 0.33, 0.04]) * 2 * p.rng.uniform(0.85, 1.1), squash=1.55, sway=0.28, phase=0.5, rings=8, sides=9)
    far = Plant("PapayaFar")
    far.tube("bark_smooth", line[[0, 20, 45]], [0.10, 0.085, 0.06], 5)
    far.ball("fruit", top - UP * 0.7, 0.2, np.array([0.17, 0.30, 0.05]) * 1.5, squash=1.8, sway=0.25, rings=3, sides=5)
    for k in range(1, 24):
        a = k / 23
        d = heading(k * GOLDEN, np.interp(a, [0, 0.3, 1], [1.3, 0.75, -0.15]))
        long = np.interp(a, [0, 0.3, 1], [0.25, 0.75, 0.85])
        far.leaves(leaf("big", [0.42], [0.45], mid=False, bend=0.5), [top - UP * 0.38 * a + d * long * 0.75], [unit(d * [1, 0.2, 1] - UP * np.interp(a, [0, 1], [-0.4, 0.55]))], [UP + d * 0.3], 0.85,
                   np.array([[0.88, 0.92, 0.8]]), 0.4, 0.2, a)
    return far


# ---------------------------------------------------------------- timber and estates

@plant("Rubber", trunk=0.14, light=True)
def _(p):
    """Hevea brasiliensis: rows of straight trunks with the slanted cut and the cup of the tapper, crowns that start high up."""
    b = crown(p, 14.0, 6.2, (2.6, 4.0, 2.6), 32, 1.15, 0.14, "bark_smooth", (0.92, 0.86, 0.76), step=0.4, low=-0.7, first=9, per=16, lift=0.10, foot=(0.2, 0.25))
    one = leaf("leaf", [0.15, 0.17], [0.30, 0.62], mid=False, bend=0.45)
    three = merge([moved(one, a, 0, 1, (0, 0.02, 0)) for a in (-0.85, 0, 0.85)])
    dress(p, b, three, 5600, 0.23, (1.12, 1.2, 1.0), back=3, spray=(5, 0.85), along=0.4, out=0.85, droop=0.45, up=0.75, old=0.03, stalk=0.6, young=((1.7, 1.1, 0.8), 0.06))
    y = np.linspace(1.35, 0.95, 9)
    a = np.linspace(-1.6, 1.4, 9)
    k = np.array([np.interp(y, b.at[:14, 1], b.at[:14, i]) for i in (0, 2)]).T
    r = 0.150
    p.tube("fruit", np.stack([k[:, 0] + np.cos(a) * r, y, k[:, 1] + np.sin(a) * r], 1), 0.012, 4, np.array([0.80, 0.70, 0.52]) * 1.6, tile="plain")
    p.ball("fruit", [k[-1, 0] + np.cos(1.4) * 0.21, 0.86, k[-1, 1] + np.sin(1.4) * 0.21], 0.055, np.array([0.12, 0.07, 0.04]) * 2, squash=0.8)
    return light("RubberFar", p, 32, wood_of(b, 5), dark=0.72)


@plant("Teak", trunk=0.16, light=True)
def _(p):
    """Tectona grandis, thekka: straight, with few upright branches and leaves as large as a plate."""
    b = crown(p, 13.0, 4.2, (2.5, 4.8, 2.5), 34, 1.05, 0.16, "bark_rough", (1.45, 1.4, 1.35), step=0.4, low=-0.8, first=6, per=12, lift=0.12)
    kinds = [leaf("big", [0.24, 0.31, 0.20], [0.22, 0.52, 0.80], fold=f, bend=q) for f, q in ((0.2, 0.5), (0.35, 1.0))]
    dress(p, b, kinds, 3600, 0.43, (1.25, 1.22, 1.0), back=3, spray=(5, 0.85), along=0.45, out=0.8, droop=0.30, up=0.8, old=0.05, stalk=0.05)
    return light("TeakFar", p, 32, wood_of(b, 5), dark=0.74)


@plant("Mahogany", trunk=0.27, light=True)
def _(p):
    """Swietenia: the shade tree of older roads. Dark, dense and round, on a rough trunk."""
    b = crown(p, 14.5, 3.6, (4.8, 5.4, 4.8), 38, 1.9, 0.27, "bark_rough", low=-0.55, first=6, per=20, lift=0.05)
    one = leaf("leaf", [0.17], [0.42], mid=False)
    twig = merge([moved(one, s * 0.95, 0.1, 0.44, (0, y, 0), (y, y + 0.2)) for y in (0.12, 0.34, 0.56, 0.78) for s in (1, -1)])
    dress(p, b, twig, 5600, 0.40, (1.0, 1.08, 0.95), back=3, spray=(5, 0.70), along=0.5, out=0.8, droop=0.45, up=0.7, old=0.012, vary=0.16)
    return light("MahoganyFar", p, 46, wood_of(b), dark=0.70)


@plant("WildTall", trunk=0.24, light=True)
def _(p):
    """A tall evergreen of the edges of paddies and of land nobody uses."""
    b = crown(p, 13.5, 3.8, (3.7, 5.0, 3.7), 32, 1.55, 0.24, "bark_smooth", (0.85, 0.80, 0.72), low=-0.6, first=6, per=20, inside=0.3, wobble=0.2, lift=0.05)
    dress(p, b, flat_oval("leaf", 0.23), 18500, 0.215, (1.12, 1.2, 1.0), back=3, spray=(9, 0.65), along=0.45, out=0.8, droop=0.25, up=0.75, old=0.02, vary=0.18)
    return light("WildTallFar", p, 42, wood_of(b), dark=0.72)


@plant("Kenda", trunk=0.08, light=True)
def _(p):
    """Macaranga peltata: the first tree on open ground, with round leaves held by their middle on long red stalks."""
    b = crown(p, 6.0, 1.5, (2.2, 2.2, 2.2), 14, 1.0, 0.08, "bark_smooth", (0.95, 0.92, 0.85), step=0.42, low=-0.6, first=2, per=9, lift=0.12)
    a = np.linspace(0, TAU, 11)[:-1] + 0.31
    r = np.where(np.arange(10) % 2 == 0, 0.48, 0.44)
    r[2] = 0.62
    v = np.concatenate([[(0, 0, -0.05)], np.stack([np.cos(a) * r, np.sin(a) * r, -0.10 * r / 0.48 * (1 + 0.5 * np.sin(a * 3))], 1)])
    round_ = Leaf(v, [(0, k + 1, (k + 1) % 10 + 1) for k in range(10)], tile_uv("round", 0.5 + v[:, 0] * 0.8, 0.5 + v[:, 1] * 0.8), np.r_[0.4, 0.5 + 0.5 * v[1:, 1]])
    dress(p, b, round_, 2000, 0.30, (0.98, 1.12, 0.95), back=2, spray=(6, 0.35), along=0.5, out=0.7, droop=0.35, up=1.0, old=0.04, stalk=0.8)
    return light("KendaFar", p, 24, wood_of(b, 4), dark=0.78)


# ---------------------------------------------------------------- temples, squares and roads

def ribs(rng, count, deep, high, keep=0.08):
    """Flutes and roots of an old fig: ridges round the trunk that fade with height."""
    turn, own = rng.uniform(0, TAU, count), rng.uniform(0.6, 1.3, count)

    def rows(y, n):
        a = np.arange(n) / n * TAU
        amount = keep + deep * np.exp(-np.maximum(y, 0) / high)
        ridge = sum(o * np.exp(-(np.angle(np.exp(1j * (a - t))) / 0.26) ** 2) for t, o in zip(turn, own))
        return 1 + amount[:, None] * (ridge[None] * 1.5 - 0.35)
    return rows


@plant("BoTree", trunk=0.5, light=True)
def _(p):
    """Ficus religiosa: the sacred fig of temples and road shrines. A pale fluted trunk, wide arms, and heart leaves with a long tip that tremble."""
    b = crown(p, 11.5, 2.3, (5.6, 4.7, 5.4), 64, 1.9, 0.48, "bark_smooth", (1.12, 1.06, 0.98), low=-0.45, first=3, per=20, foot=(0.55, 0.5), flute=ribs(p.rng, 9, 0.34, 1.3, 0.12), sides=(3, 36), power=2.15,
              wobble=0.22, sag=0.01)
    heart = [leaf("heart", [0.34, 0.33, 0.04], [0.16, 0.42, 0.74], mid=False, bend=q, rake=[-0.08, 0, 0]) for q in (0.3, 0.7)]
    dress(p, b, heart, 20600, 0.245, (1.22, 1.35, 1.05), back=3, spray=(8, 1.0), along=0.25, out=0.75, droop=0.95, up=0.55, old=0.015, stalk=0.45, flutter=0.22, young=((2.2, 1.35, 1.0), 0.10))
    return light("BoTreeFar", p, 48, wood_of(b, 8), dark=0.74)


@plant("Ficus", trunk=0.55, light=True)
def _(p):
    """Ficus benghalensis, nuga: very wide and dark, with roots that hang from the arms and become trunks."""
    b = crown(p, 12.5, 2.6, (7.6, 5.0, 7.2), 54, 2.5, 0.55, "bark_smooth", (0.90, 0.85, 0.78), step=0.55, low=-0.35, first=3, per=18, foot=(0.6, 0.5), flute=ribs(p.rng, 12, 0.45, 1.1, 0.16), sides=(3, 38),
              power=2.15, wobble=0.2, sag=0.006)
    dress(p, b, flat_oval("leaf", 0.29), 21000, 0.265, (1.0, 1.1, 0.95), back=3, spray=(9, 0.95), along=0.5, out=0.75, droop=0.15, up=0.75, old=0.01)
    arms = np.nonzero((b.r > 0.055) & (np.hypot(b.at[:, 0], b.at[:, 2]) > 1.2) & (b.at[:, 1] < 7))[0]
    for k in p.rng.choice(arms, min(44, len(arms)), replace=False):
        q = b.at[k]
        down = p.rng.random() < 0.16
        long = q[1] + 0.2 if down else p.rng.uniform(0.6, 0.75 * q[1])
        for j in range(1 if down else 4):
            o = heading(p.rng.uniform(0, TAU)) * p.rng.uniform(0.02, 0.12)
            u = np.linspace(0, 1, 6)
            line = q + o * u[:, None] * (1 if down else 1.5) - UP * (long * u * (1 if down else p.rng.uniform(0.6, 1)))[:, None] + p.rng.normal(0, 0.015, (6, 3))
            p.tube("bark_smooth", line, np.linspace(0.05, 0.07, 6) if down else np.linspace(0.010, 0.004, 6), 6 if down else 3, (0.72, 0.66, 0.58), 1.8,
                   sway=b.sway[k] * (1 - u * 0.9) if down else b.sway[k] + 0.12 * u, phase=b.phase[k])
    return light("FicusFar", p, 54, wood_of(b, 9), dark=0.70)


def feather(bend, pairs=4):
    """A twice divided leaf: each side stalk is one narrow strip with its row of small leaves painted on."""
    strip = lambda b: leaf("pinna", [], [], foot=0.105, tip=0.085, mid=False, bend=b)
    y = np.linspace(0.14, 0.80, pairs)
    side = [moved(strip(bend), s * 1.05, 0.10 + 0.10 * k, 0.56 * (1 - 0.35 * abs(q - 0.45)), (0, q, 0), (q, 1.0)) for k, q in enumerate(y) for s in (1, -1)]
    return merge(side + [moved(strip(bend), 0, 0.3, 0.32, (0, 0.78, 0), (0.78, 1.0))])


PINNA = [feather(q) for q in (0.1, 0.5)]


@plant("RainTree", trunk=0.5, light=True)
def _(p):
    """Samanea saman, mara: the great umbrella over old main roads, wider than it is high."""
    b = crown(p, 14.0, 3.6, (9.8, 3.6, 9.4), 74, 2.3, 0.50, "bark_rough", (0.95, 0.95, 0.92), step=0.55, low=-0.15, flat=0.55, first=4, per=15, inside=0.25, foot=(0.35, 0.5), power=2.1, lift=0.05,
              middle=(0, 10.4, 0), sag=0.004)
    dress(p, b, PINNA, 6000, 0.52, (1.35, 1.45, 1.05), back=3, spray=(4, 1.0), along=0.5, out=0.85, droop=0.18, up=1.1, old=0.01, loose=0.22, vary=0.15)
    pink = leaf("petal", [0.20], [0.6], mid=False, tip=0.16)
    high = np.nonzero((b.back == 0) & (b.at[:, 1] > 10.8))[0]
    for k in p.rng.choice(high, min(90, len(high)), replace=False):
        o = heading(p.rng.uniform(0, TAU, 9), p.rng.uniform(0.3, 1.4, 9))
        p.leaves(pink, b.at[k] + UP * 0.08 + o * 0.01, o, UP, 0.055, np.array([1.25, 0.55, 0.62]), b.sway[k], 0.02, b.phase[k], count=False)
    return light("RainTreeFar", p, 60, wood_of(b, 10), dark=0.74)


@plant("Flamboyant", trunk=0.24, light=True)
def _(p):
    """Delonix regia, mal mara: a flat crown of feather leaves that turns red with flowers."""
    b = crown(p, 8.0, 2.2, (5.0, 2.4, 4.8), 46, 1.5, 0.24, "bark_smooth", (0.95, 0.88, 0.80), step=0.5, low=-0.2, flat=0.55, first=3, per=14, inside=0.25, power=2.1, middle=(0, 5.7, 0), sag=0.012, foot=(0.7, 0.4),
              flute=ribs(p.rng, 6, 0.25, 0.6, 0.03), sides=(3, 24))
    dress(p, b, PINNA, 4200, 0.46, (1.45, 1.5, 1.05), back=2, spray=(4, 0.6), along=0.5, out=0.85, droop=0.25, up=1.1, old=0.01)
    petal = [leaf("petal", [0.16, 0.36], [0.35, 0.72], mid=False, bend=q, tip=0.12) for q in (0.3, 0.9)]
    ends = np.nonzero((b.back <= 1) & (b.at[:, 1] > 5.0))[0]
    red = []
    for k in ends:
        if np.modf(np.abs(np.sin(b.phase[k] * 77)) * 31)[0] > 0.92:
            continue
        for j in range(9):
            q = b.at[k] + heading(p.rng.uniform(0, TAU), 0.5) * p.rng.uniform(0.1, 0.75) + UP * p.rng.uniform(0.15, 0.5)
            turn = np.arange(5) / 5 * TAU + p.rng.uniform(0, 1)
            o = heading(turn, 0.35)
            c = np.tile([0.95, 0.085, 0.022], (5, 1)) * p.rng.uniform(0.75, 1.1)
            if j == 0:
                c[0] = [1.2, 0.75, 0.35]
            p.leaves(petal, np.tile(q, (5, 1)), o, UP, 0.12, c, b.sway[k], 0.05, b.phase[k], count=False)
            red.append(q)
    far = light("FlamboyantFar", p, 40, wood_of(b, 8), dark=0.78)
    red = np.array(red)
    for k in p.rng.choice(len(red), 46, replace=False):
        far.ball("leaf", red[k], 0.36, np.array([0.80, 0.10, 0.03]) * 0.8, "petal", 0.5, 0.5, p.rng.random(), 2, 5)
    return far


@plant("Araliya", trunk=0.13, light=True)
def _(p):
    """Plumeria, the temple flower: thick grey arms that fork again and again, bare but for tufts of long leaves and white flowers at the ends."""
    tips, sway_of = [], []

    def arm(at, d, long, r, depth, phase):
        u = np.linspace(0, 1, 5)
        side = unit(np.cross(d, [0.3, 0.9, 0.2]))
        end = at + d * long + UP * long * 0.12
        line = at + (end - at) * u[:, None] + side * (np.sin(u * np.pi) * long * 0.06)[:, None]
        if depth == 0:
            line[0, 1] = -0.2
        s = np.clip((line[:, 1] / 4.6) ** 2 * 0.45, 0, 1)
        p.tube("bark_smooth", line, r * np.array([1.25 if depth == 0 else 1.05, 1.0, 0.94, 0.92, 1.0]), max(6, 12 - depth), np.array([1.12, 1.10, 1.05]), 1.2, sway=s, phase=phase, cap=True)
        if depth == 5 or (depth >= 3 and p.rng.random() < 0.18):
            tips.append((end, unit(end - line[-2]), phase))
            return
        n = 3 if p.rng.random() < 0.55 or depth == 0 else 2
        x = unit(np.cross(d, [0.7, 0.1, 0.7]))
        z = np.cross(d, x)
        turn = p.rng.uniform(0, TAU)
        for k in range(n):
            a = turn + k * TAU / n + p.rng.normal(0, 0.2)
            open_ = p.rng.uniform(0.55, 0.85)
            nd = unit(d * np.cos(open_) + (x * np.cos(a) + z * np.sin(a)) * np.sin(open_) + UP * 0.16)
            arm(end - d * r * 0.3, nd, long * p.rng.uniform(0.70, 0.92), r * 0.74, depth + 1, p.rng.random() if depth < 2 else phase)

    arm(np.zeros(3), unit(np.array([0.08, 1, 0.03])), 1.15, 0.13, 0, 0.5)
    blade = [leaf("leaf", [0.085, 0.125, 0.10], [0.22, 0.52, 0.80], fold=f, bend=q) for f, q in ((0.3, 0.35), (0.2, 0.8))]
    petal = [leaf("petal", [0.16, 0.27], [0.35, 0.70], mid=False, bend=q, tip=0.08, twist=0.5) for q in (0.5, 1.0)]
    for end, d, phase in tips:
        s = float(np.clip((end[1] / 4.6) ** 2 * 0.45 + 0.05, 0, 1))
        n = int(p.rng.integers(9, 15))
        a = np.arange(n) * GOLDEN + p.rng.uniform(0, TAU)
        rise = np.linspace(1.0, -0.05, n)
        o = heading(a, rise) + d * 0.35
        p.leaves(blade, end - d * np.linspace(0, 0.09, n)[:, None], o, UP + d * 0.8, p.rng.uniform(0.24, 0.36, n), np.array([1.05, 1.12, 0.95]) * p.rng.uniform(0.85, 1.15, (n, 1)), s, 0.14, phase)
        if p.rng.random() < 0.55:
            for j in range(int(p.rng.integers(4, 9))):
                q = end + unit(d + p.rng.normal(0, 0.45, 3)) * p.rng.uniform(0.13, 0.22)
                p.tube("stem", [end, q], [0.006, 0.003], 3, np.array([0.35, 0.36, 0.14]) * 2, tile="plain", sway=s + 0.03, phase=phase)
                axis = unit(q - end + UP * 0.05)
                x = unit(np.cross(axis, [0.2, 0.3, 0.9]))
                t = np.arange(5) / 5 * TAU
                o = (x * np.cos(t)[:, None] + np.cross(axis, x) * np.sin(t)[:, None]) + axis * 0.45
                p.leaves(petal, np.tile(q, (5, 1)), o, axis, 0.048, np.array([1.3, 1.25, 1.12]), s + 0.03, 0.02, phase, count=False)
                p.ball("fruit", q + axis * 0.004, 0.008, np.array([0.75, 0.45, 0.03]) * 2, sway=s + 0.03, phase=phase, rings=3, sides=5)
    far = light("AraliyaFar", p, 26, [], dark=0.85, points=10)
    far.tube("bark_smooth", [[0, 0, 0], [0.09, 1.2, 0.03]], [0.15, 0.11], 5, 1.1)
    for end, d, phase in tips[::5]:
        far.tube("bark_smooth", [[0.09, 1.2, 0.03], end * np.array([0.6, 0.8, 0.6]), end], [0.08, 0.05, 0.03], 3, 1.1, sway=[0.03, 0.2, 0.3], phase=phase)
    return far
