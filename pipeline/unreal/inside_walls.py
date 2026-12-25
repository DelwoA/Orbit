"""Shop furniture that stands with its back to a wall. The back is at z 0, the goods look along +z, the foot is at y 0."""
import math

import numpy as np

from inside_goods import (appliances, balms, biscuits, books, care, cloth_stack, drink, drinks, garment, grocery, hardware_boxes, household, jars, liquids, medicine, medicines, noodles, oil_cans, oils,
                          one, packet, pair, paints, phone_boxes, sauces, soap, syrups, tins, toothpaste)
from inside_mesh import (ALU, BLACK, BLUE, CHROME, CREAM, DARK, GREEN, GREY, GROUPS, ORANGE, RED, SHEETS, TAU, WHITE, YELLOW, Mesh, blend, bottle, carton, fill, folded, heap, lying, roll, scan,
                         shade, some)

PARTS = {}


def part(*names):
    """Registers a model under its names. The function gets the mesh and the number of the variant."""
    def keep(fn):
        for k, name in enumerate(names):
            PARTS[name] = (fn, k)
        return fn
    return keep


def tag(m, x, y, z):
    """A small price ticket."""
    m.box("satin", x, y, z, x + 0.045, y + 0.026, z + 0.0012, 0, m.r.choice([WHITE, WHITE, (0.75, 0.60, 0.05)]))
    m.box("matt", x + 0.006, y + 0.006, z + 0.0012, x + 0.006 + m.r.uniform(0.018, 0.032), y + 0.013, z + 0.0015, 0, BLACK)
    m.box("matt", x + 0.006, y + 0.018, z + 0.0012, x + 0.006 + m.r.uniform(0.010, 0.026), y + 0.0205, z + 0.0015, 0, GREY)


def bay(m, w, levels, style="board", d=0.30, h=2.15, tags=0.0):
    """The empty shelves. Gives (height, free height, back, front) of each board. `frame` takes the colour of the instance."""
    x0, x1, t = -w / 2, w / 2, 0.018
    out = []
    if style == "board":                                       # painted boards, as a carpenter makes them
        for s in (-1, 1):
            m.box("frame", min(s * w / 2, s * (w / 2 - t)), 0, 0.006, max(s * w / 2, s * (w / 2 - t)), h, d, 0.0025, m.r.uniform(0.94, 1.0))
        m.box("frame", x0 + t, 0.05, 0.004, x1 - t, h, 0.010, 0, 0.82)
        m.box("frame", x0, h, 0.004, x1, h + t, d + 0.012, 0.003), m.box("frame", x0 + t, 0, d - 0.04, x1 - t, levels[0] - t, d - 0.022, 0.002, 0.7)
        inner = t
    elif style == "steel":                                     # slotted angles and pressed sheet
        for s in (-1, 1):
            for z in (0.02, d - 0.002):
                a, b = (s * w / 2, s * (w / 2 - 0.032))
                m.box("frame", min(a, b), 0, z - 0.002, max(a, b), h + 0.03, z, 0.0006), m.box("frame", min(a, a - s * 0.002), 0, z - (0.03 if z > 0.1 else 0.002), max(a, a - s * 0.002), h + 0.03, z + (0.03 if z < 0.1 else 0), 0.0006)
                if z > 0.1:
                    for k in range(int(h / 0.075)):
                        m.box("matt", s * (w / 2 - 0.016) - 0.004, 0.05 + k * 0.075, z, s * (w / 2 - 0.016) + 0.004, 0.075 + k * 0.075, z + 0.0004, 0, DARK)
        inner = 0.004
        m.box("frame", x0, h, 0.02, x1, h + 0.03, 0.021, 0), m.shelf("frame", x0, x1, h + 0.022, 0.01, d, 0.022)
    else:                                                      # a market: back wall of sheet, brackets, a rail for the prices
        m.box("frame", x0, 0, 0.004, x1, h, 0.034, 0.002)
        for s in (-1, 1):
            m.box("satin", min(s * w / 2, s * (w / 2 - 0.02)), 0, 0.034, max(s * w / 2, s * (w / 2 - 0.02)), h, 0.056, 0.001, GREY)
        m.box("frame", x0, 0, 0.034, x1, 0.12, d + 0.10, 0.002, 0.55)
        m.box("frame", x0, h, 0.004, x1, h + 0.16, 0.05, 0.004), m.box("satin", x0, h + 0.03, 0.05, x1, h + 0.13, 0.052, 0, RED)
        inner = 0.004
    for k, y in enumerate(levels):
        top = levels[k + 1] - 0.025 if k + 1 < len(levels) else h - 0.004
        depth = d if style != "market" else (d + 0.10 if k == 0 else d)
        back = 0.012 if style != "market" else 0.036
        c = m.r.uniform(0.9, 1.0)
        if style == "board":
            m.box("frame", x0 + inner, y - t, back, x1 - inner, y, depth - 0.004, 0.002, c)
        else:
            m.box("frame", x0 + inner, y - 0.003, back, x1 - inner, y, depth, 0.0008, c), m.box("frame", x0 + inner, y - 0.028, depth - 0.003, x1 - inner, y + (0.0 if style == "steel" else 0.004), depth, 0.0008, c)
        if style == "market":
            m.box("satin", x0 + inner, y - 0.036, depth, x1 - inner, y + 0.002, depth + 0.004, 0.001, WHITE)
        if tags:
            x = x0 + 0.03
            while x < x1 - 0.08:
                if m.r.random() < tags:
                    tag(m, x, y - 0.031, depth + 0.0045 if style == "market" else depth + 0.0005)
                x += m.r.uniform(0.08, 0.22)
        out.append((y, top - y, back, depth - 0.008))
    m.inner = (x0 + inner + 0.003, x1 - inner - 0.003)
    return out


def stock(m, boards, choosers, gap=0.06, tip=0.03, deep=3):
    for k, (y, room, z0, z1) in enumerate(boards):
        choose = choosers[k] if isinstance(choosers, (list, tuple)) else choosers
        if choose:
            fill(m, *m.inner, y, z0, z1, room, choose, gap, tip, deep)


def on_top(m, w, y, z0, z1):
    """What is kept on top of the shelves: cartons, mostly."""
    x = -w / 2 + m.r.uniform(0.0, 0.12)
    while x < w / 2 - 0.25:
        cw, ch, cd = m.r.uniform(0.24, 0.42), m.r.uniform(0.13, 0.24), min(z1 - z0, m.r.uniform(0.22, 0.32))
        if x + cw > w / 2:
            break
        if m.r.random() < 0.75:
            with m.at(x + cw / 2, y, (z0 + z1) / 2, ry=m.r.uniform(-0.05, 0.05)):
                box_of_card(m, cw - 0.03, ch, cd - 0.03)
        x += cw


def box_of_card(m, w, h, d, name=None):
    """A brown carton with tape and a printed end."""
    brown = blend((0.34, 0.22, 0.12), (0.42, 0.29, 0.17), m.r.random())
    m.box("matt", -w / 2, 0, -d / 2, w / 2, h, d / 2, 0.003, brown)
    m.box("satin", -w / 2 - 0.0006, h * 0.72, -0.024, w / 2 + 0.0006, h + 0.0006, 0.024, 0, (0.40, 0.30, 0.19))
    m.box("matt", -w / 2 + 0.01, h, -0.0008, w / 2 - 0.01, h + 0.0009, 0.0008, 0, DARK)
    name = name or some(m.r, m.r.choice(["food", "biscuits", "soap", "food"]))
    a = SHEETS[name]["aspect"]
    ph = min(h * 0.62, (w * 0.7) / a)
    m.picture(name, -ph * a / 2, h * 0.16, ph * a / 2, h * 0.16 + ph, d / 2 + 0.0008, c=(0.62, 0.50, 0.38))


# ---------------------------------------------------------------- grocery and supermarket

big_packs = one((packet, 3), (oils, 2), (liquids, 2), (drinks, 3))


@part("ShelfGroceryA", "ShelfGroceryB", "ShelfGroceryC")
def shelf_grocery(m, k):
    levels = ([0.10, 0.46, 0.76, 1.04, 1.32, 1.60, 1.88], [0.10, 0.42, 0.75, 1.06, 1.36, 1.64, 1.90], [0.12, 0.50, 0.82, 1.10, 1.37, 1.62, 1.87])[k]
    boards = bay(m, 0.9, levels, ("board", "steel", "board")[k])
    first = one((biscuits, 2), (tins, 1), (soap, 1))
    stock(m, boards, ([big_packs, grocery, one((packet, 5), (noodles, 1)), grocery, packet, household, first], [big_packs, one((oils, 1), (drinks, 2)), packet, grocery, grocery, first, household],
                      [big_packs, household, grocery, one((tins, 1), (biscuits, 1)), packet, grocery, one((packet, 1), (toothpaste, 1))])[k], 0.05)
    on_top(m, 0.9, 2.172 if k != 1 else 2.175, 0.01, 0.30)


