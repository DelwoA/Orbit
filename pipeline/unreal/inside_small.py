"""What stands on counters, hangs on walls and hangs from ceilings.

On a counter: the foot is at y 0, the middle at x 0 and z 0. On a wall: the back is at z 0 and the lower edge at y 0. From a ceiling: the ceiling is at y 0, the thing below it.
"""
import math

import numpy as np

from inside_floor import bucket, computer, till
from inside_goods import drink, garment
from inside_mesh import BLACK, BLUE, CHROME, DARK, GREY, SHEETS, TAU, WHITE, Mesh, at, pillow, scan, shade
from inside_walls import part, sweet_jar


@part("Till", "Computer")
def on_counter(m, k):
    if k == 0:
        with m.at(ry=math.pi):                                 # the keys look at the shopkeeper
            till(m)
    else:
        with m.at(ry=math.pi):
            computer(m)


@part("Scales")
def scales(m, k):
    """An electronic scale with a steel plate and a display on a stem."""
    m.box("satin", -0.15, 0.012, -0.14, 0.15, 0.075, 0.16, 0.012, WHITE), m.box("steel", -0.165, 0.085, -0.13, 0.165, 0.098, 0.13, 0.005, CHROME), m.lathe("satin", [(0.03, 0.07), (0.03, 0.088)], 12, DARK)
    for sx in (-1, 1):
        for sz in (-0.11, 0.13):
            m.box("matt", sx * 0.12 - 0.012, 0, sz - 0.012, sx * 0.12 + 0.012, 0.014, sz + 0.012, 0.003, BLACK)
    m.tube("steel", [(0, 0.05, -0.15), (0, 0.42, -0.15)], 0.012, 10, c=CHROME)
    for turn in (0, math.pi):
        with m.at(0, 0.42, -0.15, ry=turn):
            m.box("satin", -0.12, 0, -0.002, 0.12, 0.085, 0.025, 0.006, WHITE), m.picture("scale", -0.10, 0.018, 0.10, 0.070, 0.0255, "screen")


@part("JarRow", "JarRowSmall")
def jar_row(m, k):
    """Jars of sweets and biscuits on a wire stand."""
    n = (4, 3)[k]
    for z in (-0.085, 0.085):
        m.tube("steel", [(-n * 0.082, 0.012, z), (n * 0.082, 0.012, z)], 0.0035, 6, c=CHROME)
    for i in range(n):
        m.put(sweet_jar((i * 2 + k) % 5, k == 0), (i - (n - 1) / 2) * 0.160, 0.013, 0.0, m.r.uniform(0, 6))


@part("SachetString", "SachetStringLong")
def sachets(m, k):
    """Strips of sachets on a wire below the ceiling of the shop front, along x. The wire is at y 0."""
    w = (0.9, 1.2)[k]
    x = np.linspace(-w / 2, w / 2, 9)
    m.tube("steel", np.column_stack([x, -0.012 * (1 - (2 * x / w) ** 2), np.zeros(9)]), 0.0014, 5, c=GREY)
    at_ = -w / 2 + 0.05
    while at_ < w / 2 - 0.05:
        name = f"sachet{m.r.randrange(12)}"
        thing, (sw, sh, _) = pillow(name, 0.066, 0.010)
        yaw, back = m.r.gauss(0, 0.16), m.r.uniform(-0.03, 0.03)
        y = -0.014
        for i in range(m.r.randint(3, 8)):
            m.put(thing, at_, y - sh, back + 0.004 * math.sin(i * 1.7), yaw + 0.05 * math.sin(i), 0.05 * math.cos(i * 2.1))
            y -= sh * 0.985
        at_ += m.r.uniform(0.068, 0.085) + (0.06 if m.r.random() < 0.08 else 0)


@part("BananaHang")
def bananas(m, k):
    """A bunch of plantains on a rope from the ceiling: hands round a stalk, 1.3 m long with the rope."""
    m.tube("matt", [(0, 0, 0), (0.004, -0.25, 0), (0, -0.48, 0)], 0.005, 6, c=(0.40, 0.32, 0.18)), m.tube("matt", [(0, -0.44, 0), (0.01, -0.75, 0.004), (-0.004, -1.12, 0)], 0.019, 9, c=(0.18, 0.20, 0.07))
    for ring in range(7):
        n = 15 - ring
        for i in range(n):
            if m.r.random() < 0.04 + 0.12 * (ring == 6):
                continue
            a = i * TAU / n + ring * 0.4 + m.r.uniform(-0.08, 0.08)
            with m.at(0, -0.60 - ring * 0.082 + m.r.uniform(-0.012, 0.012), 0, ry=a):
                m.put(banana(), 0.018, 0, 0, 0, 0, 0, size=m.r.uniform(1.05, 1.25) * (1 - 0.04 * ring), c=m.r.uniform(0.85, 1.15))


