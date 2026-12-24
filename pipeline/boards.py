"""Real shop boards and buildings along the main roads, as read from street photos.

The photos are from KartaView (CC BY-SA 4.0) and are not part of this repository. What was read from them is in
street/readings.json: for each photo where the camera stood and which way it drove, for each board its place in the
photo, its colours and its words, for each building its floors, use and colour. Here every board and building gets its
place in the world, and the boards are drawn again from that description.
"""
import json
import math
from pathlib import Path

import numpy as np
import shapely
from PIL import Image, ImageDraw

from buildings import HOUSE, OFFICE, SCHOOL, SHED, SHOP, SIDES, TEMPLE, WAREHOUSE, corners, u01
from config import WORK
from words import FOOD, NAMES, SI, TRADES

READINGS = Path(__file__).parent / "street" / "readings.json"
WIDE = 1280                               # the readings count in a photo scaled to this width
# For each drive: the focal length in those dots, the row of the horizon, and how far the camera was turned to the right, in degrees.
CAMERAS = {"973": (1550, 235, 0.0), "981": (1550, 235, 0.0), "145": (1550, 235, 0.0), "741": (1550, 330, 0.0),
           "809": (1550, 235, 0.0), "345": (1550, 235, 0.0), "341": (1550, 235, 0.0)}
CAMERA_HEIGHT = 1.35
LANE = 1.9                                # from the middle of the road to a car that drives on it
ON_WALL, HANGING, POSTS, POLE, STANDEE, TOTEM = range(6)
# For each type: how it stands, and the least and most height of the board in metres.
TYPES = {"fascia": (ON_WALL, 0.55, 1.7), "wall": (ON_WALL, 0.3, 3.0), "banner": (ON_WALL, 0.4, 2.4), "hanging": (HANGING, 0.4, 3.2),
         "billboard": (POSTS, 0.9, 7.0), "pole": (POLE, 0.3, 2.2), "standee": (STANDEE, 0.5, 1.5), "totem": (TOTEM, 1.6, 8.0)}
FRONTS = ["shutters", "glass", "open", "wall", "gate", "louvres"]          # the game reads their number, counted from 1
USES = {"shop": SHOP, "market": SHOP, "office": OFFICE, "bank": OFFICE, "house": HOUSE, "school": SCHOOL, "temple": TEMPLE,
        "warehouse": WAREHOUSE, "shed": SHED}


class Ground:
    """Finds what a photo looked at: a ray from the camera to the first building beside the road."""

    def __init__(self, roads, houses):
        self.roads = [r for r in roads if r.rank >= 3]
        self.lines = shapely.STRtree([r.line for r in self.roads])
        self.houses = houses
        self.owner, boxes = [], []
        for i, b in enumerate(houses):
            for r in b["rects"]:
                self.owner.append(i)
                boxes.append(shapely.Polygon(corners(r, b["angle"])))
        self.boxes = shapely.STRtree(boxes)

    def camera(self, photo):
        """Where the camera stood, moved into its lane: the position across the road is the least sure thing in the data."""
        p, ahead = np.array([photo["x"], photo["z"]]), np.array([math.sin(photo["dir"]), -math.cos(photo["dir"])])
        best = None
        for i in self.lines.query(shapely.Point(p).buffer(14)):
            r = self.roads[i]
            s = r.line.project(shapely.Point(p))
            a, b = r.line.interpolate(max(s - 2, 0)), r.line.interpolate(min(s + 2, r.line.length))
            t = np.array([b.x - a.x, b.y - a.y])
            t /= max(np.hypot(*t), 1e-6)
            if abs(t @ ahead) < 0.8:
                continue
            q = r.line.interpolate(s)
            d = math.hypot(q.x - p[0], q.y - p[1])
            if best is None or d < best[0]:
                best = (d, np.array([q.x, q.y]), t * np.sign(t @ ahead), r.width)
        if best is None:
            return p, ahead, 7.0
        _, q, t, width = best
        return q + np.array([t[1], -t[0]]) * min(LANE, width / 4), t, width

    def look(self, photo, px):
        """Returns the camera, the direction of the road, the direction looked in, and the first building on that ray, with its distance."""
        focal, _, turned = CAMERAS[photo["drive"]]
        at, ahead, width = self.camera(photo)
        a = math.atan((px - WIDE / 2) / focal) + math.radians(turned)
        right = np.array([-ahead[1], ahead[0]])
        ray = ahead * math.cos(a) + right * math.sin(a)
        line = shapely.LineString([at + ray * 2, at + ray * 90])
        hit, near = None, 90.0
        for i in self.boxes.query(line, predicate="intersects"):
            d = shapely.Point(at).distance(self.boxes.geometries[i].intersection(line))
            if d < near:
                hit, near = self.owner[i], d
        return at, ahead, ray, a, width, hit, near