@part("ShelfGroceryWide")
def shelf_grocery_wide(m, k):
    boards = bay(m, 1.2, [0.10, 0.47, 0.79, 1.08, 1.36, 1.63, 1.89], "board")
    stock(m, boards, [big_packs, one((oils, 1), (drinks, 2), (packet, 2)), grocery, packet, grocery, one((biscuits, 1), (tins, 1), (soap, 1)), household], 0.05)
    on_top(m, 1.2, 2.172, 0.01, 0.30)


@part("ShelfDrinks", "ShelfDrinksWide")
def shelf_drinks(m, k):
    w = (0.9, 1.2)[k]
    boards = bay(m, w, [0.10, 0.50, 0.86, 1.18, 1.48, 1.78], "board")
    stock(m, boards, [drinks, drinks, one((biscuits, 2), (tins, 1)), one((drinks, 2), (packet, 1)), grocery, one((biscuits, 1), (packet, 1))], 0.08, deep=2)
    on_top(m, w, 2.172, 0.01, 0.30)


@part("ShelfMarketA", "ShelfMarketB", "ShelfMarketWide", "ShelfMarketWideB")
def shelf_market(m, k):
    w = (0.9, 0.9, 1.2, 1.2)[k]
    boards = bay(m, w, [0.13, 0.50, 0.82, 1.12, 1.41, 1.68], "market", 0.32, 1.98, 0.75)
    food, home = [big_packs, one((oils, 1), (sauces, 1), (jars, 1), (packet, 2)), packet, grocery, one((biscuits, 1), (noodles, 1)), packet], [liquids, care, household, one((toothpaste, 1), (soap, 1)), liquids, care]
    stock(m, boards, home if k in (1, 3) else food, 0.02, 0.01, 4)


def rubber(m, x0, y0, z0, x1, y1, z1, w=0.018):
    """A dark seal round a door."""
    for a in ((x0, y0, x1, y0 + w), (x0, y1 - w, x1, y1), (x0, y0 + w, x0 + w, y1 - w), (x1 - w, y0 + w, x1, y1 - w)):
        m.box("matt", a[0], a[1], z0, a[2], a[3], z1, 0.001, DARK)


@part("CoolerDrinks", "CoolerWater")
def cooler(m, k):
    """An upright glass door cooler, 0.62 m wide, full of bottles."""
    w, h, d = 0.62, 1.96, 0.62
    x0, x1 = -w / 2, w / 2
    skin = (RED, BLUE)[k]
    m.box("satin", x0, 0.08, 0.02, x0 + 0.035, h, d - 0.05, 0.004, skin), m.box("satin", x1 - 0.035, 0.08, 0.02, x1, h, d - 0.05, 0.004, skin), m.box("satin", x0 + 0.03, 0.08, 0.02, x1 - 0.03, h, 0.05, 0.002, WHITE)
    m.box("satin", x0, 0.03, 0.03, x1, 0.24, d - 0.05, 0.006, BLACK), m.box("satin", x0, h - 0.26, 0.02, x1, h, d - 0.05, 0.004, skin)
    for i in range(9):
        m.box("matt", x0 + 0.05, 0.065 + i * 0.017, d - 0.05, x1 - 0.05, 0.073 + i * 0.017, d - 0.047, 0, GREY)
    for sx in (-1, 1):
        for z in (0.08, d - 0.10):
            m.box("matt", sx * (w / 2 - 0.05) - 0.018, 0, z - 0.018, sx * (w / 2 - 0.05) + 0.018, 0.032, z + 0.018, 0.004, BLACK)
    m.picture(("drink0", "drink6")[k], x0 + 0.01, h - 0.245, x1 - 0.01, h - 0.015, d - 0.0185)
    m.box("satin", x0, h - 0.26, d - 0.05, x1, h, d - 0.02, 0.006, skin)
    m.box("lamp", x0 + 0.045, 0.30, d - 0.075, x0 + 0.058, h - 0.30, d - 0.060, 0.002), m.box("lamp", x1 - 0.058, 0.30, d - 0.075, x1 - 0.045, h - 0.30, d - 0.060, 0.002)
    levels = [0.26, 0.60, 0.88, 1.16, 1.44]
    for i, y in enumerate(levels):
        for z in np.linspace(0.07, d - 0.10, 9):
            m.box("satin", x0 + 0.036, y - 0.006, z - 0.0016, x1 - 0.036, y - 0.002, z + 0.0016, 0, WHITE)
        m.box("satin", x0 + 0.036, y - 0.008, d - 0.098, x1 - 0.036, y + 0.022, d - 0.094, 0.001, WHITE)
        x, room = x0 + 0.045, (levels[i + 1] if i < 4 else h - 0.27) - y
        while x < x1 - 0.10:
            thing, (bw, bh, bd) = drink(m.r.choice([[0, 1, 2, 4, 9], [6, 7, 6, 7, 8]][k]) if m.r.random() < 0.8 else m.r.randrange(10), room > 0.33)
            if x + bw > x1 - 0.04:
                break
            for j in range(m.r.choice([1, 0, 0, 0, 2]), 5):
                m.put(thing, x + bw / 2, y, d - 0.105 - bd / 2 - j * (bd + 0.002), m.r.uniform(-0.5, 0.5))
            x += bw + 0.003
    for a in ((x0, 0.25, x0 + 0.04, h - 0.27), (x1 - 0.04, 0.25, x1, h - 0.27), (x0, 0.25, x1, 0.29), (x0, h - 0.31, x1, h - 0.27)):
        m.box("satin", a[0], a[1], d - 0.045, a[2], a[3], d - 0.012, 0.004, (0.10, 0.10, 0.11))
    m.glazing(x0 + 0.04, 0.29, d - 0.032, x1 - 0.04, h - 0.31, d - 0.026)
    m.sweep("satin", [(x1 - 0.022, 0.85, d - 0.012), (x1 - 0.022, 0.87, d + 0.028), (x1 - 0.022, 1.18, d + 0.028), (x1 - 0.022, 1.20, d - 0.012)], [(0.008, 0), (0, 0.006), (-0.008, 0), (0, -0.006)], c=CHROME)


# ---------------------------------------------------------------- pharmacy

@part("ShelfMedicineA", "ShelfMedicineB", "ShelfMedicineWide")
def shelf_medicine(m, k):
    w = (0.9, 0.9, 1.2)[k]
    low = 0.78
    boards = bay(m, w, [low, 0.98, 1.16, 1.34, 1.52, 1.70, 1.92], "board", 0.28, 2.15)
    x0, x1 = m.inner
    half = (x1 - x0) / 2
    for i in range(2):                                          # cupboards below
        a = x0 + i * half
        m.box("frame", a + 0.002, 0.06, 0.262, a + half - 0.002, low - 0.02, 0.281, 0.003, 0.96)
        m.box("steel", a + (half - 0.045 if i == 0 else 0.03), 0.50, 0.281, a + (half - 0.030 if i == 0 else 0.045), 0.62, 0.300, 0.004, CHROME)
    m.box("frame", x0, 0, 0.23, x1, 0.06, 0.25, 0, 0.35)
    stock(m, boards, ([syrups, medicines, medicine, medicines, medicines, medicine, one((care, 1), (syrups, 1), (liquids, 2))], [one((liquids, 1), (syrups, 2)), medicines, medicines, medicine, medicines, one((balms, 1), (medicines, 2)), care],
                      [one((syrups, 2), (liquids, 1)), medicines, medicines, medicine, medicines, medicines, one((liquids, 1), (care, 1))])[k], 0.03, 0.0, 4)


# ---------------------------------------------------------------- textiles

@part("ShelfCloth", "ShelfSaree")
def shelf_cloth(m, k):
    """Folded cloth in pigeonholes."""
    w = (0.9, 1.2)[k]
    cols = (3, 4)[k]
    boards = bay(m, w, [0.10, 0.42, 0.72, 1.02, 1.32, 1.62, 1.88], "board", 0.34)
    x0, x1 = m.inner
    each = (x1 - x0) / cols
    choose = cloth_stack(("check", "stripe", "plain", "flower", "dot") if k == 0 else ("saree", "batik", "flower", "saree"))
    for i in range(1, cols):
        m.box("frame", x0 + i * each - 0.006, 0.10, 0.012, x0 + i * each + 0.006, 2.15, 0.33, 0.002, 0.93)
    for y, room, z0, z1 in boards:
        for i in range(cols):
            high, a = 0, x0 + (i + 0.5) * each
            goal = m.r.uniform(0.45, 0.95) * (room - 0.02) if m.r.random() > 0.05 else 0.05
            while high < goal:
                thing, (fw, fh, fd), *_ = choose(m.r, room)
                m.put(thing, a + m.r.uniform(-0.006, 0.006), y + high, z1 - fd / 2 - m.r.uniform(0.0, 0.02), m.r.gauss(0, 0.02), size=(min((each - 0.03) / fw, 1.05), m.r.uniform(0.8, 1.1), 1))
                high += fh * 0.95


