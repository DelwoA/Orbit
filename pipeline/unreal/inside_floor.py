"""Shop furniture that stands free on the floor: counters, stands, tables, sacks, machines. Middle at x 0 and z 0; the side for the customer is +z."""
import math

import numpy as np

from inside_goods import (SHOE_TONES, VEG, biscuits, care, drink, drinks, garment, greens, grocery, household, leek, liquids, medicines, one, packet, round_veg, shoe, syrups, wrapped)
from inside_mesh import (ALU, BLACK, BLUE, CHROME, CREAM, DARK, GREEN, GREY, RED, SHEETS, TAU, WHITE, YELLOW, Mesh, at, blend, bottle, carton, eggs, fill, folded, heap, lying, paint_tin, roll, scan,
                         shade, some)
from inside_walls import box_of_card, hang_row, loaf, necklace, part, pens, ring_binder, speaker, tag, tyre


# ---------------------------------------------------------------- counters

def glass_counter(m, w, d=0.50, h=1.0, foot=0.34, levels=(0.36, 0.66), light=False):
    """An aluminium show case with a closed foot. Its back is open for the shopkeeper. Gives the boards for the goods."""
    x0, x1, z0, z1 = -w / 2, w / 2, -d / 2, d / 2
    m.box("frame", x0, 0.05, z0, x1, foot, z1, 0.003), m.box("matt", x0 + 0.01, 0, z0 + 0.03, x1 - 0.01, 0.05, z1 - 0.04, 0, DARK)
    for sx in (x0, x1 - 0.022):
        for sz in (z0, z1 - 0.022):
            m.box("steel", sx, foot, sz, sx + 0.022, h - 0.02, sz + 0.022, 0.0015, ALU)
    for sz in (z0, z1 - 0.022):
        m.box("steel", x0 + 0.022, h - 0.040, sz, x1 - 0.022, h - 0.020, sz + 0.022, 0.0015, ALU), m.box("steel", x0 + 0.022, foot, sz, x1 - 0.022, foot + 0.016, sz + 0.022, 0.0015, ALU)
    for sx in (x0, x1 - 0.022):
        m.box("steel", sx, h - 0.040, z0 + 0.022, sx + 0.022, h - 0.020, z1 - 0.022, 0.0015, ALU)
    m.glazing(x0 - 0.004, h - 0.012, z0 - 0.004, x1 + 0.004, h - 0.004, z1 + 0.004)
    m.box("steel", x0 - 0.002, h - 0.020, z1 - 0.018, x1 + 0.002, h, z1 + 0.006, 0.0015, ALU), m.box("steel", x0 - 0.002, h - 0.020, z0 - 0.006, x1 + 0.002, h, z0 + 0.018, 0.0015, ALU)
    for sx in (x0 - 0.002, x1 - 0.018):
        m.box("steel", sx, h - 0.020, z0 + 0.018, sx + 0.020, h, z1 - 0.018, 0.0015, ALU)
    m.glazing(x0 + 0.022, foot + 0.016, z1 - 0.012, x1 - 0.022, h - 0.04, z1 - 0.008)
    for sx in (x0 + 0.008, x1 - 0.012):
        m.glazing(sx, foot + 0.016, z0 + 0.022, sx + 0.004, h - 0.04, z1 - 0.022)
    m.box("satin", x0 + 0.02, foot, z0 + 0.02, x1 - 0.02, foot + 0.018, z1 - 0.02, 0, WHITE)
    for y in levels[1:]:
        m.glazing(x0 + 0.014, y - 0.006, z0 + 0.03, x1 - 0.014, y, z1 - 0.055), m.box("steel", x0 + 0.014, y - 0.010, z1 - 0.058, x1 - 0.014, y + 0.002, z1 - 0.052, 0, ALU)
    if light:
        m.box("lamp", x0 + 0.03, h - 0.046, z1 - 0.040, x1 - 0.03, h - 0.036, z1 - 0.026, 0.001)
    rooms = [*levels[1:], h - 0.045]
    return [(y, top - y - 0.012, z0 + 0.04, z1 - (0.03 if k == 0 else 0.065)) for k, (y, top) in enumerate(zip(levels, rooms))]


def lay(m, boards, w, choosers, gap=0.08, deep=6, tip=0.0):
    for (y, room, z0, z1), choose in zip(boards, choosers):
        if choose:
            fill(m, -w / 2 + 0.03, w / 2 - 0.03, y, z0, z1, room, choose, gap, tip, deep)


def flat(group, w, h, many=(2, 7)):
    """Goods that lie flat in a show case."""
    return lambda r, room: (*lying(some(r, group), w, h), r.randint(1, 2), r.randint(*many))


@part("CounterGrocery", "CounterPharmacy", "CounterStationery", "CounterPhones")
def counters(m, k):
    levels = [(0.36, 0.68), (0.36, 0.58, 0.79), (0.36, 0.58, 0.79), (0.36, 0.60, 0.82)][k]
    boards = glass_counter(m, 1.2, 0.50, 1.0, 0.34, levels, k == 3)
    if k == 0:
        lay(m, boards, 1.2, [one((biscuits, 3), (packet, 1)), one((flat("soap", 0.092, 0.034), 2), (flat("tube", 0.19, 0.036), 1), (flat("biscuits", 0.19, 0.045), 2))])
    elif k == 1:
        lay(m, boards, 1.2, [one((syrups, 2), (care, 1)), one((medicines, 3), (flat("tube", 0.17, 0.032), 1)), flat("medicine", 0.10, 0.030, (1, 3))])
    elif k == 2:
        lay(m, boards, 1.2, [flat("exercise", 0.165, 0.011, (8, 17)), one((flat("exercise", 0.165, 0.011, (3, 10)), 1), (flat("book", 0.15, 0.015, (2, 7)), 2)), None])
        for i in range(48):                                     # pens and rulers lie in rows
            c = m.r.choice([BLUE, BLUE, RED, BLACK, GREEN, YELLOW])
            m.bar("gloss", (-0.53 + i * 0.0225, 0.796, -0.10), (-0.53 + i * 0.0225, 0.796, 0.04), 0.009, 0.009, 0.003, m.r.choice([c, WHITE])), m.bar("satin", (-0.53 + i * 0.0225, 0.7965, 0.04), (-0.53 + i * 0.0225, 0.7965, 0.085), 0.0105, 0.0105, 0.003, c)
    else:
        lay(m, boards, 1.2, [flat("phonebox", 0.088, 0.045, (2, 4)), None, None])
        for j, y in enumerate((0.60, 0.82)):                    # telephones on small sloping stands
            for i in range(9):
                for row in range(2):
                    if m.r.random() < 0.08:
                        continue
                    with m.at(-0.50 + i * 0.125, y + 0.010, -0.04 + row * 0.17, rx=-0.95):
                        handset(m, m.r.randrange(10))
                    m.bar("gloss", (-0.50 + i * 0.125, y + 0.003, -0.07 + row * 0.17), (-0.50 + i * 0.125, y + 0.045, -0.11 + row * 0.17), 0.03, 0.003, 0, WHITE)


def handset(m, k):
    """A telephone that stands on its lower edge."""
    m.box("satin", -0.036, 0, -0.004, 0.036, 0.155, 0.004, 0.0025, m.r.choice([BLACK, BLACK, WHITE, (0.10, 0.16, 0.30)])), m.picture(f"phone{k}", -0.0335, 0.003, 0.0335, 0.152, 0.0043, "screen")


@part("CounterWood", "CounterWoodShort")
def counter_wood(m, k):
    """A closed counter with a laminate front and a worn wooden top."""
    w = (1.2, 0.9)[k]
    x0, x1 = -w / 2, w / 2
    m.box("frame", x0 + 0.004, 0.07, -0.24, x1 - 0.004, 0.93, 0.24, 0.003), m.box("matt", x0 + 0.02, 0, -0.20, x1 - 0.02, 0.07, 0.20, 0, DARK), m.box("wood", x0, 0.93, -0.28, x1, 0.97, 0.28, 0.006)
    n = 2
    for i in range(n):
        a = x0 + 0.03 + i * (w - 0.03) / n
        m.box("frame", a, 0.12, 0.24, a + (w - 0.03) / n - 0.03, 0.88, 0.248, 0.003, 0.93)
    m.box("steel", x0, 0.93, 0.2795, x1, 0.97, 0.2825, 0.0005, ALU), m.box("matt", x0 + 0.02, 0.30, -0.2405, x1 - 0.02, 0.88, -0.24, 0, BLACK)


@part("CheckoutDesk")
def checkout(m, k):
    """The till of a small market: belt, screen, drawer, bags."""
    m.box("frame", -0.75, 0.06, -0.28, 0.75, 0.84, 0.28, 0.006), m.box("matt", -0.72, 0, -0.24, 0.72, 0.06, 0.24, 0, DARK), m.box("steel", -0.77, 0.84, -0.30, 0.77, 0.87, 0.30, 0.004, ALU)
    m.box("matt", -0.70, 0.866, -0.22, 0.10, 0.876, 0.22, 0.004, (0.02, 0.02, 0.022)), m.box("frame", -0.75, 0.30, 0.281, 0.75, 0.42, 0.284, 0, 0.5)
    m.box("gloss", 0.18, 0.868, -0.16, 0.42, 0.878, 0.16, 0.003, BLACK), m.box("steel", 0.15, 0.866, -0.19, 0.45, 0.873, 0.19, 0.002, CHROME)
    with m.at(0.60, 0.87, -0.08):
        till(m)
    for name, x, z in (("food4", -0.5, 0.05), ("food9", -0.32, -0.08), ("food30", -0.12, 0.04)):
        m.put(carton(name, 0.12, 0.05)[0], x, 0.876, z, m.r.uniform(-1, 1))
    m.put(drink(1)[0], -0.22, 0.876, 0.13)
    for i in range(6):
        bag = np.stack([np.stack([np.linspace(-0.13, 0.13, 7), np.full(7, 0.62 - 0.05 * j), 0.300 + i * 0.004 + 0.006 * np.sin(np.linspace(0, 9, 7) + j + i)], -1) for j in range(7)]) + (0.45, 0, 0)
        m.sheet("satin", bag, None, (0.62, 0.62, 0.60)), m.sheet("satin", bag, None, (0.62, 0.62, 0.60), True)
    m.bar("steel", (0.30, 0.63, 0.31), (0.60, 0.63, 0.31), 0.008, 0.008, 0.002, CHROME)


def till(m):
    """An electronic till with its drawer, origin on the counter."""
    m.box("satin", -0.17, 0, -0.17, 0.17, 0.085, 0.17, 0.005, DARK), m.box("matt", -0.155, 0.012, 0.1705, 0.155, 0.075, 0.172, 0, (0.07, 0.07, 0.075))
    with m.at(0, 0.042, 0.172, rx=math.pi / 2):
        m.lathe("steel", [(0.010, 0), (0.010, 0.003), (0, 0.003)], 12, CHROME)
    with m.at(0, 0.085, 0.02, rx=-0.0):
        m.extrude("satin", [(0.13, 0.0), (0.13, 0.025), (-0.05, 0.085), (-0.14, 0.085), (-0.14, 0.0)], -0.155, 0.155, (0.36, 0.36, 0.35))
        tilt = math.atan2(0.060, 0.18)
        with m.at(0, 0.0565, 0.0402, rx=-(math.pi / 2 - tilt)):
            m.picture("tillkeys", -0.135, -0.082, 0.075, 0.082, 0.0008)
        m.box("satin", 0.085, 0.085, -0.13, 0.15, 0.115, -0.05, 0.006, (0.30, 0.30, 0.30)), m.sheet("matt", [[(0.095 + 0.045 * i, 0.112 + 0.022 * j, -0.09 + 0.018 * math.sin(j * 0.7)) for i in range(2)] for j in range(5)], None, WHITE, False)
        m.sheet("matt", [[(0.095 + 0.045 * i, 0.112 + 0.022 * j, -0.0905 + 0.018 * math.sin(j * 0.7)) for i in range(2)] for j in range(5)], None, WHITE, True)
    m.box("satin", -0.05, 0.17, -0.10, -0.02, 0.25, -0.07, 0.004, DARK)
    with m.at(-0.035, 0.25, -0.085, rx=-0.15):
        m.box("satin", -0.095, 0, -0.018, 0.095, 0.075, 0.018, 0.005, DARK), m.picture("tilltotal", -0.085, 0.010, 0.085, 0.065, 0.0185, "screen")


@part("CounterReception")
def counter_reception(m, k):
    m.box("frame", -0.8, 0.06, 0.02, 0.8, 1.04, 0.30, 0.004), m.box("wood", -0.8, 0.70, -0.32, 0.8, 0.735, 0.04, 0.005), m.box("wood", -0.83, 1.04, -0.02, 0.83, 1.08, 0.34, 0.006)
    for s in (-1, 1):
        m.box("wood", s * 0.785 - 0.015, 0, -0.32, s * 0.785 + 0.015, 0.70, 0.03, 0.003)
    for i in range(3):
        m.box("wood", -0.77 + i * 0.52, 0.12, 0.30, -0.27 + i * 0.52, 0.98, 0.308, 0.004, 0.85)
    m.box("matt", -0.78, 0, 0.04, 0.78, 0.06, 0.27, 0, DARK)
    with m.at(-0.25, 0.735, -0.12, ry=math.pi):
        computer(m)
    for j in range(6):
        m.box("matt", 0.30 + m.r.uniform(-0.01, 0.01), 0.735 + j * 0.012, -0.28, 0.54, 0.745 + j * 0.012, -0.05, 0.002, m.r.choice([(0.50, 0.36, 0.18), (0.30, 0.10, 0.09), WHITE]))
    pens(m, 0.62, 1.08, 0.16), m.box("matt", 0.10, 1.08, 0.05, 0.34, 1.087, 0.24, 0, WHITE)
    for i in range(3):
        m.printed(-0.60 + i * 0.13, 1.08, 0.12, -0.49 + i * 0.13, 1.23, 0.135, some(m.r, "poster"), None, None, None, None, 0.001, "wares")


