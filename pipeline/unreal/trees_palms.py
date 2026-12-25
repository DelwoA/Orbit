"""Palms, bananas and bamboo. Sizes in metres; what a plant looks like is said at its function."""
import numpy as np

from trees_mesh import GOLDEN, TAU, UP, Plant, heading, leaf, light, merge, moved, plant, unit
from trees_leaf import tile_uv

GREY = np.array([1.0, 1.0, 1.0])
YELLOW, DRY = np.array([1.9, 1.35, 0.9]), np.array([1.0, 1.0, 1.0])


def trunk_line(height, lean=0.0, sweep=0.0, wave=0.0, turn=0.0, rows=200):
    """The middle line of a palm trunk. lean: metres the head stands beside the foot. sweep: how much of that happens near the ground."""
    t = np.linspace(0, 1, rows)
    out = lean * (t ** 1.0 * (1 - sweep) + sweep * (1 - (1 - t) ** 2.4)) + wave * np.sin(t * TAU * 0.8)
    side = wave * 0.6 * np.sin(t * TAU * 0.55 + 0.7) - wave * 0.6 * np.sin(0.7)
    x, z = out * np.cos(turn) - side * np.sin(turn), out * np.sin(turn) + side * np.cos(turn)
    return np.stack([x, height * t, z], 1)


def ringed(p, slot, line, radius, foot, ring, depth, c, metres, sides=12, swell=0.45, blend=None):
    """A trunk with the scars of old fronds: a step of `depth` every `ring` metres, not quite level, and a swollen foot."""
    h = line[-1, 1]
    s = [0.0]
    while s[-1] < h:
        gap = ring * p.rng.uniform(0.75, 1.3) * (1.35 - 0.55 * s[-1] / h)
        s += [s[-1] + gap * 0.12, s[-1] + gap * 0.55, s[-1] + gap]
    s = np.array(s[:-1])
    s = s[s < h]
    k = np.arange(len(s)) % 3
    step = np.where(k == 1, depth, np.where(k == 2, depth * 0.35, 0.0))
    path = np.stack([np.interp(s, line[:, 1], line[:, a]) for a in range(3)], 1)
    r = np.interp(s / h, [0, 0.12, 0.5, 0.92, 1], np.array(radius)) * (1 + step) + foot * np.exp(-s / swell)
    path[0, 1] = -0.25
    a = np.arange(sides) / sides * TAU
    shape = 1 + 0.03 * np.sin(a * 2 + p.rng.uniform(0, 6))[None] + p.rng.normal(0, 0.012, (len(s), sides))
    colour = np.clip(np.asarray(c) * (1 - 0.16 * (k == 0) + 0.06 * (k == 1))[:, None] * p.rng.uniform(0.92, 1.07, (len(s), 1)), 0, 2)
    if blend is not None:                                   # the upper part of thin palms stays green
        t = np.clip((s / h - blend[0]) / 0.25, 0, 1)[:, None]
        colour = colour * (1 - t) + np.asarray(blend[1]) * t
    p.tube(slot, path, r, sides, colour, metres, sway=0.22 * (s / h) ** 2, phase=0.5, shape=shape)
    return line[-1]


def frond(p, base, turn, rise, long, bend, count, blade, blades, wide=1.0, c=1.0, v=0.2, droop=0.2, bare=0.14, angle=(68, 24), rib=0.022, roll=0.0, tile="plain",
          rib_c=(0.30, 0.34, 0.10), hang=1.3, sway=(0.22, 0.85), flutter=0.16, shape=None, thin=1.0, side_bend=0.0, keep=1.0, ragged=0.05):
    """A feather leaf. rise: how steeply it starts. bend: by how much it comes down along its way (radians). blade: length of the longest
    leaflet. v: leaflets stand up (above 0) or fall (below 0) beside the rib. droop: how much their own weight pulls them down."""
    t = np.linspace(0, 1, 15)
    pitch = rise - bend * t ** hang
    pitch = np.maximum(pitch, -1.5)
    way = heading(turn + side_bend * t, pitch)
    line = np.asarray(base) + np.concatenate([[np.zeros(3)], np.cumsum((way[1:] + way[:-1]) / 2 * (long / 14), 0)])
    phase = p.rng.random()
    sw = lambda s: sway[0] + (sway[1] - sway[0]) * s ** 1.5
    r = rib * np.interp(t, [0, 0.06, 0.3, 1], [2.4, 1.3, 0.85, 0.12])
    p.tube("stem", line, r, 4, np.asarray(rib_c) * 2, tile=tile, sway=sw(t), phase=phase)
    s = np.repeat(bare + (1 - bare) * ((np.arange(count) + 0.5) / count) ** 0.94, 2)
    hand = np.tile([1.0, -1.0], count)
    s = np.clip(s + p.rng.normal(0, 0.002, len(s)), 0, 1)
    if keep < 1:
        ok = p.rng.random(len(s)) < keep
        s, hand = s[ok], hand[ok]
    at = np.stack([np.interp(s, t, line[:, a]) for a in range(3)], 1)
    T = unit(np.stack([np.interp(s, t, way[:, a]) for a in range(3)], 1))
    S0 = np.array([-np.sin(turn), 0, np.cos(turn)])
    N0 = unit(np.cross(S0, T))
    N0 = np.where(N0[:, 1:2] < 0, -N0, N0)
    q = roll * s
    S = S0 * np.cos(q)[:, None] + N0 * np.sin(q)[:, None]
    N = -S0 * np.sin(q)[:, None] + N0 * np.cos(q)[:, None]
    a = np.radians(np.interp(s, [bare, 0.6, 1], [angle[0], (angle[0] * 0.75 + angle[1] * 0.25), angle[1]])) + p.rng.normal(0, 0.05, len(s))
    lift = v + p.rng.normal(0, 0.09, len(s))
    D = T * np.cos(a)[:, None] + (S * (hand * np.cos(lift))[:, None] + N * np.sin(lift)[:, None]) * np.sin(a)[:, None]
    D = unit(D - UP * (droop * p.rng.uniform(0.8, 1.25, len(s)))[:, None])
    top = N * 0.75 + S * (hand * 0.55)[:, None] + p.rng.normal(0, ragged, (len(s), 3))
    z = (s - bare) / (1 - bare)
    size = blade * (np.interp(z, [0, 0.12, 0.38, 0.7, 0.92, 1], [0.55, 0.82, 1.0, 0.86, 0.5, 0.28]) if shape is None else np.interp(z, *shape)) * p.rng.uniform(0.92, 1.07, len(s))
    colour = np.asarray(c) * p.rng.uniform(0.88, 1.12, (len(s), 1))
    p.leaves(blades, at, D, top, size, colour, sw(s), flutter, phase, wide=wide * np.interp(z, [0, 0.4, 1], [0.8, 1, 0.75 * thin]))
    if not hasattr(p, "fronds"):
        p.fronds = []
    reach = np.interp(t, s, size * np.sin(a)) * (t > bare * 0.8)
    fall = droop * 1.0 - np.sin(v) * 0.8
    p.fronds.append((line, S0, reach, fall, np.asarray(c) * np.ones(3), sw(t), phase))
    return line


