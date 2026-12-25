"""What is sold in the shops: which goods stand on a shelf, vegetables and clothes. Made of the pieces of inside_mesh.py."""
import functools
import math

import numpy as np

from inside_mesh import (BLACK, BLUE, CHROME, DARK, GREEN, GREY, GROUPS, ORANGE, RED, SHEETS, TAU, WHITE, YELLOW, Mesh, at, blend, bottle, can, carton, folded, jar, lying,
                         paint_tin, pillow, piece, scan, shade, some, tin, tub, unit)

GLASS_GREEN, AMBER, CLEAR = (0.06, 0.16, 0.09), (0.16, 0.05, 0.008), (0.52, 0.60, 0.62)


def widest(name, widths, room):
    """The largest of the usual widths that still goes under the next shelf."""
    fits = [w for w in widths if w / SHEETS[name]["aspect"] < room * 0.96]
    return max(fits) if fits else None


def one(*ways):
    """A chooser that takes one of several, each with its weight."""
    makers, weights = zip(*ways)

    def choose(r, room):
        for _ in range(12):
            got = r.choices(makers, weights)[0](r, room)
            if got:
                return got
        return soap(r, room)
    return choose


def packet(r, room):
    name = some(r, "food")
    k = int(name[4:])
    w = widest(name, [(0.095, 0.11), (0.12, 0.10), (0.14, 0.11), (0.165, 0.13)][k % 4], room)
    if not w:
        return None
    thing, size = carton(name, w, round(w * 0.38, 3)) if k % 3 == 0 else pillow(name, w, round(w * 0.36, 3))
    return thing, size, r.randint(1, 3), 1


def noodles(r, room):
    name = some(r, "noodles")
    w = widest(name, (0.13, 0.10), room)
    return (*pillow(name, w, 0.036), r.randint(2, 4), 1) if w else None


def biscuits(r, room):
    name = some(r, "biscuits")
    w = 0.17 + 0.012 * (int(name[8:]) % 4)
    return *carton(name, round(w, 3), 0.055), r.randint(1, 2), r.randint(2, 6)


def soap(r, room):
    return *carton(some(r, "soap"), 0.092, 0.034), r.randint(2, 4), r.randint(2, 7)


def toothpaste(r, room):
    return *carton(some(r, "tube"), 0.19, 0.036), r.randint(1, 2), r.randint(2, 6)


def care(r, room):
    name = some(r, "care")
    w = widest(name, (0.17, 0.14, 0.11), room)
    return (*(carton(name, w, 0.06) if int(name[4:]) % 2 else pillow(name, w, 0.05)), r.randint(1, 3), 1) if w else None


def tins(r, room):
    name, w, h = r.choice([("wrap7", 0.037, 0.11), ("wrap8", 0.037, 0.11), ("wrap16", 0.037, 0.082), ("wrap7", 0.042, 0.062), ("wrap8", 0.042, 0.062)])
    return (*tin(name, w, h), r.randint(2, 4), r.randint(1, 4)) if h < room else None


def jars(r, room):
    k = r.choice([("wrap2", (0.20, 0.012, 0.03), RED), ("wrap3", (0.12, 0.045, 0.012), YELLOW), ("wrap11", (0.05, 0.018, 0.005), DARK)])
    return *jar(k[0], 0.036, 0.115, k[1], k[2]), r.randint(2, 4), r.randint(1, 2)


def tubs(r, room):
    return *tub(r.choice(["wrap9", "wrap10"]), 0.055, 0.075), r.randint(1, 3), r.randint(1, 3)


def sauces(r, room):
    name, colour, cap = r.choice([("wrap0", (0.32, 0.012, 0.008), WHITE), ("wrap1", (0.34, 0.03, 0.006), GREEN), ("wrap5", (0.13, 0.05, 0.015), RED), ("wrap6", (0.012, 0.006, 0.004), RED), ("wrap11", (0.05, 0.018, 0.005), YELLOW)])
    return (*bottle(name, 0.030, 0.225, colour, cap, "sauce"), r.randint(2, 4), 1) if room > 0.235 else None


def oils(r, room):
    return (*bottle("wrap4", 0.038, 0.25, (0.62, 0.52, 0.22), GREEN, "oil"), r.randint(2, 4), 1) if room > 0.26 else None


def liquids(r, room):
    name, colour, cap = r.choice([("wrap12", (0.05, 0.20, 0.03), YELLOW), ("wrap13", (0.20, 0.04, 0.32), WHITE), ("wrap14", (0.02, 0.22, 0.42), YELLOW), ("wrap15", (0.04, 0.07, 0.36), RED), ("wrap13", (0.55, 0.12, 0.25), WHITE)])
    h, r0 = (0.20, 0.030) if name in ("wrap12", "wrap13") else (0.25, 0.038)
    return (*bottle(name, r0, h, colour, cap, "pump", "satin"), r.randint(2, 4), 1) if room > h * 1.06 else None