@part("ShelfRolls")
def shelf_rolls(m, k):
    """Rolls of cloth for cutting, stood on end above and laid below."""
    boards = bay(m, 1.2, [0.10, 0.66, 1.30], "board", 0.42)
    x0, x1 = m.inner
    names = GROUPS["check"] + GROUPS["stripe"] + GROUPS["flower"] + GROUPS["plain"] + GROUPS["dot"]
    for y, room, z0, z1 in boards[:1]:
        for row in range(4):
            for j in range(3 if row % 2 == 0 else 2):
                m.put(roll(m.r.choice(names), 0.062, 1.10)[0], m.r.uniform(-0.01, 0.01), y + row * 0.108, z1 - 0.066 - (0.062 if row % 2 else 0) - j * 0.125, 0, m.r.uniform(0, 6))
    for y, room, z0, z1 in boards[1:]:
        x = x0 + 0.05
        while x < x1 - 0.05:
            r0 = m.r.choice([0.045, 0.052, 0.058])
            tall = room * m.r.uniform(0.84, 0.95)
            thing, _ = roll(m.r.choice(names), r0, 0.60)
            if m.r.random() > 0.05:
                standing(m, thing, x, y, z1 - 0.08 - r0 - m.r.uniform(0, 0.05), tall / 0.60, r0)
                if m.r.random() < 0.7:
                    standing(m, roll(m.r.choice(names), 0.045, 0.60)[0], x + 0.02, y, z1 - 0.23 - r0, tall / 0.62, 0.045)
            x += 2 * r0 + 0.006


def standing(m, thing, x, y, z, long, r):
    """A roll put on its end. Rolls lie along x with their foot at y 0."""
    with m.at(x, y, z, ry=m.r.uniform(0, TAU), rz=math.pi / 2):
        m.put(thing, 0.30 * long, -r, 0, size=(long, 1, 1))


@part("RailWall", "RailWallWide")
def rail_wall(m, k):
    """Two rows of clothes on rails fixed to the wall."""
    w = (0.9, 1.2)[k]
    m.box("frame", -w / 2, 0.30, 0.003, w / 2, 2.15, 0.018, 0.003)
    for i in range(12):                                         # grooves of the slat wall
        m.box("matt", -w / 2, 0.42 + i * 0.145, 0.018, w / 2, 0.428 + i * 0.145, 0.0184, 0, GREY)
    kinds = [("blouse", "shirt"), ("frock", "shirt")][k]
    for y, kind in ((1.98, kinds[0]), (1.10, kinds[1])):
        for s in (-1, 1):
            m.bar("steel", (s * (w / 2 - 0.12), y, 0.018), (s * (w / 2 - 0.12), y, 0.345), 0.012, 0.022, 0.002, CHROME)
        m.tube("steel", [(-w / 2 + 0.02, y, 0.335), (w / 2 - 0.02, y, 0.335)], 0.0125, 12, c=CHROME)
        hang_row(m, -w / 2 + 0.06, w / 2 - 0.06, y + 0.0125, 0.335, (kind,), 0.052)


def hang_row(m, x0, x1, y, z, kinds, step=0.05, along=True):
    """Clothes side by side on a rail, seen from the edge of their sleeves."""
    names = {"shirt": ("check", "stripe", "plain"), "blouse": ("flower", "dot", "plain"), "dress": ("flower", "batik", "dot", "leaves"), "frock": ("flower", "dot", "check"), "saree": ("saree", "batik")}
    x = x0
    while x < x1:
        kind = m.r.choice(kinds)
        name = some(m.r, m.r.choice(names[kind]))
        m.put(garment(name, kind, 0.022)[0], x, y, z, math.pi / 2 + m.r.gauss(0, 0.10), size=(0.93, 1, 1), c=m.r.uniform(0.9, 1.05))
        x += step * m.r.uniform(0.75, 1.3) + (m.r.uniform(0.05, 0.12) if m.r.random() < 0.06 else 0)


# ---------------------------------------------------------------- phones, electronics

@part("WallPhones", "WallPhonesWide")
def wall_phones(m, k):
    """Chargers, cables and covers on hooks."""
    w = (0.9, 1.2)[k]
    m.box("frame", -w / 2, 0.55, 0.003, w / 2, 2.15, 0.018, 0.003)
    for i in range(11):
        m.box("matt", -w / 2, 0.66 + i * 0.145, 0.018, w / 2, 0.667 + i * 0.145, 0.0184, 0, GREY)
    m.box("frame", -w / 2, 0, 0.003, w / 2, 0.53, 0.24, 0.004, 0.9), m.box("frame", -w / 2, 0.53, 0.003, w / 2, 0.55, 0.26, 0.004)
    for i in range(2):
        m.box("steel", -0.05 + i * 0.07, 0.42, 0.24, -0.02 + i * 0.07, 0.435, 0.262, 0.003, CHROME)
    y = 2.03
    while y > 0.75:
        x, high = -w / 2 + 0.06, 0.0
        while x < w / 2 - 0.05:
            name = some(m.r, "blister")
            bw = m.r.choice([0.075, 0.085, 0.095])
            bh = bw / SHEETS[name]["aspect"]
            if m.r.random() > 0.06:
                m.tube("steel", [(x, y, 0.018), (x, y, 0.13), (x, y + 0.012, 0.137)], 0.0022, 5, c=CHROME)
                n = m.r.randint(1, 5)
                for j in range(n):
                    z = 0.118 - j * 0.017 - m.r.uniform(0, 0.004)
                    m.put(hung_card(name, bw), x, y - 0.004, z, m.r.gauss(0, 0.05), m.r.uniform(0.0, 0.05))
            high = max(high, bh)
            x += bw + m.r.uniform(0.012, 0.022)
        y -= high + m.r.uniform(0.03, 0.045)


def hung_card(name, w, made={}):
    """A card with a blister, hanging from its top edge."""
    if (name, w) not in made:
        m = made[name, w] = Mesh(f"card {name} {w}")
        h = w / SHEETS[name]["aspect"]
        m.printed(-w / 2, -h + 0.012, -0.0006, w / 2, 0.012, 0.0006, name, None, None, None, (0.5, 0.5, 0.5), 0.0002, "wares")
        m.printed(-w * 0.32, -h * 0.70, 0.0006, w * 0.32, -h * 0.22, 0.013, None, None, None, None, (0.06, 0.06, 0.07), 0.003, "wares") if m.r.random() < 0.35 else m.cushion("gloss", -w * 0.33, -h * 0.72, -0.002, w * 0.33, -h * 0.20, 0.013, m.r.choice([WHITE, BLACK, (0.4, 0.4, 0.42)]), power=5, n=3)
    return made[name, w]


@part("ShelfPhones")
def shelf_phones(m, k):
    boards = bay(m, 0.9, [0.62, 0.86, 1.10, 1.34, 1.58, 1.82], "board", 0.24)
    x0, x1 = m.inner
    m.box("frame", x0, 0.05, 0.215, x1, 0.60, 0.232, 0.003, 0.95), m.box("matt", -0.0015, 0.05, 0.2322, 0.0015, 0.60, 0.2326, 0, DARK)
    stock(m, boards, phone_boxes, 0.07, 0.0, 3)
    for y, room, z0, z1 in boards:
        m.box("lamp", x0, y + room - 0.004, z1 - 0.02, x1, y + room + 0.004, z1 - 0.008, 0.001)


@part("WallTv", "WallTvB")
def wall_tv(m, k):
    """Televisions on a slat wall, 1.2 m."""
    m.box("frame", -0.6, 0.0, 0.003, 0.6, 2.15, 0.018, 0.003)
    sizes = ([(0, 1.62, 0.96, 0), (-0.29, 1.02, 0.56, 2), (0.30, 1.02, 0.56, 1)], [(0, 1.52, 1.08, 3), (0, 0.80, 0.92, 2)])[k]
    for x, y, w, name in sizes:
        h = w / 1.78
        m.box("matt", x - 0.10, y - 0.08, 0.018, x + 0.10, y + 0.08, 0.045, 0.004, BLACK)
        m.box("satin", x - w / 2, y - h / 2, 0.045, x + w / 2, y + h / 2, 0.082, 0.004, BLACK)
        m.picture(f"tv{name}", x - w / 2 + 0.009, y - h / 2 + 0.016, x + w / 2 - 0.009, y + h / 2 - 0.009, 0.0826, "screen")
        m.box("steel", x - 0.03, y - h / 2 + 0.005, 0.0822, x + 0.03, y - h / 2 + 0.010, 0.083, 0, CHROME)
        tag(m, x + w / 2 - 0.06, y - h / 2 - 0.035, 0.019)
    if k == 0:                                                  # a low bench with small speakers
        m.box("frame", -0.6, 0.0, 0.018, 0.6, 0.42, 0.36, 0.004, 0.9)
        for x in (-0.44, -0.16, 0.14, 0.42):
            speaker(m, x, 0.42, 0.20, 0.17, 0.26, 0.18)
    else:
        m.box("frame", -0.6, 0.0, 0.018, 0.6, 0.30, 0.36, 0.004, 0.9)


def speaker(m, x, y, z, w, h, d):
    m.box("satin", x - w / 2, y, z - d / 2, x + w / 2, y + h, z + d / 2, 0.006, BLACK)
    for cy, r in ((y + h * 0.34, min(w * 0.38, h * 0.27)), (y + h * 0.78, min(w * 0.18, h * 0.13))):
        with m.at(x, cy, z + d / 2, rx=math.pi / 2):
            m.lathe("matt", [(r * 1.1, 0), (r * 1.1, 0.004), (r, 0.006), (r * 0.9, 0.001), (r * 0.45, -0.012), (r * 0.32, -0.010), (0, -0.004)], 22, (0.03, 0.03, 0.032)), m.lathe("steel", [(r * 1.13, 0), (r * 1.13, 0.003), (r * 1.06, 0.005)], 22, GREY)