def banana(made={}):
    """One plantain that grows outward along x and bends up."""
    if not made:
        m = made[0] = Mesh("banana")
        t, a = np.linspace(0, 1, 13), np.linspace(0, TAU, 9)
        bend = 1.25 * t
        x, y = 0.105 * np.sin(bend) / 1.0 + 0.045 * t, -0.012 + 0.125 * (1 - np.cos(bend))
        r0 = np.interp(t, [0, 0.10, 0.22, 0.5, 0.85, 0.95, 1.0], [0.005, 0.006, 0.0135, 0.0165, 0.0130, 0.006, 0.004])
        edge = 1 + 0.07 * np.cos(a * 5)
        n = np.column_stack([-np.sin(bend), np.cos(bend)])
        v = np.stack([x[:, None] + n[:, :1] * r0[:, None] * np.cos(a) * edge, y[:, None] + n[:, 1:] * r0[:, None] * np.cos(a) * edge, r0[:, None] * np.sin(a) * edge], -1)
        c = np.array([(0.14, 0.17, 0.03) if s < 0.12 else (0.03, 0.02, 0.012) if s > 0.95 else (0.58, 0.40, 0.035) for s in t])[:, None] * np.ones((13, 9, 1))
        spots = np.random.default_rng(1).random((13, 9, 1)) < 0.10
        m.sheet("skin", v, None, np.where(spots, c * 0.45, c), True)
    return made[0]


@part("ShirtsHigh", "ShirtsHighNarrow")
def shirts_high(m, k):
    """Clothes shown one beside the other high on the wall, their fronts to the room. The rail is at y 0.80, back at z 0."""
    w = (1.2, 0.9)[k]
    m.tube("steel", [(-w / 2 + 0.01, 0.80, 0.09), (w / 2 - 0.01, 0.80, 0.09)], 0.009, 8, c=CHROME)
    for s in (-1, 1):
        m.bar("steel", (s * (w / 2 - 0.05), 0.80, 0), (s * (w / 2 - 0.05), 0.80, 0.09), 0.012, 0.012, 0.002, CHROME)
    n = (3, 2)[k]
    for i in range(n):
        kind = ("blouse", "shirt", "frock")[(i + k) % 3]
        name = f"cloth{m.r.randrange(8) * 8 + (2, 0, 5)[(i + k) % 3]}"
        m.put(garment(name, kind, 0.045)[0], (i - (n - 1) / 2) * 0.41, 0.809, 0.09, m.r.gauss(0, 0.05), size=(0.80 if kind != "frock" else 1.05, 0.95, 1))


@part("ShrineShelf")
def shrine(m, k):
    """A small shelf high on the wall with an oil lamp, flowers and a coloured bulb, as many shops have. No figures."""
    m.box("wood", -0.17, 0.0, 0.0, 0.17, 0.016, 0.20, 0.003), m.box("wood", -0.17, 0.016, 0.0, 0.17, 0.30, 0.010, 0.002), m.box("wood", -0.18, 0.30, 0.0, 0.18, 0.314, 0.21, 0.003)
    for s in (-1, 1):
        m.box("wood", s * 0.163 - 0.007, 0.016, 0.0, s * 0.163 + 0.007, 0.30, 0.19, 0.002)
        m.extrude("wood", [(0.0, -0.09), (0.012, -0.09), (0.17, 0.0), (0.0, 0.0)], s * 0.12 - 0.006, s * 0.12 + 0.006)
    with m.at(0, 0, 0.10):
        m.lathe("gold", [(0.032, 0.016), (0.032, 0.021), (0.012, 0.030), (0.007, 0.060), (0.012, 0.072), (0.037, 0.086), (0.040, 0.094), (0.034, 0.090), (0, 0.086)], 24)
        m.lathe("lamp_warm", [(0.004, 0.092), (0.007, 0.100), (0.004, 0.114), (0, 0.122)], 8)
    for s in (-1, 1):                                           # small clay lamps and jasmine
        with m.at(s * 0.10, 0.016, 0.13):
            m.lathe("matt", [(0.012, 0), (0.026, 0.012), (0.027, 0.017), (0.022, 0.013), (0, 0.008)], 16, (0.30, 0.09, 0.03))
        with m.at(s * 0.10, 0.016, 0.055):
            m.lathe("steel", [(0.018, 0), (0.012, 0.03), (0.020, 0.065), (0.017, 0.065), (0, 0.04)], 14, (0.6, 0.42, 0.16))
            for _ in range(16):
                a, q = m.r.uniform(0, TAU), m.r.uniform(0.004, 0.030)
                m.put(flower(m.r.random() < 0.7), q * math.cos(a), 0.075 + m.r.uniform(0, 0.03), q * math.sin(a), m.r.uniform(0, 6))
    m.lathe("matt", [(0.004, 0.31), (0.004, 0.33)], 6, WHITE)
    with m.at(0.13, 0.27, 0.16):
        m.lathe("lamp_green", [(0.004, 0.02), (0.014, 0.006), (0.016, -0.008), (0.010, -0.022), (0, -0.026)], 12)