def drink(k, big=False):
    colour, cap = [((0.03, 0.008, 0.003), RED), ((0.62, 0.17, 0.01), ORANGE), ((0.30, 0.50, 0.10), GREEN), ((0.60, 0.42, 0.50), (0.3, 0.02, 0.3)), ((0.32, 0.17, 0.05), YELLOW), ((0.42, 0.02, 0.06), RED),
                   ((0.45, 0.56, 0.62), BLUE), ((0.45, 0.56, 0.60), (0.01, 0.25, 0.22)), ((0.62, 0.52, 0.40), RED), ((0.70, 0.33, 0.02), GREEN)][k]
    return bottle(f"drink{k}", *((0.046, 0.31) if big else (0.032, 0.225)), colour, cap)


def drinks(r, room):
    big = room > 0.32 and r.random() < 0.6
    return (*drink(r.randrange(10), big), r.randint(2, 4), 1) if room > 0.235 else None


def syrups(r, room):
    name = some(r, "syrup")
    return *carton(name, 0.125, 0.052), r.randint(1, 3), r.randint(2, 4)


def medicines(r, room):
    name = some(r, "medicine")
    w = 0.075 + 0.010 * (int(name[8:]) % 5)
    return *carton(name, round(w, 3), 0.045), r.randint(1, 3), r.randint(2, 6)


def balms(r, room):
    name = some(r, "herbal")
    return *jar(name, 0.026, 0.055, GLASS_GREEN, YELLOW), r.randint(3, 6), r.randint(1, 2)


def phone_boxes(r, room):
    name = some(r, "phonebox")
    return (*carton(name, 0.088, 0.05), r.randint(1, 3), 1) if room > 0.165 else None


def appliances(r, room):
    name = some(r, "appliance")
    w = widest(name, (0.40, 0.33, 0.27, 0.2), room)
    return (*carton(name, w, 0.24), 1, 2) if w else None


def hardware_boxes(r, room):
    name = some(r, "parts")
    w = 0.10 + 0.015 * (int(name[5:]) % 3)
    return *carton(name, round(w, 3), 0.07), r.randint(1, 3), r.randint(2, 5)


def oil_cans(r, room):
    name = some(r, "oil")
    colour = shade(SHEETS[name]["edge"], 0.9)
    w, h = r.choice([(0.19, 0.27), (0.12, 0.21)])
    return (*can(name, w, h, tuple(round(c, 3) for c in colour)), r.randint(1, 3), 1) if h < room else None


def paints(r, room):
    k = r.randrange(8)
    rr, h, big = r.choice([(0.085, 0.19, False), (0.055, 0.12, False), (0.14, 0.27, True), (0.085, 0.19, False)])
    return (*paint_tin(f"paint{k}", rr, h, big), r.randint(1, 3), 2 if h < 0.2 else 1) if h < room else None


def cloth_stack(kinds):
    names = [n for k in kinds for n in GROUPS[k]]

    def choose(r, room):
        w = 0.27
        return *folded(r.choice(names), w, 0.034, 0.26), 1, int(r.uniform(0.6, 0.97) * room / 0.034)
    return choose


grocery = one((packet, 5), (noodles, 1), (biscuits, 1.6), (tins, 1.4), (jars, 1), (sauces, 1), (tubs, 0.4), (oils, 0.4))
household = one((soap, 2), (toothpaste, 1.2), (care, 2), (liquids, 2.4))
medicine = one((medicines, 6), (syrups, 1.4), (balms, 0.5))


@functools.lru_cache(None)
def book(name, w, h, d):
    """A book that stands with its back to the customer: the edge colour with a strip of the cover on it."""
    m = Mesh(f"book {name} {w} {h} {d}")
    slot = SHEETS[name]["sheet"].removeprefix("inside_")
    c = SHEETS[name]["edge"]
    m.printed(-w / 2, 0, -d / 2, w / 2, h, d / 2, None, None, name, None, c, 0.002, slot)
    m.box("matt", -w / 2 + 0.0016, h - 0.002, -d / 2, w / 2 - 0.0016, h + 0.0004, d / 2 - 0.004, 0, (0.60, 0.56, 0.45))
    x0, y0, x1, y1 = SHEETS[name]["box"]
    v = np.array([(-w / 2 + 0.001, h * 0.05, d / 2 + 0.0006), (w / 2 - 0.001, h * 0.05, d / 2 + 0.0006), (w / 2 - 0.001, h * 0.95, d / 2 + 0.0006), (-w / 2 + 0.001, h * 0.95, d / 2 + 0.0006)])
    m.add(slot, v, [(0, 1, 2), (0, 2, 3)], np.tile((0, 0, 1.0), (4, 1)), at(name, [(0.06, 0.95), (0.06, 0.05), (0.40, 0.05), (0.40, 0.95)]))        # the title runs along the back
    return m, (w, h, d)


