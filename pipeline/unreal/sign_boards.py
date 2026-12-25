"""Draw the board of one shop as a sign maker in the suburbs of Colombo would lay it out.

render(board, key, per_metre) takes the `board` part of a storefront (docs/storefronts.md) and returns the pictures of it at its final size.
"""
import math
import random
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sign_paint as sp
from sign_paint import Board, Words, bright, mix, ramp, rgb

WEATHER = None
SEPARATORS = ["  •  ", "  |  ", ",  ", "  /  ", "    "]


def weather():
    global WEATHER
    if WEATHER is None:
        WEATHER = sp.Weather()
    return WEATHER


def contrast(c, against):
    """The colour itself when it can be read there, or else white or near black."""
    if abs(bright(c) - bright(against)) > 0.28:
        return c
    return (255, 255, 255) if bright(against) < 0.5 else (22, 22, 24)


def rows(b, box, items, rng, centre=True):
    """Stack lines of text in a box. items: (text, share of the height, look, font number, how to write it)."""
    x0, y0, x1, y1 = box
    total = sum(i[1] for i in items)
    gap = (y1 - y0) * (0.09 if len(items) > 1 else 0)
    room = (y1 - y0) - gap * (len(items) - 1)
    done = []
    for text, share, look, k, how in items:
        out = max([how[q][1] for q in ("outline", "outline2") if how.get(q)] + [0])
        low = out + max(how["shade"][2] if how.get("shade") else 0, 0)
        words = Words(text, sp.pick_font(text, look, k), (x1 - x0) * 0.985 - 2 * low, room * share / total - out - low)
        done.append((words, how, out, low))
    used = sum(w.h + out + low for w, _, out, low in done)
    spare = (y1 - y0) - used
    step = min(spare / (len(done) + 1), (y1 - y0) * 0.16)
    y = y0 + (spare - step * (len(done) - 1)) / 2
    for words, how, out, low in done:
        x = x0 + ((x1 - x0) - words.w) / 2 if centre else x0 + out
        b.write(words, x, y + out, **how)
        y += words.h + out + low + step


def split_long(text, box_w, box_h, look, k):
    """One line, or two when two fill the box better."""
    parts = text.split(" ")
    if len(parts) < 3:
        return [text]
    one = Words(text, sp.pick_font(text, look, k), box_w, box_h)
    at = min(range(1, len(parts)), key=lambda i: abs(len(" ".join(parts[:i])) - len(text) / 2))
    two = [" ".join(parts[:at]), " ".join(parts[at:])]
    if one.h < box_h * 0.40 and min(len(t) for t in two) > 2:
        return two
    return [text]


def strip(b, box, board, rng, fill, ink, small):
    """The band along the lower edge with what the shop sells, the town and the telephone number."""
    x0, y0, x1, y1 = box
    if fill:
        b.shape(lambda d: d.rectangle(box, fill=255), fill)
    pad, h = (y1 - y0) * 0.45, y1 - y0
    right = x1 - pad
    if board.get("phone"):
        lead = rng.choice(["Tel: ", "T.P. ", "", "Hotline ", "දු.ක. " if script_first(board) == "si" else "Tel. "])
        words = Words(lead + board["phone"], sp.pick_font(lead or "0", "small", small), (x1 - x0) * 0.42, h * 0.60)
        right -= words.w
        b.write(words, right, y0 + (h - words.h) / 2, ink)
        call = sp.icon("call", max(int(h * 0.62), 4))
        right -= call.width * 1.15
        b.paste(ink, (right, y0 + (h - call.height) / 2), call)
        right -= pad
    said = SEPARATORS[rng.randrange(len(SEPARATORS))].join(board.get("services", []) + ([board["place"]] if board.get("place") else []))
    if said and right - x0 > h * 2.5:
        words = Words(said, sp.pick_font(said, "small", small), right - x0 - pad, h * 0.62, narrow=0.7)
        b.write(words, x0 + pad if board.get("phone") else x0 + ((x1 - x0) - words.w) / 2, y0 + (h - words.h) / 2, ink)


def script_first(board):
    return board["lines"][0]["lang"] if board["lines"] else "en"