def flower(white, made={}):
    if white not in made:
        m = made[white] = Mesh(f"flower {white}")
        m.ball("matt", 0.0085, (0.72, 0.72, 0.64) if white else (0.60, 0.25, 0.01), 7, 0.75, 4)
    return made[white]


@part("CalendarA", "CalendarB")
def calendar(m, k):
    name = ("calendar0", "calendar1")[k]
    h = 0.38 / SHEETS[name]["aspect"]
    v = [[(x, h * (1 - t), 0.004 + 0.012 * t ** 3 + 0.002 * math.sin(x * 14)) for x in np.linspace(-0.19, 0.19, 5)] for t in np.linspace(0, 1, 9)]
    uv = at(name, np.stack(np.meshgrid(np.linspace(0, 1, 5), np.linspace(0, 1, 9)), -1).reshape(-1, 2)).reshape(9, 5, 2)
    m.sheet("wares", v, uv, 1.0), m.box("steel", -0.192, h - 0.010, 0.002, 0.192, h + 0.008, 0.009, 0.002, CHROME), m.tube("steel", [(-0.02, h + 0.006, 0.005), (0, h + 0.025, 0.004), (0.02, h + 0.006, 0.005)], 0.0012, 5, c=CHROME)


@part("Clock")
def clock(m, k):
    """A round wall clock, its hands at 10 past 10."""
    r0 = 0.15
    with m.at(0, r0, 0, rx=math.pi / 2):
        m.lathe("satin", [(r0, 0), (r0, 0.026), (r0 - 0.006, 0.034), (r0 - 0.016, 0.030), (r0 - 0.018, 0.018)], 48, (0.05, 0.05, 0.055))
    a = np.linspace(0, TAU, 41)
    ring = np.stack([np.zeros((41, 3)) + (0, r0, 0.018), np.column_stack([(r0 - 0.017) * np.cos(a), r0 + (r0 - 0.017) * np.sin(a), np.full(41, 0.018)])])
    uv = at("clock", np.stack([np.full((41, 2), 0.5), np.column_stack([0.5 + 0.49 * np.cos(a), 0.5 - 0.49 * np.sin(a)])]).reshape(-1, 2)).reshape(2, 41, 2)
    m.grid("wares", ring, np.broadcast_to((0, 0, 1.0), ring.shape), uv, 1.0)
    for angle, long, wide in ((-math.radians(305), 0.070, 0.008), (-math.radians(62), 0.105, 0.006)):
        d = np.array([-math.sin(angle), math.cos(angle), 0])
        m.bar("matt", np.array([0, r0, 0.021]) - d * 0.018, np.array([0, r0, 0.021]) + d * long, wide, 0.0015, 0, BLACK, (0, 0, 1))


@part("Certificate", "NoticeCredit", "NoticeSmoking", "NoticeCards", "NoticePrices")
def notices(m, k):
    name = ("notice3", "notice0", "notice1", "notice5", "notice4")[k]
    w = (0.36, 0.30, 0.30, 0.30, 0.34)[k]
    h = w / SHEETS[name]["aspect"]
    if k == 0:                                                  # framed behind glass
        m.box("matt", -w / 2, 0, 0.002, w / 2, h, 0.010, 0, WHITE), m.picture(name, -w / 2 + 0.004, 0.004, w / 2 - 0.004, h - 0.004, 0.0105)
        for a in ((-w / 2 - 0.014, -0.014, w / 2 + 0.014, 0.004), (-w / 2 - 0.014, h - 0.004, w / 2 + 0.014, h + 0.014), (-w / 2 - 0.014, 0.004, -w / 2 + 0.004, h - 0.004), (w / 2 - 0.004, 0.004, w / 2 + 0.014, h - 0.004)):
            m.box("wood", a[0], a[1], 0, a[2], a[3], 0.020, 0.004)
    else:
        m.printed(-w / 2, 0, 0.0005, w / 2, h, 0.003, name, None, None, None, (0.6, 0.6, 0.6), 0.0004, "wares")
        for sx in (-1, 1):
            with m.at(sx * (w / 2 - 0.018), h - 0.018, 0.003, rx=math.pi / 2):
                m.lathe("steel", [(0.005, 0), (0.004, 0.002), (0, 0.003)], 8, CHROME)