def books(m, x0, x1, y, z1, room):
    """A row of books, some leaning, some laid flat, some with their cover to the front."""
    r, x = m.r, x0 + 0.004
    while x < x1 - 0.03:
        what = r.random()
        if what < 0.10 and x + 0.16 < x1:
            name = some(r, "book")
            thing, (w, h, d) = carton(name, 0.145, 0.02)
            if h < room:
                for k in range(r.randint(1, 5)):
                    m.put(thing, x + w / 2, y, z1 - 0.012 - k * 0.022, r.uniform(-0.03, 0.03), -0.06)
                x += w + 0.008
                continue
        if what < 0.20 and x + 0.22 < x1:
            h = 0
            for _ in range(r.randint(3, 8)):
                thing, (w, t, d) = lying(some(r, "book"), 0.15, r.choice([0.012, 0.018, 0.025]))
                m.put(thing, x + 0.105, y + h, z1 - 0.10, r.uniform(-0.08, 0.08) + math.pi / 2)
                h += t
            x += 0.215
            continue
        name = some(r, "book")
        copies = r.choice([1, 1, 2, 3, 5])
        w, h, d = r.choice([0.014, 0.018, 0.024, 0.032]), min(r.choice([0.18, 0.205, 0.23, 0.25]), room - 0.01), 0.15
        lean = r.choice([0, 0, 0, 0, r.uniform(0.05, 0.16)])
        tone = r.choice([(1, 1, 1), (1.0, 0.45, 0.35), (0.45, 0.55, 0.85), (1.1, 0.85, 0.45), (0.40, 0.40, 0.42), (0.75, 0.62, 0.50), (0.45, 0.75, 0.55)])        # covers in more sober colours
        for _ in range(copies):
            if x + w + h * math.sin(lean) > x1:
                break
            m.put(book(name, w, round(h, 3), d)[0], x + w / 2 + h * math.sin(lean) * 0.5 if lean else x + w / 2, y, z1 - d / 2 - r.uniform(0.004, 0.02), 0, 0, -lean, c=tone)
            x += w + 0.001
        x += h * math.sin(lean) * 0.9 + (r.uniform(0.02, 0.08) if r.random() < 0.05 else 0)


# ---------------------------------------------------------------- vegetables

@piece
def pod(m, long, r, bend, tone, top, tip):
    """A long vegetable that lies along x. tone: its colours from the stalk to the tip."""
    n, k = (9, 13) if r > 0.012 else (6, 9)                     # thin ones are many
    t = np.linspace(0, 1, k)
    a = np.linspace(0, TAU, n + 1)
    wide = r * np.minimum(1, np.sqrt(np.clip(t / top, 0, 1))) * np.where(t > tip, np.sqrt(np.clip((1 - t) / (1 - tip), 0, 1)), 1)
    x, y = (t - 0.5) * long, r + bend * (4 * (t - 0.5) ** 2) * long
    y -= (y - wide).min() if bend < 0 else 0
    v = np.stack([np.repeat(x[:, None], n + 1, 1), y[:, None] + wide[:, None] * np.sin(a), wide[:, None] * np.cos(a)], -1)
    c = np.array([blend(tone[0], tone[1], s) if s < 0.5 else blend(tone[1], tone[2], s * 2 - 1) if len(tone) > 2 else blend(tone[0], tone[1], s) for s in t])
    m.sheet("skin", v, None, np.repeat(c[:, None], n + 1, 1))
    return long, 2 * r, 2 * r