def far_palm(name, p, every, trunk, radius, slot, c, dark=0.72, wide=0.72, tile="pinna", extra=(), segs=4):
    """Fronds become two strips each, the trunk a pipe of five sides."""
    far = Plant(name)
    fronds = p.fronds[::every]
    for line, S, reach, fall, colour, sw, phase in fronds:
        k = np.linspace(1, 14, segs + 1).round().astype(int)
        mid = line[k]
        w = reach[k] * wide
        w[0] = max(w[0], reach.max() * 0.25)
        w[-1] = 0.05
        for hand in (1, -1):
            edge = mid + S * (hand * w)[:, None] - UP * (w * fall)[:, None]
            v = np.stack([mid, edge], 1).reshape(-1, 3)
            f = np.concatenate([[(2 * i, 2 * i + 1, 2 * i + 3), (2 * i, 2 * i + 3, 2 * i + 2)] for i in range(segs)])
            g = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]])
            f = np.where((g[:, 1] < 0)[:, None], f[:, ::-1], f)
            n = unit(np.tile(unit(UP * 0.9 + S * hand * 0.5), (len(v), 1)) + unit(v - line[0]) * 0.3)
            t = np.repeat(np.linspace(0, 1, segs + 1), 2)
            u = np.tile([0.5, 0.5 + 0.48 * hand], segs + 1)
            far.add("leaf", v, f, n, tile_uv(tile, u, t), colour * dark * 1.35, np.repeat(sw[k], 2), phase)
    if trunk is not None:
        k = np.linspace(0, len(trunk) - 1, 5).round().astype(int)
        far.tube(slot, trunk[k], np.interp(np.linspace(0, 1, 5), np.linspace(0, 1, len(radius)), radius), 5, c, sway=0.22 * np.linspace(0, 1, 5) ** 2, phase=0.5)
    for e in extra:
        e(far)
    return far


NUT = {"green": (0.20, 0.30, 0.05), "pale": (0.36, 0.40, 0.09), "yellow": (0.62, 0.42, 0.06), "brown": (0.24, 0.14, 0.065), "orange": (0.92, 0.36, 0.03)}


def nuts(p, base, turn, colour, count, r, drop=0.45, out=0.55, ripe=1.0):
    """A bunch on its stalk, which leaves the trunk between two fronds and hangs."""
    d = heading(turn)
    line = np.array([base + d * 0.10, base + d * (0.10 + out * 0.45) + UP * 0.12, base + d * (0.1 + out * 0.8) - UP * drop * 0.25, base + d * (0.1 + out) - UP * drop])
    p.tube("stem", line, [0.03, 0.024, 0.02, 0.012], 5, np.array([0.42, 0.36, 0.10]) * 2, tile="plain", sway=0.24, phase=0.4)
    for k in range(count):
        t = 0.45 + 0.6 * k / count
        q = np.array([np.interp(t, [0, 0.4, 0.75, 1.05], line[:, a]) for a in range(3)])
        a = k * GOLDEN
        o = heading(a, p.rng.uniform(-0.6, 0.35))
        at = q + o * r * (1.15 + 0.35 * (k % 3))
        size = r * p.rng.uniform(0.9, 1.08) * ripe
        # a nut has three soft edges and hangs with its cap up
        p.ball("fruit", at, size, np.array(colour) * 2 * p.rng.uniform(0.82, 1.15), squash=1.22, sway=0.25, phase=0.4, rings=6, sides=9, axis=unit(UP + o * 0.6))
        p.tube("stem", [q, at + UP * size * 1.05], [0.010, 0.008], 3, np.array([0.36, 0.30, 0.09]) * 2, tile="plain", sway=0.25, phase=0.4)