@part("PosterFood", "PosterCare", "PosterTea", "PosterTyre", "MenuBoard", "SalonPrices")
def posters(m, k):
    name = ("poster0", "poster4", "poster2", "tyreposter", "menu", "salonprices")[k]
    w = (0.42, 0.42, 0.42, 0.42, 0.66, 0.60)[k]
    h = w / SHEETS[name]["aspect"]
    if k < 4:                                                   # paper, curled a little at its corners
        xs, ys = np.linspace(-1, 1, 7), np.linspace(-1, 1, 9)
        v = [[(x * w / 2, h / 2 + y * h / 2, 0.003 + 0.010 * max(0, abs(x) + abs(y) - 1.55) ** 1.5) for x in xs] for y in reversed(ys)]
        m.sheet("wares", v, at(name, np.stack(np.meshgrid((xs + 1) / 2, (ys + 1) / 2), -1).reshape(-1, 2)).reshape(9, 7, 2), 1.0)
    else:
        m.printed(-w / 2, 0, 0.002, w / 2, h, 0.020, name, None, None, None, (0.30, 0.02, 0.02) if k == 4 else (0.02, 0.03, 0.08), 0.003, "wares")


@part("CrossSign")
def cross(m, k):
    """The green cross of a pharmacy, lit from inside."""
    for a in ((-0.22, 0.14, 0.22, 0.30), (-0.08, 0.0, 0.08, 0.44)):
        m.box("satin", a[0], a[1], 0, a[2], a[3], 0.06, 0.008, WHITE)
    m.box("lamp_green", -0.205, 0.155, 0.058, 0.205, 0.285, 0.066, 0.004), m.box("lamp_green", -0.065, 0.015, 0.058, 0.065, 0.155, 0.066, 0.004), m.box("lamp_green", -0.065, 0.285, 0.058, 0.065, 0.425, 0.066, 0.004)


@part("FanWall")
def fan_wall(m, k):
    """A fan on a bracket. The bracket is at y 0.25."""
    m.box("satin", -0.055, 0.12, 0, 0.055, 0.36, 0.035, 0.008, WHITE), m.bar("satin", (0, 0.25, 0.03), (0, 0.28, 0.16), 0.05, 0.05, 0.010, WHITE)
    with m.at(0, 0.28, 0.17, rx=math.pi / 2 + 0.22):
        m.lathe("satin", [(0, -0.02), (0.05, -0.02), (0.065, 0.02), (0.065, 0.09), (0, 0.09)], 24, WHITE)
        cage(m, 0.20, 0.10), blades(m, 0.165, 0.155)


def cage(m, r0, y0):
    """The wire cage of a fan, about the y axis."""
    for i in range(52):
        a = i * TAU / 52
        c, s = math.cos(a), math.sin(a)
        m.tube("satin", [(0.045 * c, y0 - 0.005, 0.045 * s), (r0 * 0.7 * c, y0 + 0.004, r0 * 0.7 * s), (r0 * c, y0 + 0.045, r0 * s), (r0 * 0.72 * c, y0 + 0.095, r0 * 0.72 * s), (0.045 * c, y0 + 0.110, 0.045 * s)], 0.0011, 4, c=WHITE)
    a = np.linspace(0, TAU, 49)[:-1]
    m.tube("satin", np.column_stack([r0 * np.cos(a), np.full(48, y0 + 0.045), r0 * np.sin(a)]), 0.006, 7, True, WHITE)
    with m.at(0, y0 + 0.108, 0):
        m.lathe("satin", [(0.048, 0), (0.046, 0.006), (0, 0.010)], 24, BLUE)