@part("ShelfElectronics", "ShelfElectronicsWide")
def shelf_electronics(m, k):
    w = (0.9, 1.2)[k]
    boards = bay(m, w, [0.12, 0.55, 0.97, 1.38, 1.78], "steel", 0.36, 2.16)
    stock(m, boards, appliances, 0.10, 0, 1)


# ---------------------------------------------------------------- hardware

@part("ShelfPaint")
def shelf_paint(m, k):
    stock(m, bay(m, 0.9, [0.10, 0.45, 0.76, 1.04, 1.32, 1.60, 1.86], "steel", 0.34), paints, 0.04, 0, 2)


@part("ShelfTools")
def shelf_tools(m, k):
    boards = bay(m, 1.2, [0.10, 0.52, 0.88, 1.18, 1.48, 1.80], "steel", 0.36)
    stock(m, boards, [paints, None, None, hardware_boxes, hardware_boxes, hardware_boxes], 0.05, 0, 3)
    y, room, z0, z1 = boards[1]
    m.put(scan("metal_toolbox")[0], -0.38, y, 0.18, 0.06, size=0.9), m.put(scan("plastic_jerrycan")[0], 0.0, y, 0.18, 0.2, size=0.9), m.put(scan("pot_enamel_01")[0], 0.27, y, 0.17, 0.3), m.put(scan("pot_enamel_01")[0], 0.27, y + 0.10, 0.17, 0.9, size=0.98), m.put(scan("metal_jug")[0], 0.48, y, 0.17, 0.4, size=0.95)
    y, room, z0, z1 = boards[2]
    for x in (-0.46, -0.20, 0.07):
        m.put(scan("Drill_01")[0], x, y + 0.001, 0.20, m.r.uniform(-0.3, 0.2), size=1.15)
    for j in range(5):
        m.put(coil(m.r.choice([RED, GREEN, YELLOW, BLACK, BLUE])), 0.34, y + j * 0.045, 0.20, m.r.uniform(0, 6))


def coil(colour, made={}):
    """A ring of electric wire in its wrapping."""
    if colour not in made:
        m = made[colour] = Mesh(f"coil {colour}")
        a = np.linspace(0, TAU, 25)[:-1]
        for k in range(3):
            for j in range(3):
                m.tube("satin", [(math.cos(q) * (0.062 + j * 0.013), 0.007 + k * 0.0135, math.sin(q) * (0.062 + j * 0.013)) for q in a], 0.0068, 6, True, shade(colour, 0.9 + 0.1 * ((j + k) % 2)))
    return made[colour]


@part("WallTools")
def wall_tools(m, k):
    """Hand tools on a board with hooks."""
    m.box("planks", -0.45, 0.85, 0.003, 0.45, 2.15, 0.022, 0.003), m.box("frame", -0.45, 0, 0.003, 0.45, 0.62, 0.36, 0.004, 0.8), m.box("frame", -0.45, 0.62, 0.003, 0.45, 0.645, 0.38, 0.004)
    rows = [("handsaw_wood", 1.98, 3), ("cross_pein_hammer", 1.62, 6), ("combination_wrench", 1.30, 9), ("screwdriver", 1.02, 10)]
    for name, y, n in rows:
        for i in range(n):
            x = -0.40 + (i + 0.5) * 0.80 / n
            thing, (w, h, d) = scan(name)
            m.tube("steel", [(x, y, 0.022), (x, y, 0.055), (x, y + 0.008, 0.06)], 0.002, 5, c=CHROME)
            if name == "handsaw_wood":
                m.put(thing, x, y - 0.09, 0.050, math.pi / 2 if i % 2 else -math.pi / 2, size=(1, 1, 0.42))
            elif name == "combination_wrench":
                with m.at(x, y - 0.13 * (0.6 + 0.07 * i), 0.034, rx=math.pi / 2):
                    m.put(thing, 0, 0, 0, size=0.55 + 0.055 * i)
            else:
                m.put(thing, x, y - h * 0.93, 0.048, 0, 0, m.r.uniform(-0.04, 0.04))
    for i, x in enumerate((-0.30, -0.02, 0.27)):               # boxes of nails and bolts on the bench
        with m.at(x, 0.645, 0.19):
            for a in ((-0.12, -0.15, 0.12, -0.142), (-0.12, 0.142, 0.12, 0.15), (-0.12, -0.142, -0.112, 0.142), (0.112, -0.142, 0.12, 0.142)):
                m.box("wood", a[0], 0, a[1], a[2], 0.075, a[3], 0.001)
            nail = nails(i)
            heap(m, -0.11, 0.11, -0.14, 0.14, 0.004, 0.07, [(nail, (0.05, 0.012, 0.012))], 330, (0.8, 1.1), 0.4)


def nails(k, made={}):
    if k not in made:
        m = made[k] = Mesh(f"nail {k}")
        if k == 0:
            m.bar("steel", (-0.03, 0.003, 0), (0.028, 0.003, 0), 0.003, 0.003, 0, (0.40, 0.40, 0.40)), m.box("steel", 0.028, -0.001, -0.004, 0.030, 0.007, 0.004, 0, (0.4, 0.4, 0.4))
        else:
            m.bar("steel", (-0.02, 0.005, 0), (0.012, 0.005, 0), 0.006, 0.006, 0.001, (0.45, 0.42, 0.33) if k == 1 else (0.5, 0.5, 0.5)), m.box("steel", 0.012, -0.001, -0.007, 0.018, 0.012, 0.007, 0.002, (0.45, 0.42, 0.33) if k == 1 else (0.5, 0.5, 0.5))
    return made[k]