def coconut(p, height, line, fronds, long, nut=("green", "pale", "yellow", "brown"), old=2, tint=(1, 1, 1), girth=1.0, bunches=7, rib=(0.34, 0.36, 0.10)):
    """Cocos nucifera: 26 to 34 fronds of 4.5 to 5.5 m, the oldest below level, dead ones along the trunk, nuts of all ages in the crown."""
    top = ringed(p, "bark_palm", line, np.array([0.170, 0.155, 0.140, 0.125, 0.120]) * girth, 0.17 * girth, 0.115, 0.055, GREY, 0.9)
    blades = [leaf("palm", [0.021, 0.019], [0.22, 0.66], fold=-0.55, bend=b) for b in (0.25, 0.55, 0.9)]
    dead = [leaf("drypalm", [0.018, 0.012], [0.2, 0.6], fold=-1.0, bend=b, twist=w) for b, w in ((0.3, 0.8), (0.7, -1.2))]
    for k in range(fronds):
        a = k / (fronds - 1)
        turn = k * GOLDEN + p.rng.normal(0, 0.10)
        rise = np.interp(a, [0, 0.12, 0.45, 0.8, 1], [1.50, 1.28, 0.72, 0.10, -0.42]) + p.rng.normal(0, 0.06)
        bend = np.interp(a, [0, 0.2, 0.6, 1], [0.25, 0.75, 1.30, 1.05]) * p.rng.uniform(0.85, 1.15)
        size = long * np.interp(a, [0, 0.10, 0.3], [0.45, 0.82, 1.0]) * p.rng.uniform(0.92, 1.05)
        c = np.array(tint) * (np.array([1.10, 1.06, 0.95]) * (1 - a) + np.array([1.05, 0.93, 0.85]) * a)
        if a > 0.86 and p.rng.random() < 0.6:
            c = c * np.array([1.55, 1.10, 0.8])             # going yellow before it dies
        frond(p, top + UP * (0.12 - 0.62 * a) + heading(turn) * 0.09, turn, rise, size, bend, 92 if a > 0.08 else 60, 1.12 if a > 0.08 else 0.55, blades, c=c,
              v=np.interp(a, [0, 0.3, 0.7, 1], [0.75, 0.42, 0.05, -0.25]), droop=np.interp(a, [0, 0.4, 1], [0.05, 0.40, 1.05]), rib=0.024,
              roll=p.rng.uniform(-0.9, 0.9), rib_c=rib, angle=(70, 22), side_bend=p.rng.normal(0, 0.12), keep=np.interp(a, [0, 0.6, 1], [1, 0.99, 0.93]))
    for k in range(old):
        turn = p.rng.uniform(0, TAU)
        frond(p, top - UP * 0.60 + heading(turn) * 0.12, turn, -0.9, long * 0.85, 0.75, 62, 0.85, dead, c=DRY * p.rng.uniform(0.8, 1.1), v=-0.5, droop=1.5,
              rib=0.022, rib_c=(0.24, 0.16, 0.09), keep=0.75, hang=0.5, ragged=0.35, flutter=0.10)
        p.fronds[-1] = (*p.fronds[-1][:4], np.array([2.6, 1.0, 1.6]) * 0.75, *p.fronds[-1][5:])
    # brown cloth between the feet of the fronds, and stubs of cut ones
    for k in range(26):
        turn = k * GOLDEN
        d = heading(turn)
        y = -0.55 + 0.55 * k / 26
        p.tube("stem", [top + UP * y + d * 0.08, top + UP * (y + 0.16) + d * 0.17, top + UP * (y + 0.30) + d * 0.24], [0.055, 0.042, 0.03], 4,
               np.array([0.23, 0.17, 0.10]) * 2 * p.rng.uniform(0.7, 1.2), tile="plain", sway=0.22, phase=0.5, cap=True)
    p.ball("stem", top - UP * 0.18, 0.17 * girth + 0.02, np.array([0.20, 0.145, 0.085]) * 2, "plain", squash=2.4, sway=0.22, phase=0.5, bump=0.06)
    for k in range(bunches):
        a = k / max(bunches - 1, 1)
        kind = nut[min(int(a * len(nut)), len(nut) - 1)]
        nuts(p, top - UP * (0.08 + 0.36 * a), k * GOLDEN + 0.6, NUT[kind], int(p.rng.integers(6, 13)), 0.112 * np.interp(a, [0, 0.35, 1], [0.55, 0.95, 1.0]),
             drop=np.interp(a, [0, 1], [0.2, 0.62]))
    return top


def coconut_light(name, p, line, every=1, c=GREY, nut="pale", tint=1.0):
    def crown(far):
        far.ball("fruit", line[-1] - UP * 0.35, 0.36, np.array(NUT[nut]) * 1.5, sway=0.22, phase=0.5, rings=3, sides=5)
    return far_palm(name, p, every, line, [0.26, 0.15, 0.14, 0.13, 0.12], "bark_palm", c, extra=(crown,))


@plant("CoconutStraight", trunk=0.17, light=True)
def _(p):
    line = trunk_line(12.2, 0.5, wave=0.12, turn=0.4)
    coconut(p, 12.2, line, 32, 5.0)
    return coconut_light("CoconutStraightFar", p, line)


@plant("CoconutLean", trunk=0.17, light=True)
def _(p):
    """Grown towards the light: it leaves the ground slanted and straightens higher up."""
    line = trunk_line(10.6, 3.2, sweep=0.75, wave=0.1)
    coconut(p, 10.6, line, 30, 4.8, old=3)
    return coconut_light("CoconutLeanFar", p, line)


@plant("CoconutTall", trunk=0.16, light=True)
def _(p):
    """An old one: tall and thin, a small crown, few nuts."""
    line = trunk_line(16.5, 1.3, sweep=0.35, wave=0.28)
    coconut(p, 16.5, line, 26, 4.3, old=2, girth=0.92, bunches=5, tint=(1.05, 0.97, 0.9))
    return coconut_light("CoconutTallFar", p, line)