def blades(m, r0, y0, n=3, tone=(0.20, 0.36, 0.48)):
    for i in range(n):
        with m.at(0, y0, 0, ry=i * TAU / n):
            q, s = np.linspace(0, 1, 7), np.linspace(-1, 1, 5)
            half = r0 * np.interp(q, [0, 0.2, 0.6, 0.9, 1], [0.12, 0.30, 0.46, 0.40, 0.18])
            v = np.stack([np.repeat((0.03 + (r0 - 0.03) * q)[:, None], 5, 1), 0.016 * s * np.ones((7, 1)), half[:, None] * s], -1)
            m.sheet("satin", v, None, tone), m.sheet("satin", v - (0, 0.0012, 0), None, tone, True)
    m.lathe("satin", [(0.032, y0 - 0.02), (0.032, y0 + 0.015), (0, y0 + 0.022)], 18, tone)


@part("FanStand")
def fan_stand(m, k):
    m.lathe("satin", [(0.19, 0), (0.19, 0.018), (0.16, 0.035), (0.04, 0.05), (0.022, 0.06), (0.022, 0.62), (0.014, 0.63), (0.014, 1.08), (0, 1.08)], 34, DARK)
    with m.at(0, 1.12, -0.05, rx=math.pi / 2 - 0.10):
        m.lathe("satin", [(0, -0.05), (0.05, -0.05), (0.065, 0.0), (0.065, 0.09), (0, 0.09)], 24, DARK), cage(m, 0.215, 0.10), blades(m, 0.18, 0.155, 4, (0.05, 0.05, 0.055))


@part("CeilingFan")
def fan_ceiling(m, k):
    """The ordinary ceiling fan: three long blades, 0.32 m below the ceiling."""
    tone = (0.42, 0.36, 0.26)
    m.lathe("satin", [(0.014, -0.02), (0.050, -0.012), (0.056, 0)], 20, tone), m.tube("satin", [(0, 0, 0), (0, -0.22, 0)], 0.011, 10, c=tone)
    m.lathe("satin", [(0, -0.345), (0.05, -0.342), (0.098, -0.325), (0.105, -0.300), (0.105, -0.265), (0.085, -0.235), (0.03, -0.215), (0.02, -0.19), (0.012, -0.19)], 36, tone), m.lathe("steel", [(0.106, -0.290), (0.108, -0.283), (0.106, -0.276)], 36, CHROME)
    for i in range(3):
        with m.at(0, -0.295, 0, ry=i * TAU / 3):
            m.bar("steel", (0.09, 0, 0), (0.20, 0.004, 0), 0.034, 0.004, 0.001, (0.4, 0.4, 0.4), (0, 1, 0))
            q = np.linspace(0, 1, 9)
            half = np.interp(q, [0, 0.06, 0.8, 0.97, 1.0], [0.050, 0.062, 0.070, 0.060, 0.040])
            s = np.linspace(-1, 1, 5)
            v = np.stack([np.repeat((0.17 + 0.43 * q)[:, None], 5, 1), 0.006 + 0.012 * s * np.ones((9, 1)) - 0.004 * s ** 2, half[:, None] * s], -1)
            m.sheet("satin", v, None, tone, False), m.sheet("satin", v - (0, 0.0016, 0), None, tone, True)


@part("LampTube", "LampLed", "LampBulb")
def lamps(m, k):
    """Ceiling lamps: a tube in its batten along x, a round LED plate, a bulb on a wire."""
    if k == 0:
        m.box("satin", -0.61, -0.045, -0.022, 0.61, 0, 0.022, 0.004, WHITE)
        for s in (-1, 1):
            m.box("satin", s * 0.602 - 0.012, -0.085, -0.014, s * 0.602 + 0.012, -0.045, 0.014, 0.004, WHITE)
        with m.at(0, -0.072, 0, rz=math.pi / 2):
            m.lathe("lamp", [(0.0125, -0.585), (0.0125, 0.585)], 14)
            for s in (-1, 1):
                m.lathe("steel", [(0, s * 0.594), (0.0128, s * 0.594), (0.0128, s * 0.574)][::s], 14, CHROME)
    elif k == 1:
        m.lathe("satin", [(0.105, -0.026), (0.120, -0.024), (0.124, -0.010), (0.120, 0)], 40, WHITE), m.lathe("lamp", [(0, -0.030), (0.09, -0.029), (0.106, -0.025)], 36)
    else:
        m.tube("matt", [(0, 0, 0), (0.004, -0.16, 0), (0, -0.30, 0)], 0.003, 6, c=BLACK), m.lathe("satin", [(0.014, -0.355), (0.019, -0.35), (0.019, -0.31), (0.008, -0.295)], 16, WHITE)
        m.lathe("lamp", [(0, -0.470), (0.020, -0.466), (0.034, -0.448), (0.038, -0.425), (0.030, -0.395), (0.016, -0.370), (0.014, -0.355)], 20)