def readings():
    return json.loads(READINGS.read_text())


def fix_buildings(roads, houses):
    """Give the houses along the photographed roads the floors, use and colour they have on the photos."""
    data, ground = readings(), Ground(roads, houses)
    seen = {}
    for r in data["buildings"]:
        if r["use"] not in USES and r["use"] != "unfinished":
            continue
        *_, hit, near = ground.look(data["photos"][r["photo"]], np.clip(sum(r["px"]) / 2, 0, WIDE))
        if hit is not None and houses[hit]["gap"] < 16 and (hit not in seen or near < seen[hit][0]):
            seen[hit] = (near, r)
    for i, (_, r) in seen.items():
        b = houses[i]
        b["seen"] = dict(kind=USES.get(r["use"], SHOP), floors=int(np.clip(r["floors"] or 1, 1, 7)), wall=r["wall"], roof=r["roof"],
                         front=r["front"], state=r["state"], unfinished=r["use"] == "unfinished")
    return len(seen)


def against_wall(b, spot, look, wide, stands):
    """Move a board to the wall it belongs to: flat on it, or on a bracket at the front."""
    x, z, half_x, half_z = b["rects"][0]
    c, s = math.cos(b["angle"]), math.sin(b["angle"])
    walls = [(np.array([c * u - s * v, s * u + c * v]), (half_x, half_z)[k % 2 == 0], (half_z, half_x)[k % 2 == 0]) for k, (u, v) in enumerate(SIDES)]
    out, reach, half = walls[b["side"]] if stands == HANGING else max(walls, key=lambda q: q[0] @ look)
    along = np.array([-out[1], out[0]])
    centre = np.array([x, z])
    if stands == HANGING:
        wide = min(wide, 1.5)
        t = float(np.clip((spot - centre) @ along, -half, half))
        spot = centre + out * (reach + 0.22 + wide / 2) + along * t
        across = np.array([-look[1], look[0]])                 # what lies to the right for someone who reads the board is the other way round
        return spot, look, wide, 1 if across @ out > 0 else -1
    wide = min(wide, half * 2)
    t = float(np.clip((spot - centre) @ along, -(half - wide / 2), half - wide / 2))
    return centre + out * (reach + 0.10) + along * t, out, wide, 0


def place(roads, houses, add_sign):
    """Boards that hang flat over a shop go to their building's list of names. Returns rows for all others:
    x, z, height of the lower edge over the ground, direction it faces, width, height, sign, how it stands,
    and for a board on a bracket the side its wall is on (1 or -1)."""
    data, ground = readings(), Ground(roads, houses)
    rows, on_shops = [], 0
    for k, r in enumerate(data["boards"]):
        stands, low, high = TYPES[r["type"]]
        photo = data["photos"][r["photo"]]
        focal, horizon, _ = CAMERAS[photo["drive"]]
        at, ahead, ray, turn, width, hit, near = ground.look(photo, sum(r["px"]) / 2)
        right = np.array([-ahead[1], ahead[0]])
        across = 1 if r["side"] == "R" else -1
        kerb = width / 2 + across * min(LANE, width / 4)             # from the car to the edge of the road on that side
        if stands in (POLE, STANDEE, TOTEM, POSTS) or hit is None:
            beside = kerb + {POLE: 0.7, STANDEE: 1.0, TOTEM: 2.4, POSTS: 3.0}.get(stands, 3.5)
            if turn * across < math.radians(1.2):
                continue                                             # straight ahead: there is no telling how far away it is
            along = min(beside / math.tan(abs(turn)), 80.0)
            distance = along
            if hit is not None and near * math.cos(turn) < along:    # a house is in front of that place, so it stands before the house
                distance = max(near * math.cos(turn) - 0.8, 3.0)
            spot = at + ahead * distance + right * (math.tan(turn) * distance)
        else:
            distance = near * math.cos(turn)
            spot = at + ray * near
        tall = float(np.clip(distance * (r["py"][1] - r["py"][0]) / focal, low, high))
        aspect = float(np.clip(r["aspect"] or 1.5, 0.12, 9.0))
        foot = CAMERA_HEIGHT + distance * (horizon - r["py"][1]) / focal
        sign = add_sign(k, r, tall * aspect, tall)
        if hit is not None and r["type"] == "fascia" and houses[hit]["gap"] < 16:
            houses[hit].setdefault("boards", []).append((float(spot[0]), float(spot[1]), sign, r["name"]))
            on_shops += 1
            continue
        look = -ahead if r["faces"] == "road_ahead" or stands == HANGING else -across * right
        wide, wall = tall * aspect, 0
        if hit is not None and stands in (ON_WALL, HANGING):
            spot, look, wide, wall = against_wall(houses[hit], spot, look, wide, stands)
            tall = wide / aspect
        elif stands in (ON_WALL, HANGING):                           # the map has no house there, so it needs feet of its own
            stands = POSTS
        lowest = 2.1 if stands in (HANGING, POLE) else 0.4
        foot = {STANDEE: 0.12, TOTEM: 0.4}.get(stands, float(np.clip(foot, lowest, 14.0)))
        rows.append((float(spot[0]), float(spot[1]), foot, math.atan2(look[0], -look[1]), wide, tall, sign, stands, wall))
    return rows, on_shops