@plant("CoconutYoung", trunk=0.0, light=True)
def _(p):
    """A few years old: fronds straight out of the ground."""
    blades = [leaf("palm", [0.027, 0.024], [0.25, 0.66], fold=-0.5, bend=b) for b in (0.2, 0.5)]
    p.tube("bark_palm", [[0, -0.2, 0], [0.02, 0.25, 0], [0.03, 0.7, 0]], [0.24, 0.20, 0.12], 10, GREY * 0.8, 0.9)
    for k in range(13):
        a = k / 12
        frond(p, np.array([0.03, 0.62 - 0.45 * a, 0]) + heading(k * GOLDEN) * 0.06, k * GOLDEN, np.interp(a, [0, 0.3, 1], [1.45, 1.2, 0.62]), 3.7 * np.interp(a, [0, 0.3, 1], [0.7, 1, 0.8]),
              np.interp(a, [0, 1], [0.35, 1.05]), 62, 0.85, blades, c=np.array([1.12, 1.08, 0.95]), v=0.35 - 0.25 * a, droop=0.12 + 0.35 * a, bare=0.24, rib=0.022, sway=(0.1, 0.7))
    return far_palm("CoconutYoungFar", p, 1, None, None, None, None)


@plant("KingCoconut", trunk=0.14, light=True)
def _(p):
    """Thambili: a smaller palm of front gardens, with yellow ribs and orange nuts."""
    line = trunk_line(6.8, 0.5, sweep=0.3, wave=0.1)
    coconut(p, 6.8, line, 27, 4.1, nut=("orange", "orange"), old=1, tint=(1.10, 1.03, 0.85), girth=0.82, bunches=7, rib=(0.62, 0.40, 0.05))
    return coconut_light("KingCoconutFar", p, line, nut="orange")


def slim(p, line, radius, ring, c, shaft, fronds, long, count, blade, wide, bend, rise, v, droop, swell=0.02, shaft_c=(0.9, 1.05, 0.8), blend=None, angle=(62, 26), curl=0.3, roll=0.4, tint=1.0,
         shape=None, slot="bark_smooth"):
    """Palms with a green sleeve between trunk and crown."""
    ringed(p, slot, line, np.array([1.12, 1.03, 1, 0.92, 0.88]) * radius, swell, ring, 0.05, c, 0.8, sides=10, blend=blend, swell=0.3)
    d = unit(line[-1] - line[-6])
    foot, head = line[-1] - d * 0.02, line[-1] + d * shaft
    p.tube("stem", [foot, foot + d * shaft * 0.12, foot + d * shaft * 0.5, foot + d * shaft * 0.85, head], np.array([1.0, 1.45, 1.35, 0.95, 0.6]) * radius, 10, np.array(shaft_c), tile="stem", sway=0.24, phase=0.5)
    blades = [leaf("palm", [0.5, 0.46], [0.25, 0.7], fold=-0.35, bend=b) for b in (curl, curl * 2)]
    for k in range(fronds):
        a = k / max(fronds - 1, 1)
        turn = k * GOLDEN + p.rng.normal(0, 0.12)
        frond(p, head - d * 0.15 * a + heading(turn) * radius * 0.4, turn, np.interp(a, [0, 1], rise) + p.rng.normal(0, 0.05), long * np.interp(a, [0, 0.2, 1], [0.6, 1, 0.95]), np.interp(a, [0, 1], bend),
              count, blade, blades, wide=wide, c=np.array([1.0, 1.0, 0.95]) * tint * np.interp(a, [0, 1], [1.1, 0.95]), v=v - 0.25 * a, droop=droop * (0.6 + 0.7 * a), bare=0.12, angle=angle,
              rib=0.013 + long * 0.002, roll=p.rng.uniform(-roll, roll), rib_c=(0.26, 0.34, 0.10), shape=shape)
    return head


def areca(p, height, lean, fronds):
    """Areca catechu, puwak: a thin straight trunk with pale rings, green near the top, and orange nuts below the sleeve."""
    line = trunk_line(height, lean, wave=0.05)
    head = slim(p, line, 0.062, 0.16, GREY * 0.95, 0.85, fronds, 1.75, 24, 0.62, 0.062 * 2, (0.9, 1.9), (1.35, 0.35), 0.35, 0.35, swell=0.035, blend=(0.55, (0.62, 0.86, 0.42)),
                shape=([0, 0.2, 0.6, 0.9, 1], [0.55, 0.9, 1.0, 0.85, 0.6]))
    for k in range(2):
        a = p.rng.uniform(0, TAU)
        for j in range(26):
            d = heading(a + p.rng.normal(0, 0.55), p.rng.uniform(-1.2, 0.2))
            at = line[-1] - UP * 0.10 * (k + 1) + d * p.rng.uniform(0.12, 0.42)
            p.tube("stem", [line[-1] - UP * 0.10 * (k + 1), at], [0.008, 0.004], 3, np.array([0.45, 0.42, 0.14]) * 2, tile="plain", sway=0.24, phase=0.5)
            p.ball("fruit", at, 0.022, np.array((0.80, 0.30, 0.03) if k == 0 else (0.18, 0.30, 0.05)) * 2, squash=1.35, sway=0.24, phase=0.5, rings=4, sides=5)
    return line


@plant("Areca", trunk=0.07, light=True)
def _(p):
    line = areca(p, 9.4, 0.25, 8)
    return far_palm("ArecaFar", p, 1, line, [0.09, 0.065, 0.06], "bark_smooth", GREY * 0.9, segs=3)


@plant("ArecaShort", trunk=0.07, light=True)
def _(p):
    line = areca(p, 6.3, -0.12, 9)
    return far_palm("ArecaShortFar", p, 1, line, [0.09, 0.065, 0.06], "bark_smooth", GREY * 0.9, segs=3)