@piece
def round_veg(m, kind):
    """Round vegetables and fruit, true to size."""
    s = m.r.randrange(1000)
    if kind == "tomato":
        m.ball("gloss", 0.033, (0.50, 0.022, 0.012), 12, 0.80, 7, 0.10, s)
        with m.at(0, 0.051, 0):
            for k in range(5):
                m.box("matt", 0.001, -0.001, -0.0025, 0.016, 0.0008, 0.0025, 0, (0.05, 0.16, 0.02)) if k == 0 else m.put(leaf_star(), 0, 0, 0, k * TAU / 5)
        return 0.066, 0.052, 0.066
    if kind == "potato":
        with m.at(ry=0.4):
            m.ball("matt", 0.032, (0.30, 0.19, 0.095), 11, 0.86, 7, 0.26, s)
        return 0.072, 0.055, 0.06
    if kind == "beetroot":
        m.ball("matt", 0.036, np.array([(0.10, 0.02, 0.03)] * 5 + [(0.14, 0.03, 0.05), (0.18, 0.05, 0.05), (0.08, 0.10, 0.02)]), 12, 0.92, 7, 0.10, s)
        return 0.072, 0.066, 0.072
    if kind == "cabbage":
        green, pale = (0.30, 0.42, 0.14), (0.52, 0.60, 0.30)
        m.ball("skin", 0.082, np.array([blend(green, pale, t) for t in np.linspace(0, 1, 13)]), 24, 0.88, 12, 0.05, s)
        for k in range(6):                                      # loose outer leaves with a thick middle vein
            m.put(cabbage_leaf(k), 0, 0, 0, k * TAU / 6 + m.r.uniform(-0.2, 0.2))
        return 0.18, 0.15, 0.18
    if kind == "pumpkin":
        a, t = np.linspace(0, TAU, 61), np.linspace(-math.pi / 2, math.pi / 2, 13)
        rib = 1 - 0.09 * np.abs(np.cos(a * 5)) ** 6
        rr = 0.13 * (np.cos(t)[:, None] ** 0.75) * rib
        v = np.stack([rr * np.cos(a), 0.078 + 0.078 * np.sin(t)[:, None] * np.ones(61) - 0.02 * np.exp(-(rr / 0.035) ** 2) * np.sign(np.sin(t))[:, None], rr * np.sin(a)], -1)
        c = np.array(blend((0.09, 0.12, 0.03), (0.36, 0.20, 0.05), 0.35))[None, None] * (0.75 + 0.5 * rib[None, :, None]) * np.ones((13, 61, 1))
        m.sheet("skin", v, None, c, True)
        m.tube("matt", [(0, 0.13, 0), (0.004, 0.155, 0), (0.014, 0.175, 0.004)], 0.010, 7, c=(0.16, 0.13, 0.06))
        return 0.26, 0.175, 0.26
    if kind == "coconut":
        m.ball("matt", 0.058, np.array([(0.10, 0.055, 0.025)] * 6 + [(0.15, 0.09, 0.045), (0.24, 0.16, 0.09)]), 14, 1.06, 7, 0.10, s)
        for k in range(26):                                     # hair of the husk
            a, e = m.r.uniform(0, TAU), m.r.uniform(0.7, 1.45)
            p = np.array([math.cos(a) * math.cos(e), math.sin(e) * 1.06, math.sin(a) * math.cos(e)]) * 0.057 + (0, 0.0615, 0)
            m.bar("matt", p, p + (m.r.uniform(-0.02, 0.02), m.r.uniform(0.008, 0.03), m.r.uniform(-0.02, 0.02)), 0.0012, 0.0012, 0, (0.30, 0.20, 0.10))
        return 0.12, 0.125, 0.12
    if kind == "garlic":
        m.ball("matt", 0.024, np.array([(0.62, 0.55, 0.45)] * 7 + [(0.50, 0.40, 0.28)]), 14, 0.85, 7, 0.12, s)
        m.tube("matt", [(0, 0.036, 0), (0.002, 0.055, 0)], 0.005, 6, c=(0.55, 0.45, 0.30))
        return 0.048, 0.05, 0.048
    if kind == "orange":
        m.ball("skin", 0.036, (0.62, 0.22, 0.015), 13, 0.95, 8, 0.03, s)
        return 0.072, 0.069, 0.072
    if kind == "mango":
        m.ball("skin", 0.040, np.array([(0.20, 0.26, 0.03)] * 3 + [(0.46, 0.34, 0.04)] * 3 + [(0.50, 0.20, 0.03)] * 2), 12, 1.22, 7, 0.16, s)
        return 0.08, 0.098, 0.08
    if kind == "papaya":
        m.ball("skin", 0.066, np.array([(0.55, 0.32, 0.03)] * 4 + [(0.34, 0.32, 0.05)] * 3 + [(0.12, 0.22, 0.04)] * 4), 14, 1.75, 10, 0.05, s)
        return 0.13, 0.23, 0.13
    if kind == "melon":
        a, t = np.linspace(0, TAU, 49), np.linspace(-math.pi / 2, math.pi / 2, 13)
        v = np.stack([0.115 * np.cos(t)[:, None] * np.cos(a), 0.125 + 0.125 * np.repeat(np.sin(t)[:, None], 49, 1), 0.115 * np.cos(t)[:, None] * np.sin(a)], -1)
        dark = (np.sin(a * 9)[None] + 0.35 * np.sin(t * 14 + 2)[:, None] > 0.15)[..., None]
        m.sheet("skin", v, None, np.where(dark, (0.02, 0.07, 0.02), (0.22, 0.34, 0.10)), True)
        return 0.23, 0.25, 0.23
    raise KeyError(kind)


@functools.lru_cache(None)
def leaf_star():
    m = Mesh("leaf star")
    m.box("matt", 0.001, -0.001, -0.0025, 0.016, 0.0008, 0.0025, 0, (0.05, 0.16, 0.02))
    return m


@functools.lru_cache(None)
def cabbage_leaf(k):
    m = Mesh(f"cabbage leaf {k}")
    a, t = np.linspace(-0.62, 0.62, 9), np.linspace(-1.2, 0.75, 9)
    r = 0.086 + 0.012 * np.clip(t[:, None], 0, 1) + 0.0035 * np.sin(a * 17 + k) * np.clip(t[:, None] + 0.6, 0, 1)
    w = np.cos(np.clip(t, -1.2, 0.75) * 0.8)[:, None]
    v = np.stack([r * np.cos(t)[:, None] * np.sin(a * w), 0.072 + r * 0.9 * np.sin(t)[:, None] * np.ones(9), r * np.cos(t)[:, None] * np.cos(a * w)], -1)
    vein = np.exp(-(a / 0.06) ** 2)[None, :, None] * 0.6 + 0.25 * (np.sin((t[:, None] - np.abs(a)) * 16) > 0.7)[..., None]
    c = np.array((0.20, 0.33, 0.08)) * (1 - vein) + np.array((0.50, 0.58, 0.32)) * vein
    m.sheet("skin", v, None, c), m.sheet("skin", v * (0.985, 1, 0.985), None, c, True)
    return m