def backdrop(b, board, rng):
    """The printed ground of a flex banner: a ramp of colour with sweeps, rays, stripes or dots."""
    w, h = b.w, b.h
    c = {k: rgb(v) for k, v in board["colours"].items()}
    kind = rng.choice(["plain", "ramp", "ramp", "sweep", "sweep", "rays", "slant", "halves", "dots", "wave"])
    a, z = c["back"], c["back2"]
    if kind == "plain":
        return
    b.color.paste(ramp(w, h, a, z) if rng.random() < 0.6 else ramp(w, h, a, z, across=True))
    if kind == "sweep":
        lift, k = rng.uniform(0.5, 1.1), rng.choice([-1, 1])
        for i, (t, col) in enumerate(((0.0, mix(a, (255, 255, 255), 0.25)), (0.10, c["accent"]), (0.16, mix(z, (0, 0, 0), 0.15)))):
            xs = np.linspace(0, w, 60)
            ys = h * (0.86 + t + 0.20 * lift * k * np.sin(xs / w * math.pi * 1.15 + 0.4))
            b.shape(lambda d: d.polygon([(0, h), *zip(xs, ys), (w, h)], fill=255), col)
    elif kind == "rays":
        cx, n = w * rng.choice([0.0, 0.5, 1.0]), 28
        far = w * 1.2
        light = mix(a, (255, 255, 255), 0.16)
        b.shape(lambda d: [d.polygon([(cx, h * 0.5), (cx + far * math.cos(q * math.tau / n), h * 0.5 + far * math.sin(q * math.tau / n)),
                                      (cx + far * math.cos((q + 0.5) * math.tau / n), h * 0.5 + far * math.sin((q + 0.5) * math.tau / n))], fill=255) for q in range(n)], light)
    elif kind == "slant":
        x = w * rng.uniform(0.62, 0.78)
        for k, col in ((0, c["accent"]), (0.10 * h, (255, 255, 255)), (0.16 * h, z)):
            b.shape(lambda d: d.polygon([(x + k + h * 0.35, 0), (w, 0), (w, h), (x + k - h * 0.35, h)], fill=255), col)
    elif kind == "halves":
        b.shape(lambda d: d.rectangle([0, h * 0.62, w, h], fill=255), mix(z, (0, 0, 0), 0.22))
    elif kind == "dots":
        step = max(int(h / 16), 4)
        b.shape(lambda d: [d.ellipse([x - r, y - r, x + r, y + r], fill=255) for j, y in enumerate(range(0, h, step)) for x in range((j % 2) * step // 2, w, step)
                           for r in [step * 0.42 * max(1 - abs(x / w - 1) * 2.4, 0)] if r > 0.6], mix(a, (255, 255, 255), 0.28))
    elif kind == "wave":
        xs = np.linspace(0, w, 80)
        for k, col in ((0.10, mix(a, (255, 255, 255), 0.35)), (0.02, c["accent"])):
            b.shape(lambda d: d.polygon([(0, 0), *zip(xs, h * (k + 0.06 * np.sin(xs / w * math.tau * 1.5))), (w, 0)], fill=255), col)


def letter_style(board, rng, h, ground):
    """How the name is lettered on a printed banner. Returns the keyword arguments for Board.write."""
    c = {k: rgb(v) for k, v in board["colours"].items()}
    ink = contrast(c["letters"], ground)
    dark, pale = (24, 18, 20), (255, 255, 255)
    n = max(int(h * 0.028), 2)
    roll = rng.random()
    if roll < 0.22:
        return dict(fill=ink)
    if roll < 0.50:
        return dict(fill=ink, outline=(dark if bright(ink) > 0.5 else pale, n))
    if roll < 0.68:
        return dict(fill=ink, outline=(dark if bright(ink) > 0.5 else pale, n), shade=((0, 0, 0) if bright(ground) > 0.25 else c["accent"], n * 2, n * 2))
    if roll < 0.86:
        other = c["accent"] if abs(bright(c["accent"]) - bright(ink)) > 0.25 else dark if bright(ink) > 0.5 else pale
        return dict(fill=ink, outline=(other, n), outline2=(pale if bright(other) < 0.6 else dark, n * 2), drop=(n * 2, n * 2))
    top, low = ((255, 236, 90), (244, 140, 10)) if bright(ground) < 0.45 else ((226, 30, 36), (120, 6, 16))
    return dict(fill=(top, low), outline=(dark if bright(ground) < 0.45 else pale, n), drop=(n * 2, n * 2))


def main_and_rest(board):
    names = [l["text"] for l in board["lines"] if l.get("role") != "trade"]
    trades = [l["text"] for l in board["lines"] if l.get("role") == "trade"]
    return names, trades


def flex(board, rng, w, h):
    c = {k: rgb(v) for k, v in board["colours"].items()}
    b = Board(w, h, c["back"], 0.42)
    backdrop(b, board, rng)
    k1, small = rng.randrange(60), rng.randrange(8)
    names, trades = main_and_rest(board)
    box = [h * 0.16, h * 0.09, w - h * 0.16, h * 0.92]
    if board.get("services") or board.get("phone"):
        top = int(h * rng.uniform(0.775, 0.82))
        fill = rng.choice([c["accent"], c["accent"], mix(c["back2"], (0, 0, 0), 0.35), None])
        ground = fill or c["back2"]
        strip(b, (0, top, w, h), board, rng, fill, contrast(c["on_accent"] if fill == c["accent"] else (255, 255, 255), ground), small)
        box[3] = top - h * 0.05
    tall = box[3] - box[1]
    pictures = board.get("goods", []) if w > h * 2.6 else []
    if pictures:
        side = rng.choice(["right", "right", "left", "both"]) if len(pictures) > 1 else rng.choice(["right", "left"])
        half = {"both": [pictures[::2], pictures[1::2]], "right": [[], pictures], "left": [pictures, []]}[side]
        plate = rng.random() < 0.4
        for left, group in zip((True, False), half):
            if not group:
                continue
            wide = min(tall * (0.9 + 0.55 * (len(group) - 1)), w * 0.30)
            x0 = box[0] - h * 0.06 if left else box[2] + h * 0.06 - wide
            if plate:
                b.shape(lambda d: d.ellipse([x0 - tall * 0.05, box[1] - tall * 0.02, x0 + wide + tall * 0.05, box[3] + tall * 0.05], fill=255), mix(c["back"], (255, 255, 255), 0.8))
            for i, g in enumerate(group):
                im = sp.goods(g)
                size = min(tall * 0.92 / im.height, wide * (0.95 if len(group) == 1 else 0.68) / im.width)
                im = im.resize((max(int(im.width * size), 1), max(int(im.height * size), 1)), Image.LANCZOS)
                x = x0 + (wide - im.width) * (i / max(len(group) - 1, 1) if len(group) > 1 else 0.5)
                halo = im.getchannel("A").filter(ImageFilter.GaussianBlur(max(h // 60, 1)))
                b.paste((255, 255, 255) if bright(c["back"]) < 0.55 else (60, 50, 40), (x, box[3] - im.height + tall * 0.02), halo.point(lambda v: v // 2))
                b.paste(im.convert("RGB"), (x, box[3] - im.height), im.getchannel("A"))
            if left:
                box[0] = x0 + wide + h * 0.12
            else:
                box[2] = x0 - h * 0.12
    elif rng.random() < 0.55:
        size = int(min(tall * 0.78, w * 0.16))
        disc = rng.random() < 0.7
        x, y = box[0], box[1] + (tall - size) / 2
        if disc:
            b.shape(lambda d: d.ellipse([x, y, x + size, y + size], fill=255), c["accent"])
        pic = sp.icon(board["icon"], int(size * (0.62 if disc else 1)))
        b.paste(contrast(c["on_accent"], c["accent"]) if disc else contrast(c["letters"], c["back"]), (x + (size - pic.width) / 2, y + (size - pic.height) / 2), pic)
        box[0] = x + size + h * 0.14
    style = letter_style(board, rng, h, c["back"])
    second = dict(fill=contrast(c["accent"], c["back"]) if rng.random() < 0.5 else contrast(c["letters"], c["back"]))
    if rng.random() < 0.4:
        second["outline"] = ((20, 16, 20) if bright(second["fill"]) > 0.5 else (255, 255, 255), max(int(h * 0.012), 2))
    first = split_long(names[0], box[2] - box[0], tall * (0.6 if len(names) + len(trades) > 1 else 1), "heavy", k1)
    items = [(t, 1.0 if len(first) == 1 else 0.62, "heavy", k1, style) for t in first]
    items += [(t, rng.uniform(0.42, 0.62), "heavy", k1 + 1, second) for t in names[1:]]
    if trades and rng.random() < 0.35 and len(names) == 1:     # the trade in a pill of the second colour
        ink = contrast(c["on_accent"], c["accent"])
        y = box[3] - tall * 0.27
        words = Words(trades[0], sp.pick_font(trades[0], "heavy", k1), (box[2] - box[0]) * 0.9, tall * 0.17)
        x = (box[0] + box[2] - words.w) / 2
        b.shape(lambda d: d.rounded_rectangle([x - tall * 0.12, y, x + words.w + tall * 0.12, y + tall * 0.27], tall * 0.13, fill=255), c["accent"])
        b.write(words, x, y + (tall * 0.27 - words.h) / 2, ink)
        rows(b, (box[0], box[1], box[2], y - tall * 0.05), items, rng)
    else:
        items += [(t, 0.36, "heavy", k1 + 2, dict(fill=contrast(c["letters"], c["back"]))) for t in trades]
        rows(b, box, items, rng, centre=rng.random() < 0.8)
    if rng.random() < 0.35:                                    # a printed border
        n = max(int(h * 0.018), 2)
        b.shape(lambda d: d.rectangle([n, n, w - n, h - n], outline=255, width=n), contrast(c["accent"], c["back"]))
    return b


def painted(board, rng, w, h):
    """Enamel paint on sheet steel over a timber frame, lettered by hand."""
    c = {k: rgb(v) for k, v in board["colours"].items()}
    b = Board(w, h, c["back"], 0.5)
    k1, small = rng.randrange(60), rng.randrange(8)
    n = max(int(h * 0.02), 2)
    border = rng.choice(["line", "double", "band", "none"])
    if border in ("line", "double"):
        b.shape(lambda d: d.rounded_rectangle([n * 3, n * 3, w - n * 3, h - n * 3], n * 4, outline=255, width=n), contrast(c["accent"], c["back"]))
    if border == "double":
        b.shape(lambda d: d.rectangle([n * 5, n * 5, w - n * 5, h - n * 5], outline=255, width=max(n // 2, 1)), contrast(c["letters"], c["back"]))
    box = [h * 0.2, h * 0.14, w - h * 0.2, h * 0.87]
    if border == "band" or board.get("phone") or board.get("services"):
        top = int(h * 0.80)
        strip(b, (n * 3, top, w - n * 3, h - n * 3), board, rng, c["accent"] if border != "none" else None, contrast(c["on_accent"], c["accent"] if border != "none" else c["back"]), small)
        box[3] = top - h * 0.05
    if rng.random() < 0.4:
        size = int((box[3] - box[1]) * 0.8)
        for x in ([box[0]] if rng.random() < 0.6 else [box[0], box[2] - size]):
            b.paste(contrast(c["accent"], c["back"]), (x, box[1] + (box[3] - box[1] - size) / 2), sp.icon(board["icon"], size))
            if x == box[0]:
                box[0] += size + h * 0.12
            else:
                box[2] -= size + h * 0.12
    ink = contrast(c["letters"], c["back"])
    dark = (20, 18, 22) if bright(c["back"]) > 0.3 else mix(c["back"], (0, 0, 0), 0.75)
    how = rng.choice([dict(), dict(shade=(dark, n * 2, n * 2)), dict(outline=(dark, n), shade=(contrast(c["accent"], c["back"]), n * 2, n * 2)), dict(shade=(dark, -n * 2, n * 2))])
    names, trades = main_and_rest(board)
    first = split_long(names[0], box[2] - box[0], (box[3] - box[1]) * 0.6, "hand", k1)
    items = [(t, 1.0 if len(first) == 1 else 0.62, "hand", k1, dict(fill=ink, rise=0.4, **how)) for t in first]
    items += [(t, 0.52, "hand", k1 + 1, dict(fill=contrast(c["accent"], c["back"]), rise=0.4)) for t in names[1:]]
    items += [(t, 0.36, "hand", k1 + 1, dict(fill=ink, rise=0.4)) for t in trades]
    rows(b, box, items, rng)
    return b


def lightbox(board, rng, w, h):
    """Printed film on an acrylic face in an aluminium frame, tubes behind it."""
    c = {k: rgb(v) for k, v in board["colours"].items()}
    b = Board(w, h, c["back"], 0.16)
    k1, small = rng.randrange(60), rng.randrange(8)
    if rng.random() < 0.35:
        b.color.paste(ramp(w, h, c["back"], c["back2"]))
    names, trades = main_and_rest(board)
    edge = int(h * 0.05)
    box = [h * 0.2, h * 0.14, w - h * 0.2, h * 0.86]
    deco = rng.choice(["base", "side", "tail", "none"])
    side = 0
    if deco == "side" or rng.random() < 0.3:
        size = int(h * 0.66)
        side = int(h * 0.28 + size)
        b.shape(lambda d: d.rectangle([0, 0, side, h], fill=255), c["accent"])
        b.paste(contrast(c["on_accent"], c["accent"]), (h * 0.14, (h - size) / 2), sp.icon(board["icon"], size))
        box[0] = side + h * 0.14
    if board.get("phone") or board.get("services"):
        top = int(h * 0.79)
        strip(b, (side + (int(h * 0.03) if side else 0), top, w, h - edge), board, rng, c["accent"], contrast(c["on_accent"], c["accent"]), small)
        box[3] = top - h * 0.06
    elif deco == "base":
        b.shape(lambda d: d.rectangle([0, h * 0.83, w, h], fill=255), c["accent"])
        box[3] = h * 0.77
    elif deco == "tail":
        b.shape(lambda d: d.polygon([(w - h * 0.9, h), (w - h * 0.3, 0), (w, 0), (w, h)], fill=255), c["accent"])
        box[2] = w - h * 0.95
    ink = contrast(c["letters"], c["back"])
    look = rng.choice(["heavy", "heavy", "fine"])
    first = split_long(names[0], box[2] - box[0], (box[3] - box[1]) * 0.6, look, k1)
    n = max(int(h * 0.02), 2)
    how = dict(outline=((255, 255, 255) if bright(ink) < 0.5 else mix(c["back"], (0, 0, 0), 0.6), n)) if rng.random() < 0.3 else {}
    items = [(t, 1.0 if len(first) == 1 else 0.62, look, k1, dict(fill=ink, **how)) for t in first]
    items += [(t, 0.55, "heavy", k1 + 1, dict(fill=ink)) for t in names[1:]]
    items += [(t, 0.36, "fine", k1 + 1, dict(fill=contrast(c["accent"], c["back"]))) for t in trades]
    rows(b, box, items, rng)
    metal = rng.choice([(168, 170, 172), (196, 197, 198), (70, 72, 76)])
    b.light = Image.new("L", (w, h), 255)
    frame = Image.new("L", (w, h), 0)
    ImageDraw.Draw(frame).rectangle([0, 0, w - 1, h - 1], outline=255, width=edge)
    b.paste(metal, (0, 0), frame, rise=9.0, rough=0.38, light=0)
    line = Image.new("L", (w, h), 0)
    ImageDraw.Draw(line).rectangle([edge, edge, w - edge, h - edge], outline=150, width=max(edge // 5, 1))
    b.paste((30, 30, 32), (0, 0), line)
    return b


GROUNDS = ["acp", "acp", "acp", "louvre", "wood", "pale"]


def raised(board, rng, w, h, per_dot):
    """Letters of acrylic or steel that stand off a clad front."""
    c = {k: rgb(v) for k, v in board["colours"].items()}
    ground = rng.choice(GROUNDS)
    back = c["back"] if ground in ("acp", "louvre") else (112, 72, 42) if ground == "wood" else (226, 226, 222)
    b = Board(w, h, back, 0.33)
    if ground in ("acp", "pale"):                              # panels of aluminium with open joints
        step = int(per_dot * rng.choice([0.9, 1.2, 1.5]))
        joints = [x for x in range(step, w - step // 3, step)]
        n = max(int(per_dot * 0.012), 2)
        b.shape(lambda d: [d.rectangle([x - n // 2, 0, x + n // 2, h], fill=255) for x in joints], mix(back, (0, 0, 0), 0.7), rise=-6, rough=0.8)
    elif ground == "louvre":
        step = max(int(per_dot * 0.1), 4)
        for y in range(0, h, step):
            b.shape(lambda d: d.rectangle([0, y, w, y + step * 0.16], fill=255), mix(back, (0, 0, 0), 0.6), rise=-8, rough=0.7)
    else:
        step = max(int(per_dot * 0.12), 5)
        noise = np.random.default_rng(rng.randrange(1 << 30))
        for i, y in enumerate(range(0, h, step)):
            shade = mix(back, (58, 34, 18) if i % 3 else (150, 104, 66), float(noise.random()) * 0.6)
            grain = np.asarray(Image.fromarray((noise.random((step, max(w // 90, 2))) * 255).astype(np.uint8)).resize((w, step), Image.BICUBIC), np.float32)[..., None] / 255
            plank = Image.fromarray(np.clip(np.array(shade) * (0.72 + 0.5 * grain), 0, 255).astype(np.uint8))
            b.color.paste(plank, (0, y))
            b.shape(lambda d: d.rectangle([0, y, w, y + max(step // 18, 1)], fill=255), (30, 18, 10), rise=-4, rough=0.8)
    names, trades = main_and_rest(board)
    k1 = rng.randrange(60)
    look = rng.choice(["fine", "heavy", "heavy"])
    box = [h * 0.24, h * 0.17, w - h * 0.24, h * 0.84]
    if board.get("services") or board.get("phone"):
        strip(b, (0, int(h * 0.82), w, h), board, rng, None, contrast(c["letters"], back), rng.randrange(8))
        box[3] = h * 0.79
    metal = rng.choice([None, None, (212, 176, 96), (206, 208, 210)])
    ink = contrast(metal or c["letters"], back)
    n = max(int(h * 0.02), 2)
    rough = 0.24 if metal else 0.2
    if rng.random() < 0.55:
        size = int((box[3] - box[1]) * 0.82)
        pic = sp.icon(board["icon"], size)
        x, y = box[0], box[1] + (box[3] - box[1] - size) / 2
        b.paste((8, 8, 10), (x + n, y + n), pic.filter(ImageFilter.GaussianBlur(n)).point(lambda v: v // 2))
        b.paste(contrast(c["accent"], back), (x, y), pic, rise=22, rough=0.2, light=1)
        box[0] += size + h * 0.16
    first = split_long(names[0], box[2] - box[0], (box[3] - box[1]) * 0.6, look, k1)
    items = [(t, 1.0 if len(first) == 1 else 0.62, look, k1, dict(fill=ink, drop=(n, n), rise=25, rough=rough, light=1)) for t in first]
    items += [(t, 0.5, "fine", k1 + 1, dict(fill=ink, drop=(max(n // 2, 1), max(n // 2, 1)), rise=14, rough=rough, light=1)) for t in names[1:]]
    items += [(t, 0.34, "fine", k1 + 1, dict(fill=ink, rise=3, rough=rough)) for t in trades]
    rows(b, box, items, rng, centre=rng.random() < 0.7)
    return b


def wall_painting(board, rng, w, h):
    """Letters straight on the plaster, sometimes on a painted field. What is not painted is cut out."""
    c = {k: rgb(v) for k, v in board["colours"].items()}
    b = Board(w, h, (222, 218, 206), 0.88)
    b.solid = Image.new("L", (w, h), 0)
    field = rng.random() < 0.6
    ground = c["back"] if field else (222, 218, 206)
    if field:
        b.paste(ground, (0, 0), Image.new("L", (w, h), 255), rough=0.8)
    k1 = rng.randrange(60)
    names, trades = main_and_rest(board)
    ink = contrast(c["letters"] if field else c["back"], ground)
    n = max(int(h * 0.02), 2)
    box = [h * 0.12, h * 0.1, w - h * 0.12, h * 0.9]
    if board.get("phone") or board.get("services"):
        strip(b, (h * 0.05, h * 0.8, w - h * 0.05, h * 0.97), board, rng, None, ink, rng.randrange(8))
        box[3] = h * 0.76
    how = rng.choice([dict(), dict(shade=((30, 28, 30), n * 2, n * 2))])
    first = split_long(names[0], box[2] - box[0], (box[3] - box[1]) * 0.6, "hand", k1)
    items = [(t, 1.0 if len(first) == 1 else 0.62, "hand", k1, dict(fill=ink, **how)) for t in first]
    items += [(t, 0.52, "hand", k1 + 1, dict(fill=contrast(c["accent"], ground))) for t in names[1:]]
    items += [(t, 0.36, "hand", k1 + 1, dict(fill=ink)) for t in trades]
    rows(b, box, items, rng)
    return b


def fittings(b, board, rng, per_dot):
    """Seams, screws, eyelets and the pull of the cloth: height in millimetres, and the dark lines that go with it."""
    w, h, kind = b.w, b.h, board["type"]
    d = ImageDraw.Draw(b.color)
    screws = []
    if kind == "flex":
        inset = per_dot * 0.035
        for y in (inset, h - inset):
            screws += [(x, y, "eyelet") for x in np.linspace(inset, w - inset, max(int(w / per_dot / 0.55), 2) + 1)]
    elif kind == "painted":
        inset = per_dot * 0.03
        for y in (inset, h - inset):
            screws += [(x, y, "nail") for x in np.linspace(inset, w - inset, max(int(w / per_dot / 0.6), 2) + 1)]
        sheet = int(per_dot * 2.44)
        for x in range(sheet, w - per_dot // 4, sheet):         # sheets of steel are eight feet long
            d.line([(x, 0), (x, h)], fill=mix(rgb(board["colours"]["back"]), (0, 0, 0), 0.55), width=max(int(per_dot * 0.004), 1))
            b.height.paste(128 - 5, (int(x - per_dot * 0.003), 0, int(x + per_dot * 0.003) + 1, h))
            screws += [(x + s * per_dot * 0.03, y, "nail") for s in (-1, 1) for y in np.linspace(inset, h - inset, 4)]
    elif kind == "raised":
        return
    for x, y, what in screws:
        r = per_dot * (0.011 if what == "eyelet" else 0.006)
        m = Image.new("L", (int(r * 2) + 3, int(r * 2) + 3))
        ImageDraw.Draw(m).ellipse([1, 1, r * 2 + 1, r * 2 + 1], fill=255)
        b.paste((150, 146, 138) if what == "eyelet" else (118, 104, 92), (x - r, y - r), m, rise=2.0, rough=0.4)
        if what == "eyelet":
            q = r * 0.5
            d.ellipse([x - q, y - q, x + q, y + q], fill=(28, 26, 26))


def folds(w, h, rng, wear, per_metre):
    """The pull of banner cloth on its frame, in millimetres, on the final grid."""
    small = 24
    gx, gy = np.meshgrid(np.arange(0, w, w / max(int(w / per_metre * small), 8)), np.arange(0, h, h / max(int(h / per_metre * small), 6)))
    x, y = gx / per_metre, gy / per_metre
    width, tall = w / per_metre, h / per_metre
    out = np.zeros_like(x)
    amount = 1.2 + 4.0 * wear
    for _ in range(int(4 + width * 1.6)):                       # folds run from an eyelet inwards
        cx, top = rng.uniform(0, width), rng.random() < 0.6
        lean = rng.uniform(-0.9, 0.9)
        cy = 0 if top else tall
        depth = (y - cy) if top else (cy - y)
        away = (x - cx) - lean * depth
        out += rng.uniform(-1, 1) * amount * np.exp(-(away / (0.03 + 0.10 * depth / tall)) ** 2) * np.exp(-depth / (tall * rng.uniform(0.25, 0.8)))
    out += 1.5 * amount * np.sin(x / width * math.pi * max(round(width / 1.2), 1)) ** 2 * np.sin(np.clip(y / tall, 0, 1) * math.pi)
    return np.asarray(Image.fromarray(out.astype(np.float32)).resize((w, h), Image.BICUBIC))


def tubes(w, h, rng, per_metre):
    """Uneven light of the tubes in a box: brighter in the middle, a dim or dead one here and there."""
    x, y = np.arange(w)[None, :] / per_metre, np.linspace(-1, 1, h)[:, None]
    n = max(int(w / per_metre / 0.6), 1)
    share = np.array([1.0 if rng.random() > 0.06 else rng.choice([0.25, 0.55]) for _ in range(n + 1)])
    along = np.interp(x[0], np.linspace(0, w / per_metre, n + 1), share)[None, :]
    return (0.74 + 0.26 * np.exp(-(y / 0.65) ** 2)) * along


def picture(board, w, h, root):
    """The owner's own picture of the board."""
    im = Image.open(root / board["picture"]).convert("RGB").resize((w, h), Image.LANCZOS)
    b = Board(w, h, (128, 128, 128), 0.45)
    b.color = im
    return b


def dots(board, per_metre):
    return max(int(round(board["w"] * per_metre)), 16), max(int(round(board["h"] * per_metre)), 12)


def render(board, key, per_metre, root=None):
    """Returns color (h, w, 3), alpha or None, rough, height in mm (float), light and wear, all at final size; bytes where not said otherwise."""
    rng = random.Random(f"{key}:{board['style']}")
    w, h = dots(board, per_metre)
    w2, h2, kind = w * 2, h * 2, board["type"]
    if board.get("picture"):
        b = picture(board, w2, h2, root)
    elif kind == "raised":
        b = raised(board, rng, w2, h2, per_metre * 2)
    else:
        b = {"flex": flex, "painted": painted, "lightbox": lightbox, "wall_painting": wall_painting}[kind](board, rng, w2, h2)
        fittings(b, board, rng, per_metre * 2)
    return finish(b, w, h, per_metre, kind, board["wear"], rng, back=board["colours"]["back"], aged=not board.get("picture"))


def finish(b, w, h, per_metre, kind, wear, rng, back="#808080", aged=True):
    """Bring a drawn board to its final size and let it age."""
    color = np.asarray(b.color.reduce(2), np.float32) / 255
    height = (np.asarray(b.height.reduce(2), np.float32) - 128) / 3
    rough = np.asarray(b.rough.reduce(2), np.float32) / 255
    light = np.asarray(b.light.reduce(2), np.float32) / 255
    alpha = np.asarray(b.solid.reduce(2), np.float32) / 255 if b.solid is not None else None
    dice = np.random.default_rng(rng.randrange(1 << 40))
    if kind == "flex":
        height = height + folds(w, h, rng, wear, per_metre)
    if kind == "lightbox":
        light = light * tubes(w, h, rng, per_metre)
    if aged:
        color, height, rough, worn = sp.age_board(color, height, rough, kind, wear, dice, weather(), per_metre, back)
    else:
        worn = np.zeros((h, w), np.float32)
    if alpha is not None:                                      # brick and plaster eat the paint
        if wear > 0:
            alpha = alpha * (1 - sp.soft(weather().cut("blot", dice, w, h, per_metre), 1 - 0.15 * wear, 1.03 - 0.13 * wear))
        alpha = (alpha * 255).astype(np.uint8)
    byte = lambda a: (np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)
    return dict(color=byte(color), alpha=alpha, rough=byte(rough), height=height, light=byte(light * (1 - 0.6 * worn)), wear=byte(worn))


def lit(pic, sun=(-0.35, -0.55, 0.75), per_metre=200):
    """A picture of a board in daylight, only for looking at our own work."""
    height = pic["height"] / 1000 * per_metre
    gy, gx = np.gradient(height)
    n = np.dstack([-gx, -gy, np.ones_like(gx)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    s = np.array(sun) / np.linalg.norm(sun)
    shade = 0.42 + 0.75 * np.clip(n @ s, 0, 1)
    out = np.clip((pic["color"] / 255.0) ** 2.2 * shade[..., None] * 1.15, 0, 1) ** (1 / 2.2)
    if pic["alpha"] is not None:
        out = out * (pic["alpha"][..., None] / 255) + np.array([0.80, 0.78, 0.72]) * (1 - pic["alpha"][..., None] / 255)
    return Image.fromarray((out * 255).astype(np.uint8))