@plant("KingPalm", trunk=0.13, light=True)
def _(p):
    """The palm of front gardens and gates: pale ringed trunk, long green sleeve, a round head of arching fronds."""
    line = trunk_line(5.4, 0.1, wave=0.03)
    slim(p, line, 0.115, 0.13, np.array([1.25, 1.22, 1.15]), 1.05, 11, 2.5, 44, 0.66, 0.036 * 2, (1.0, 1.9), (1.35, 0.25), 0.15, 0.55, swell=0.08, roll=1.1)
    return far_palm("KingPalmFar", p, 1, line, [0.19, 0.12, 0.11], "bark_smooth", GREY * 1.2)


@plant("Kitul", trunk=0.21, light=True)
def _(p):
    """Caryota urens: twice divided fronds with leaflets like the tail of a fish, and flowers that hang like the tail of a horse."""
    line = trunk_line(9.0, 0.3, wave=0.08)
    top = ringed(p, "bark_smooth", line, np.array([0.21, 0.205, 0.20, 0.185, 0.17]), 0.05, 0.42, 0.035, np.array([1.02, 1.0, 0.95]), 1.2, sides=14, swell=0.3)
    tail = leaf("palm", [0.20, 0.33, 0.42], [0.35, 0.62, 0.86], mid=False, rake=[0, 0, 0.10], tip=0.10, fold=0.1, bend=0.35)
    for k in range(12):
        a = k / 11
        turn = k * GOLDEN
        phase = p.rng.random()
        base = top - UP * (3.0 * a ** 1.3) + heading(turn) * 0.13
        t = np.linspace(0, 1, 13)
        rise, bend = np.interp(a, [0, 0.4, 1], [1.35, 0.95, 0.35]), np.interp(a, [0, 1], [0.7, 1.25])
        long = 4.3 * np.interp(a, [0, 0.2, 1], [0.7, 1, 0.95])
        way = heading(turn, rise - bend * t ** 1.2)
        rib = base + np.concatenate([[np.zeros(3)], np.cumsum(way[1:] * long / 12, 0)])
        p.tube("stem", rib, np.interp(t, [0, 0.1, 1], [0.075, 0.045, 0.008]), 5, np.array([0.24, 0.32, 0.10]) * 2, tile="plain", sway=0.22 + 0.5 * t ** 1.5, phase=phase)
        S0 = np.array([-np.sin(turn), 0, np.cos(turn)])
        pairs = 15
        reach = np.zeros(15)
        for j in range(pairs * 2):
            s = 0.16 + 0.84 * (j // 2 + 0.5) / pairs
            hand = 1 if j % 2 else -1
            at, T = np.array([np.interp(s, t, rib[:, i]) for i in range(3)]), unit(np.array([np.interp(s, t, way[:, i]) for i in range(3)]))
            size = 1.25 * np.interp(s, [0.16, 0.4, 0.8, 1], [0.8, 1, 0.75, 0.4]) * p.rng.uniform(0.9, 1.1)
            ang = np.interp(s, [0.16, 1], [1.25, 0.5])
            D = unit(T * np.cos(ang) + S0 * hand * np.sin(ang) + UP * 0.15)
            u = np.linspace(0, 1, 5)
            twig = at + D * (u * size)[:, None] - UP * (0.42 * size * u ** 2)[:, None]
            sw = 0.22 + 0.5 * s ** 1.5
            p.tube("stem", twig, np.linspace(0.011, 0.003, 5), 3, np.array([0.24, 0.32, 0.10]) * 2, tile="plain", sway=sw + 0.12 * u, phase=phase)
            n = 9
            q = np.repeat(0.12 + 0.88 * (np.arange(n) + 0.5) / n, 2)
            h = np.tile([1.0, -1.0], n)
            here = np.stack([np.interp(q, u, twig[:, i]) for i in range(3)], 1)
            dd = unit(np.stack([np.interp(q, u, np.gradient(twig[:, i], u)) for i in range(3)], 1))
            side = unit(np.cross(dd, UP))
            lean = p.rng.normal(0, 0.15, (len(q), 3))
            p.leaves(tail, here, dd * 0.65 + side * (h * 0.8)[:, None] - UP * 0.45 + lean, UP + dd * 0.4 + lean, 0.21 * p.rng.uniform(0.75, 1.15, len(q)),
                     np.array([0.86, 0.92, 0.9]) * p.rng.uniform(0.85, 1.15, (len(q), 1)), sw + 0.1 * q, 0.15, phase)
            reach[min(int(s * 14), 14)] = size * 0.8
        reach = np.interp(np.linspace(0, 1, 15), np.nonzero(reach)[0] / 14, reach[reach > 0])
        reach[:2] = 0
        line15 = np.stack([np.interp(np.linspace(0, 1, 15), t, rib[:, i]) for i in range(3)], 1)
        p.fronds = getattr(p, "fronds", []) + [(line15, S0, reach, 0.35, np.array([0.86, 0.92, 0.9]), 0.22 + 0.5 * np.linspace(0, 1, 15) ** 1.5, phase)]
    for k, (y, c) in enumerate(((1.0, (0.34, 0.36, 0.10)), (2.1, (0.30, 0.12, 0.05)))):
        a = 1.1 + k * 2.4
        root, d = top - UP * y + heading(a) * 0.17, heading(a)
        p.tube("stem", [root, root + d * 0.35 + UP * 0.12, root + d * 0.55 - UP * 0.15], [0.05, 0.045, 0.03], 6, np.array([0.26, 0.32, 0.10]) * 2, tile="plain", sway=0.24, phase=0.5)
        for j in range(46):
            o = heading(p.rng.uniform(0, TAU)) * 0.17 * p.rng.random() ** 0.5
            q = root + d * 0.5 - UP * 0.08
            long = p.rng.uniform(1.5, 2.2)
            p.tube("stem", [q, q + o - UP * 0.25, q + o * 1.3 - UP * long * 0.6, q + o * 1.2 - UP * long], [0.012, 0.019, 0.017, 0.008], 4, np.array(c) * 2 * p.rng.uniform(0.75, 1.25), tile="skin",
                   sway=np.array([0.24, 0.27, 0.34, 0.45]), phase=p.rng.random())
    far = far_palm("KitulFar", p, 1, line, [0.23, 0.2, 0.19, 0.17], "bark_smooth", GREY, wide=0.95, dark=0.62)
    far.tube("stem", [top - UP * 1.2 + heading(1.1) * 0.5, top - UP * 3.2 + heading(1.1) * 0.6], [0.16, 0.10], 4, np.array([0.30, 0.30, 0.10]) * 1.6, tile="plain", sway=0.3)
    return far


# ---------------------------------------------------------------- banana

def banana_leaf(p, base, turn, rise, long, bend, torn, c, tile="banana", half=0.30, sag=0.35, sway=(0.25, 0.9), dead=False):
    """A blade up to 2.4 m long that the wind has torn along its veins. Each piece hangs at its own angle."""
    n = 26
    t = np.linspace(0, 1, n)
    way = heading(turn, np.maximum(rise - bend * t ** 1.25, -1.5))
    line = np.asarray(base) + np.concatenate([[np.zeros(3)], np.cumsum((way[1:] + way[:-1]) / 2 * long / (n - 1), 0)])
    phase = p.rng.random()
    sw = sway[0] + (sway[1] - sway[0]) * t ** 1.4
    p.tube("stem", line[::3], np.interp(t[::3], [0, 0.15, 1], [0.030, 0.021, 0.004]), 5, np.array([0.40, 0.46, 0.14]) * (2 if not dead else 1) * np.array([1, 0.9 if dead else 1, 1]), tile="plain", sway=sw[::3], phase=phase)
    S0 = np.array([-np.sin(turn), 0, np.cos(turn)])
    foot = 0.17
    wide = lambda s: half * np.interp((s - foot) / (1 - foot), [0, 0.06, 0.2, 0.6, 0.85, 0.95, 1], [0.25, 0.62, 0.92, 1.0, 0.78, 0.48, 0.05])
    v, f, uv, nn, ww = [], [], [], [], []
    for hand in (1, -1):
        cuts = [foot]
        while cuts[-1] < 0.995:
            cuts.append(min(cuts[-1] + (p.rng.uniform(0.018, 0.09) if p.rng.random() < torn else p.rng.uniform(0.10, 0.22)), 1.0))
        fall = 0.0
        for s0, s1 in zip(cuts, cuts[1:]):
            fall = 0.55 * fall + p.rng.normal(0, 0.22) * torn + (abs(p.rng.normal(0, 0.55)) if p.rng.random() < torn * 0.35 else 0)
            rows = max(2, int((s1 - s0) / 0.05) + 1)
            ss = np.linspace(s0, s1, rows)
            q = np.array([0.0, 0.35, 0.7, 1.0])
            shrink = (0.10 if s1 - s0 < 0.1 else 0.03) * torn
            sp = ss[:, None] + (np.linspace(0.5, -0.5, rows)[:, None] * shrink * (s1 - s0) * 4 * q ** 2)
            at = np.stack([np.interp(sp, t, line[:, i]) for i in range(3)], -1)
            T = unit(np.stack([np.interp(sp, t, way[:, i]) for i in range(3)], -1))
            N = np.cross(S0, T)
            N = np.where(N[..., 1:2] < 0, -N, N)
            drop = 0.28 - (sag + fall + (0.9 if dead else 0)) * q[None] * 1.5          # up near the rib, down at the edge
            drop = np.maximum(drop, -1.45)
            w = wide(ss)[:, None] * q
            step = np.diff(np.concatenate([np.zeros((rows, 1)), w], 1), axis=1)
            run_out, run_up = np.cumsum(step * np.cos(drop), 1), np.cumsum(step * np.sin(drop), 1)
            lead = 0.18 * w                                   # the veins run a little towards the tip
            pos = at + S0 * (hand * run_out)[..., None] + N * run_up[..., None] + T * lead[..., None]
            ripple = 0.012 * np.sin(sp * 60 + hand) * q
            pos = pos + N * ripple[..., None]
            b = len(np.concatenate(v)) if v else 0
            i, j = np.meshgrid(np.arange(rows - 1), np.arange(3), indexing="ij")
            k = (i * 4 + j).ravel()
            tri = np.concatenate([np.stack([k, k + 1, k + 5], 1), np.stack([k, k + 5, k + 4], 1)])
            pv = pos.reshape(-1, 3)
            g = np.cross(pv[tri[:, 1]] - pv[tri[:, 0]], pv[tri[:, 2]] - pv[tri[:, 0]])
            if (g * N.reshape(-1, 3)[tri[:, 0]]).sum() < 0:
                tri, g = tri[:, ::-1], -g
            nv = np.zeros_like(pv)
            for z in range(3):
                np.add.at(nv, tri[:, z], g)
            v.append(pv); f.append(tri + b); nn.append(unit(nv))
            uv.append(tile_uv(tile, np.broadcast_to(q, (rows, 4)), np.repeat(((ss * 2.3) % 0.8 + 0.1)[:1] + (ss - s0) * 1.5, 4).reshape(rows, 4) % 1.0).reshape(-1, 2) if not dead
                      else tile_uv(tile, np.broadcast_to(q, (rows, 4)), np.repeat(ss, 4).reshape(rows, 4)).reshape(-1, 2))
            ww.append(np.clip(np.interp(ss, t, sw)[:, None] + 0.16 * q, 0, 1).ravel())
    v, f, uv, nn, ww = np.concatenate(v), np.concatenate(f), np.concatenate(uv), np.concatenate(nn), np.concatenate(ww)
    p.add("leaf", v, f, nn, uv, c, ww, phase)
    if not hasattr(p, "blades"):
        p.blades = []
    p.blades.append((line, S0, half, np.asarray(c) * np.ones(3), sw, phase, sag + (0.9 if dead else 0)))


def banana_stem(p, x, z, height, leaves, long, lean=0.0, turn=0.0, torn=0.7, dead=2, bunch=False, tint=1.0):
    """The false trunk is rolled leaf stalks: green, streaked with brown, loose dry ends at the foot."""
    d = heading(turn)
    foot = np.array([x, 0, z])
    t = np.linspace(0, 1, 8)
    line = foot + UP * (height * t)[:, None] + d * (lean * t ** 2)[:, None]
    line[0, 1] = -0.15
    r = height * 0.043 + 0.02
    p.tube("stem", line, r * np.interp(t, [0, 0.1, 0.6, 1], [1.25, 1.05, 0.85, 0.55]), 10, np.array([1.0, 1.0, 0.95]) * p.rng.uniform(0.85, 1.1), tile="stem", sway=0.25 * t ** 2, phase=p.rng.random())
    top = line[-1]
    for k in range(leaves):
        a = k / max(leaves - 1, 1)
        banana_leaf(p, top - UP * 0.35 * a * height / 3 + heading(k * 2.4 + turn) * 0.03, k * 2.4 + turn + p.rng.normal(0, 0.2), np.interp(a, [0, 0.3, 1], [1.42, 1.12, 0.62]) + p.rng.normal(0, 0.08),
                    long * np.interp(a, [0, 0.25, 1], [0.8, 1.0, 0.92]), np.interp(a, [0, 0.4, 1], [0.45, 1.25, 1.95]), torn * np.interp(a, [0, 0.3, 1], [0.15, 0.7, 1.15]),
                    np.array([1.05, 1.03, 1.0]) * tint * np.interp(a, [0, 1], [1.12, 0.92]) * p.rng.uniform(0.92, 1.08), half=0.29 * long / 2.2)
    for k in range(dead):
        banana_leaf(p, top - UP * (0.35 + 0.22 * k) * height / 3, p.rng.uniform(0, TAU), -0.5, long * 0.72, 0.95, 1.0, np.array([1.05, 1.0, 1.0]) * p.rng.uniform(0.7, 1.1), "drypalm", half=0.13, dead=True, sway=(0.22, 0.5))
    if bunch:
        a = turn + 0.8
        o = heading(a)
        stalk = np.array([top, top + o * 0.22 + UP * 0.18, top + o * 0.48 + UP * 0.02, top + o * 0.60 - UP * 0.45, top + o * 0.62 - UP * 1.25])
        p.tube("stem", stalk, [0.035, 0.032, 0.03, 0.028, 0.018], 7, np.array([0.24, 0.32, 0.08]) * 2, tile="plain", sway=0.26, phase=0.3)
        for h in range(7):
            y = 0.02 - 0.115 * h
            at = top + o * (0.55 + 0.01 * h) + UP * (y - 0.12)
            m = 13 - h
            for j in range(m):
                b = j / m * TAU + h * 0.4
                q = heading(b)
                s = 0.155 * np.interp(h, [0, 6], [1, 0.72])
                u = np.linspace(0, 1, 5)
                path = at + q * (0.045 + s * np.sin(u * 1.9) * 0.62)[:, None] + UP * (s * (1 - np.cos(u * 1.9)) * 0.75 - 0.02)[:, None]
                p.tube("fruit", path, np.array([0.008, 0.018, 0.020, 0.017, 0.005]), 5, np.array([0.24, 0.36, 0.06]) * 2 * p.rng.uniform(0.85, 1.1), tile="skin", sway=0.27, phase=0.3)
        p.ball("fruit", stalk[-1] - UP * 0.10, 0.065, np.array([0.20, 0.035, 0.055]) * 2, squash=2.0, sway=0.3, phase=0.3, rings=8, sides=9)
        for k in range(3):
            q = heading(k * 2.1)
            p.leaves(leaf("petal", [0.32, 0.34], fold=0.5, bend=-0.6, foot=0.1), [stalk[-1] - UP * 0.02], [q * 0.6 - UP * 0.8], [q], 0.17, np.array([0.30, 0.05, 0.09]), 0.3, 0.02, 0.3)
    return top


def banana_light(name, p):
    """Two strips for each leaf and a pipe for each trunk."""
    far = Plant(name)
    for line, S0, half, c, sw, phase, sag in p.blades:
        k = np.array([4, 11, 18, 25])
        mid, w = line[k], half * np.array([0.7, 1, 0.9, 0.05])
        for hand in (1, -1):
            v = np.stack([mid, mid + S0 * (hand * w * 0.85)[:, None] - UP * (w * sag * 0.9)[:, None]], 1).reshape(-1, 3)
            f = np.concatenate([[(2 * i, 2 * i + 1, 2 * i + 3), (2 * i, 2 * i + 3, 2 * i + 2)] for i in range(3)])
            g = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]])
            f = np.where((g[:, 1] < 0)[:, None], f[:, ::-1], f)
            far.add("leaf", v, f, np.tile(unit(UP + S0 * hand * 0.4), (8, 1)), tile_uv("banana" if c[0] > 0 else "dry", np.tile([0.1, 0.8], 4), np.repeat(np.linspace(0.1, 0.9, 4), 2)), c * 0.85, np.repeat(sw[k], 2), phase)
    return far