@piece
def greens(m, kind):
    """A bunch of leaves tied with a string, lying on its side with the stalks to the back."""
    r = m.r
    tone, wide, long = {"gotukola": ((0.06, 0.20, 0.02), 0.030, 0.15), "mukunu": ((0.05, 0.16, 0.03), 0.014, 0.20), "spinach": ((0.03, 0.13, 0.02), 0.045, 0.20), "curry": ((0.03, 0.11, 0.015), 0.012, 0.16)}[kind]
    for k in range(34):
        a, b = r.uniform(-0.55, 0.55), abs(r.gauss(0, 0.30))
        h = long * r.uniform(0.7, 1.1)
        end = np.array([math.sin(a) * h * 0.7, 0.02 + math.sin(b) * h * 0.55, math.cos(a) * h * 0.8 - 0.02])
        m.bar("skin", (r.uniform(-0.012, 0.012), r.uniform(0.004, 0.028), -long * 0.55), end, 0.0022, 0.0022, 0, shade(tone, 1.7))
        many = {"gotukola": 1, "spinach": 2, "mukunu": 6, "curry": 9}[kind]
        for j in range(many):
            p = end * (1 - 0.09 * j) + (0.006 * (j % 2 * 2 - 1) if many > 2 else 0, 0, 0)
            yaw, tilt = r.uniform(0, TAU), r.uniform(-0.9, 0.5)
            u = np.array([math.cos(yaw), 0.25 * math.sin(tilt), math.sin(yaw)])
            w = np.array([-math.sin(yaw) * math.cos(tilt), math.sin(tilt), math.cos(yaw) * math.cos(tilt)])
            size = wide * r.uniform(0.7, 1.15)
            q = np.array([p - w * size * 0.0, p + (u + w * 0.9) * size * 0.62, p + w * size * 1.7, p + (-u + w * 0.9) * size * 0.62, p + w * size * 0.85 - np.array([0, 0.25 * size, 0])])
            n = unit(np.cross(q[1] - q[3], q[2] - q[0]))
            n = n if n[1] > 0 else -n
            f = [(0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4)]
            c = shade(tone, r.uniform(0.7, 1.6))
            m.add("skin", q, f, np.tile(n, (5, 1)), None, c), m.add("skin", q - n * 0.0004, f, np.tile(-n, (5, 1)), None, shade(c, 1.25))
    m.tube("matt", [(0.018 * math.cos(q), 0.016 + 0.016 * math.sin(q), -long * 0.36) for q in np.linspace(0, TAU, 11)[:-1]], 0.0022, 5, True, (0.5, 0.42, 0.25))
    return 0.17, 0.09, long * 1.25


@piece
def leek(m):
    """Leeks: white below, flat green leaves above. Lies along z, its leaves to the back."""
    r = m.r
    white, green = (0.62, 0.62, 0.45), (0.10, 0.24, 0.06)
    t = np.linspace(0, 1, 8)
    a = np.linspace(0, TAU, 9)
    c = np.array([blend(white, green, max(0, (s - 0.35) / 0.65)) for s in t])
    v = np.stack([0.011 * np.cos(a) * np.ones((8, 1)), 0.012 + 0.011 * np.sin(a) * np.ones((8, 1)), np.repeat((0.18 - 0.26 * t)[:, None], 9, 1)], -1)
    m.sheet("skin", v, None, np.repeat(c[:, None], 9, 1))
    for k in range(6):
        x = np.linspace(-0.011, 0.011, 3)
        s = np.linspace(0, 1, 7)
        side, up = r.uniform(-0.05, 0.05), r.uniform(0.0, 0.05)
        v = np.stack([side * s[:, None] ** 1.5 + x * (1 - s[:, None] * 0.7), 0.014 + up * np.sin(s * 2.2)[:, None] + 0.004 * (x / 0.011) ** 2, np.repeat((-0.05 - 0.26 * s)[:, None], 3, 1)], -1)
        m.sheet("skin", v, None, shade(green, r.uniform(0.8, 1.4))), m.sheet("skin", v - (0, 0.0006, 0), None, shade(green, 1.2), True)
    return 0.045, 0.035, 0.49


def bean(k):
    return pod(0.17 + 0.02 * k, 0.0048, 0.06 - 0.05 * k, ((0.10, 0.25, 0.03), (0.13, 0.30, 0.04)), 0.06, 0.92)