def computer(m):
    """Screen, keys and mouse on a desk. Its user sits on the side of +z."""
    m.box("satin", -0.27, 0.10, -0.09, 0.27, 0.42, -0.065, 0.005, BLACK), m.picture("desktop", -0.262, 0.115, 0.262, 0.412, -0.0645, "screen")
    m.box("satin", -0.03, 0.01, -0.11, 0.03, 0.26, -0.088, 0.004, BLACK), m.box("satin", -0.11, 0, -0.17, 0.11, 0.010, -0.02, 0.004, BLACK)
    m.box("satin", -0.22, 0, 0.05, 0.22, 0.016, 0.19, 0.004, BLACK)
    with m.at(0, 0.0165, 0.12, rx=-math.pi / 2):
        m.picture("keyboard", -0.212, -0.063, 0.212, 0.063, 0.0)
    m.cushion("satin", 0.265, 0, 0.07, 0.325, 0.034, 0.17, BLACK, power=3, n=5)


@part("DeskOffice")
def desk_office(m, k):
    """A desk 1.4 m wide with a computer and papers. The one who works sits at -z, the visitor at +z."""
    m.box("wood", -0.70, 0.725, -0.36, 0.70, 0.75, 0.36, 0.005)
    for s in (-1, 1):
        m.box("wood", s * 0.675 - 0.012, 0, -0.33, s * 0.675 + 0.012, 0.725, 0.33, 0.003, 0.9)
    m.box("wood", -0.66, 0.25, 0.27, 0.66, 0.725, 0.288, 0.002, 0.9)
    for j in range(3):
        m.box("wood", 0.27, 0.13 + j * 0.195, -0.35, 0.655, 0.315 + j * 0.195, -0.332, 0.003), m.box("steel", 0.42, 0.22 + j * 0.195, -0.368, 0.51, 0.232 + j * 0.195, -0.35, 0.003, CHROME)
    m.box("wood", 0.265, 0.12, -0.33, 0.285, 0.725, 0.27, 0.002, 0.9)
    with m.at(-0.20, 0.75, 0.05, ry=math.pi):
        computer(m)
    for j in range(9):
        m.box("matt", 0.36 + m.r.uniform(-0.012, 0.012), 0.75 + j * 0.011, 0.02 + m.r.uniform(-0.01, 0.01), 0.60, 0.76 + j * 0.011, 0.33, 0.002, m.r.choice([(0.50, 0.36, 0.18), (0.30, 0.10, 0.09), (0.25, 0.30, 0.36), WHITE]))
    pens(m, 0.40, 0.75, -0.12)
    for j in range(4):
        m.box("matt", -0.62, 0.75 + j * 0.0012, -0.24, -0.41, 0.7508 + j * 0.0012, 0.05, 0, (0.7, 0.7, 0.69))
    telephone(m, 0.53, 0.75, -0.18)
    ring_binder(m, -0.62, 0.75, 0.33, 0.07, BLUE), ring_binder(m, -0.545, 0.75, 0.32, 0.07, BLACK)