@part("ShelfBolts")
def shelf_bolts(m, k):
    """Small drawers for screws, with boxes above them."""
    boards = bay(m, 0.9, [1.42, 1.66, 1.90], "board", 0.30)
    x0, x1 = m.inner
    cols, rows = 6, 9
    dx, dy = (x1 - x0) / cols, 1.34 / rows
    for i in range(cols):
        for j in range(rows):
            a, b, z = x0 + i * dx, 0.05 + j * dy, 0.290 + (0.05 if m.r.random() < 0.05 else 0)
            m.box("satin", a + 0.004, b + 0.004, 0.10, a + dx - 0.004, b + dy - 0.004, z, 0.004, (blend(BLUE, GREY, 0.35), blend(RED, GREY, 0.3), (0.55, 0.50, 0.38))[j // 3])
            m.box("satin", a + dx * 0.3, b + dy * 0.28, z, a + dx * 0.7, b + dy * 0.40, z + 0.016, 0.004, WHITE), m.box("matt", a + dx * 0.2, b + dy * 0.58, z, a + dx * 0.8, b + dy * 0.80, z + 0.0008, 0, CREAM)
    stock(m, boards, hardware_boxes, 0.05, 0, 3)


@part("PipeRack")
def pipe_rack(m, k):
    """Water pipes and conduits stood on end between two rails."""
    for y in (0.35, 1.35):
        m.box("frame", -0.45, y, 0.003, 0.45, y + 0.05, 0.03, 0.003), m.box("frame", -0.45, y, 0.30, 0.45, y + 0.04, 0.33, 0.003)
        for x in (-0.45, -0.15, 0.15, 0.412):
            m.box("frame", x, y, 0.03, x + 0.038, y + 0.04, 0.30, 0.002)
    m.box("planks", -0.45, 0, 0.0, 0.45, 0.03, 0.34, 0.004)
    for bin_, (tone, r0, n) in enumerate((((0.24, 0.25, 0.27), 0.0165, 34), ((0.55, 0.56, 0.55), 0.0135, 46), ((0.45, 0.16, 0.03), 0.0125, 40))):
        for _ in range(n):
            x, z = -0.39 + bin_ * 0.30 + m.r.uniform(0, 0.21), m.r.uniform(0.055, 0.28)
            h = m.r.choice([2.15, 2.3, 2.35, 1.6, 1.9]) if bin_ else m.r.choice([2.1, 2.3, 2.35])
            r1 = r0 * m.r.choice([1, 1, 1.35])
            with m.at(x, 0.03, z, rx=m.r.uniform(-0.012, 0.004), rz=m.r.uniform(-0.012, 0.012)):
                m.lathe("satin", [(r1, 0), (r1, h), (r1 * 0.84, h), (r1 * 0.84, h - 0.08), (0, h - 0.08)], 10, shade(tone, m.r.uniform(0.9, 1.15)))


# ---------------------------------------------------------------- bakery

@part("RackBread")
def rack_bread(m, k):
    """Loaves and buns on sloping trays."""
    for s in (-1, 1):
        m.box("frame", min(s * 0.45, s * 0.43), 0, 0.01, max(s * 0.45, s * 0.43), 2.0, 0.42, 0.003)
    m.box("frame", -0.43, 0.1, 0.006, 0.43, 2.0, 0.014, 0, 0.9), m.box("frame", -0.45, 2.0, 0.004, 0.45, 2.02, 0.43, 0.003)
    for j, y in enumerate((0.22, 0.58, 0.94, 1.30, 1.64)):
        with m.at(0, y, 0.02, rx=0.16):
            for i in range(9):
                m.box("wood", -0.43, 0, i * 0.045, 0.43, 0.010, i * 0.045 + 0.034, 0.002)
            m.box("wood", -0.43, 0, 0.40, 0.43, 0.045, 0.412, 0.002)
            if j < 3:                                           # whole loaves, side by side
                for r in range(2):
                    for i in range(6):
                        if m.r.random() > 0.10:
                            m.put(loaf(m.r.randrange(3)), -0.355 + i * 0.142, 0.010, 0.095 + r * 0.195, m.r.gauss(0, 0.05), c=m.r.uniform(0.85, 1.15))
            elif j == 3:
                heap(m, -0.40, 0.40, 0.05, 0.38, 0.010, 0.10, [scan("hamburger_buns", q) for q in range(3)], 34, (0.85, 1.0))
            else:
                heap(m, -0.38, 0.38, 0.05, 0.38, 0.010, 0.10, [scan("croissant")], 22, (0.75, 0.9))
    m.box("frame", -0.43, 0, 0.36, 0.43, 0.12, 0.38, 0.002, 0.6)


def loaf(k, made={}):
    """The pound loaf of every Sri Lankan bakery: tall, soft sides where it was torn from its neighbours, a dark crown."""
    if k not in made:
        m = made[k] = Mesh(f"loaf {k}")
        r = np.random.default_rng(k)
        t = np.linspace(-1, 1, 15)
        a = np.linspace(0, TAU, 37)
        v, c = np.zeros((15, 37, 3)), np.zeros((15, 37, 3))
        for i, s in enumerate(t):
            end = (1 - abs(s) ** 5) ** 0.35 if abs(s) < 1 else 0.0
            x = 0.058 * np.sign(np.sin(a)) * np.abs(np.sin(a)) ** 0.45 * (0.90 + 0.10 * end)
            y = 0.055 - 0.055 * np.sign(np.cos(a)) * np.abs(np.cos(a)) ** 0.45
            crown = np.clip(y / 0.11, 0, 1) ** 2
            y = y + crown * (0.030 + 0.008 * np.sin(s * 3 + k)) * end * np.cos(x / 0.062 * 1.2) ** 0.8
            y, x = y * (0.25 + 0.75 * end) + 0.014 * (1 - end), x * (0.35 + 0.65 * end)
            bump = 0.0016 * np.sin(a * 7 + s * 9 + k) + 0.001 * r.normal(size=37)
            bump[-1] = bump[0]
            v[i] = np.column_stack([x + bump, np.maximum(y + bump * (y > 0.01), 0), np.full(37, s * 0.092)])
            side = np.array(blend((0.52, 0.32, 0.13), (0.40, 0.20, 0.06), 0.4))
            c[i] = side * (1 - crown[:, None]) + np.array((0.20, 0.070, 0.016)) * crown[:, None]
            c[i] *= (1 + 0.10 * r.normal(size=(37, 1)))
        m.sheet("skin", v, None, np.clip(c, 0, 1), False)
    return made[k]


@part("ShelfBakery")
def shelf_bakery(m, k):
    boards = bay(m, 1.2, [0.10, 0.50, 0.86, 1.18, 1.50, 1.82], "board", 0.32)
    x0, x1 = m.inner
    stock(m, boards, [drinks, drinks, None, None, one((biscuits, 2), (packet, 1)), one((packet, 2), (biscuits, 1))], 0.06, deep=2)
    for y, room, z0, z1 in boards[2:4]:                         # big jars with rusks, cookies and sweets
        for i in range(7):
            m.put(sweet_jar(m.r.randrange(5), room > 0.30), x0 + 0.085 + i * 0.166, y, 0.20 + m.r.uniform(-0.02, 0.03), m.r.uniform(0, 6))
    on_top(m, 1.2, 2.172, 0.01, 0.30)


def sweet_jar(k, big=False, made={}):
    """A clear jar with a red or white lid, full of sweets. The jar is glass, its contents show."""
    if (k, big) not in made:
        m = made[k, big] = Mesh(f"sweet jar {k} {big}")
        r0, h = 0.072, 0.245 if big else 0.20
        m.lathe("glass", [(r0 * 0.9, 0.002), (r0, 0.014), (r0, h * 0.78), (r0 * 0.80, h * 0.88)], 20)
        m.lathe("satin", [(r0 * 0.82, h * 0.86), (r0 * 0.86, h * 0.87), (r0 * 0.86, h * 0.985), (r0 * 0.80, h), (0, h)], 20, (RED, WHITE, YELLOW, RED, GREEN)[k])
        tone = [(0.55, 0.30, 0.06), (0.30, 0.10, 0.03), (0.60, 0.42, 0.18), (0.60, 0.05, 0.04), (0.50, 0.30, 0.02)][k]
        sweet = Mesh("sweet")
        if k in (1, 2):
            sweet.lathe("matt", [(0, 0), (0.019, 0), (0.021, 0.004), (0.018, 0.008), (0, 0.009)], 10, 1.0)
        elif k == 0:
            sweet.cushion("matt", -0.024, 0, -0.011, 0.024, 0.016, 0.011, 1.0, power=5, n=3)
        else:
            sweet.ball("gloss", 0.0125, 1.0, 7, 0.9, 5)
        level = h * m.r.uniform(0.55, 0.76)
        n = {0: 120, 1: 130, 2: 130, 3: 260, 4: 260}[k]
        for _ in range(n):                                      # only those that touch the glass or the top are seen
            a, y = m.r.uniform(0, TAU), m.r.uniform(0.008, level)
            q = r0 * 0.80 if y < level - 0.02 else r0 * 0.85 * math.sqrt(m.r.random())
            colour = shade(tone, m.r.uniform(0.7, 1.3)) if k < 3 else m.r.choice([RED, GREEN, YELLOW, ORANGE, (0.6, 0.2, 0.4)])
            m.put(sweet, q * math.cos(a), y, q * math.sin(a), m.r.uniform(0, 6), m.r.uniform(-1.4, 1.4), m.r.uniform(-1, 1), c=colour)
    return made[k, big]


# ---------------------------------------------------------------- books, office, shoes

@part("ShelfBooksA", "ShelfBooksB", "ShelfBooksWide")
def shelf_books(m, k):
    w = (0.9, 0.9, 1.2)[k]
    for y, room, z0, z1 in bay(m, w, [0.10, 0.44, 0.75, 1.05, 1.34, 1.62, 1.88], "board", 0.26):
        books(m, *m.inner, y, z1, room)


@part("ShelfStationery", "ShelfStationeryWide")
def shelf_stationery(m, k):
    w = (0.9, 1.2)[k]
    boards = bay(m, w, [0.10, 0.40, 0.66, 0.92, 1.18, 1.44, 1.72], "board", 0.30)
    x0, x1 = m.inner
    for n, (y, room, z0, z1) in enumerate(boards):
        if n in (0, 1, 2):                                      # exercise books, laid in piles
            x = x0 + 0.01
            while x + 0.17 < x1:
                name, high = some(m.r, "exercise"), m.r.uniform(0.35, 0.92) * room
                y1 = 0
                while y1 < high:
                    m.put(lying(name, 0.165, 0.011)[0], x + 0.0825 + m.r.uniform(-0.003, 0.003), y + y1, z1 - 0.115, m.r.gauss(0, 0.02))
                    y1 += 0.0112
                x += 0.178
        elif n in (3, 5):                                       # pens in tubs, glue, tape
            x = x0 + 0.05
            while x < x1 - 0.05:
                if m.r.random() < 0.6:
                    pens(m, x, y, z1 - 0.06), pens(m, x + 0.01, y, z1 - 0.17)
                    x += 0.098
                else:
                    tone = m.r.choice([YELLOW, RED, BLUE, WHITE])
                    for j in range(m.r.randint(2, 6)):
                        with m.at(x + 0.02, y + j * 0.024, z1 - 0.07):
                            m.lathe("satin", [(0.022, 0), (0.045, 0), (0.045, 0.022), (0.022, 0.022), (0.022, 0)], 18, tone)
                    x += 0.115
        elif n == 4:
            fill(m, x0, x1, y, z0, z1, room, lambda r, q: (*carton(some(r, "exercise"), 0.13, 0.03), r.randint(1, 3), 1), 0.05, 0, 4)
        else:
            books(m, x0, x1, y, z1, room)


def pens(m, x, y, z, r0=0.036):
    tone = m.r.choice([BLACK, BLUE, RED, WHITE, GREY])
    with m.at(x, y, z):
        m.lathe("satin", [(0, 0.003), (r0 - 0.002, 0.003), (r0, 0), (r0, 0.095), (r0 - 0.002, 0.095), (r0 - 0.002, 0.004)], 16, tone)
        for _ in range(17):
            a, q = m.r.uniform(0, TAU), m.r.uniform(0, r0 - 0.008)
            foot = np.array([q * math.cos(a), 0.005, q * math.sin(a)])
            head = np.array([(r0 - 0.004) * math.cos(a + m.r.uniform(-0.6, 0.6)) * m.r.uniform(0.3, 1.1), m.r.uniform(0.135, 0.165), (r0 - 0.004) * math.sin(a) * m.r.uniform(0.3, 1.1)])
            c = m.r.choice([BLUE, BLUE, BLACK, RED, GREEN, YELLOW])
            m.bar("gloss", foot, foot + (head - foot) * 0.8, 0.0075, 0.0075, 0.002, m.r.choice([WHITE, c, c])), m.bar("satin", foot + (head - foot) * 0.72, head, 0.0088, 0.0088, 0.002, c)


@part("BagsWall")
def bags_wall(m, k):
    """School bags on hooks."""
    m.box("frame", -0.45, 0.30, 0.003, 0.45, 2.15, 0.018, 0.003)
    for j, y in enumerate((1.98, 1.42, 0.86)):
        m.tube("steel", [(-0.44, y + 0.03, 0.06), (0.44, y + 0.03, 0.06)], 0.009, 8, c=CHROME)
        for i in range(3):
            m.put(school_bag(m.r.randrange(5)), -0.29 + i * 0.29, y, 0.075, m.r.gauss(0, 0.06), size=(0.95, m.r.uniform(0.94, 1.02), 1))


def school_bag(k, made={}):
    if k not in made:
        m = made[k] = Mesh(f"school bag {k}")
        tone = [BLUE, (0.45, 0.03, 0.16), BLACK, (0.20, 0.03, 0.28), GREEN][k]
        m.cushion("matt", -0.14, -0.46, 0.0, 0.14, -0.05, 0.13, tone, power=5, n=8), m.cushion("matt", -0.115, -0.43, 0.10, 0.115, -0.22, 0.185, shade(tone, 1.5), power=5, n=7)
        m.picture(f"cloth{k * 8 + 5}", -0.08, -0.38, 0.08, -0.27, 0.1865)
        for s in (-1, 1):
            m.tube("satin", [(s * 0.125, -0.42 + 0.16, 0.115), (s * 0.132, -0.10, 0.10), (s * 0.06, -0.055, 0.07)], 0.003, 5, c=YELLOW if k % 2 else WHITE)
            m.sweep("matt", [(s * 0.07, -0.06, 0.02), (s * 0.085, -0.02, -0.012), (s * 0.09, -0.2, -0.026), (s * 0.07, -0.42, -0.004)], [(0.024, 0), (0, 0.005), (-0.024, 0), (0, -0.005)], c=shade(tone, 0.7))
        m.tube("matt", [(-0.04, -0.055, 0.03), (-0.03, 0.03, 0.02), (0.03, 0.03, 0.02), (0.04, -0.055, 0.03)], 0.007, 7, c=shade(tone, 0.6))
    return made[k]


def ring_binder(m, x, y, z, w, tone):
    m.box("satin", x - w / 2, y, z - 0.27, x + w / 2, y + 0.315, z, 0.004, tone)
    m.box("matt", x - w * 0.32, y + 0.15, z, x + w * 0.32, y + 0.27, z + 0.0008, 0, WHITE), m.box("matt", x - w * 0.22, y + 0.20, z + 0.0008, x + w * 0.22, y + 0.206, z + 0.0012, 0, BLACK), m.box("matt", x - w * 0.22, y + 0.225, z + 0.0008, x + w * 0.12, y + 0.231, z + 0.0012, 0, BLACK)
    with m.at(x, y + 0.05, z, rx=math.pi / 2):
        m.lathe("steel", [(0.014, 0), (0.014, 0.0015), (0.010, 0.002), (0.0095, 0.0002), (0, 0.0002)], 14, CHROME)


@part("ShelfFiles", "ShelfFilesWide")
def shelf_files(m, k):
    w = (0.9, 1.2)[k]
    boards = bay(m, w, [0.10, 0.50, 0.89, 1.28, 1.67], "board", 0.33)
    x0, x1 = m.inner
    tones = [BLACK, BLACK, BLUE, (0.03, 0.10, 0.12), RED, GREY]
    for y, room, z0, z1 in boards:
        x, tone = x0 + 0.01, m.r.choice(tones)
        while x < x1 - 0.08:
            q = m.r.random()
            if q < 0.08:
                x += m.r.uniform(0.05, 0.15)
            elif q < 0.18 and x + 0.26 < x1:                    # a pile of flat files with strings
                for j in range(m.r.randint(6, 20)):
                    m.box("matt", x + 0.01, y + j * 0.012, z1 - 0.25 + m.r.uniform(-0.01, 0.008), x + 0.235, y + j * 0.012 + 0.010, z1 - m.r.uniform(0, 0.012), 0.002, m.r.choice([(0.50, 0.36, 0.18), (0.45, 0.32, 0.17), (0.30, 0.10, 0.09), (0.25, 0.30, 0.36)]))
                x += 0.26
            else:
                if m.r.random() < 0.15:
                    tone = m.r.choice(tones)
                bw = m.r.choice([0.075, 0.075, 0.05])
                if x + bw > x1:
                    break
                ring_binder(m, x + bw / 2, y, z1 - m.r.uniform(0.002, 0.02), bw - 0.003, tone)
                x += bw


@part("CabinetFiles")
def cabinet_files(m, k):
    """Two steel cabinets of four drawers, 0.9 m together."""
    for i in (-1, 1):
        x0, x1 = i * 0.225 - 0.222, i * 0.225 + 0.222
        m.box("frame", x0, 0.02, 0.005, x1, 1.32, 0.60, 0.004)
        for j in range(4):
            y, out = 0.045 + j * 0.318, 0.05 if (i, j) == (1, 2) else 0.0
            m.box("frame", x0 + 0.010, y, 0.40, x1 - 0.010, y + 0.305, 0.618 + out, 0.004, 0.97)
            m.box("steel", x0 + 0.13, y + 0.20, 0.618 + out, x1 - 0.13, y + 0.215, 0.640 + out, 0.004, CHROME), m.box("satin", x0 + 0.16, y + 0.235, 0.618 + out, x1 - 0.16, y + 0.27, 0.621 + out, 0.001, CHROME), m.box("matt", x0 + 0.165, y + 0.24, 0.621 + out, x1 - 0.165, y + 0.265, 0.6215 + out, 0, WHITE)
        m.box("matt", x0 + 0.02, 0, 0.03, x1 - 0.02, 0.02, 0.58, 0, BLACK)
    for j in range(9):
        m.box("matt", -0.36 + m.r.uniform(-0.01, 0.01), 1.32 + j * 0.012, 0.20 + m.r.uniform(-0.01, 0.01), -0.12, 1.33 + j * 0.012, 0.52, 0.002, m.r.choice([(0.50, 0.36, 0.18), (0.30, 0.10, 0.09), (0.25, 0.30, 0.36)]))
    m.put(scan("cardboard_box_01")[0], 0.22, 1.32, 0.29, 0.1 + math.pi / 2, size=(0.8, 0.8, 0.75))


@part("ShelfShoesA", "ShelfShoesB", "ShelfShoesWide")
def shelf_shoes(m, k):
    """Pairs on sloping boards."""
    w = (0.9, 0.9, 1.2)[k]
    for s in (-1, 1):
        m.box("frame", min(s * w / 2, s * (w / 2 - 0.018)), 0, 0.006, max(s * w / 2, s * (w / 2 - 0.018)), 2.15, 0.34, 0.003)
    m.box("frame", -w / 2 + 0.018, 0.05, 0.004, w / 2 - 0.018, 2.15, 0.010, 0, 0.85), m.box("frame", -w / 2, 2.15, 0.004, w / 2, 2.17, 0.35, 0.003)
    kinds = [("court", "sandal", "court"), ("sport", "school", "slipper"), ("sandal", "sport", "school", "court")][k]
    n = 4 if k < 2 else 5
    for j in range(7):
        y, tilt = 0.16 + j * 0.285, 0.28
        kind = kinds[j % len(kinds)]
        with m.at(0, y, 0.03, rx=tilt):
            m.box("frame", -w / 2 + 0.019, -0.016, 0, w / 2 - 0.019, 0, 0.305, 0.002), m.box("steel", -w / 2 + 0.02, 0, 0.292, w / 2 - 0.02, 0.012, 0.296, 0.001, CHROME)
            for i in range(n):
                if m.r.random() > 0.05:
                    pair(m, m.r, -w / 2 + 0.018 + (i + 0.5) * (w - 0.036) / n, 0.001, 0.150, kind)
        for i in range(n):
            if m.r.random() < 0.7:
                tag(m, -w / 2 + (i + 0.5) * w / n - 0.02, y - 0.118 + 0.02, 0.323)


@part("ShelfShoeBoxes")
def shelf_shoe_boxes(m, k):
    boards = bay(m, 0.9, [0.10, 0.50, 0.90, 1.30, 1.70], "steel", 0.34)
    x0, x1 = m.inner
    for y, room, z0, z1 in boards:
        for i in range(4):
            tone = m.r.choice([RED, WHITE, BLUE, (0.40, 0.28, 0.16), BLACK, ORANGE])
            for j in range(3):
                if j == 2 and m.r.random() < 0.3:
                    continue
                x, h, z = x0 + (i + 0.5) * (x1 - x0) / 4 + m.r.uniform(-0.004, 0.004), 0.112, z1 - m.r.uniform(0.0, 0.03)
                yy = y + j * (h + 0.002)
                m.box("matt", x - 0.097, yy, z - 0.30, x + 0.097, yy + h - 0.03, z - 0.003, 0.002, tone), m.box("matt", x - 0.100, yy + h - 0.034, z - 0.303, x + 0.100, yy + h, z, 0.002, shade(tone, 0.8))
                m.box("matt", x - 0.045, yy + 0.02, z - 0.003, x + 0.045, yy + 0.062, z - 0.0022, 0, WHITE), m.box("matt", x - 0.035, yy + 0.045, z - 0.0022, x + 0.02, yy + 0.054, z - 0.0018, 0, BLACK)


# ---------------------------------------------------------------- tyres

def tyre(k, made={}):
    """A tyre that lies flat: 0 car, 1 van, 2 three-wheeler, 3 motorcycle. With tread and rings on its wall."""
    if k not in made:
        m = made[k] = Mesh(f"tyre {k}")
        ro, ri, w = [(0.30, 0.185, 0.18), (0.335, 0.195, 0.20), (0.205, 0.10, 0.10), (0.29, 0.215, 0.085)][k]
        rubber_ = (0.022, 0.022, 0.024)
        h = w / 2
        wall = [(ri + 0.012, -h * 0.72), (ri, -h * 0.80), (ri + 0.004, -h * 0.90), (ri + 0.02, -h * 0.97), (ri + (ro - ri) * 0.40, -h), (ri + (ro - ri) * 0.44, -h * 1.02), (ri + (ro - ri) * 0.60, -h * 1.02), (ri + (ro - ri) * 0.64, -h * 0.99), (ro - 0.012, -h * 0.84), (ro - 0.003, -h * 0.70)]
        with m.at(0, h * 1.02, 0):
            m.lathe("matt", wall, 48, rubber_, 50), m.lathe("matt", [(r, -y) for r, y in reversed(wall)], 48, rubber_, 50)
            m.lathe("matt", [(ro - 0.003, -h * 0.70), (ro - 0.009, -h * 0.66), (ro - 0.009, h * 0.66), (ro - 0.003, h * 0.70)], 48, shade(rubber_, 0.6), 50)
            m.lathe("matt", [(ri + 0.012, h * 0.72), (ro - 0.03, h * 0.5), (ro - 0.03, -h * 0.5), (ri + 0.012, -h * 0.72)], 48, shade(rubber_, 0.5), 50)
            n = 46
            for i in range(n):                                  # the blocks of the tread, in five rows
                for j, (a, b) in enumerate(((-0.68, -0.42), (-0.38, -0.14), (-0.10, 0.10), (0.14, 0.38), (0.42, 0.68))):
                    q = (i + 0.35 * (j % 2)) * TAU / n
                    with m.at(ry=q):
                        m.box("matt", ro - 0.012, a * h, -ro * math.pi / n * 0.80, ro, b * h, ro * math.pi / n * 0.80, 0.0012, rubber_)
            for s in (-1, 1):                                   # raised letters, too small to read
                for i in range(22):
                    if i % 11 < 7:
                        with m.at(ry=i * 0.105 + (1.2 if i > 10 else 0) + 0.6):
                            m.box("matt", ri + (ro - ri) * 0.47, s * h * 1.02 - 0.0008, -0.010, ri + (ro - ri) * 0.57, s * h * 1.02 + 0.0012, 0.008, 0, (0.035, 0.035, 0.037) if k != 1 else (0.45, 0.45, 0.44))
    return made[k], [(0.30, 0.18), (0.335, 0.20), (0.205, 0.10), (0.29, 0.085)][k]


@part("RackTyres", "RackTyresSmall")
def rack_tyres(m, k):
    """Tyres that stand on two pipes, in three rows."""
    w = (1.2, 0.9)[k]
    m.place.append((m.place[-1][0], m.place[-1][1] + (0, 0, 0.075)))        # room for the tyres behind the posts
    for s in (-1, 1):
        for z in (0.03, 0.52):
            m.box("frame", s * (w / 2 - 0.02) - 0.02, 0, z - 0.02, s * (w / 2 - 0.02) + 0.02, 2.25 if z < 0.1 else 2.10, z + 0.02, 0.002)
        for y in (0.12, 0.82, 1.52):
            m.box("frame", s * (w / 2 - 0.02) - 0.015, y - 0.02, 0.05, s * (w / 2 - 0.02) + 0.015, y + 0.02, 0.50, 0.002)
    for j, y in enumerate((0.12, 0.82, 1.52)):
        for z in (0.12, 0.42):
            m.tube("frame", [(-w / 2 + 0.03, y + 0.03, z), (w / 2 - 0.03, y + 0.03, z)], 0.017, 10)
        kind = [(1, 0, 0), (0, 0, 3)][k][j]
        x = -w / 2 + 0.05
        while True:
            thing, (ro, tw) = tyre(kind)
            if x + tw > w / 2 - 0.04:
                break
            up = y + 0.03 + math.sqrt((ro + 0.017) ** 2 - 0.15 ** 2)
            if m.r.random() > 0.04:
                with m.at(x + tw / 2, up, 0.27, rx=m.r.uniform(0, 6)):
                    m.put(thing, tw * 0.51, 0, 0, 0, 0, math.pi / 2)
            x += tw + 0.006
    if k == 0:                                                  # inner tubes hang from the top
        for i in range(5):
            a = np.linspace(0, TAU, 25)[:-1]
            m.tube("satin", [(-0.36 + i * 0.18 + 0.085 * math.cos(q), 1.93 + 0.13 * math.sin(q), 0.565 + 0.006 * math.sin(q * 3)) for q in a], 0.017, 8, True, (0.02, 0.02, 0.022))


@part("ShelfOil")
def shelf_oil(m, k):
    stock(m, bay(m, 0.9, [0.10, 0.46, 0.80, 1.14, 1.44, 1.74], "steel", 0.32), one((oil_cans, 4), (hardware_boxes, 1)), 0.06, 0, 2)


@part("WallRims")
def wall_rims(m, k):
    """Alloy wheels on a board."""
    m.box("frame", -0.45, 0.45, 0.003, 0.45, 2.15, 0.018, 0.003, 0.8)
    for i, (x, y, tone) in enumerate(((-0.22, 1.90, ALU), (0.22, 1.90, (0.08, 0.08, 0.085)), (-0.22, 1.45, (0.35, 0.36, 0.38)), (0.22, 1.45, ALU), (-0.22, 1.00, (0.06, 0.06, 0.065)), (0.22, 1.00, ALU))):
        with m.at(x, y, 0.02, rx=math.pi / 2):
            m.lathe("steel", [(0.185, 0), (0.203, 0.004), (0.203, 0.012), (0.190, 0.018), (0.188, 0.15), (0.205, 0.156), (0.205, 0.164), (0.196, 0.166), (0.184, 0.150), (0.172, 0.10), (0.170, 0.02)], 40, tone)
            spokes = (5, 10, 6)[i % 3]
            for s in range(spokes):
                with m.at(ry=s * TAU / spokes):
                    m.bar("steel", (0.028, 0.115, 0), (0.180, 0.142, 0), 0.040 if spokes < 8 else 0.018, 0.020, 0.005, tone, (0, 1, 0))
            m.lathe("steel", [(0.055, 0.09), (0.058, 0.118), (0.034, 0.128), (0.030, 0.122), (0, 0.122)], 24, tone)
            for s in range(5):
                with m.at(0.043 * math.cos(s * TAU / 5), 0.118, 0.043 * math.sin(s * TAU / 5)):
                    m.lathe("steel", [(0.006, 0), (0.006, 0.010), (0, 0.010)], 6, CHROME)


# ---------------------------------------------------------------- salon and jeweller

@part("BarberStation", "BarberStationNarrow")
def barber_station(m, k):
    """A mirror with lamps, a shelf with what a barber needs, a drawer below."""
    w = (1.2, 0.9)[k]
    m.box("frame", -w / 2 + 0.05, 0.98, 0.003, w / 2 - 0.05, 2.06, 0.022, 0.004), m.box("mirror", -w / 2 + 0.09, 1.02, 0.022, w / 2 - 0.09, 2.02, 0.0245, 0)
    for s in (-1, 1):
        m.box("lamp", s * (w / 2 - 0.065) - 0.012, 1.06, 0.022, s * (w / 2 - 0.065) + 0.012, 1.98, 0.040, 0.004)
    m.box("wood", -w / 2, 0.84, 0.003, w / 2, 0.875, 0.36, 0.005), m.box("frame", -w / 2 + 0.03, 0.60, 0.003, w / 2 - 0.03, 0.84, 0.33, 0.003)
    for i in range(2):
        a = -w / 2 + 0.04 + i * (w / 2 - 0.035)
        m.box("frame", a, 0.62, 0.33, a + w / 2 - 0.045, 0.825, 0.347, 0.003, 0.95), m.box("steel", a + w / 4 - 0.08, 0.72, 0.347, a + w / 4 + 0.04, 0.732, 0.366, 0.003, CHROME)
    y = 0.875
    x = -w / 2 + 0.07
    for name, r0, h, tone, cap in (("wrap12", 0.028, 0.18, (0.05, 0.20, 0.03), YELLOW), ("wrap13", 0.030, 0.20, (0.20, 0.04, 0.32), WHITE), ("wrap13", 0.030, 0.20, (0.55, 0.12, 0.25), WHITE), ("wrap14", 0.033, 0.17, (0.02, 0.22, 0.42), WHITE), ("drink7", 0.03, 0.19, (0.4, 0.5, 0.5), BLUE)):
        m.put(bottle(name, r0, h, tone, cap, "pump", "satin")[0], x, y, 0.08 + m.r.uniform(-0.01, 0.03), m.r.uniform(-0.5, 0.5))
        x += 0.078
    pens(m, w / 2 - 0.09, y, 0.10)                              # combs and scissors stand like pens in a jar
    m.put(scissors(), w / 2 - 0.24, y + 0.003, 0.20, 0.5), m.put(scissors(), w / 2 - 0.33, y + 0.003, 0.22, 0.2, size=0.9)
    for i in range(3):
        with m.at(0.02 + i * 0.05, y, 0.26, ry=0.2 + i * 0.1):
            m.box("satin", -0.013, 0, -0.09, 0.013, 0.004, 0.09, 0.001, m.r.choice([BLACK, RED, BLUE]))
            for j in range(26):
                m.box("satin", 0.013, 0, -0.085 + j * 0.0065, 0.030, 0.003, -0.082 + j * 0.0065, 0, BLACK)
    m.cushion("satin", 0.10, y, 0.06, 0.24, y + 0.075, 0.13, BLACK, power=4, n=5), m.tube("satin", [(0.17, y + 0.04, 0.10), (0.20, y + 0.02, 0.16), (0.24, y + 0.008, 0.20), (w / 2 - 0.06, y + 0.006, 0.06), (w / 2 - 0.05, 0.60, 0.012)], 0.003, 6, c=BLACK)
    m.put(folded("cloth6", 0.22, 0.03, 0.16)[0], -0.10, y, 0.23, 0.1)


def scissors(made={}):
    if not made:
        m = made[0] = Mesh("scissors")
        for s in (-1, 1):
            m.bar("steel", (s * 0.010, 0, -0.02), (-s * 0.006, 0, 0.09), 0.008, 0.002, 0.0005, CHROME, (0, 1, 0))
            a = np.linspace(0, TAU, 13)[:-1]
            m.tube("satin", [(s * 0.020 + 0.012 * math.cos(q), 0, -0.045 + 0.018 * math.sin(q)) for q in a], 0.003, 5, True, BLACK), m.bar("steel", (s * 0.010, 0, -0.02), (s * 0.016, 0, -0.03), 0.006, 0.002, 0, CHROME, (0, 1, 0))
    return made[0]


@part("ShelfSalon")
def shelf_salon(m, k):
    boards = bay(m, 0.9, [0.70, 1.00, 1.30, 1.60, 1.88], "board", 0.26)
    x0, x1 = m.inner
    stock(m, boards, [liquids, household, one((liquids, 3), (care, 1)), liquids, None], 0.08)
    for i in range(3):
        for j in range(4):
            m.put(folded(m.r.choice(["cloth6", "cloth14", "cloth22"]), 0.25, 0.034, 0.20)[0], x0 + 0.14 + i * 0.285, 1.88 + j * 0.032, 0.14, m.r.gauss(0, 0.03))
    m.box("frame", x0, 0.05, 0.232, x1, 0.68, 0.250, 0.003, 0.95)


def necklace(m, x, y, z, wide, long, heavy, tilt=0.0):
    """A chain on a dark bust, with a pendant."""
    with m.at(x, y, z, rx=tilt):
        t = np.linspace(-1, 1, 25)
        path = np.column_stack([wide * np.sign(t) * np.abs(t) ** 0.7, long * (np.abs(t) ** 2.2 - 1), 0.012 + 0.010 * (1 - np.abs(t))])
        for i in range(len(path) - 1):
            p, q = path[i], path[i + 1]
            m.bar("gold", p, q, 0.0045 * heavy, 0.0032, 0.001)
            if heavy > 1 and 5 < i < 19:
                c = (p + q) / 2 - (0, 0.006 * heavy, 0)
                with m.at(*c, rx=math.pi / 2):
                    m.lathe("gold", [(0.0052 * heavy, 0), (0.004 * heavy, 0.003), (0, 0.004)], 8)
        with m.at(0, -long - 0.012 * heavy, 0.022, rx=math.pi / 2):
            m.lathe("gold", [(0.012 * heavy, 0), (0.010 * heavy, 0.003), (0.005 * heavy, 0.004), (0, 0.006)], 14), m.lathe("gloss", [(0.0045 * heavy, 0.004), (0.003 * heavy, 0.007), (0, 0.008)], 8, m.r.choice([RED, GREEN, BLUE, WHITE]))


def bust(m, x, y, z, high, tone):
    """A flat stand for a necklace, covered with velvet."""
    t = np.linspace(0, 1, 9)
    half = high * np.interp(t, [0, 0.25, 0.62, 0.80, 1], [0.34, 0.42, 0.40, 0.17, 0.15])
    a = np.linspace(0, TAU, 21)
    v = np.stack([x + half[:, None] * np.cos(a), y + np.repeat(high * t[:, None], 21, 1), z + (0.030 * high / 0.25) * np.sin(a) * np.interp(t, [0, 0.5, 1], [0.8, 1.0, 0.5])[:, None] - 0.10 * high * t[:, None]], -1)
    m.sheet("matt", v, None, tone), m.add("matt", v[-1], [(0, j, j + 1) for j in range(1, 20)], np.tile((0, 1.0, 0), (21, 1)), None, tone)


@part("WallJewel", "WallJewelWide")
def wall_jewel(m, k):
    """A lit niche with necklaces, a cupboard below."""
    w = (0.9, 1.2)[k]
    x0, x1 = -w / 2, w / 2
    for s in (-1, 1):
        m.box("wood", min(s * w / 2, s * (w / 2 - 0.03)), 0, 0.004, max(s * w / 2, s * (w / 2 - 0.03)), 2.20, 0.32, 0.004)
    m.box("wood", x0 + 0.03, 0.0, 0.004, x1 - 0.03, 0.86, 0.31, 0.004), m.box("wood", x0, 2.20, 0.004, x1, 2.26, 0.34, 0.006), m.box("matt", x0 + 0.03, 0.86, 0.004, x1 - 0.03, 2.20, 0.012, 0, (0.20, 0.010, 0.018))
    n = 2 if k == 0 else 3
    for i in range(n):
        a = x0 + 0.04 + i * (w - 0.08) / n
        m.box("wood", a + 0.004, 0.06, 0.31, a + (w - 0.08) / n - 0.004, 0.83, 0.326, 0.004), m.box("wood", a + 0.05, 0.12, 0.326, a + (w - 0.08) / n - 0.05, 0.77, 0.330, 0.006, 0.85)
        with m.at(a + (w - 0.08) / n * (0.86 if i % 2 == 0 else 0.14), 0.50, 0.33, rx=math.pi / 2):
            m.lathe("gold", [(0.006, 0), (0.006, 0.012), (0.013, 0.018), (0.010, 0.026), (0, 0.027)], 12)
    velvet = [(0.22, 0.012, 0.02), (0.56, 0.52, 0.45), (0.015, 0.02, 0.07)]
    for j, y in enumerate((0.88, 1.32, 1.76)):
        m.box("satin", x0 + 0.03, y - 0.02, 0.012, x1 - 0.03, y, 0.29, 0.003, WHITE)
        m.box("lamp_warm", x0 + 0.04, y + 0.412, 0.255, x1 - 0.04, y + 0.420, 0.275, 0.001)
        n = (3, 4)[k]
        for i in range(n):
            x, high = x0 + 0.03 + (i + 0.5) * (w - 0.06) / n, m.r.choice([0.27, 0.30])
            bust(m, x, y, 0.13, high, velvet[j])
            necklace(m, x, y + high * 0.80, 0.150, high * 0.17, high * m.r.uniform(0.36, 0.52), m.r.choice([1, 1.5, 2.0]), -0.10)
        for i in range(n * 3):                                  # bangles and rings before them
            with m.at(x0 + 0.09 + i * (w - 0.18) / (n * 3 - 1), y + 0.001, 0.245):
                if i % 3 == 1:
                    for q in range(3):
                        m.lathe("gold", [(0.030, 0.001 + q * 0.007), (0.0325, 0.0035 + q * 0.007), (0.030, 0.006 + q * 0.007), (0.028, 0.0035 + q * 0.007), (0.030, 0.001 + q * 0.007)], 24)
                else:
                    m.box("matt", -0.018, 0, -0.018, 0.018, 0.022, 0.018, 0.003, velvet[0])
                    with m.at(0, 0.034, 0, rx=math.pi / 2):
                        m.lathe("gold", [(0.0105, -0.002), (0.012, 0), (0.0105, 0.002), (0.009, 0), (0.0105, -0.002)], 16)
    m.glazing(x0 + 0.03, 0.88, 0.300, x1 - 0.03, 2.19, 0.304)