VEG = {
    "tomato": (lambda: [round_veg("tomato")], 150, (0.85, 1.1)),
    "potato": (lambda: [round_veg("potato")], 130, (0.75, 1.15)),
    "onion": (lambda: [scan("yellow_onion")], 170, (0.62, 0.82)),
    "beetroot": (lambda: [round_veg("beetroot")], 110, (0.8, 1.1)),
    "garlic": (lambda: [round_veg("garlic")], 230, (0.8, 1.1)),
    "lime": (lambda: [scan("food_lime_01")], 190, (0.55, 0.72)),
    "ginger": (lambda: [scan("food_ginger_01")], 80, (0.20, 0.30)),
    "apple": (lambda: [scan("food_apple_01")], 90, (0.70, 0.82)),
    "orange": (lambda: [round_veg("orange")], 110, (0.85, 1.05)),
    "mango": (lambda: [round_veg("mango")], 80, (0.85, 1.1)),
    "avocado": (lambda: [scan("food_avocado_01")], 80, (0.85, 1.05)),
    "pomegranate": (lambda: [scan("food_pomegranate_01")], 60, (0.7, 0.9)),
    "sweet_potato": (lambda: [scan("sweet_potato")], 110, (1.2, 1.7)),
    "carrot": (lambda: [pod(0.17, 0.0155, 0.02, ((0.55, 0.15, 0.012), (0.62, 0.19, 0.02)), 0.05, 0.2), pod(0.14, 0.014, -0.03, ((0.58, 0.16, 0.012), (0.60, 0.18, 0.02)), 0.05, 0.25)], 150, (0.85, 1.15)),
    "chilli": (lambda: [pod(0.10, 0.007, 0.08, ((0.05, 0.14, 0.015), (0.08, 0.24, 0.02)), 0.08, 0.3), pod(0.09, 0.006, -0.10, ((0.05, 0.14, 0.015), (0.09, 0.26, 0.02)), 0.08, 0.3)], 420, (0.8, 1.15)),
    "bean": (lambda: [bean(0), bean(1), bean(2)], 330, (0.85, 1.1)),
    "brinjal": (lambda: [pod(0.19, 0.021, 0.10, ((0.06, 0.13, 0.03), (0.10, 0.012, 0.08), (0.08, 0.008, 0.07)), 0.12, 0.7)], 80, (0.85, 1.15)),
    "cucumber": (lambda: [pod(0.21, 0.026, 0.05, ((0.12, 0.20, 0.03), (0.17, 0.27, 0.05), (0.30, 0.36, 0.10)), 0.10, 0.88)], 60, (0.85, 1.1)),
    "okra": (lambda: [pod(0.12, 0.0085, 0.05, ((0.14, 0.24, 0.04), (0.18, 0.32, 0.06)), 0.06, 0.25)], 300, (0.8, 1.15)),
    "snake_gourd": (lambda: [pod(0.55, 0.021, 0.03, ((0.20, 0.32, 0.12), (0.32, 0.42, 0.20)), 0.05, 0.90)], 24, (0.8, 1.0)),
    "plantain": (lambda: [scan("bananas", 0), scan("bananas", 1)], 26, (0.9, 1.0)),
    "cabbage": (lambda: [round_veg("cabbage")], 14, (0.85, 1.15)),
}


# ---------------------------------------------------------------- clothes

def wrapped(u):
    """There and back again, so that a pattern goes on past the end of its picture."""
    return np.abs((np.asarray(u) + 1) % 2 - 1) * 0.96 + 0.02