@plant("Banana", trunk=0.12, light=True)
def _(p):
    """A clump: the mother plant, two that follow and small suckers."""
    stems = [(0, 0, 2.7, 9, 2.25, 0.25, 0.3), (0.55, 0.35, 2.1, 8, 2.0, 0.2, 2.2), (-0.45, 0.5, 1.5, 7, 1.7, 0.1, 4.0)]
    for x, z, h, n, long, lean, turn in stems:
        banana_stem(p, x, z, h, n, long, lean, turn)
    for x, z, h in ((0.2, -0.5, 0.55), (-0.5, -0.15, 0.4)):
        banana_stem(p, x, z, h, 4, 0.95, 0, p.rng.uniform(0, 6), torn=0.1, dead=0, tint=1.12)
    far = banana_light("BananaFar", p)
    for x, z, h, *_ in stems:
        far.tube("stem", [[x, 0, z], [x, h, z]], [0.13, 0.08], 4, 0.9, tile="stem")
    return far


@plant("BananaFruit", trunk=0.13, light=True)
def _(p):
    """With a bunch of green fruit and the purple flower below it."""
    stems = [(0, 0, 3.1, 8, 2.4, 0.45, 0.8), (-0.6, 0.3, 2.0, 8, 2.0, 0.1, 3.6)]
    for k, (x, z, h, n, long, lean, turn) in enumerate(stems):
        banana_stem(p, x, z, h, n, long, lean, turn, bunch=k == 0, dead=3 if k == 0 else 1, torn=0.85)
    banana_stem(p, 0.45, -0.4, 0.7, 5, 1.1, 0, 1.0, torn=0.15, dead=0, tint=1.1)
    far = banana_light("BananaFruitFar", p)
    for x, z, h, *_ in stems:
        far.tube("stem", [[x, 0, z], [x, h, z]], [0.14, 0.08], 4, 0.9, tile="stem")
    return far