@part("Bucket")
def bucket_(m, k):
    bucket(m, BLUE)


@part("Dustbin")
def dustbin(m, k):
    m.lathe("satin", [(0, 0.01), (0.105, 0.01), (0.11, 0), (0.135, 0.30), (0.142, 0.305), (0.142, 0.318), (0.130, 0.318), (0.108, 0.02), (0, 0.02)], 32, (0.03, 0.10, 0.05))
    m.cushion("satin", -0.10, 0.10, -0.10, 0.10, 0.27, 0.10, (0.35, 0.35, 0.36), power=2.6, n=6)


@part("Broom")
def broom(m, k):
    """A soft broom and an ekel broom leaning in a corner. The wall is at z 0 behind them."""
    with m.at(-0.07, 0, 0.17, rx=-0.105):
        m.tube("satin", [(0, 0.13, 0), (0, 1.32, 0)], 0.0115, 9, c=(0.42, 0.04, 0.04)), m.box("satin", -0.13, 0.10, -0.02, 0.13, 0.145, 0.02, 0.006, BLUE)
        for i in range(170):
            x, z = m.r.uniform(-0.125, 0.125), m.r.uniform(-0.015, 0.015)
            m.bar("matt", (x, 0.105, z), (x * 1.18 + m.r.uniform(-0.006, 0.006), 0.012 + m.r.uniform(0, 0.012), z * 2.0), 0.0022, 0.0022, 0, m.r.choice([BLUE, BLACK, (0.10, 0.20, 0.45)]))
    with m.at(0.13, 0, 0.20, rx=-0.14):
        for i in range(110):
            a, q = m.r.uniform(0, TAU), m.r.uniform(0, 1) ** 0.5
            foot = np.array([0.085 * q * math.cos(a), 0.01 + m.r.uniform(0, 0.03), 0.05 * q * math.sin(a)])
            m.bar("matt", foot, (0.020 * q * math.cos(a), 0.82 + m.r.uniform(-0.05, 0.12), 0.020 * q * math.sin(a)), 0.0026, 0.0026, 0, shade((0.24, 0.15, 0.06), m.r.uniform(0.7, 1.4)))
        for y in (0.52, 0.70):
            m.lathe("matt", [(0.034 - 0.02 * (y - 0.5), y - 0.012), (0.037 - 0.02 * (y - 0.5), y), (0.034 - 0.02 * (y - 0.5), y + 0.012)], 14, (0.45, 0.38, 0.22))


@part("TowelRail")
def towels(m, k):
    """Towels over a rail on the wall."""
    m.tube("steel", [(-0.30, 0.42, 0.06), (0.30, 0.42, 0.06)], 0.008, 8, c=CHROME)
    for s in (-1, 1):
        m.bar("steel", (s * 0.28, 0.42, 0), (s * 0.28, 0.42, 0.06), 0.014, 0.014, 0.003, CHROME)
    for i, name in enumerate(("cloth6", "cloth14")):
        t, x = np.linspace(-1, 1, 25), np.linspace(-0.125, 0.125, 9)
        y = 0.43 - 0.40 * np.abs(t) ** 1.0 * np.where(t > 0, 1, 0.8)
        z = 0.06 + 0.014 * np.tanh(t * 9) + 0.0
        v = np.stack([np.broadcast_to(x + (i - 0.5) * 0.28, (25, 9)), np.repeat(y[:, None], 9, 1), z[:, None] + 0.004 * np.sin(x * 60 + i) * np.abs(t)[:, None]], -1)
        uv = at(name, np.stack(np.meshgrid(np.linspace(0.2, 0.7, 9), np.abs(t)), -1).reshape(-1, 2)).reshape(25, 9, 2)
        m.sheet("cloth", v, uv, 1.0), m.sheet("cloth", v, uv, 0.8, True)


@part("EmptyBottles")
def empties(m, k):
    """A crate for returned bottles."""
    m.put(scan("plastic_crate_02")[0], 0, 0, 0, c=(1.1, 0.30, 0.22))
    for i in range(6):
        for j in range(4):
            if m.r.random() > 0.15:
                m.put(drink((0, 2, 4)[(i + j) % 3])[0], -0.19 + i * 0.076, 0.02, -0.12 + j * 0.080, m.r.uniform(0, 6))