@piece
def garment(m, cloth, kind, full):
    """Clothing on a hanger; its hook is at y 0. x runs across the shoulders. full: how thick the body is."""
    r = m.r
    long, hem, waist = {"shirt": (0.72, 0.27, 0.25), "blouse": (0.60, 0.25, 0.22), "dress": (1.08, 0.36, 0.20), "frock": (0.66, 0.27, 0.16), "saree": (0.95, 0.19, 0.19)}[kind]
    small = 0.72 if kind == "frock" else 1.0
    c = np.array(r.choice([(1, 1, 1), (1, 1, 1), (0.9, 0.9, 0.95)]))
    top = -0.075
    rows, n = int(long / 0.05) + 5, 36
    a = np.linspace(0, TAU, n + 1)
    phase = [r.uniform(0, 6) for _ in range(4)]
    v, uv = np.zeros((rows, n + 1, 3)), np.zeros((rows, n + 1, 2))
    for i in range(rows):
        d = 0.0 if i == 0 else 0.018 * i if i < 5 else 0.072 + (i - 4) * 0.05         # down from the neck
        s = min(d / 0.075, 1)
        body = max(0, (d - 0.10) / (long - 0.10))
        half = (0.055 + 0.135 * s ** 0.8) if kind != "saree" else 0.19
        half = half if d < 0.10 else (half + (waist - half) * min(body * 3, 1) if body < 0.4 else waist + (hem - waist) * (body - 0.4) / 0.6)
        thick = full * (0.35 + 0.65 * min(body * 2 + s * 0.4, 1)) + (0.03 * body if kind in ("dress", "frock") else 0)
        fold = 1 + (0.08 + 0.25 * body) * (np.sin(a * 5 + phase[0]) * 0.4 + np.sin(a * 9 + phase[1] + body * 2) * 0.35)
        x = half * small * np.sign(np.cos(a)) * np.abs(np.cos(a)) ** 0.8
        z = thick * np.sin(a) * fold
        v[i] = np.column_stack([x, np.full(n + 1, top - d * small) + 0.003 * np.sin(a * 3 + phase[2]) * body, z])
        uv[i] = np.column_stack([wrapped(x / 0.5 + 0.5), np.full(n + 1, wrapped(d / 0.5))])
    m.sheet("cloth", v, at(cloth, uv.reshape(-1, 2)).reshape(rows, n + 1, 2), c)
    f = [(0, j, j + 1) for j in range(1, n)]                    # closed below by its own shade
    m.add("cloth", v[-1] + (0, 0.02, 0), f, np.tile((0, -1.0, 0), (n + 1, 1)), at(cloth, np.tile((0.5, 0.5), (n + 1, 1))), 0.25)
    if kind != "saree":
        for s in (-1, 1):
            t, b = np.linspace(0, 1, 5), np.linspace(0, TAU, 13)
            way, reach = np.array([s * 0.62, -0.78, 0.0]), (0.21 if kind != "dress" else 0.13) * small
            across = np.array([0.78, s * 0.62, 0])
            start = np.array([s * (0.165 * small), top - 0.075 * small, 0])
            sleeve = np.array([start + way * reach * q + np.outer(np.cos(b), across) * (0.055 + 0.018 * q) * small + np.outer(np.sin(b) * full * 0.75, (0, 0, 1)) for q in t])
            m.sheet("cloth", sleeve, at(cloth, np.stack(np.meshgrid(np.linspace(0.1, 0.8, 13), np.linspace(0.1, 0.5, 5)), -1).reshape(-1, 2)).reshape(5, 13, 2), c * 0.96, s > 0)
            m.add("cloth", sleeve[-1], [(0, j, j + 1) for j in range(1, 12)], np.tile(way, (13, 1)), at(cloth, np.tile((0.5, 0.5), (13, 1))), 0.25)
        if kind == "shirt":                                     # collar and buttons
            for s in (-1, 1):
                m.bar("cloth", (s * 0.052, top - 0.002, full * 0.15), (s * 0.012, top - 0.062, full * 0.75), 0.034, 0.006, 0.002)
            for k in range(6):
                with m.at(0, top - 0.09 - k * 0.095, full * 1.12, rx=math.pi / 2):
                    m.lathe("satin", [(0.0055, 0), (0.0055, 0.003), (0, 0.003)], 8, WHITE)
    colour = r.choice([WHITE, BLACK, (0.35, 0.18, 0.08), BLUE])
    m.tube("satin", [(-0.19 * small, top - 0.055, 0), (-0.03, top + 0.012, 0), (0.03, top + 0.012, 0), (0.19 * small, top - 0.055, 0)], 0.005, 6, c=colour)
    m.tube("steel", [(0, top + 0.012, 0), (0, -0.035, 0), (0.016, -0.022, 0), (0.015, -0.004, 0), (0, 0.002, 0), (-0.013, -0.008, 0)], 0.0017, 5, c=CHROME)
    return 0.5 * small, long * small - top, 2.3 * full