# ---------------------------------------------------------------- bamboo

@plant("Bamboo", trunk=0.55, light=True)
def _(p):
    """Bambusa vulgaris: a tight clump that opens like a fountain, stems yellow or green, thin leaves on fine twigs."""
    blades = [leaf("palm", [0.075], [0.36], mid=False), leaf("palm", [0.068, 0.045], [0.25, 0.65], mid=False, bend=0.8)]
    stems = []
    for k in range(24):
        a = k * GOLDEN
        r0 = 0.62 * np.sqrt((k + 0.5) / 24)
        height, out = p.rng.uniform(8.0, 11.5), p.rng.uniform(1.4, 3.6) * (0.5 + r0)
        t = np.linspace(0, 1, 30)
        d = heading(a + p.rng.normal(0, 0.35))
        line = heading(a) * r0 + d * (out * t ** 2.4)[:, None] + UP * (height * (t - 0.17 * t ** 4))[:, None]
        line[0, 1] = -0.2
        yellow = p.rng.random() < 0.55
        c = np.array([0.62, 0.50, 0.09] if yellow else [0.24, 0.34, 0.08]) * 2 * p.rng.uniform(0.8, 1.1)
        r = 0.043 * p.rng.uniform(0.8, 1.15) * np.interp(t, [0, 0.4, 1], [1, 0.9, 0.12]) * (1 + 0.10 * (np.arange(30) % 2))
        phase = p.rng.random()
        sway = 0.75 * t ** 2.2
        p.tube("stem", line, r, 7, np.clip(c * (1 - 0.18 * (np.arange(30) % 2))[:, None], 0, 2), tile="plain", sway=sway, phase=phase)
        stems.append((line, r))
        for j in range(8, 30):
            for m in range(2 if j < 12 else 4):
                b = p.rng.uniform(0, TAU)
                go = unit(heading(b, p.rng.uniform(-0.2, 0.7)) + d * 0.35)
                size = p.rng.uniform(0.5, 1.15) * np.interp(j, [8, 14, 29], [0.6, 1, 0.65])
                u = np.linspace(0, 1, 3)
                twig = line[j] + go * (size * u)[:, None] - UP * (0.30 * size * u ** 2)[:, None]
                p.tube("stem", twig, [0.006, 0.004, 0.002], 3, np.array([0.26, 0.30, 0.09]) * 2, tile="plain", sway=np.minimum(sway[j] + 0.15 * u, 1), phase=phase)
                n = 12
                s = np.linspace(0.15, 1, n)
                at = np.stack([np.interp(s, u, twig[:, i]) for i in range(3)], 1)
                w = heading(b + np.tile([0.8, -0.8], n)[:n] + p.rng.normal(0, 0.35, n), p.rng.uniform(-1.1, 0.0, n))
                p.leaves(blades, at, w + go * 0.5, UP + p.rng.normal(0, 0.35, (n, 3)), p.rng.uniform(0.19, 0.31, n), np.array([0.92, 1.04, 0.95]) * p.rng.uniform(0.8, 1.2, (n, 1)), min(sway[j] + 0.12, 0.9), 0.12, phase)
    return light("BambooFar", p, 46, [(q[[0, 10, 20]], r[[0, 10, 20]] * 1.3, "stem", np.array([0.75, 0.75, 0.2])) for q, r in stems[::3]], dark=0.75)