def telephone(m, x, y, z):
    with m.at(x, y, z, ry=math.pi - 0.3):
        m.extrude("satin", [(0.09, 0), (0.09, 0.02), (-0.09, 0.055), (-0.09, 0)], -0.08, 0.08, (0.35, 0.34, 0.31)), m.cushion("satin", -0.082, 0.045, -0.10, -0.030, 0.085, 0.10, (0.35, 0.34, 0.31), power=4, n=5)
        for i in range(12):
            m.box("satin", -0.012 + (i % 3) * 0.026, 0.030 + (3 - i // 3) * 0.0092 - 0.012, 0.055 - (3 - i // 3) * 0.024 - 0.009, 0.006 + (i % 3) * 0.026, 0.030 + (3 - i // 3) * 0.0092, 0.055 - (3 - i // 3) * 0.024 + 0.009, 0.002, DARK)


# ---------------------------------------------------------------- food in cases

def curved_case(m, w, d, h, foot, levels, slot="frame", front=0.10):
    """A case for food with a sloping front pane and a lit top. Open to the shopkeeper."""
    x0, x1 = -w / 2, w / 2
    z0, z1 = -d / 2, d / 2
    m.box(slot, x0, 0.05, z0, x1, foot, z1, 0.004), m.box("matt", x0 + 0.02, 0, z0 + 0.03, x1 - 0.02, 0.05, z1 - 0.03, 0, DARK), m.box("steel", x0, foot, z0, x1, foot + 0.02, z1, 0.003, ALU)
    m.box("steel", x0, h - 0.035, z0, x1, h, z1 - front, 0.004, ALU)
    lean = math.atan2(front, h - 0.02 - foot)
    for s in (-1, 1):
        a = s * (w / 2 - 0.012)
        m.bar("steel", (a, foot + 0.01, z1 - 0.012), (a, h - 0.01, z1 - front - 0.010), 0.024, 0.020, 0.002, ALU), m.box("steel", a - 0.012, foot, z0, a + 0.012, h - 0.03, z0 + 0.024, 0.002, ALU)
        q = [(z0 + 0.024, foot + 0.02), (z1 - 0.022, foot + 0.02), (z1 - front - 0.018, h - 0.035), (z0 + 0.024, h - 0.035)]
        m.extrude("glass", q, a - 0.002, a + 0.002)
    with m.at(0, foot + 0.015, z1 - 0.008, rx=-lean):
        m.glazing(x0 + 0.024, 0, -0.005, x1 - 0.024, (h - 0.03 - foot) / math.cos(lean), 0)
    m.box("lamp_warm", x0 + 0.04, h - 0.045, z1 - front - 0.07, x1 - 0.04, h - 0.034, z1 - front - 0.05, 0.001)
    boards = []
    for k, y in enumerate(levels):
        far = z1 - 0.05 - front * (y - foot) / (h - foot)
        if k:
            m.glazing(x0 + 0.026, y - 0.006, z0 + 0.03, x1 - 0.026, y, far), m.box("steel", x0 + 0.026, y - 0.010, far - 0.002, x1 - 0.026, y + 0.002, far + 0.004, 0, ALU)
        boards.append((y, z0 + 0.04, far - 0.02))
    return boards


def tray(m, x0, x1, z0, z1, y, high=0.022, tone=CHROME, slot="steel"):
    m.box(slot, x0, y, z0, x1, y + 0.004, z1, 0, tone)
    for a in ((x0, z0, x1, z0 + 0.004), (x0, z1 - 0.004, x1, z1), (x0, z0, x0 + 0.004, z1), (x1 - 0.004, z0, x1, z1)):
        m.box(slot, a[0], y, a[1], a[2], y + high, a[3], 0.001, tone)


def snack(kind, made={}):
    """Short eats: rolls, patties, samosa, cutlets, pastries, buns, vadai, doughnuts."""
    if kind in made:
        return made[kind]
    m = Mesh(f"snack {kind}")
    if kind == "roll":                                          # Chinese roll, crumbed and fried
        m.cushion("matt", -0.055, 0, -0.019, 0.055, 0.036, 0.019, (0.36, 0.15, 0.035), power=3.2, n=6)
        for _ in range(70):
            a, x = m.r.uniform(0.2, 2.9), m.r.uniform(-0.05, 0.05)
            m.box("matt", x, 0.018 + 0.0175 * math.sin(a), 0.0185 * math.cos(a), x + 0.003, 0.020 + 0.0185 * math.sin(a), 0.0185 * math.cos(a) + 0.003, 0, shade((0.40, 0.18, 0.045), m.r.uniform(0.6, 1.5)))
        size = (0.11, 0.038, 0.04)
    elif kind in ("patty", "samosa"):
        n = 13 if kind == "patty" else 4
        a = np.linspace(0, math.pi, n) if kind == "patty" else None
        edge = np.column_stack([0.055 * np.cos(a), np.full(n, 0.004), 0.05 * np.sin(a) - 0.02]) if kind == "patty" else np.array([(-0.055, 0.003, -0.03), (0.0, 0.003, 0.055), (0.055, 0.003, -0.03), (-0.055, 0.003, -0.03)])
        if kind == "samosa":
            edge = np.concatenate([np.linspace(p, q, 5)[:-1] for p, q in zip(edge[:-1], edge[1:])] + [edge[:1]])
        middle = np.array([0, 0.034 if kind == "patty" else 0.036, 0.0])
        s = np.linspace(0, 1, 7)[:, None, None]
        v = edge[None] * (1 - s) + middle * s
        v[..., 1] = 0.004 + (middle[1] - 0.004) * np.sin(s[..., 0] * math.pi / 2) ** 0.8
        c = np.array((0.50, 0.29, 0.09)) * (1 - 0.25 * s) * np.ones((7, len(edge), 1))
        m.sheet("skin", v, None, c, kind == "samosa")
        if kind == "patty":
            for i in range(n):                                  # the pressed edge
                m.bar("skin", edge[i] * (0.93, 1, 0.93) + (0, 0.003, 0), edge[i] * (1.08, 1, 1.08), 0.008, 0.005, 0.0015, (0.42, 0.22, 0.06))
        size = (0.11, 0.036, 0.085)
    elif kind == "cutlet":
        m.ball("matt", 0.024, (0.26, 0.10, 0.025), 12, 0.92, 8, 0.10, 3)
        for _ in range(60):
            a, e = m.r.uniform(0, TAU), m.r.uniform(-0.6, 1.5)
            m.box("matt", 0.0235 * math.cos(a) * math.cos(e), 0.0215 + 0.0225 * math.sin(e), 0.0235 * math.sin(a) * math.cos(e), 0.0235 * math.cos(a) * math.cos(e) + 0.003, 0.0240 + 0.0225 * math.sin(e), 0.0235 * math.sin(a) * math.cos(e) + 0.003, 0, shade((0.36, 0.16, 0.04), m.r.uniform(0.6, 1.5)))
        size = (0.048, 0.044, 0.048)
    elif kind in ("vadai", "doughnut"):
        R, r0 = (0.028, 0.013) if kind == "vadai" else (0.030, 0.018)
        a, b = np.linspace(0, TAU, 21), np.linspace(0, TAU, 11)
        rough = 1 + (0.12 * np.sin(a * 7)[None] * np.sin(b * 3 + 1)[:, None] if kind == "vadai" else 0)
        v = np.stack([(R + r0 * rough * np.cos(b)[:, None]) * np.cos(a), r0 + r0 * np.sin(b)[:, None] * rough * np.ones(21), (R + r0 * rough * np.cos(b)[:, None]) * np.sin(a)], -1)
        c = np.array((0.34, 0.15, 0.03) if kind == "vadai" else (0.42, 0.22, 0.07)) * np.ones((11, 21, 1))
        if kind == "doughnut":
            c = np.where((np.sin(b)[:, None, None] > 0.25), np.array((0.70, 0.64, 0.58)), c)
        m.sheet("skin", v, None, c)
        size = (0.085, 0.034, 0.085)
    elif kind == "fishbun":                                     # the three-cornered malu paan
        t, a = np.linspace(0, 1, 8), np.linspace(0, TAU, 31)
        out = 0.058 / (0.70 + 0.30 * np.abs(np.cos(1.5 * (a - math.pi / 2))) ** 0.8)
        v = np.stack([out * np.cos(t * 1.57)[:, None] ** 0.6 * np.cos(a), 0.002 + 0.042 * np.repeat(np.sin(t * 1.57)[:, None], 31, 1), out * np.cos(t * 1.57)[:, None] ** 0.6 * np.sin(a)], -1)
        c = np.array([blend((0.50, 0.28, 0.09), (0.30, 0.11, 0.02), min(1, s * 1.6)) for s in t])[:, None] * np.ones((8, 31, 1))
        m.sheet("skin", v, None, c)
        size = (0.12, 0.044, 0.11)
    elif kind == "cupcake":
        m.lathe("matt", [(0.020, 0), (0.028, 0.026)], 24, (0.55, 0.10, 0.10)), m.ball("skin", 0.029, (0.46, 0.26, 0.07), 14, 0.55, 6, 0.06, 5, 0.026)
        size = (0.058, 0.044, 0.058)
    made[kind] = m, size
    return made[kind]


def rows_of(m, thing, size, x0, x1, z0, z1, y, layers=1, turn=0.0, missing=0.08):
    """Things laid out in rows, with some already sold."""
    w, h, d = size if abs(math.sin(turn)) < 0.5 else (size[2], size[1], size[0])
    nx, nz = max(1, int((x1 - x0) / (w * 1.04))), max(1, int((z1 - z0) / (d * 1.04)))
    for layer in range(layers):
        for i in range(nx - layer % 2):
            for j in range(nz):
                if m.r.random() < missing + 0.25 * (layer > 0) or (layer and j == nz - 1):
                    continue
                m.put(thing, x0 + (i + 0.5 + 0.5 * (layer % 2)) * (x1 - x0) / nx + m.r.uniform(-0.003, 0.003), y + layer * h * 0.86, z0 + (j + 0.5) * (z1 - z0) / nz + m.r.uniform(-0.003, 0.003), turn + m.r.gauss(0, 0.10), c=m.r.uniform(0.80, 1.20))


@part("CaseShortEats", "CaseBakery", "CaseBakeryB")
def case_food(m, k):
    if k == 0:                                                  # the small glass case that stands on tea shop counters, here with its own foot
        boards = curved_case(m, 0.9, 0.46, 1.42, 0.80, (0.825, 1.02, 1.21), "frame", 0.08)
        what = [("fishbun", "roll", "cutlet"), ("patty", "samosa", "roll"), ("vadai", "doughnut", "patty")]
        w = 0.9
    else:
        boards = curved_case(m, 1.2, 0.62, 1.28, 0.34, (0.365, 0.66, 0.94), "frame", 0.12)
        what = [[("loaf", "bun", "croissant"), ("fishbun", "bun", "patty", "roll"), ("cake", "cupcake", "doughnut")], [("bun", "fishbun", "loaf"), ("croissant", "roll", "samosa"), ("slice", "cake", "cupcake")]][k - 1]
        w = 1.2
    for (y, z0, z1), kinds in zip(boards, what):
        n = len(kinds)
        for i, kind in enumerate(kinds):
            a, b = -w / 2 + 0.035 + i * (w - 0.07) / n, -w / 2 + 0.035 + (i + 1) * (w - 0.07) / n - 0.012
            if kind == "cake":                                  # one whole cake on a board
                name = m.r.choice(["carrot_cake", "strawberry_chocolate_cake"])
                thing, (cw, ch, cd) = scan(name)
                with m.at((a + b) / 2, y, (z0 + z1) / 2):
                    m.lathe("steel", [(0.12, 0), (0.138, 0.004), (0.13, 0.008), (0, 0.008)], 28, (0.7, 0.65, 0.5))
                    m.put(thing, 0, 0.008, 0, m.r.uniform(0, 6), size=min(1.0, (b - a) / 0.26))
                continue
            tray(m, a, b, z0, z1, y, 0.02, (0.35, 0.35, 0.36) if k else CHROME)
            if kind == "loaf":
                rows_of(m, loaf(i % 3), (0.128, 0.13, 0.19), a + 0.008, b - 0.008, z0 + 0.01, z1 - 0.01, y + 0.004, 1)
            elif kind == "bun":
                heap(m, a + 0.01, b - 0.01, z0 + 0.01, z1 - 0.01, y + 0.004, 0.13, [scan("hamburger_buns", q) for q in range(3)], 34, (0.8, 0.95))
            elif kind == "croissant":
                heap(m, a + 0.01, b - 0.01, z0 + 0.01, z1 - 0.01, y + 0.004, 0.13, [scan("croissant")], 20, (0.7, 0.85))
            elif kind == "slice":
                block = Mesh("cake slice")
                for q, tone in enumerate(((0.16, 0.05, 0.02), (0.72, 0.62, 0.48), (0.16, 0.05, 0.02), (0.70, 0.35, 0.40))):
                    block.box("skin", -0.024, q * 0.013, -0.036, 0.024, q * 0.013 + 0.0128, 0.036, 0.002, tone)
                rows_of(m, block, (0.056, 0.05, 0.08), a + 0.008, b - 0.008, z0 + 0.01, z1 - 0.01, y + 0.004)
            else:
                thing, size = snack(kind)
                rows_of(m, thing, size, a + 0.008, b - 0.008, z0 + 0.01, z1 - 0.01, y + 0.004, 1 if kind in ("doughnut", "cupcake") else m.r.choice([2, 2, 3]))
        for i in range(n):
            tag(m, -w / 2 + 0.035 + (i + 0.4) * (w - 0.07) / n, y + 0.003, z1 + 0.010)


@part("CaseRice")
def case_rice(m, k):
    """Rice and curries in clay pots and steel pans behind glass."""
    boards = curved_case(m, 1.2, 0.60, 1.34, 0.80, (0.825,), "frame", 0.10)
    y, z0, z1 = boards[0]
    curries = [("rice_white", (1.0, 1.0, 1.0), 0.09), ("dhal", (0.95, 0.80, 0.5), 0.02), ("chilli", (0.55, 0.35, 0.3), 0.03), ("gram", (0.55, 0.75, 0.35), 0.03), ("coriander", (0.45, 0.25, 0.15), 0.02), ("dhal", (0.6, 0.30, 0.2), 0.02), ("rice_red", (0.9, 0.8, 0.8), 0.08), ("gram", (0.8, 0.9, 0.5), 0.03)]
    for i, (grain, tone, dome) in enumerate(curries):
        x, z = -0.435 + (i % 4) * 0.29, (z0 + z1) / 2 + (0.115 if i > 3 else -0.125)
        r0, h = (0.125, 0.085) if i not in (0, 6) else (0.132, 0.10)
        with m.at(x, y, z, ry=m.r.uniform(0, 6)):
            if i % 3 == 1:
                m.lathe("matt", [(0.05, 0), (r0 * 0.9, h * 0.35), (r0, h * 0.7), (r0 * 0.93, h * 0.93), (r0, h), (r0 * 0.92, h), (r0 * 0.88, h * 0.8)], 28, (0.26, 0.075, 0.03))
            else:
                m.lathe("steel", [(r0 * 0.85, 0), (r0 * 0.95, h * 0.1), (r0 * 0.97, h * 0.95), (r0 * 1.04, h), (r0 * 0.95, h * 0.98), (r0 * 0.94, h * 0.6)], 28, CHROME)
            grain_top(m, grain, r0 * 0.94, h * 0.78, dome, tone)
            a = m.r.uniform(0, 6)
            m.bar("steel", (0.02 * math.cos(a), h * 0.8, 0.02 * math.sin(a)), (0.17 * math.cos(a), h + 0.10, 0.17 * math.sin(a)), 0.012, 0.004, 0.001, CHROME)
    m.box("steel", -0.6, 1.34, -0.30, 0.6, 1.345, 0.19, 0.001, ALU)
    for i in range(3):                                          # plates on top
        for j in range(m.r.randint(5, 12)):
            with m.at(-0.40 + i * 0.33, 1.345 + j * 0.009, -0.08):
                m.lathe("satin", [(0.05, 0), (0.09, 0.004), (0.125, 0.016), (0.123, 0.018), (0.09, 0.008), (0, 0.006)], 26, (WHITE, (0.50, 0.55, 0.62), CREAM)[i])


def grain_top(m, name, r0, y, dome, tone=1.0, n=24):
    """Loose rice or pulses, heaped, with the picture of the grains on it."""
    t, a = np.linspace(0, 1, 9), np.linspace(0, TAU, n + 1)
    high = y + dome * (1 - t[:, None] ** 1.6) * (1 + 0.12 * np.sin(t[:, None] * 9) * np.sin(a * 3 + 1)) - 0.01 * np.exp(-((t[:, None] - 0.4) / 0.15) ** 2) * (np.sin(a) > 0.3)
    v = np.stack([r0 * t[:, None] * np.cos(a), high, r0 * t[:, None] * np.sin(a)], -1)
    uv = at(name, np.stack([0.5 + 0.47 * t[:, None] * np.cos(a) * min(r0 / 0.2, 1), 0.5 + 0.47 * t[:, None] * np.sin(a) * min(r0 / 0.2, 1)], -1).reshape(-1, 2)).reshape(9, n + 1, 2)
    m.sheet("wares", v, uv, np.asarray(tone, float), True)


# ---------------------------------------------------------------- the grocer's floor

@part("SackRice", "SackRedRice", "SackDhal", "SackGram", "SackChilli", "SackPotato", "SackOnion")
def sacks(m, k):
    """An open sack with its edge rolled down, a scoop in the grain, and a price on a stick."""
    r0, h = m.r.uniform(0.20, 0.225), m.r.uniform(0.50, 0.62)
    h = 0.48 if k == 4 else h
    white = k in (0, 2, 3)
    slot, tone = ("matt", (0.55, 0.55, 0.51)) if white else ("sacking", 1.0)
    t, a = np.linspace(0, 1, 17), np.linspace(0, TAU, 49)
    p = [m.r.uniform(0, 6) for _ in range(5)]
    prof = r0 * np.interp(t, [0, 0.03, 0.12, 0.45, 0.80, 1.0], [0.78, 0.93, 1.04, 1.06, 0.98, 0.94])
    fold = 0.010 * np.sin(a * 7 + p[0]) * np.sin(t * 5 + p[1])[:, None] + 0.006 * np.sin(a * 13 + p[2] + 4 * t[:, None]) + 0.008 * np.sin(t * 17)[:, None] * np.sin(a * 2 + p[3])
    rr = prof[:, None] * (1 + 0.05 * np.cos(a * 4 + p[4])) + fold
    v = np.stack([rr * np.cos(a), np.repeat(h * t[:, None], 49, 1), rr * np.sin(a)], -1)
    uv = np.stack([np.broadcast_to(a * r0, (17, 49)), np.repeat(t[:, None] * h, 49, 1)], -1)
    dirt = 1 - 0.35 * np.exp(-t / 0.08)[:, None, None] * np.ones((17, 49, 1))
    m.sheet(slot, v, uv, np.asarray(tone, float) * dirt * np.ones(3))
    b = np.linspace(0, TAU, 9)                                  # the rolled edge
    top = rr[-1]
    ring = np.stack([np.stack([(top + 0.016 * np.cos(q) + 0.004 * np.sin(a * 9 + p[0])) * np.cos(a), h - 0.012 + 0.030 * np.sin(q) + 0.006 * np.sin(a * 3 + p[1]), (top + 0.016 * np.cos(q)) * np.sin(a)], -1) for q in b])
    m.sheet(slot, ring, np.stack([np.broadcast_to(a * r0, (9, 49)), np.repeat(b[:, None] * 0.02, 49, 1)], -1), tone)
    if white:                                                   # a printed name on the woven sack
        name = ("ricebag2", None, "ricebag0", "ricebag3")[k]
        q = np.linspace(-0.55, 0.55, 13)
        rows = np.linspace(0.12, 0.82, 9)
        rad2 = np.array([np.interp(math.pi / 2 - q, a, np.array([np.interp(s, t, rr[:, j]) for j in range(49)])) for s in rows]) + 0.0025
        v = np.stack([rad2 * np.sin(q), np.repeat(h * rows[:, None], 13, 1), rad2 * np.cos(q)], -1)
        m.sheet("packets", v, at(name, np.stack(np.meshgrid(np.linspace(0.04, 0.96, 13), np.linspace(0.96, 0.04, 9)), -1).reshape(-1, 2)).reshape(9, 13, 2), 0.95, True)
    if k < 5:
        grain_top(m, ("rice_white", "rice_red", "dhal", "gram", "chilli")[k], r0 * 0.99, h - 0.035, (0.055, 0.05, 0.05, 0.04, 0.09)[k], n=36)
        with m.at(0.05, h + 0.022, 0.02, rx=0.35, ry=m.r.uniform(-1, 1)):                                   # an aluminium scoop
            s, q = np.linspace(-0.085, 0.045, 5), np.linspace(math.pi, TAU, 9)
            v = np.stack([0.042 * np.cos(q) * np.ones((5, 1)), 0.030 + 0.042 * np.sin(q) * np.ones((5, 1)), np.repeat(s[:, None], 9, 1)], -1)
            m.sheet("steel", v, None, ALU), m.sheet("steel", v * (0.97, 1, 1) + (0, 0.0012, 0), None, ALU, True), m.bar("steel", (0, 0.02, -0.085), (0, 0.05, -0.18), 0.018, 0.018, 0.005, ALU)
        with m.at(-0.07, h, -0.06, rx=-0.2, ry=0.1):
            m.box("wood", -0.004, -0.03, -0.002, 0.004, 0.14, 0.002, 0.0005), m.box("matt", -0.06, 0.10, 0.002, 0.06, 0.18, 0.004, 0, WHITE), m.box("matt", -0.042, 0.118, 0.004, 0.030, 0.128, 0.0045, 0, RED), m.box("matt", -0.042, 0.142, 0.004, 0.042, 0.164, 0.0045, 0, BLACK)
    else:
        kind = ("potato", "onion")[k - 5]
        things, _, size = VEG[kind]
        s = r0 * 0.70
        heap(m, -s, s, -s, s, h - 0.075, 0.135, things(), 95 if k == 5 else 130, size, 0.9)
        for _ in range(26):
            q = m.r.uniform(0, TAU)
            thing, (w, hh, d) = m.r.choice(things())
            m.put(thing, r0 * 0.80 * math.cos(q), h - 0.045, r0 * 0.80 * math.sin(q), m.r.uniform(0, 6), m.r.uniform(-1, 1), size=m.r.uniform(*size))


@part("RiceBags")
def rice_bags(m, k):
    """Printed bags of 5 and 10 kg, piled up."""
    y = 0.0
    for layer in range(5):
        for i in range(2 if layer < 4 else 1):
            name = f"ricebag{(layer + i * 2) % 4 if m.r.random() < 0.7 else 0}"
            with m.at((i - 0.5) * 0.36 + m.r.uniform(-0.015, 0.015), y + 0.055, m.r.uniform(-0.02, 0.02), ry=m.r.gauss(0, 0.05), rx=-math.pi / 2, rz=0 if (layer + i) % 2 else math.pi):
                m.cushion("packets", -0.17, -0.25, -0.056, 0.17, 0.25, 0.056, 1.0, name=name, power=4.2, n=9)
        y += 0.103


@part("EggTrays")
def egg_trays(m, k):
    m.put(eggs(6)[0], -0.16, 0, 0, 0.03), m.put(eggs(4)[0], 0.16, 0, 0.0, -0.05)


@part("CrateOnions", "CratePotatoes", "CrateCoconuts")
def crates(m, k):
    """Two plastic crates, one on the other, the upper one full."""
    tone = ((0.9, 0.35, 0.25), (0.35, 0.55, 1.1), (0.45, 0.9, 0.5))[k]
    crate, (w, h, d) = scan("plastic_crate_02")
    m.put(crate, 0, 0, 0, 0.02, c=tone), m.put(crate, 0, h * 0.97, 0, -0.03, c=tone)
    y = h * 0.97 + 0.02
    if k < 2:
        things, n, size = VEG[("onion", "potato")[k]]
        heap(m, -0.225, 0.225, -0.175, 0.175, y + 0.11, 0.19, things(), 200, size, 0.6)
    else:
        heap(m, -0.225, 0.225, -0.175, 0.175, y, 0.36, [round_veg("coconut")], 34, (0.85, 1.0), 0.3)


@part("FreezerChest")
def freezer(m, k):
    """A chest freezer for ice cream with sliding panes."""
    w, d, h = 1.2, 0.62, 0.88
    m.box("satin", -w / 2, 0.06, -d / 2, w / 2, h - 0.05, d / 2, 0.02, WHITE), m.box("matt", -w / 2 + 0.03, 0, -d / 2 + 0.03, w / 2 - 0.03, 0.06, d / 2 - 0.03, 0, BLACK)
    m.box("satin", -w / 2 - 0.004, h - 0.075, -d / 2 - 0.004, w / 2 + 0.004, h - 0.05, d / 2 + 0.004, 0.006, BLUE)
    for a in ((-w / 2, -d / 2, w / 2, -d / 2 + 0.05), (-w / 2, d / 2 - 0.05, w / 2, d / 2), (-w / 2, -d / 2 + 0.05, -w / 2 + 0.05, d / 2 - 0.05), (w / 2 - 0.05, -d / 2 + 0.05, w / 2, d / 2 - 0.05)):
        m.box("satin", a[0], h - 0.05, a[1], a[2], h, a[3], 0.006, GREY)
    m.box("satin", -w / 2 + 0.05, h - 0.34, -d / 2 + 0.05, w / 2 - 0.05, h - 0.33, d / 2 - 0.05, 0, WHITE)
    for a in ((-w / 2 + 0.048, -d / 2 + 0.05, -w / 2 + 0.052, d / 2 - 0.05), (w / 2 - 0.052, -d / 2 + 0.05, w / 2 - 0.048, d / 2 - 0.05), (-w / 2 + 0.05, -d / 2 + 0.048, w / 2 - 0.05, -d / 2 + 0.052), (-w / 2 + 0.05, d / 2 - 0.052, w / 2 - 0.05, d / 2 - 0.048)):
        m.box("satin", a[0], h - 0.34, a[1], a[2], h - 0.05, a[3], 0, (0.65, 0.68, 0.70))
    m.glazing(-w / 2 + 0.05, h - 0.016, -d / 2 + 0.05, 0.04, h - 0.011, d / 2 - 0.05), m.glazing(-0.04, h - 0.027, -d / 2 + 0.05, w / 2 - 0.05, h - 0.022, d / 2 - 0.05)
    m.box("satin", 0.02, h - 0.020, -d / 2 + 0.05, 0.045, h - 0.006, d / 2 - 0.05, 0.002, GREY), m.box("satin", -0.045, h - 0.030, -d / 2 + 0.05, -0.02, h - 0.018, d / 2 - 0.05, 0.002, GREY)
    for i in range(4):
        x = -0.41 + i * 0.275
        name = ("drink3", "drink5", "drink8", "drink9")[i]
        for j in range(26):
            with m.at(x + m.r.uniform(-0.09, 0.09), h - 0.33 + 0.012 + (j // 6) * 0.030, m.r.uniform(-0.17, 0.17), ry=m.r.uniform(-0.5, 0.5) + (math.pi / 2 if j % 3 else 0), rx=-math.pi / 2 + m.r.uniform(-0.2, 0.2)):
                m.cushion("packets", -0.075, -0.030, -0.012, 0.075, 0.030, 0.012, 1.0, name=name, power=3.5, n=3)
        if i:
            m.box("steel", x - 0.139, h - 0.33, -d / 2 + 0.055, x - 0.136, h - 0.13, d / 2 - 0.055, 0, CHROME)
    m.picture("drink3", -0.42, 0.24, 0.42, 0.24 + 0.84 / SHEETS["drink3"]["aspect"], d / 2 + 0.001)
    m.box("satin", 0.46, 0.10, d / 2, 0.57, 0.20, d / 2 + 0.002, 0, BLACK)


@part("NewsStand")
def news_stand(m, k):
    """A wire stand with the morning papers."""
    for s in (-1, 1):
        m.tube("frame", [(s * 0.32, 0.01, 0.20), (s * 0.32, 0.45, 0.16), (s * 0.32, 1.05, -0.12)], 0.008, 7), m.tube("frame", [(s * 0.32, 0.01, -0.20), (s * 0.32, 1.05, -0.12)], 0.008, 7)
    for j, (y, z) in enumerate(((0.22, 0.17), (0.56, 0.08), (0.88, -0.05))):
        m.bar("frame", (-0.32, y, z + 0.02), (0.32, y, z + 0.02), 0.008, 0.05, 0.002), m.bar("frame", (-0.32, y + 0.06, z + 0.045), (0.32, y + 0.06, z + 0.045), 0.006, 0.006, 0.001)
        for i in range(2):
            name = f"paper{(j * 2 + i) % 6}"
            for q in range(m.r.randint(4, 9)):
                with m.at(-0.16 + i * 0.32 + m.r.uniform(-0.004, 0.004), y + 0.006, z + 0.040 - q * 0.0045, rx=-0.30, rz=m.r.uniform(-0.015, 0.015)):
                    hh = 0.27 / SHEETS[name]["aspect"] * 0.9
                    m.printed(-0.135, 0, -0.002, 0.135, hh, 0.002, name, None, None, None, (0.55, 0.54, 0.50), 0.0004, "wares")


# ---------------------------------------------------------------- market

@part("GondolaFood", "GondolaHome", "GondolaDrinks", "GondolaShort")
def gondola(m, k):
    """An island of shelves with two faces, 1.2 m long along x."""
    w, h, d = (1.2, 1.2, 1.2, 0.9)[k], 1.50, 0.38
    m.box("frame", -w / 2, 0, -0.016, w / 2, h, 0.016, 0.002), m.box("frame", -w / 2, h, -0.026, w / 2, h + 0.02, 0.026, 0.004)
    sets = [[one((packet, 2), (drinks, 1)), packet, grocery, packet], [liquids, care, household, household], [drinks, drinks, one((drinks, 2), (biscuits, 1)), biscuits], [packet, grocery, biscuits, packet]][k]
    for turn in (0, math.pi):
        with m.at(ry=turn):
            m.box("frame", -w / 2, 0, 0.016, w / 2, 0.13, d + 0.04, 0.002, 0.55)
            for j, y in enumerate((0.15, 0.52, 0.86, 1.18)):
                depth = d + (0.04 if j == 0 else 0)
                m.box("frame", -w / 2 + 0.003, y - 0.022, 0.016, w / 2 - 0.003, y, depth, 0.001), m.box("satin", -w / 2 + 0.003, y - 0.034, depth, w / 2 - 0.003, y + 0.004, depth + 0.004, 0.001, WHITE)
                for q in range(6):
                    if m.r.random() < 0.8:
                        tag(m, -w / 2 + 0.06 + q * w / 6, y - 0.029, depth + 0.0045)
                fill(m, -w / 2 + 0.01, w / 2 - 0.01, y, 0.02, depth - 0.006, 0.31, sets[j], 0.02, 0.01, 2 if k == 2 else 3)
    for s in (-1, 1):
        m.box("satin", s * w / 2 - 0.006, 0, -d - 0.02, s * w / 2 + 0.006, 0.02, d + 0.02, 0.001, GREY)


@part("BasketStack")
def baskets(m, k):
    for i in range(9):
        with m.at(m.r.uniform(-0.004, 0.004), i * 0.042, m.r.uniform(-0.004, 0.004), ry=m.r.gauss(0, 0.01)):
            for s in (-1, 1):
                for j in range(6):
                    a = 0.10 + j * 0.022
                    m.box("satin", -0.20 - a * 0.1, a, s * (0.13 + a * 0.1) - 0.002, 0.20 + a * 0.1, a + 0.011, s * (0.13 + a * 0.1) + 0.002, 0.001, RED), m.box("satin", s * (0.20 + a * 0.1) - 0.002, a, -0.13 - a * 0.1, s * (0.20 + a * 0.1) + 0.002, a + 0.011, 0.13 + a * 0.1, 0.001, RED)
                for j in range(9):
                    x = -0.19 + j * 0.0475
                    m.bar("satin", (x, 0.004, s * 0.13), (x * 1.05, 0.232, s * 0.155), 0.008, 0.004, 0.001, RED)
            m.box("satin", -0.20, 0.0, -0.13, 0.20, 0.005, 0.13, 0.001, RED), m.box("satin", -0.232, 0.222, -0.162, 0.232, 0.236, -0.146, 0.003, RED), m.box("satin", -0.232, 0.222, 0.146, 0.232, 0.236, 0.162, 0.003, RED), m.box("satin", -0.232, 0.222, -0.146, -0.216, 0.236, 0.146, 0.003, RED), m.box("satin", 0.216, 0.222, -0.146, 0.232, 0.236, 0.146, 0.003, RED)
    y = 8 * 0.042 + 0.236
    m.sweep("satin", [(-0.21, y - 0.02, 0.15), (-0.12, y + 0.004, 0.02), (0.12, y + 0.004, 0.02), (0.21, y - 0.02, 0.15)], [(0.010, 0), (0, 0.005), (-0.010, 0), (0, -0.005)], c=BLACK)


# ---------------------------------------------------------------- vegetables

def veg_box(m, x0, x1, z0, z1, y, kind, high=0.15):
    """A wooden or plastic tray with one kind of vegetable."""
    wood = m.r.random() < 0.6
    for a in ((x0, z0, x1, z0 + 0.012), (x0, z1 - 0.012, x1, z1), (x0, z0, x0 + 0.012, z1), (x1 - 0.012, z0, x1, z1)):
        if wood:
            m.box("planks", a[0], y, a[1], a[2], y + 0.045, a[3], 0.0015), m.box("planks", a[0], y + 0.052, a[1], a[2], y + 0.10, a[3], 0.0015)
        else:
            m.box("satin", a[0], y, a[1], a[2], y + 0.10, a[3], 0.003, (GREEN, BLUE, RED)[int(x0 * 37 + 40) % 3])
    m.box("planks" if wood else "satin", x0, y, z0, x1, y + 0.008, z1, 0, 1.0 if wood else DARK)
    a, b, c, d = x0 + 0.014, x1 - 0.014, z0 + 0.014, z1 - 0.014
    if kind in ("gotukola", "mukunu", "spinach", "curry"):
        for i in range(max(2, int((b - a) / 0.105))):
            for j in range(3):
                if m.r.random() > 0.08:
                    m.put(greens(kind)[0], a + 0.05 + i * (b - a - 0.10) / max(1, int((b - a) / 0.105) - 1), y + 0.085 + 0.022 * (2 - j), d - 0.09 - j * 0.085, m.r.gauss(0, 0.2), m.r.uniform(-0.35, -0.1), size=m.r.uniform(0.85, 1.05), c=m.r.uniform(0.85, 1.15))
        return
    if kind == "leek":
        for i in range(26):
            m.put(leek()[0], (a + b) / 2 - 0.05, y + 0.05 + (i % 4) * 0.022, c + 0.03 + m.r.random() * (d - c - 0.06), -math.pi / 2 + m.r.gauss(0, 0.05), c=m.r.uniform(0.85, 1.1))
        return
    things, n, size = VEG[kind]
    m.box("matt", a, y + 0.008, c, b, y + 0.055, d, 0, shade((0.20, 0.13, 0.07), 0.4))        # nobody sees what lies below
    if kind == "snake_gourd":
        a, b = (a + b) / 2 - 0.06, (a + b) / 2 + 0.06          # they lie side by side
    heap(m, a, b, c, d, y + 0.05, high, things(), int(n * (x1 - x0) * (d - c) / 0.11), size, 0.9, 0.05 if kind == "snake_gourd" else TAU)


@part("StandVegA", "StandVegB", "StandVegC", "StandFruit")
def stand_veg(m, k):
    """Three steps of trays, 1.2 m wide."""
    kinds = [["tomato", "carrot", "bean", "brinjal", "chilli", "lime", "cabbage", "beetroot"], ["potato", "onion", "garlic", "cucumber", "okra", "sweet_potato", "leek", "snake_gourd"], ["gotukola", "mukunu", "spinach", "bean", "chilli", "tomato", "leek", "curry"],
             ["mango", "orange", "avocado", "apple", "pomegranate", "plantain", "mango", "lime"]][k]
    for i, (y, z0, z1, n) in enumerate(((0.42, 0.10, 0.42, 3), (0.66, -0.20, 0.12, 3), (0.90, -0.44, -0.18, 2))):
        for s in (-1, 1):
            m.box("wood", s * 0.575 - 0.022, 0, z0 + 0.01, s * 0.575 + 0.022, y - 0.03, z0 + 0.05, 0.002, 0.8), m.box("wood", s * 0.575 - 0.022, 0, z1 - 0.06, s * 0.575 + 0.022, y - 0.03, z1 - 0.02, 0.002, 0.8)
        m.box("wood", -0.60, y - 0.03, z0, 0.60, y, z1, 0.003, 0.85)
        w = 1.2 / n
        for j in range(n):
            kind = kinds.pop(0)
            with m.at(0, y, (z0 + z1) / 2, rx=0.10):
                veg_box(m, -0.60 + j * w + 0.006, -0.60 + (j + 1) * w - 0.006, -(z1 - z0) / 2 + 0.004, (z1 - z0) / 2 - 0.004, 0.012, kind, 0.13)
            if m.r.random() < 0.8:
                with m.at(-0.60 + (j + 0.5) * w, y + 0.10, z1 - 0.004, rx=-0.15):
                    m.box("matt", -0.055, -0.045, 0, 0.055, 0.03, 0.002, 0, (0.62, 0.60, 0.52)), m.box("matt", -0.040, -0.012, 0.002, 0.036, 0.018, 0.0024, 0, m.r.choice([BLACK, RED, BLUE])), m.box("matt", -0.040, -0.034, 0.002, 0.012, -0.022, 0.0024, 0, BLACK)


@part("PumpkinPile", "MelonPile")
def pumpkins(m, k):
    kind, r0, rows = [("pumpkin", 0.135, ((3, 0.0), (2, 0.0), (1, 0.0))), ("melon", 0.118, ((3, 0.0), (2, 0.0), (1, 0.0)))][k]
    m.box("sacking", -0.46, 0, -0.40, 0.46, 0.006, 0.40, 0.002)
    y = 0.006
    for n, _ in rows:
        for i in range(n):
            for j in range(n):
                m.put(round_veg(kind)[0], (i - (n - 1) / 2) * r0 * 2.02, y, (j - (n - 1) / 2) * r0 * 1.92, m.r.uniform(0, 6), m.r.uniform(-0.15, 0.15), size=m.r.uniform(0.86, 1.0), c=m.r.choice([(1, 1, 1), (1.15, 0.95, 0.9), (0.8, 0.9, 0.8)]))
        y += r0 * (0.88 if k == 0 else 1.45)


@part("CoconutPile")
def coconuts(m, k):
    m.box("sacking", -0.45, 0, -0.40, 0.45, 0.006, 0.40, 0.002)
    heap(m, -0.43, 0.43, -0.38, 0.38, 0.006, 0.44, [round_veg("coconut")], 95, (0.85, 1.05), 1.0)


# ---------------------------------------------------------------- textiles

@part("RailClothes", "RailDresses")
def rail_clothes(m, k):
    """A free rail on castors, clothes on both sides of its foot."""
    for s in (-1, 1):
        m.tube("steel", [(s * 0.56, 0.08, 0), (s * 0.56, 1.52, 0)], 0.013, 10, c=CHROME), m.tube("steel", [(s * 0.56, 0.08, -0.24), (s * 0.56, 0.08, 0.24)], 0.013, 10, c=CHROME)
        for z in (-0.22, 0.22):
            with m.at(s * 0.56, 0.032, z, rz=math.pi / 2):
                m.lathe("matt", [(0.026, -0.010), (0.031, -0.006), (0.031, 0.006), (0.026, 0.010), (0, 0.010)], 14, BLACK)
            m.box("steel", s * 0.56 - 0.014, 0.032, z - 0.012, s * 0.56 + 0.014, 0.075, z + 0.012, 0.002, CHROME)
    m.tube("steel", [(-0.60, 1.52, 0), (0.60, 1.52, 0)], 0.013, 10, c=CHROME), m.tube("steel", [(-0.56, 0.10, 0), (0.56, 0.10, 0)], 0.010, 8, c=CHROME)
    hang_row(m, -0.50, 0.50, 1.533, 0.0, (("shirt", "blouse"), ("dress",))[k], 0.040)


def torso(m, tone, high=0.78):
    """The upper body of a shop dummy, without a head, on a steel foot."""
    t, a = np.linspace(0, 1, 23), np.linspace(0, TAU, 33)
    wide = np.interp(t, [0, 0.12, 0.42, 0.68, 0.82, 0.90, 0.94, 1.0], [0.165, 0.175, 0.125, 0.160, 0.185, 0.115, 0.060, 0.055])
    deep = np.interp(t, [0, 0.12, 0.42, 0.68, 0.82, 0.90, 0.94, 1.0], [0.110, 0.120, 0.095, 0.120, 0.085, 0.065, 0.055, 0.050])
    v = np.stack([wide[:, None] * np.cos(a), np.repeat((high + 0.70 * t)[:, None], 33, 1), deep[:, None] * np.sin(a)], -1)
    m.sheet("satin", v, None, tone)
    with m.at(0, high + 0.70, 0):
        m.lathe("steel", [(0.056, 0), (0.050, 0.006), (0.016, 0.010), (0.012, 0.03), (0, 0.034)], 20, CHROME)
    m.tube("steel", [(0, 0.02, 0), (0, high + 0.05, 0)], 0.014, 12, c=CHROME)
    m.lathe("steel", [(0.17, 0), (0.17, 0.008), (0.03, 0.022), (0, 0.022)], 30, CHROME)


@part("MannequinDress", "MannequinShirt", "MannequinSaree")
def mannequin(m, k):
    torso(m, CREAM)
    t_, a = np.linspace(0, 1, 27), np.linspace(0, TAU, 61)
    if k == 1:
        thing, _ = garment("cloth1", "blouse", 0.125)
        m.put(thing, 0, 1.505, 0, 0, size=(0.96, 1.0, 1.0))
        return
    name = ("cloth26", None, "cloth20")[k]
    top, low = 1.36, (0.42 if k == 0 else 0.03)
    y = top + (low - top) * t_
    s = (y - 0.78) / 0.70
    wide = np.interp(s, [-1.1, -0.35, 0, 0.12, 0.42, 0.68, 0.83], [0.33, 0.25, 0.185, 0.18, 0.132, 0.168, 0.175]) if k == 0 else np.interp(s, [-1.1, -0.35, 0, 0.12, 0.42, 0.68, 0.83], [0.25, 0.20, 0.180, 0.18, 0.135, 0.168, 0.178])
    deep = np.interp(s, [-1.1, -0.35, 0, 0.12, 0.42, 0.68, 0.83], [0.30, 0.20, 0.125, 0.125, 0.102, 0.128, 0.100])
    ripple = 1 + np.clip(0.45 - s, 0, 1)[:, None] * 0.10 * (np.sin(a * 9) * 0.6 + np.sin(a * 14 + 1) * 0.4)
    v = np.stack([wide[:, None] * np.cos(a) * ripple, np.repeat(y[:, None], 61, 1), deep[:, None] * np.sin(a) * ripple], -1)
    uv = at(name, np.stack([np.broadcast_to(wrapped(a * 0.18 / 0.5), (27, 61)), np.repeat(wrapped((top - y) / 0.5)[:, None], 61, 1)], -1).reshape(-1, 2)).reshape(27, 61, 2)
    m.sheet("cloth", v, uv, 1.0, False), m.sheet("cloth", v[14:] * (0.985, 1, 0.985), uv[14:], 0.4, True)
    if k == 0:
        for s_ in (-1, 1):
            m.sweep("cloth", [(s_ * 0.12, 1.33, 0.085), (s_ * 0.105, 1.42, 0.03), (s_ * 0.10, 1.40, -0.05), (s_ * 0.11, 1.33, -0.08)], [(0.022, 0), (0, 0.004), (-0.022, 0), (0, -0.004)], c=0.9)
    else:                                                       # the fall of the saree over the left shoulder
        path = [(-0.15, 0.98, 0.12), (-0.06, 1.16, 0.145), (0.06, 1.32, 0.115), (0.115, 1.435, 0.02), (0.12, 1.30, -0.12), (0.11, 0.85, -0.16), (0.10, 0.35, -0.20)]
        s2 = np.linspace(0, 1, 25)
        p = np.array([np.interp(s2, np.linspace(0, 1, 7), np.array(path)[:, i]) for i in range(3)]).T
        x = np.linspace(-0.11, 0.11, 13)
        across = np.array((0.80, 0.50, 0)) * (1 - s2[:, None]) + np.array((1.0, 0.0, 0)) * s2[:, None]
        v = p[:, None] + across[:, None] * x[None, :, None] + np.stack([np.zeros((25, 13)), np.zeros((25, 13)), 0.008 * np.sin(x * 130)[None] * np.ones((25, 1))], -1)
        uv = at("cloth12", np.stack(np.meshgrid(np.linspace(0.1, 0.9, 13), wrapped(s2 * 2.6)), -1).reshape(-1, 2)).reshape(25, 13, 2)
        m.sheet("cloth", v, uv, 1.0), m.sheet("cloth", v, uv, 0.9, True)


@part("TableCloth")
def table_cloth(m, k):
    """A table with cut pieces and an offer."""
    m.box("wood", -0.60, 0.70, -0.40, 0.60, 0.73, 0.40, 0.005)
    for sx in (-1, 1):
        for sz in (-1, 1):
            m.box("wood", sx * 0.55 - 0.022, 0, sz * 0.35 - 0.022, sx * 0.55 + 0.022, 0.70, sz * 0.35 + 0.022, 0.004, 0.8)
    m.box("wood", -0.53, 0.60, 0.34, 0.53, 0.70, 0.358, 0.002, 0.8), m.box("wood", -0.53, 0.60, -0.358, 0.53, 0.70, -0.34, 0.002, 0.8), m.box("wood", -0.55, 0.16, -0.35, 0.55, 0.18, 0.35, 0.003, 0.8)
    names = [f"cloth{q}" for q in range(64) if q % 8 not in (7,)]
    for i in range(4):
        for j in range(3):
            for q in range(m.r.randint(1, 7)):
                m.put(folded(m.r.choice(names), 0.24, 0.032, 0.21)[0], -0.44 + i * 0.29 + m.r.uniform(-0.012, 0.012), 0.73 + q * 0.030, -0.255 + j * 0.25, m.r.gauss(0, 0.07) + (math.pi / 2 if m.r.random() < 0.1 else 0))
    for i in range(9):
        m.put(roll(m.r.choice(names), 0.05, 0.95)[0], 0, 0.18 + (0.09 if i > 5 else 0), -0.27 + (i % 6) * 0.105 + (0.05 if i > 5 else 0), 0)


# ---------------------------------------------------------------- hardware

@part("CementStack")
def cement(m, k):
    bag, (w, h, d) = scan("cement_bag")
    for layer in range(7):
        for i in range(2 if layer < 6 else 1):
            with m.at((i - 0.5) * 0.47 + m.r.uniform(-0.015, 0.015), 0.01 + layer * 0.145, m.r.uniform(-0.02, 0.02), ry=m.r.gauss(0, 0.03) + (math.pi if (layer + i) % 2 else 0)):
                m.put(bag, size=(1.0, 0.84, 1.0))
    m.box("planks", -0.47, 0, -0.36, 0.47, 0.012, 0.36, 0.001)


@part("BucketStack")
def buckets(m, k):
    for x, z, tone, n in ((-0.20, 0, BLUE, 8), (0.18, -0.10, RED, 10), (0.16, 0.24, GREEN, 5)):
        for i in range(n):
            with m.at(x, i * 0.055, z, ry=m.r.uniform(0, 6)):
                bucket(m, tone)


def bucket(m, tone, r0=0.145, h=0.27):
    m.lathe("satin", [(0, 0.012), (r0 * 0.70, 0.012), (r0 * 0.72, 0), (r0 * 0.76, 0), (r0 * 0.94, h * 0.80), (r0 * 0.98, h * 0.82), (r0 * 0.985, h * 0.88), (r0 * 0.955, h * 0.89), (r0 * 0.97, h * 0.96), (r0 * 1.04, h * 0.965), (r0 * 1.04, h), (r0 * 0.96, h), (r0 * 0.74, 0.018), (0, 0.018)], 28, tone)
    a = np.linspace(0.05, math.pi - 0.05, 15)
    m.tube("steel", np.column_stack([r0 * 1.05 * np.cos(a), h * 0.92 - 0.02 * np.sin(a), r0 * 1.10 * np.sin(a)]), 0.0022, 5, c=CHROME)


@part("WireRolls")
def wire_rolls(m, k):
    """Drums of cable and a coil of hose."""
    for x, y, r0, w, tone in ((-0.22, 0, 0.21, 0.24, (0.35, 0.02, 0.02)), (0.20, 0, 0.17, 0.22, (0.02, 0.02, 0.022)), (-0.22, 0.42, 0.16, 0.20, (0.55, 0.38, 0.02))):
        with m.at(x, y + r0, 0, rx=0, ry=0.05, rz=math.pi / 2):
            for s in (-1, 1):
                m.lathe("planks", [(0.022, s * w / 2 - 0.009), (r0, s * w / 2 - 0.009), (r0, s * w / 2 + 0.009), (0.022, s * w / 2 + 0.009), (0.022, s * w / 2 - 0.009)], 36)
            for i in range(int((w - 0.02) / 0.0105)):
                y0 = -w / 2 + 0.014 + i * 0.0105
                m.lathe("satin", [(r0 * 0.74, y0 - 0.0052), (r0 * 0.74 + 0.004, y0 - 0.003), (r0 * 0.74 + 0.0052, y0), (r0 * 0.74 + 0.004, y0 + 0.003), (r0 * 0.74, y0 + 0.0052)], 32, shade(tone, m.r.uniform(0.9, 1.15)), 80)
    a = np.linspace(0, TAU * 7, 170)
    m.tube("satin", np.column_stack([0.20 + (0.13 + 0.012 * np.sin(a * 0.31)) * np.cos(a), 0.355 + 0.0175 * a / TAU, (0.13 + 0.012 * np.sin(a * 0.31)) * np.sin(a)]), 0.0095, 8, c=(0.02, 0.22, 0.06))


@part("PaintStack")
def paint_stack(m, k):
    """A pyramid of paint pails."""
    y = 0
    for n in (3, 2, 1):
        for i in range(n):
            for j in range(2 if n > 1 else 1):
                m.put(paint_tin(f"paint{m.r.randrange(8)}", 0.14, 0.27, True)[0], (i - (n - 1) / 2) * 0.295, y, (j - (0.5 if n > 1 else 0)) * 0.295, m.r.uniform(-0.6, 0.6))
        y += 0.27


@part("CartonStack", "CartonStackBig")
def carton_stack(m, k):
    if k == 0:
        y = 0
        for i in range(4):
            w, h, d = m.r.uniform(0.38, 0.46), m.r.uniform(0.22, 0.32), m.r.uniform(0.30, 0.36)
            with m.at(m.r.uniform(-0.02, 0.02), y, m.r.uniform(-0.02, 0.02), ry=m.r.gauss(0, 0.06)):
                box_of_card(m, w, h, d)
            y += h
        return
    for x, z, n in ((-0.26, 0, 3), (0.24, 0.02, 2)):            # boxes of household machines
        y = 0
        for i in range(n):
            name = some(m.r, "appliance")
            thing, (w, h, d) = carton(name, 0.46, 0.44)
            m.put(thing, x, y, z, m.r.gauss(0, 0.03))
            y += h


# ---------------------------------------------------------------- tables and seats

@part("ChairPlastic", "ChairPlasticStack")
def chairs(m, k):
    chair = scan("plastic_monobloc_chair_01")[0]
    if k == 0:
        m.put(chair, 0, 0, 0, size=0.94)
    else:
        for i in range(6):
            m.put(chair, 0, i * 0.075, i * 0.012, m.r.gauss(0, 0.01), size=0.94, c=1 - 0.03 * (i % 3))


def table_top(m, w, d, y=0.74):
    m.box("satin", -w / 2, y - 0.022, -d / 2, w / 2, y, d / 2, 0.005, (0.40, 0.30, 0.20)), m.box("steel", -w / 2 - 0.001, y - 0.019, -d / 2 - 0.001, w / 2 + 0.001, y - 0.004, d / 2 + 0.001, 0.002, ALU)
    for sx in (-1, 1):
        for sz in (-1, 1):
            m.tube("frame", [(sx * (w / 2 - 0.07), y - 0.02, sz * (d / 2 - 0.07)), (sx * (w / 2 - 0.045), 0, sz * (d / 2 - 0.045))], 0.014, 8)
        m.box("frame", sx * (w / 2 - 0.07) - 0.010, y - 0.05, -d / 2 + 0.07, sx * (w / 2 - 0.07) + 0.010, y - 0.022, d / 2 - 0.07, 0.002)


def laid(m, y=0.74):
    """What stands on the table of a tea shop: water, glasses turned over, sugar, sauce, a tray for the bill."""
    m.put(scan("metal_jug")[0], -0.10, y, -0.02, 0.6, size=0.80)
    for i in range(4):
        with m.at(0.05 + 0.075 * (i % 2), y, -0.06 + 0.075 * (i // 2)):
            m.lathe("glass", [(0.033, 0.0), (0.026, 0.105), (0, 0.106)], 14)
    m.put(bottle("wrap1", 0.027, 0.19, (0.34, 0.03, 0.006), GREEN, "sauce")[0], -0.02, y, 0.13)
    with m.at(0.14, y, 0.14):
        m.lathe("satin", [(0, 0), (0.036, 0), (0.040, 0.05), (0.036, 0.055), (0.030, 0.075), (0, 0.082)], 18, (0.50, 0.50, 0.52))
    m.box("satin", -0.20, y, 0.10, -0.09, y + 0.075, 0.15, 0.004, WHITE), m.box("matt", -0.19, y + 0.07, 0.11, -0.10, y + 0.10, 0.14, 0.002, (0.7, 0.7, 0.7))


@part("TableFour", "TableTwo")
def tables(m, k):
    """A table with plastic chairs drawn up to it."""
    chair = scan("plastic_monobloc_chair_01")[0]
    if k == 0:
        table_top(m, 0.95, 0.70)
        for x, z, turn in ((-0.24, -0.50, 0.0), (0.24, -0.50, 0.05), (-0.24, 0.50, math.pi), (0.25, 0.54, math.pi - 0.12)):
            m.put(chair, x, 0, z, turn, size=(0.74, 0.94, 0.86))
    else:
        table_top(m, 0.62, 0.60)
        for z, turn in ((-0.46, 0.06), (0.48, math.pi - 0.05)):
            m.put(chair, 0, 0, z, turn, size=(0.86, 0.94, 0.86))
    laid(m)


@part("StoolPlastic", "StoolRound")
def stools(m, k):
    if k == 0:                                                  # the square plastic stool found in every shop
        m.box("satin", -0.145, 0.42, -0.145, 0.145, 0.45, 0.145, 0.010, RED)
        for i in range(3):
            m.box("matt", -0.06, 0.4502, -0.05 + i * 0.045, 0.06, 0.4506, -0.04 + i * 0.045, 0, BLACK)
        for sx in (-1, 1):
            for sz in (-1, 1):
                m.bar("satin", (sx * 0.125, 0.43, sz * 0.125), (sx * 0.165, 0, sz * 0.165), 0.045, 0.030, 0.006, RED)
        for s in (-1, 1):
            m.box("satin", -0.13, 0.35, s * 0.137 - 0.006, 0.13, 0.42, s * 0.137 + 0.006, 0.003, RED), m.box("satin", s * 0.137 - 0.006, 0.35, -0.13, s * 0.137 + 0.006, 0.42, 0.13, 0.003, RED)
            m.box("satin", -0.145, 0.17, s * 0.150 - 0.006, 0.145, 0.20, s * 0.150 + 0.006, 0.003, RED), m.box("satin", s * 0.150 - 0.006, 0.17, -0.145, s * 0.150 + 0.006, 0.20, 0.145, 0.003, RED)
    else:                                                       # a padded stool before a jeweller's counter
        m.lathe("steel", [(0.20, 0), (0.20, 0.012), (0.05, 0.030), (0.026, 0.05), (0.026, 0.46), (0, 0.46)], 30, CHROME)
        m.lathe("satin", [(0.05, 0.46), (0.17, 0.47), (0.185, 0.50), (0.180, 0.53), (0.14, 0.548), (0, 0.552)], 34, (0.22, 0.02, 0.03)), m.lathe("steel", [(0.182, 0.468), (0.189, 0.475), (0.189, 0.490), (0.182, 0.497)], 34, CHROME)
        a = np.linspace(0, TAU, 25)[:-1]
        m.tube("steel", np.column_stack([0.14 * np.cos(a), np.full(24, 0.20), 0.14 * np.sin(a)]), 0.008, 7, True, CHROME)
        for i in range(3):
            m.bar("steel", (0, 0.20, 0), (0.14 * math.cos(i * TAU / 3), 0.20, 0.14 * math.sin(i * TAU / 3)), 0.010, 0.010, 0.002, CHROME)


@part("ChairOffice")
def chair_office(m, k):
    m.cushion("matt", -0.24, 0.44, -0.23, 0.24, 0.53, 0.24, DARK, power=6, n=8)
    with m.at(0, 0.58, -0.25, rx=-0.12):
        m.cushion("matt", -0.22, 0, -0.035, 0.22, 0.50, 0.035, DARK, power=6, n=8)
    m.bar("satin", (0, 0.42, -0.10), (0, 0.44, -0.27), 0.05, 0.02, 0.004, BLACK), m.bar("satin", (0, 0.43, -0.28), (0, 0.80, -0.31), 0.05, 0.016, 0.004, BLACK)
    m.lathe("steel", [(0.028, 0.10), (0.028, 0.30), (0.016, 0.30), (0.016, 0.44), (0, 0.44)], 16, CHROME)
    for i in range(5):
        a = i * TAU / 5 + 0.3
        c, s = math.cos(a), math.sin(a)
        m.bar("satin", (0, 0.105, 0), (0.28 * c, 0.070, 0.28 * s), 0.040, 0.026, 0.005, BLACK)
        with m.at(0.28 * c, 0.028, 0.28 * s, ry=m.r.uniform(0, 6), rz=math.pi / 2):
            m.lathe("matt", [(0.022, -0.020), (0.028, -0.014), (0.028, 0.014), (0.022, 0.020), (0, 0.020)], 14, BLACK)
    for s in (-1, 1):
        m.sweep("satin", [(s * 0.22, 0.46, 0.05), (s * 0.29, 0.50, 0.05), (s * 0.29, 0.68, 0.06), (s * 0.29, 0.70, 0.02), (s * 0.29, 0.70, -0.16), (s * 0.25, 0.68, -0.27)], [(0.020, 0), (0, 0.010), (-0.020, 0), (0, -0.010)], c=BLACK)


@part("BenchWait", "BenchTry")
def benches(m, k):
    if k == 0:                                                  # three seats on one steel bar
        m.box("steel", -0.72, 0.36, -0.03, 0.72, 0.40, 0.03, 0.004, (0.10, 0.10, 0.105))
        for s in (-1, 1):
            m.box("steel", s * 0.55 - 0.02, 0.03, -0.02, s * 0.55 + 0.02, 0.37, 0.02, 0.003, (0.1, 0.1, 0.105)), m.box("steel", s * 0.55 - 0.022, 0, -0.25, s * 0.55 + 0.022, 0.03, 0.25, 0.006, (0.1, 0.1, 0.105))
        for i in range(3):
            x = (i - 1) * 0.50
            v = [[(x + (u - 0.5) * 0.44, *p) for u in np.linspace(0, 1, 7)] for p in ((0.43, 0.27), (0.44, 0.22), (0.425, 0.05), (0.42, -0.12), (0.45, -0.20), (0.60, -0.26), (0.82, -0.31), (0.84, -0.325))]
            v = np.array(v)
            v[..., 1] += 0.018 * (np.abs(v[..., 0] - x) / 0.22) ** 2
            m.sheet("frame", v, None, 1.0, False), m.sheet("frame", v - (0, 0.006, 0), None, 0.6, True)
            m.bar("steel", (x, 0.39, 0), (x, 0.42, -0.02), 0.20, 0.10, 0.004, (0.1, 0.1, 0.105))
    else:                                                       # a padded bench to try shoes on
        m.cushion("satin", -0.50, 0.34, -0.19, 0.50, 0.44, 0.19, (0.10, 0.045, 0.02), power=7, n=8), m.box("wood", -0.48, 0.30, -0.17, 0.48, 0.345, 0.17, 0.004)
        for sx in (-1, 1):
            for sz in (-1, 1):
                m.bar("wood", (sx * 0.44, 0.31, sz * 0.13), (sx * 0.46, 0, sz * 0.15), 0.036, 0.036, 0.004)
        for i in range(5):
            with m.at(-0.36 + i * 0.18, 0.4395, 0):
                m.lathe("satin", [(0.010, -0.002), (0.008, 0.003), (0, 0.004)], 10, (0.07, 0.03, 0.015))


# ---------------------------------------------------------------- eating house, salon

@part("TeaUrn")
def tea_urn(m, k):
    """A steel urn with its tap, on a small table with cups and a strainer."""
    m.box("steel", -0.42, 0.80, -0.27, 0.42, 0.825, 0.27, 0.003, CHROME), m.box("steel", -0.40, 0.30, -0.25, 0.40, 0.32, 0.25, 0.002, CHROME)
    for sx in (-1, 1):
        for sz in (-1, 1):
            m.tube("steel", [(sx * 0.385, 0, sz * 0.235), (sx * 0.385, 0.80, sz * 0.235)], 0.016, 9, c=CHROME)
    with m.at(-0.18, 0.825, -0.04):
        m.lathe("steel", [(0.12, 0), (0.135, 0.04), (0.145, 0.05), (0.155, 0.09), (0.155, 0.40), (0.160, 0.41), (0.160, 0.425), (0.10, 0.47), (0.03, 0.485), (0.03, 0.50), (0.016, 0.505), (0.022, 0.53), (0, 0.538)], 40, CHROME)
        m.bar("steel", (0, 0.13, 0.15), (0, 0.13, 0.215), 0.022, 0.022, 0.006, (0.55, 0.38, 0.14)), m.bar("steel", (0, 0.135, 0.205), (0, 0.095, 0.205), 0.016, 0.016, 0.004, (0.55, 0.38, 0.14)), m.bar("steel", (-0.03, 0.165, 0.195), (0.03, 0.165, 0.195), 0.009, 0.009, 0.003, (0.55, 0.38, 0.14))
        for s in (-1, 1):
            m.tube("satin", [(s * 0.155, 0.36, 0), (s * 0.205, 0.36, 0), (s * 0.205, 0.26, 0), (s * 0.155, 0.26, 0)], 0.009, 8, c=BLACK)
    for i in range(12):                                         # cups upside down on a tray
        with m.at(0.10 + (i % 4) * 0.078, 0.838, -0.16 + (i // 4) * 0.085):
            m.lathe("satin", [(0.034, 0), (0.026, 0.055), (0.020, 0.060), (0, 0.058)], 16, WHITE), m.tube("satin", [(0.030, 0.045, 0), (0.048, 0.040, 0), (0.046, 0.018, 0), (0.032, 0.014, 0)], 0.0035, 6, c=WHITE)
    tray(m, 0.05, 0.40, -0.21, 0.06, 0.825, 0.014)
    with m.at(0.14, 0.825, 0.16):
        m.lathe("steel", [(0.04, 0), (0.055, 0.02), (0.058, 0.09), (0.050, 0.10), (0.050, 0.098), (0.052, 0.02), (0, 0.004)], 22, CHROME), m.tube("steel", [(0.055, 0.08, 0), (0.10, 0.08, 0), (0.095, 0.02, 0), (0.052, 0.02, 0)], 0.005, 6, c=CHROME)
    with m.at(0.30, 0.825, 0.15):
        m.lathe("satin", [(0, 0), (0.045, 0), (0.048, 0.10), (0.046, 0.115), (0, 0.12)], 20, (0.30, 0.02, 0.02))
    m.put(scan("metal_jug")[0], -0.20, 0.32, 0.0, 0.8), m.put(scan("pot_enamel_01")[0], 0.16, 0.32, 0.02, 0.4, size=1.05)


@part("WashBasin")
def wash_basin(m, k):
    """The basin where guests wash their hands, with its mirror. Stands at a wall: its back is at z -0.22."""
    with m.at(0, 0, -0.22):
        a = np.linspace(0, TAU, 33)
        def oval(w, d, z, y):
            return np.column_stack([w * np.sign(np.cos(a)) * np.abs(np.cos(a)) ** 0.7, np.full(33, y), z + d * np.sign(np.sin(a)) * np.abs(np.sin(a)) ** 0.7])
        rings = [oval(0.09, 0.08, 0.17, 0.62), oval(0.17, 0.15, 0.19, 0.68), oval(0.235, 0.195, 0.20, 0.78), oval(0.245, 0.20, 0.205, 0.815), oval(0.235, 0.19, 0.205, 0.822), oval(0.20, 0.135, 0.225, 0.818), oval(0.17, 0.11, 0.225, 0.74), oval(0.05, 0.04, 0.22, 0.700)]
        m.sheet("gloss", np.array(rings), None, WHITE), m.add("gloss", rings[-1], [(0, j, j + 1) for j in range(1, 32)], np.tile((0, 1.0, 0), (33, 1)), None, GREY)
        with m.at(0, 0, 0.15):
            m.lathe("gloss", [(0.088, 0), (0.078, 0.05), (0.066, 0.5), (0.088, 0.64)], 26, WHITE)
        m.tube("steel", [(0, 0.82, 0.055), (0, 0.93, 0.055), (0, 0.96, 0.08), (0, 0.955, 0.14), (0, 0.93, 0.15)], 0.010, 9, c=CHROME), m.bar("steel", (-0.03, 0.975, 0.055), (0.03, 0.975, 0.055), 0.012, 0.012, 0.003, CHROME)
        m.box("frame", -0.22, 1.18, 0.002, 0.22, 1.72, 0.018, 0.004), m.box("mirror", -0.195, 1.205, 0.018, 0.195, 1.695, 0.020, 0)
        m.put(carton("soap2", 0.08, 0.03)[0], 0.17, 0.822, 0.06, 0.4)
        m.tube("steel", [(0.30, 1.20, 0.004), (0.30, 1.20, 0.07), (0.30, 1.20, 0.07)], 0.005, 6, c=CHROME)


@part("BarberChair")
def barber_chair(m, k):
    """A chair with a pump foot. Who sits in it looks at -z, to the mirror."""
    with m.at(ry=math.pi):
        m.lathe("steel", [(0.30, 0), (0.31, 0.015), (0.30, 0.03), (0.12, 0.055), (0.065, 0.075), (0.065, 0.24), (0.045, 0.245), (0.045, 0.38), (0, 0.38)], 40, CHROME)
        tone = (0.16, 0.012, 0.016)
        m.box("satin", -0.24, 0.37, -0.24, 0.24, 0.41, 0.22, 0.006, BLACK), m.cushion("satin", -0.26, 0.40, -0.25, 0.26, 0.54, 0.27, tone, power=6, n=9)
        with m.at(0, 0.56, -0.26, rx=-0.14):
            m.cushion("satin", -0.25, 0, -0.05, 0.25, 0.56, 0.05, tone, power=6, n=9), m.cushion("satin", -0.13, 0.62, -0.045, 0.13, 0.78, 0.045, tone, power=4.5, n=7)
            for s in (-1, 1):
                m.bar("steel", (s * 0.05, 0.53, -0.01), (s * 0.05, 0.66, -0.01), 0.012, 0.012, 0.003, CHROME)
        for s in (-1, 1):
            m.cushion("satin", s * 0.31 - 0.035, 0.70, -0.24, s * 0.31 + 0.035, 0.765, 0.18, tone, power=5, n=6)
            m.sweep("steel", [(s * 0.31, 0.71, -0.20), (s * 0.31, 0.44, -0.18), (s * 0.31, 0.42, 0.12), (s * 0.31, 0.71, 0.14)], [(0.014, 0), (0, 0.006), (-0.014, 0), (0, -0.006)], c=CHROME)
            m.tube("steel", [(s * 0.17, 0.42, 0.24), (s * 0.17, 0.20, 0.42), (s * 0.17, 0.17, 0.47)], 0.011, 8, c=CHROME)
        m.box("steel", -0.19, 0.155, 0.44, 0.19, 0.175, 0.60, 0.006, CHROME)
        for i in range(5):
            m.box("matt", -0.17, 0.175, 0.455 + i * 0.028, 0.17, 0.180, 0.470 + i * 0.028, 0.001, BLACK)
        m.bar("steel", (0.06, 0.20, 0), (0.30, 0.22, 0.10), 0.014, 0.014, 0.004, CHROME), m.cushion("matt", 0.27, 0.205, 0.06, 0.33, 0.24, 0.14, BLACK, power=4, n=4)


# ---------------------------------------------------------------- machines

@part("Photocopier")
def photocopier(m, k):
    w, d = 0.60, 0.60
    pale, dark = (0.52, 0.52, 0.50), (0.10, 0.10, 0.11)
    m.box("satin", -w / 2, 0.06, -d / 2, w / 2, 0.80, d / 2, 0.010, pale), m.box("satin", -w / 2 - 0.01, 0.80, -d / 2, w / 2 + 0.01, 0.98, d / 2, 0.012, pale), m.box("satin", -w / 2 + 0.02, 0.985, -d / 2 + 0.01, w / 2 - 0.02, 1.09, d / 2 - 0.12, 0.014, pale)
    m.box("matt", -w / 2 + 0.04, 0, -d / 2 + 0.04, w / 2 - 0.04, 0.06, d / 2 - 0.04, 0, BLACK)
    for j in range(3):
        m.box("satin", -w / 2 + 0.015, 0.09 + j * 0.155, d / 2, w / 2 - 0.015, 0.235 + j * 0.155, d / 2 + 0.010, 0.004, pale), m.box("matt", -0.10, 0.185 + j * 0.155, d / 2 + 0.008, 0.10, 0.215 + j * 0.155, d / 2 + 0.0105, 0, dark)
    m.box("matt", -w / 2 + 0.03, 0.62, d / 2 - 0.20, w / 2 - 0.10, 0.77, d / 2 + 0.002, 0, BLACK), m.box("matt", -0.20, 0.65, d / 2 - 0.15, 0.10, 0.662, d / 2 + 0.003, 0, WHITE)
    with m.at(0.02, 0.985, d / 2 - 0.06, rx=-1.2):
        m.box("satin", -0.27, -0.05, -0.006, 0.27, 0.05, 0.006, 0.003, dark), m.picture("desktop", -0.10, -0.035, 0.04, 0.035, 0.0065, "screen")
        for i in range(12):
            m.box("satin", 0.08 + (i % 4) * 0.030, 0.022 - (i // 4) * 0.026, 0.006, 0.10 + (i % 4) * 0.030, 0.038 - (i // 4) * 0.026, 0.010, 0.002, (0.45, 0.45, 0.44) if i != 11 else GREEN)
    m.box("satin", -w / 2 - 0.16, 0.66, -0.16, -w / 2, 0.672, 0.16, 0.003, pale), m.box("matt", -w / 2 - 0.14, 0.672, -0.105, -w / 2, 0.690, 0.105, 0.001, WHITE)


@part("Fridge", "FridgeTall")
def fridges(m, k):
    w, h, d = [(0.56, 1.45, 0.58), (0.64, 1.72, 0.62)][k]
    tone = [(0.28, 0.02, 0.03), (0.42, 0.43, 0.44)][k]
    slot = ("gloss", "steel")[k]
    m.box("satin", -w / 2, 0.03, -d / 2, w / 2, h, d / 2 - 0.06, 0.008, shade(tone, 0.7) if k else tone), m.box("matt", -w / 2 + 0.02, 0, -d / 2 + 0.02, w / 2 - 0.02, 0.05, d / 2 - 0.08, 0, BLACK)
    split = h * 0.70
    for y0, y1 in ((0.05, split - 0.004), (split + 0.004, h)):
        m.box(slot, -w / 2, y0, d / 2 - 0.055, w / 2, y1, d / 2, 0.012, tone), m.box("matt", -w / 2 + 0.01, y0 + 0.01, d / 2 - 0.062, w / 2 - 0.01, y1 - 0.01, d / 2 - 0.054, 0, DARK)
        yy = (y1 - 0.38, y0 + 0.02)[y0 > 1]
        m.sweep("steel", [(-w / 2 + 0.045, yy, d / 2), (-w / 2 + 0.045, yy + 0.02, d / 2 + 0.032), (-w / 2 + 0.045, yy + (0.34 if y0 < 1 else 0.24), d / 2 + 0.032), (-w / 2 + 0.045, yy + (0.36 if y0 < 1 else 0.26), d / 2)], [(0.010, 0), (0, 0.007), (-0.010, 0), (0, -0.007)], c=CHROME)
    m.box("satin", 0.02, h - 0.10, d / 2, 0.13, h - 0.075, d / 2 + 0.002, 0, CHROME), m.box("matt", 0.02, split - 0.30, d / 2, 0.17, split - 0.10, d / 2 + 0.0008, 0, (0.70, 0.62, 0.10)), m.box("matt", 0.035, split - 0.17, d / 2 + 0.0008, 0.155, split - 0.12, d / 2 + 0.0014, 0, (0.03, 0.20, 0.42))
    for i in range(5):
        m.box("matt", 0.035, split - 0.28 + i * 0.019, d / 2 + 0.0008, 0.075 + i * 0.012, split - 0.268 + i * 0.019, d / 2 + 0.0014, 0, blend(RED, GREEN, i / 4))


@part("Washer")
def washer(m, k):
    m.box("satin", -0.29, 0.02, -0.28, 0.29, 0.85, 0.27, 0.012, WHITE), m.box("satin", -0.29, 0.72, 0.27, 0.29, 0.84, 0.285, 0.006, (0.60, 0.60, 0.60)), m.box("satin", -0.27, 0.735, 0.285, -0.10, 0.825, 0.290, 0.003, WHITE)
    m.box("gloss", 0.02, 0.755, 0.285, 0.13, 0.805, 0.287, 0, BLACK)
    with m.at(0.20, 0.78, 0.285, rx=math.pi / 2):
        m.lathe("steel", [(0.032, 0), (0.030, 0.020), (0, 0.022)], 24, CHROME)
    with m.at(0, 0.40, 0.27, rx=math.pi / 2):
        m.lathe("satin", [(0.205, 0), (0.205, 0.018), (0.19, 0.035), (0.165, 0.038), (0.155, 0.020)], 44, (0.35, 0.36, 0.37)), m.lathe("gloss", [(0.157, 0.022), (0.13, 0.030), (0.07, 0.012), (0, 0.006)], 40, (0.02, 0.022, 0.025))
    for s in (-1, 1):
        m.box("matt", s * 0.24 - 0.025, 0, -0.24, s * 0.24 + 0.025, 0.02, 0.23, 0.002, BLACK)


@part("SpeakerStack")
def speakers(m, k):
    speaker(m, 0, 0, 0, 0.36, 0.60, 0.34), speaker(m, 0.0, 0.60, 0, 0.32, 0.50, 0.30), speaker(m, -0.09, 1.10, 0, 0.16, 0.26, 0.18), speaker(m, 0.09, 1.10, 0, 0.16, 0.26, 0.18)


@part("Compressor")
def compressor(m, k):
    """The air compressor of a tyre shop: a tank on wheels with motor, pump and belt guard."""
    tone = (0.40, 0.03, 0.02)
    with m.at(0, 0.36, 0, rz=math.pi / 2):
        m.lathe("satin", [(0, -0.55), (0.10, -0.545), (0.17, -0.51), (0.19, -0.45), (0.19, 0.45), (0.17, 0.51), (0.10, 0.545), (0, 0.55)], 36, tone)
    for s in (-1, 1):
        m.box("satin", -0.42, 0.10, s * 0.13 - 0.02, -0.36, 0.22, s * 0.13 + 0.02, 0.003, tone)
        with m.at(0.36, 0.13, s * 0.20, rx=math.pi / 2):
            m.lathe("matt", [(0.03, -0.03), (0.10, -0.028), (0.13, -0.02), (0.13, 0.02), (0.10, 0.028), (0.03, 0.03)], 26, BLACK), m.lathe("satin", [(0, -0.032), (0.045, -0.032), (0.045, 0.032), (0, 0.032)], 16, YELLOW)
    m.box("satin", -0.36, 0.54, -0.15, 0.34, 0.56, 0.15, 0.003, DARK), m.tube("steel", [(0.30, 0.13, -0.20), (0.30, 0.13, 0.20)], 0.010, 7, c=CHROME)
    with m.at(-0.20, 0.68, 0.0, rx=math.pi / 2):                # the motor with its ribs
        m.lathe("satin", [(0, -0.14), (0.09, -0.14), (0.10, -0.12), (0.10, 0.12), (0.09, 0.14), (0, 0.14)], 26, (0.05, 0.12, 0.25))
        for i in range(20):
            with m.at(ry=i * TAU / 20):
                m.box("satin", 0.098, -0.11, -0.0025, 0.114, 0.11, 0.0025, 0, (0.05, 0.12, 0.25))
    for x in (0.10, 0.22):                                      # two cylinders with cooling ribs
        with m.at(x, 0.62, 0):
            m.lathe("steel", [(0.045, 0), (0.045, 0.16), (0, 0.16)], 18, (0.25, 0.25, 0.26))
            for i in range(9):
                m.box("steel", -0.062, 0.015 + i * 0.016, -0.062, 0.062, 0.020 + i * 0.016, 0.062, 0.001, (0.28, 0.28, 0.29))
    m.box("steel", 0.04, 0.56, -0.09, 0.28, 0.63, 0.09, 0.010, (0.20, 0.20, 0.21))
    m.box("satin", -0.32, 0.57, 0.165, 0.30, 0.86, 0.225, 0.020, YELLOW)
    m.tube("steel", [(0.22, 0.78, 0), (0.22, 0.83, 0), (0.34, 0.83, 0), (0.40, 0.70, 0), (0.40, 0.52, 0)], 0.009, 8, c=(0.55, 0.30, 0.15))
    with m.at(-0.46, 0.58, 0.05, rx=math.pi / 2):
        m.lathe("steel", [(0.032, 0), (0.032, 0.02), (0.028, 0.022)], 20, CHROME), m.lathe("matt", [(0.029, 0.0215), (0, 0.0215)], 20, WHITE)
    a = np.linspace(0, TAU * 4, 100)
    m.tube("satin", np.column_stack([-0.46 + 0.09 * np.cos(a) * 1.0, 0.30 + 0.12 * np.sin(a), 0.225 + 0.012 * a / TAU]), 0.008, 7, c=(0.55, 0.10, 0.02)), m.box("steel", -0.475, 0.41, 0.17, -0.445, 0.43, 0.28, 0.002, CHROME)


@part("TyreChanger")
def tyre_changer(m, k):
    """A turntable that takes a tyre off its rim, with a wheel on it."""
    tone = (0.42, 0.03, 0.02)
    m.box("satin", -0.34, 0.03, -0.30, 0.34, 0.62, 0.36, 0.014, tone), m.box("matt", -0.32, 0, -0.28, 0.32, 0.03, 0.34, 0, BLACK), m.box("satin", -0.10, 0.03, -0.44, 0.10, 1.62, -0.30, 0.008, tone)
    m.box("satin", -0.05, 1.50, -0.44, 0.05, 1.60, 0.10, 0.006, tone), m.box("steel", -0.018, 1.06, 0.02, 0.018, 1.68, 0.056, 0.003, CHROME), m.box("steel", -0.045, 1.04, 0.0, 0.045, 1.065, 0.085, 0.006, (0.3, 0.3, 0.31))
    m.lathe("steel", [(0.10, 0.62), (0.10, 0.68), (0.23, 0.685), (0.24, 0.70), (0.23, 0.715), (0, 0.715)], 30, (0.22, 0.22, 0.23))
    for i in range(4):
        with m.at(ry=i * TAU / 4 + 0.4):
            m.box("steel", 0.10, 0.715, -0.03, 0.24, 0.745, 0.03, 0.004, (0.35, 0.35, 0.36))
    m.put(tyre(0)[0], 0, 0.745, 0)
    with m.at(0, 0.755, 0):
        m.lathe("steel", [(0.17, 0), (0.188, 0.012), (0.18, 0.03), (0.165, 0.06), (0.165, 0.12), (0.180, 0.15), (0.188, 0.165), (0.176, 0.168), (0.155, 0.13), (0.08, 0.115), (0.05, 0.128), (0.03, 0.128), (0.03, 0.10), (0, 0.10)], 36, (0.42, 0.43, 0.44))
    for i in range(3):
        m.sweep("steel", [(-0.18 + i * 0.12, 0.05, 0.40), (-0.18 + i * 0.12, 0.10, 0.50)], [(0.035, 0), (0, 0.006), (-0.035, 0), (0, -0.006)], c=DARK)
    m.box("matt", 0.34, 0.12, -0.10, 0.38, 0.52, 0.22, 0.008, BLACK), m.bar("satin", (0.42, 0.20, -0.30), (0.42, 0.72, 0.10), 0.05, 0.05, 0.006, tone), m.bar("steel", (0.42, 0.34, 0.02), (0.36, 0.34, 0.06), 0.24, 0.02, 0.004, (0.35, 0.35, 0.36), up=(0, 1, 0))


@part("TyreStack", "TyreStackSmall")
def tyre_stack(m, k):
    y = 0
    for i in range((6, 5)[k]):
        thing, (ro, w) = tyre((0, 0, 1, 0, 0, 0)[i] if k == 0 else (2, 3, 2, 3, 2)[i])
        m.put(thing, m.r.uniform(-0.025, 0.025), y, m.r.uniform(-0.025, 0.025), m.r.uniform(0, 6))
        y += w * 1.01


@part("WaterTub")
def water_tub(m, k):
    """The tub where a tube is held under water to find the hole."""
    m.lathe("satin", [(0, 0.004), (0.23, 0.004), (0.24, 0), (0.33, 0.24), (0.355, 0.245), (0.355, 0.262), (0.325, 0.258), (0.235, 0.012), (0, 0.012)], 44, (0.02, 0.02, 0.022))
    m.lathe("gloss", [(0.312, 0.20), (0, 0.20)], 40, (0.035, 0.040, 0.036))
    a = np.linspace(0, TAU, 33)[:-1]
    m.tube("satin", np.column_stack([0.04 + 0.20 * np.cos(a), 0.19 + 0.06 * np.sin(a + 0.4), 0.02 + 0.19 * np.sin(a)]), 0.032, 10, True, (0.022, 0.022, 0.024))


@part("WaterDispenser")
def water_dispenser(m, k):
    m.box("satin", -0.15, 0.03, -0.16, 0.15, 0.94, 0.16, 0.014, WHITE), m.box("matt", -0.13, 0, -0.14, 0.13, 0.03, 0.14, 0, BLACK), m.box("matt", -0.12, 0.60, 0.155, 0.12, 0.86, 0.1615, 0, DARK), m.box("satin", -0.12, 0.575, 0.15, 0.12, 0.60, 0.24, 0.004, GREY)
    for x, tone in ((-0.05, BLUE), (0.05, RED)):
        m.box("satin", x - 0.012, 0.77, 0.16, x + 0.012, 0.80, 0.21, 0.003, WHITE), m.box("satin", x - 0.014, 0.80, 0.18, x + 0.014, 0.812, 0.225, 0.003, tone)
    with m.at(0, 0.94, 0):
        m.lathe("glass", [(0.05, 0.0), (0.06, 0.03), (0.13, 0.07), (0.135, 0.12), (0.128, 0.16), (0.135, 0.20), (0.135, 0.33), (0.12, 0.365), (0, 0.37)], 30)
        m.lathe("steel", [(0.062, 0.0), (0.066, 0.012), (0.058, 0.026)], 22, (0.05, 0.16, 0.45))


# ---------------------------------------------------------------- jeweller, shoes, others

@part("CounterJewel")
def counter_jewel(m, k):
    """A low show case on a wooden foot, with velvet trays of rings, chains and bangles."""
    w, d, h = 1.2, 0.54, 0.95
    x0, x1, z0, z1 = -w / 2, w / 2, -d / 2, d / 2
    m.box("wood", x0, 0.06, z0, x1, 0.62, z1, 0.005), m.box("matt", x0 + 0.02, 0, z0 + 0.03, x1 - 0.02, 0.06, z1 - 0.04, 0, DARK), m.box("wood", x0, 0.62, z0, x1, 0.65, z1 + 0.012, 0.004, 0.8)
    for i in range(3):
        a = x0 + 0.03 + i * 0.385
        m.box("wood", a, 0.12, z1, a + 0.37, 0.58, z1 + 0.008, 0.005, 0.85), m.box("gold", a + 0.02, 0.14, z1 + 0.008, a + 0.35, 0.144, z1 + 0.0095, 0), m.box("gold", a + 0.02, 0.556, z1 + 0.008, a + 0.35, 0.56, z1 + 0.0095, 0)
    for sx in (x0, x1 - 0.016):
        for sz in (z0, z1 - 0.016):
            m.box("gold", sx, 0.65, sz, sx + 0.016, h - 0.012, sz + 0.016, 0.001)
    for sz in (z0, z1 - 0.016):
        m.box("gold", x0, h - 0.022, sz, x1, h, sz + 0.016, 0.001)
    for sx in (x0, x1 - 0.016):
        m.box("gold", sx, h - 0.022, z0 + 0.016, sx + 0.016, h, z1 - 0.016, 0.001)
    m.glazing(x0 + 0.012, h - 0.010, z0 + 0.012, x1 - 0.012, h - 0.003, z1 - 0.012), m.glazing(x0 + 0.016, 0.65, z1 - 0.010, x1 - 0.016, h - 0.022, z1 - 0.006)
    for sx in (x0 + 0.004, x1 - 0.008):
        m.glazing(sx, 0.65, z0 + 0.016, sx + 0.004, h - 0.022, z1 - 0.016)
    m.box("lamp_warm", x0 + 0.03, h - 0.030, z1 - 0.034, x1 - 0.03, h - 0.022, z1 - 0.020, 0.001)
    red, cream, blue = (0.22, 0.012, 0.02), (0.56, 0.52, 0.45), (0.015, 0.02, 0.07)
    for i in range(4):
        a, b, tone = x0 + 0.03 + i * 0.288, x0 + 0.03 + (i + 1) * 0.288 - 0.012, (red, cream, blue, red)[i]
        with m.at(0, 0.655, 0.0, rx=0.14):
            m.box("matt", a, 0, -0.20, b, 0.022, 0.20, 0.004, tone)
            if i in (0, 2):                                     # rings in rows
                for p in range(9):
                    m.box("matt", a + 0.012, 0.022, -0.185 + p * 0.042, b - 0.012, 0.034, -0.170 + p * 0.042, 0.004, shade(tone, 0.8))
                    for q in range(9):
                        if m.r.random() > 0.08:
                            with m.at(a + 0.026 + q * 0.028, 0.036, -0.1775 + p * 0.042, rx=math.pi / 2, rz=0):
                                m.lathe("gold", [(0.0085, -0.0015), (0.0100, 0), (0.0085, 0.0015), (0.0075, 0), (0.0085, -0.0015)], 14)
                            if m.r.random() < 0.5:
                                m.box("gloss", a + 0.0235 + q * 0.028, 0.044, -0.1800 + p * 0.042, a + 0.0285 + q * 0.028, 0.049, -0.1750 + p * 0.042, 0.0015, m.r.choice([RED, GREEN, BLUE, WHITE, WHITE]))
            elif i == 1:                                        # chains laid out side by side
                for q in range(7):
                    with m.at(a + 0.032 + q * 0.034, 0.024, 0.02, rx=-math.pi / 2):
                        necklace(m, 0, 0.14, 0, 0.012, 0.26, m.r.choice([0.6, 0.8]), 0)
            else:                                               # bangles on rolls
                for p in range(3):
                    y, z = 0.050, -0.135 + p * 0.135
                    with m.at((a + b) / 2, y, z, rz=math.pi / 2):
                        m.lathe("matt", [(0, -0.125), (0.026, -0.125), (0.026, 0.125), (0, 0.125)], 20, tone)
                        for q in range(17):
                            yy = -0.112 + q * 0.014
                            m.lathe("gold", [(0.029, yy - 0.003), (0.0315, yy), (0.029, yy + 0.003), (0.027, yy), (0.029, yy - 0.003)], 22)


@part("SafeBox")
def safe_box(m, k):
    m.box("satin", -0.28, 0.02, -0.26, 0.28, 0.80, 0.25, 0.012, (0.05, 0.09, 0.07)), m.box("satin", -0.25, 0.06, 0.25, 0.25, 0.76, 0.275, 0.006, (0.06, 0.11, 0.085)), m.box("matt", -0.27, 0, -0.25, 0.27, 0.02, 0.24, 0, BLACK)
    with m.at(0.06, 0.46, 0.275, rx=math.pi / 2):
        m.lathe("steel", [(0.045, 0), (0.045, 0.008), (0.032, 0.010), (0.028, 0.035), (0, 0.036)], 26, CHROME)
    m.box("steel", 0.04, 0.32, 0.275, 0.06, 0.34, 0.31, 0.003, CHROME), m.box("steel", 0.04, 0.32, 0.300, 0.16, 0.34, 0.312, 0.004, CHROME)
    for y in (0.16, 0.62):
        m.box("steel", -0.268, y, 0.25, -0.250, y + 0.09, 0.285, 0.004, (0.3, 0.3, 0.3))


@part("RackSlippers")
def rack_slippers(m, k):
    """A wire stand with rubber slippers on hooks, on four sides."""
    m.tube("steel", [(0, 0.03, 0), (0, 1.55, 0)], 0.016, 10, c=CHROME), m.lathe("steel", [(0.24, 0), (0.24, 0.012), (0.03, 0.035), (0, 0.035)], 30, CHROME)
    for side in range(4):
        with m.at(ry=side * math.pi / 2):
            for x in (-0.13, 0.13):
                m.tube("steel", [(x, 0.30, 0.10), (x, 1.52, 0.10)], 0.0045, 6, c=CHROME)
            for j in range(4):
                y = 0.62 + j * 0.30
                m.tube("steel", [(-0.14, y, 0.10), (0.14, y, 0.10)], 0.004, 6, c=CHROME)
                for x in (-0.07, 0.07):
                    m.tube("steel", [(x, y, 0.10), (x, y, 0.22), (x, y + 0.012, 0.23)], 0.003, 5, c=CHROME)
                    n = m.r.randint(1, 3)
                    for q in range(n):
                        with m.at(x, y - 0.13, 0.125 + q * 0.034, rx=-math.pi / 2):
                            pair_flat(m, "slipper")


def pair_flat(m, kind):
    thing, _ = shoe(kind, m.r.choice(SHOE_TONES[kind]))
    m.put(thing, 0, 0, 0, size=(0.95, 0.8, 0.95)), m.put(thing, 0.012, 0.018, 0.012, 0.10, size=(-0.95, 0.8, 0.95))


@part("MirrorFloor")
def mirror_floor(m, k):
    """A tall mirror that leans back on its stand."""
    with m.at(0, 0.02, 0.05, rx=-0.10):
        m.box("wood", -0.25, 0, -0.012, 0.25, 1.62, 0.012, 0.004), m.box("mirror", -0.215, 0.035, 0.012, 0.215, 1.585, 0.014, 0)
    for s in (-1, 1):
        m.bar("wood", (s * 0.20, 1.20, -0.09), (s * 0.20, 0.01, -0.24), 0.03, 0.02, 0.002, 0.8)


@part("RackMagazines")
def rack_magazines(m, k):
    """A sloping stand with papers and magazines, 0.9 m wide."""
    for s in (-1, 1):
        m.extrude("wood", [(0.28, 0), (0.28, 0.30), (-0.10, 1.40), (-0.28, 1.40), (-0.28, 0)], s * 0.44 - 0.01, s * 0.44 + 0.01)
    for j in range(5):
        y, z = 0.30 + j * 0.215, 0.26 - j * 0.080
        with m.at(0, y, z, rx=-0.33):
            m.box("wood", -0.43, -0.012, -0.055, 0.43, 0, 0.010, 0.002), m.box("wood", -0.43, 0, 0.004, 0.43, 0.05, 0.010, 0.002)
            for i in range(5):
                name = m.r.choice([f"paper{q}" for q in range(6)] + [f"book{q}" for q in range(20)])
                w = 0.15
                hh = w / SHEETS[name]["aspect"]
                for q in range(m.r.randint(1, 4)):
                    m.printed(-0.425 + i * 0.171 + 0.004, 0.001, -0.006 - q * 0.007, -0.425 + i * 0.171 + 0.004 + w, hh, -0.001 - q * 0.007, name, None, None, None, (0.6, 0.6, 0.58), 0.0008, "wares")


@part("PlantPot")
def plant_pot(m, k):
    """A money plant in a glazed pot, as beside every reception desk."""
    m.lathe("gloss", [(0, 0.01), (0.10, 0.01), (0.11, 0), (0.155, 0.26), (0.170, 0.265), (0.170, 0.295), (0.150, 0.295), (0.145, 0.25), (0, 0.25)], 34, (0.16, 0.045, 0.02)), m.lathe("matt", [(0.148, 0.262), (0, 0.27)], 24, (0.03, 0.02, 0.012))
    for i in range(46):
        a, r0, h = m.r.uniform(0, TAU), m.r.uniform(0.05, 0.30), m.r.uniform(0.15, 0.80)
        foot, tip = np.array([0.05 * math.cos(a), 0.26, 0.05 * math.sin(a)]), np.array([r0 * math.cos(a), 0.27 + h, r0 * math.sin(a)])
        bend = (foot + tip) / 2 + (0, 0.05, 0)
        m.tube("skin", [foot, bend, tip], 0.003, 5, c=(0.10, 0.18, 0.05))
        size, yaw, droop = m.r.uniform(0.07, 0.13), a + m.r.uniform(-0.7, 0.7), m.r.uniform(-0.8, 0.1)
        s, x = np.linspace(0, 1, 8), np.linspace(-1, 1, 5)
        half = size * 0.55 * np.interp(s, [0, 0.12, 0.35, 0.75, 1], [0.35, 0.80, 0.95, 0.55, 0.0])
        along, side = np.array([math.cos(yaw) * math.cos(droop), math.sin(droop), math.sin(yaw) * math.cos(droop)]), np.array([-math.sin(yaw), 0, math.cos(yaw)])
        up = np.cross(side, along)
        up = up if up[1] > 0 else -up
        v = tip + s[:, None, None] * size * 1.25 * along + (half[:, None] * x)[..., None] * side + ((np.abs(x) * half[:, None]) * 0.35 - (s ** 2 * size * 0.25)[:, None])[..., None] * up
        pale = (np.sin(np.abs(x) * 6 + s[:, None] * 9 + i) > 0.75)[..., None]
        c = np.where(pale, (0.30, 0.36, 0.09), shade((0.03, 0.13, 0.025), m.r.uniform(0.8, 1.6)))
        n = np.cross(v[4, 3] - v[4, 1], v[5, 2] - v[3, 2])
        flip = n @ up > 0
        m.sheet("skin", v, None, c, flip), m.sheet("skin", v - up * 0.0006, None, c * 1.1, not flip)