# ---------------------------------------------------------------------------------------------------------------- drawing

LATIN_STYLE = {"heavy": [("ArchivoBlack-Regular.ttf", None), ("Montserrat_wght.ttf", 900), ("Poppins-Bold.ttf", None)],
               "sans": [("Rubik_wght.ttf", 600), ("Poppins-SemiBold.ttf", None), ("Montserrat_wght.ttf", 650)],
               "narrow": [("BebasNeue-Regular.ttf", None), ("Oswald_wght.ttf", 600), ("Anton-Regular.ttf", None)],
               "serif": [("AbhayaLibre-ExtraBold.ttf", None)], "script": [("Lobster-Regular.ttf", None), ("Pacifico-Regular.ttf", None)],
               "hand": [("Pacifico-Regular.ttf", None)]}
SINHALA_STYLE = {"heavy": [("GemunuLibre_wght.ttf", 800), ("Yaldevi_wght.ttf", 700)], "sans": [("NotoSansSinhala_wdth_wght.ttf", None)],
                 "narrow": [("StickNoBills_wght.ttf", 700)], "serif": [("AbhayaLibre-ExtraBold.ttf", None)],
                 "script": [("GemunuLibre_wght.ttf", 600)], "hand": [("StickNoBills_wght.ttf", 600)]}
# Words in a description of a picture, and the scanned objects that can stand for it.
PICTURES = [(("bread", "bake", "bun", "cake"), ["croissant", "hamburger_buns", "carrot_cake", "strawberry_chocolate_cake"]),
            (("burger", "food", "noodle", "snack", "plate", "soup", "rice"), ["hamburger_buns", "croissant", "tea_set_01", "pot_enamel_01"]),
            (("fruit", "juice", "orange"), ["food_apple_01", "food_pomegranate_01", "bananas", "food_lime_01"]),
            (("tyre", "wheel"), ["old_tyre"]), (("gas", "cylinder"), ["small_lpg_tank"]), (("paint", "tins"), ["spray_paint_bottles", "oil_tin"]),
            (("tool", "drill", "spanner", "power"), ["Drill_01", "combination_wrench", "handsaw_wood", "screwdriver"]),
            (("applianc", "electric", "goods"), ["television_02", "ceiling_fan", "boombox"]), (("milk", "bottle"), ["plastic_bottle_gallon"]),
            (("laptop", "computer"), ["classic_laptop"]), (("book", "teacher"), ["book_encyclopedia_set_01", "stationery_supplies"])]


def rgb(code, other="#8a8a86"):
    code = code if isinstance(code, str) and len(code) == 7 else other
    return tuple(int(code[i:i + 2], 16) for i in (1, 3, 5))