@piece
def shoe(m, kind, tone):
    """One shoe, its toe along +z. kind: slipper, sandal, court (a ladies' shoe), sport, school."""
    dark = shade(tone, 0.45)
    long, wide = 0.27, 0.094
    if kind == "court":
        long, wide = 0.24, 0.078
    t = np.linspace(0, 1, 15)
    half = wide / 2 * np.interp(t, [0, 0.06, 0.25, 0.45, 0.72, 0.90, 1.0], [0.35, 0.68, 0.74, 0.70, 1.0, 0.80, 0.30])
    z = (t - 0.5) * long
    lean = 0.006 * np.sin(np.pi * t)
    lift = np.interp(t, [0, 0.3, 0.6, 1.0], [0.045, 0.030, 0.004, 0.010]) if kind == "court" else np.interp(t, [0, 0.8, 1], [0.0, 0.0, 0.008])
    thick = {"slipper": 0.016, "sandal": 0.020, "court": 0.006, "sport": 0.028, "school": 0.020}[kind]
    a = np.linspace(0, TAU, 17)
    ring = lambda k, y0, y1, out=1.0: np.column_stack([lean[k] + half[k] * out * np.sign(np.cos(a)) * np.abs(np.cos(a)) ** 0.7, (y0 + y1) / 2 + (y1 - y0) / 2 * np.sign(np.sin(a)) * np.abs(np.sin(a)) ** 0.4, np.full(17, z[k])])
    sole = np.array([ring(k, lift[k], lift[k] + thick) for k in range(15)])
    m.sheet("matt", sole, None, WHITE if kind == "sport" else dark if kind != "slipper" else tone)
    for k, s in ((0, -1), (14, 1)):
        m.add("matt", sole[k], [(0, j, j + 1) for j in range(1, 16)], np.tile((0, 0, float(s)), (17, 1)), None, dark)
    top = lift + thick
    if kind == "court":
        m.box("satin", -0.010, 0, -long / 2 + 0.004, 0.010, 0.047, -long / 2 + 0.028, 0.003, dark)
    if kind in ("slipper", "sandal"):
        toe = np.array([lean[10], top[10] + 0.004, z[10] + 0.018])
        for s in (-1, 1):
            end = np.array([s * half[7] * 1.0, top[7] - 0.002, z[7] - 0.01])
            p = [toe + (end - toe) * q + np.array([0, 0.032 * math.sin(math.pi * min(q * 1.15, 1)), 0]) for q in np.linspace(0, 1, 7)]
            m.sweep("satin", p, [(0.007, 0), (0, 0.0025), (-0.007, 0), (0, -0.0025)], c=dark if kind == "slipper" else shade(tone, 0.9))
        if kind == "sandal":
            for q in (0.55, 0.30):
                k = int(q * 14)
                arch = [(lean[k] + half[k] * math.cos(b), top[k] + 0.052 * math.sin(b), z[k]) for b in np.linspace(0, math.pi, 9)]
                m.sweep("satin", arch, [(0.0, 0.010), (0.002, 0), (0.0, -0.010), (-0.002, 0)], c=shade(tone, 0.8))
        return wide, 0.055, long
    high = {"court": [0.045, 0.046, 0.022, 0.010, 0.026, 0.022, 0.008], "sport": [0.060, 0.070, 0.066, 0.070, 0.046, 0.032, 0.010], "school": [0.055, 0.060, 0.056, 0.058, 0.038, 0.030, 0.010]}[kind]
    h = np.interp(t, [0, 0.08, 0.30, 0.45, 0.70, 0.90, 1.0], high)
    opening = np.interp(t, [0, 0.05, 0.42, 0.58 if kind != "court" else 0.78, 1], [0.2, 0.62, 0.62, 0.0, 0.0])
    b = np.linspace(0, math.pi, 13)
    for flip in (False, True):                                  # the upper and its lining
        v = []
        for k in range(15):
            up = np.sin(b) ** 0.55
            x = half[k] * (0.98 if not flip else 0.93) * np.cos(b) * (1 - 0.18 * up)
            y = top[k] + h[k] * up * (1 if not flip else 0.96)
            gap = np.abs(np.cos(b)) < opening[k] * 1.0
            y = np.where(gap, top[k] + h[k] * (1 - opening[k] ** 2) ** 0.275 if not flip else top[k] + 0.004, y) if opening[k] > 0.05 else y
            v.append(np.column_stack([lean[k] + x, y, np.full(13, z[k])]))
        if not flip:
            v = np.array(v)
            f = [(i * 13 + j, i * 13 + j + 1, (i + 1) * 13 + j + 1, (i + 1) * 13 + j) for i in range(14) for j in range(12) if not (min(abs(math.cos(b[j])), 1) < opening[i] - 0.02 and abs(math.cos(b[j + 1])) < opening[i] - 0.02 and opening[i + 1] > 0.05)]
            f = [tri for q in f for tri in ((q[0], q[1], q[2]), (q[0], q[2], q[3]))]
            n = unit(np.cross(np.gradient(v, axis=1), np.gradient(v, axis=0)))
            n = np.where((n[..., 1:2] < -0.2), -n, n).reshape(-1, 3)
            p = v.reshape(-1, 3)
            stripe = np.where((np.arange(15)[:, None] % 5 == 3) & (np.arange(13)[None] % 9 < 4), 1, 0)[..., None] if kind == "sport" else np.zeros((15, 13, 1))
            c = (np.array(tone) * (1 - stripe) + np.array(WHITE) * stripe).reshape(-1, 3)
            m.add("satin" if kind != "sport" else "matt", p, f, n, None, c), m.add("matt", p * (0.96, 0.985, 0.99), f, -n, None, shade(tone, 0.3) if kind != "sport" else GREY)
    inner = np.array([[(lean[k] - half[k] * 0.8, top[k] + 0.003, z[k]), (lean[k], top[k] + 0.003, z[k]), (lean[k] + half[k] * 0.8, top[k] + 0.003, z[k])] for k in range(12)])
    m.sheet("matt", inner, None, (0.25, 0.18, 0.12) if kind != "sport" else GREY, True)
    if kind != "court":
        for k in range(4):
            i = 7 + k * 0.6
            zz, yy = np.interp(i, range(15), z), np.interp(i, range(15), top + h)
            m.bar("matt", (-0.018, yy - 0.004, zz), (0.022, yy - 0.002, zz + 0.006), 0.005, 0.004, 0.001, WHITE if kind == "sport" else dark)
    return wide, float(max(top + h)), long


SHOE_TONES = {"slipper": [BLUE, RED, (0.30, 0.17, 0.08), BLACK, GREEN], "sandal": [(0.13, 0.06, 0.025), BLACK, (0.28, 0.15, 0.06)], "court": [RED, BLACK, (0.50, 0.30, 0.22), (0.45, 0.35, 0.20)],
              "sport": [GREY, BLUE, BLACK, (0.5, 0.05, 0.04)], "school": [BLACK, (0.10, 0.045, 0.02), WHITE]}


def pair(m, r, x, y, z, kind, turn=0.0, tilt=0.0):
    thing, (w, h, d) = shoe(kind, r.choice(SHOE_TONES[kind]))
    for s in (-1, 1):
        m.put(thing, x + s * 0.052, y, z + r.uniform(-0.006, 0.006), turn + r.gauss(0, 0.05), tilt, size=(s, 1, 1))