def size_of(metres, readable):
    """Dots for a board: enough to read it from the pavement, fewer when there is nothing to read."""
    w, h = metres
    k = min(190 if readable else 64, 1000 / max(w, h), math.sqrt((260_000 if readable else 30_000) / (w * h)))
    return max(40, int(w * k) // 4 * 4), max(40, int(h * k) // 4 * 4)


def draw(r, k, metres, font, is_sinhala):
    """Draw board number k again from its description."""
    big = 2                                                            # drawn at twice the size, so slanted edges are smooth
    w, h = (v * big for v in size_of(metres, bool(r["text"])))
    base = rgb(r["bg"], "#dddcd6")
    im = Image.new("RGB", (w, h), base)
    if u01(k, 31) < 0.55:                                              # printed sheets are rarely one flat colour
        deep = tuple(int(c * 0.80) for c in base)
        ramp = Image.linear_gradient("L").resize((w, h))
        im = Image.composite(Image.new("RGB", (w, h), deep), im, ramp if u01(k, 32) < 0.6 else ramp.transpose(Image.ROTATE_180))
    d = ImageDraw.Draw(im)
    for e in r["extra"]:
        if e.get("shape") != "picture":
            shape(d, e, w, h)
    lines = r["text"] or stand_in(r, k, w, h, base, is_sinhala)
    shown = False
    for e in r["extra"]:
        if e.get("shape") == "picture" and not shown:
            shown = picture(im, str(e.get("what") or ""), str(e.get("where") or ""), lines, w, h, u01(k, 5))
    if r["type"] != "standee":
        lines = lines + fill_gaps(im, r, k, lines, w, h, base, shown)
    for t in lines:
        under = im.getpixel((int(np.clip(t["at"][0], 0.03, 0.97) * w), int(np.clip(t["at"][1], 0.04, 0.96) * h)))
        if max(abs(a - b) for a, b in zip(under, rgb(t["color"], "#1c1c1c"))) < 60:       # misjudged in the evening light: nobody paints this
            t = {**t, "color": ink_on(under, k)}
        line(d, t, lines, w, h, k, font, is_sinhala)
    return aged(im.resize((w // big, h // big), Image.LANCZOS), r, k)


def ink_on(base, k, extra=()):
    """A colour that can be read on this one. Boards here like yellow and white on dark colours, red and blue on pale ones."""
    light = base[0] * 0.3 + base[1] * 0.59 + base[2] * 0.11
    for e in extra:
        c = rgb(e.get("color"), "#8a8a86")
        if e.get("shape") != "picture" and abs(c[0] * 0.3 + c[1] * 0.59 + c[2] * 0.11 - light) > 90:
            return "#%02x%02x%02x" % c
    return (["#ffffff", "#ffe23a", "#ffffff", "#ffd21c"] if light < 125 else ["#b3131b", "#12357a", "#151515", "#0c5a33"])[int(u01(k, 33) * 4)]


def stand_in(r, k, w, h, base, is_sinhala):
    """Words for a board that is only a blur on the photo: its trade, in both languages, or a made-up brand if it advertises something."""
    main = ink_on(base, k, r["extra"])
    if r["kind"] == "advert" and u01(k, 34) < 0.6:
        n, (en, si, _, _) = int(u01(k, 35) * len(NAMES)), FOOD[int(u01(k, 36) * len(FOOD))]
        first, second = (NAMES[n], si) if u01(k, 37) < 0.5 else (SI[n], en)
    else:
        options, _, _ = TRADES.get(r["kind"], TRADES["other"])
        en, si = options[int(u01(k, 35) * len(options))]
        first, second = (si, en) if u01(k, 37) < 0.6 else (en, si)
    if h > w * 2.6:                                                    # one narrow column, read from below
        return [dict(t=first, color=main, size=0.62 * w / h, at=[0.5, 0.5], style="heavy")]
    y = 0.36 if w > h else 0.3
    return [dict(t=first, color=main, size=0.40 if w > h * 2 else 0.24, at=[0.5, y], style="heavy"),
            dict(t=second, color=ink_on(base, k + 7), size=0.22 if w > h * 2 else 0.13, at=[0.5, y + 0.36 if w > h else y + 0.22], style="sans")]


def fill_gaps(im, r, k, lines, w, h, base, shown):
    """Boards here are full: where a large part of one would stay empty, show a thing the shop sells or small print about its trade."""
    _, small, things = TRADES.get(r["kind"], TRADES["other"])
    used = sorted((max(0.0, t["at"][1] - t["size"] * 0.6), min(1.0, t["at"][1] + t["size"] * 0.6)) for t in lines)
    edge, gap = 0.03, (0.0, 0.0)
    for a, b in used + [(0.97, 1.0)]:
        if a - edge > gap[1] - gap[0]:
            gap = (edge, a)
        edge = max(edge, b)
    size = gap[1] - gap[0]
    if size * h < 26 or size < 0.2:
        return []
    middle = (gap[0] + gap[1]) / 2
    if things and not shown and size * h > w * 0.16 and u01(k, 41) < 0.75:
        art = cut_out(things[int(u01(k, 42) * len(things))], w * 0.7, size * h * 0.85)
        if art:
            im.paste(art, (int((w - art.width) / 2), int(middle * h - art.height / 2)), art)
            return []
    if shown or not small:
        return []
    rows = 1 if size < 0.3 else 2
    under = im.getpixel((int(w * 0.5), int(middle * h)))
    first = int(u01(k, 43) * len(small))
    return [dict(t=small[(first + i) % len(small)], color=ink_on(under, k + 3), size=min(0.09, size * 0.24), at=[0.5, middle + (i - (rows - 1) / 2) * size * 0.4],
                 style="sans") for i in range(min(rows, len(small)))]


def cut_out(name, w, h):
    file = WORK / "goods" / f"{name}.png"
    if not file.exists() or w < 8 or h < 8:
        return None
    art = Image.open(file).convert("RGBA")
    art = art.crop(art.getchannel("A").getbbox() or (0, 0, *art.size))
    s = min(w / art.width, h / art.height)
    return art.resize((max(1, int(art.width * s)), max(1, int(art.height * s))), Image.LANCZOS)


def shape(d, e, w, h):
    kind, where, size = e.get("shape"), str(e.get("where") or ""), float(e.get("size") or 0.25)
    color = rgb(e.get("color"), "#f4f4f0")
    if kind == "band":
        box = {"top": (0, 0, w, h * size), "bottom": (0, h * (1 - size), w, h), "left": (0, 0, w * size, h), "right": (w * (1 - size), 0, w, h)}
        d.rectangle(box.get(where, (0, h * (0.5 - size / 2), w, h * (0.5 + size / 2))), fill=color)
    elif kind == "frame":
        t = max(3, int(min(w, h) * min(size, 0.06)))
        d.rectangle((t // 2, t // 2, w - t // 2, h - t // 2), outline=color, width=t)
    elif kind == "circle":
        q = min(w, h) * float(np.clip(size, 0.12, 0.9)) / 2
        x = {"left": 0.18 * w, "right": 0.82 * w}.get(where, 0.5 * w)
        y = {"top": 0.22 * h, "bottom": 0.8 * h}.get(where, 0.5 * h)
        d.ellipse((x - q, y - q, x + q, y + q), fill=color)
    elif kind == "slant":
        s = h * 0.35
        x = w * size
        points = {"right": [(w - x + s / 2, 0), (w, 0), (w, h), (w - x - s / 2, h)], "top": [(0, 0), (w, 0), (w, h * size * 0.8), (0, h * size * 1.1)],
                  "bottom": [(0, h * (1 - size * 0.8)), (w, h * (1 - size * 1.1)), (w, h), (0, h)]}
        d.polygon(points.get(where, [(0, 0), (x + s / 2, 0), (x - s / 2, h), (0, h)]), fill=color)


def picture(im, what, where, lines, w, h, roll):
    """A scanned object in place of a photo on the board, where it covers no words. Faces and people are left out. Returns whether one fitted."""
    things = next((things for words, things in PICTURES if any(q in what.lower() for q in words)), None)
    if not things:
        return False
    q = min(w * 0.42, h * 0.62)
    art = cut_out(things[int(roll * len(things))], q, q)
    if not art:
        return False
    taken = []
    for t in lines:
        half = min(0.5, len(t["t"]) * t["size"] * h * 0.32 / w)
        taken.append(((t["at"][0] - half) * w, (t["at"][1] - t["size"] * 0.55) * h, (t["at"][0] + half) * w, (t["at"][1] + t["size"] * 0.55) * h))
    places = {"left": (0.04, 0.5), "right": (0.96, 0.5), "top": (0.5, 0.05), "bottom": (0.5, 0.95), "middle": (0.5, 0.5)}
    corners_ = [(1.0, 0.95), (0.0, 0.95), (1.0, 0.05), (0.0, 0.05)]
    for u, v in ([places[where]] if where in places else []) + [places["right"], places["bottom"], places["left"], places["middle"]] + corners_:
        x, y = u * (w - art.width), v * (h - art.height)
        if not any(x < c and x + art.width > a and y < d and y + art.height > b for a, b, c, d in taken):
            im.paste(art, (int(x), int(y)), art)
            return True
    return False


def line(d, t, others, w, h, k, font, is_sinhala):
    styles = SINHALA_STYLE if is_sinhala(t["t"]) else LATIN_STYLE
    options = styles.get(t.get("style"), styles["sans"])
    spec = options[int(u01(k, 3) * len(options))]
    at = t.get("at") or [0.5, 0.5]
    x, y = float(np.clip(at[0], 0.03, 0.97)) * w, float(np.clip(at[1], 0.04, 0.96)) * h
    want = max(9.0, float(t.get("size") or 0.2) * h)
    upright = h > w * 1.6 and want * len(t["t"]) * 0.5 > w * 1.6 and len(t["t"]) > 3
    room = (2 * min(y, h - y) if upright else 2 * min(x, w - x)) * 0.97
    room = max(room, (h if upright else w) * 0.3)
    for o in others:                                                   # words side by side share the width
        level = abs(o["at"][1] - at[1]) * h < (o["size"] + t["size"]) * h * 0.45
        if o is not t and not upright and level and abs(o["at"][0] - at[0]) > 0.08:
            room = min(room, abs(o["at"][0] - at[0]) * w * 0.94)
    f = font(spec, int(want * 1.36))
    box = d.textbbox((0, 0), t["t"], font=f, anchor="mm")
    long, tall = box[2] - box[0], box[3] - box[1]
    squeeze = min(1.0, room / max(long, 1), want * 1.25 / max(tall, 1))
    if squeeze < 1.0:
        f = font(spec, max(9, int(want * 1.36 * squeeze)))
    color = rgb(t.get("color"), "#1c1c1c")
    if not upright:
        d.text((x, y), t["t"], font=f, fill=color, anchor="mm")
        return
    box = d.textbbox((0, 0), t["t"], font=f, anchor="mm")
    strip = Image.new("L", (box[2] - box[0] + 8, box[3] - box[1] + 8))
    ImageDraw.Draw(strip).text((4 - box[0], 4 - box[1]), t["t"], font=f, fill=255, anchor="mm")
    strip = strip.rotate(90, expand=True)
    d.bitmap((x - strip.width / 2, y - strip.height / 2), strip, fill=color)


def aged(im, r, k):
    """Sun, rain and dust: a faded, slightly uneven print with streaks from the upper edge and the seams of its sheets."""
    w, h = im.size
    rng = np.random.default_rng(k + 11)
    a = np.asarray(im, np.float32) / 255.0
    old = 0.25 + 0.75 * rng.random() ** 1.5
    if r["type"] == "billboard":
        old *= 0.6
    grey = a.mean(2, keepdims=True)
    a = a + (grey * 0.6 + 0.32 - a) * 0.16 * old
    streak = Image.fromarray((rng.random((1, max(4, w // 5))) * 255).astype(np.uint8)).resize((w, h), Image.BICUBIC)
    streak = np.asarray(streak, np.float32) / 255.0
    fall = np.exp(-np.linspace(0, 5, h))[:, None]
    blot = Image.fromarray((rng.random((max(2, h // 30), max(2, w // 30))) * 255).astype(np.uint8)).resize((w, h), Image.BICUBIC)
    blot = np.asarray(blot, np.float32) / 255.0
    dirt = np.clip((streak - 0.55) * 2.2, 0, 1) * fall * 0.5 + np.clip(blot - 0.62, 0, 1) * 0.5
    a = a * (1 - dirt[..., None] * old * (0.30, 0.36, 0.44))
    if w > h * 1.4 and rng.random() < 0.6:                              # sheets side by side
        n = int(np.clip(round(w / h), 2, 6))
        for i in range(1, n):
            a[:, w * i // n] *= 0.82
    a[0] *= 0.7
    a[-1] *= 0.6
    a[:, 0] *= 0.7
    a[:, -1] *= 0.7
    return Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8))


def pack(sizes, page=2048, edge=2):
    """Lay boards on square pages in rows, tallest first. Returns page, x, y for each."""
    out, pages, x, y, row = [None] * len(sizes), 0, 0, 0, 0
    for i in sorted(range(len(sizes)), key=lambda i: (-sizes[i][1], -sizes[i][0])):
        w, h = sizes[i][0] + edge * 2, sizes[i][1] + edge * 2
        if x + w > page:
            x, y, row = 0, y + row, 0
        if y + h > page:
            pages, x, y, row = pages + 1, 0, 0, 0
        out[i] = (pages, x + edge, y + edge)
        x, row = x + w, max(row, h)
    return out, pages + 1
