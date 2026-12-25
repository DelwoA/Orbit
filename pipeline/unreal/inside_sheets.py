"""Draws what is printed on the goods inside the shops, the patterns of cloth, and packs the pictures of the scanned objects.

From pipeline/, after inside_scans.py:
  DYLD_FALLBACK_LIBRARY_PATH=/opt/homebrew/lib uv run python unreal/inside_sheets.py [packets] [wares] [cloth] [things]
Writes data/work/unreal/inside/textures/inside_<sheet>/{diff,nor,arm}.jpg of 4096 dots, and inside/sheets.json: for each picture its
place on the sheet (0 to 1, v runs down), how wide it is for its height, and the mean colour of its edge (linear) for the sides of a pack.
"""
import colorsys
import json
import math
import random
import sys
import zlib
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from scipy import ndimage as ndi

import inside_words as words
from sign_paint import GOODS, Words, bright, goods, mix, need_shaping, pick_font, rgb

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "data" / "work" / "unreal" / "inside"
HAVEN = ROOT / "data" / "work" / "polyhaven"
SIDE, GUTTER = 4096, 5
WHITE, BLACK = (250, 249, 245), (22, 22, 24)


class Label:
    """A picture while it is drawn, at twice its final size. Boxes are shares of its width and height."""

    def __init__(self, w, h, back, seed):
        self.w, self.h, self.rng = w * 2, h * 2, random.Random(zlib.crc32(str(seed).encode()))
        self.im = Image.new("RGB", (self.w, self.h), back)
        self.relief = None                                     # heights in dots, for grain
        self.rough = 0.42

    @property
    def d(self):
        return ImageDraw.Draw(self.im)

    def px(self, x0, y0, x1, y1):
        return x0 * self.w, y0 * self.h, x1 * self.w, y1 * self.h

    def text(self, text, x0, y0, x1, y1, fill, look="heavy", k=0, edge=None, shade=None, left=False, tilt=0):
        a, b, c, d = self.px(x0, y0, x1, y1)
        t = Words(text, pick_font(text, look, k), max(c - a, 4), max(d - b, 4), narrow=0.8, wide=1.0)
        wide = max(2, int(t.h * 0.09)) if edge else 0
        layer = Image.new("RGBA", (int(t.w + 6 * wide + 12), int(t.h + 6 * wide + 12)))
        for colour, grow, off in ((shade, wide, max(2, t.h // 14)), (edge, wide, 0), (fill, 0, 0)):
            if colour is None:
                continue
            m, px, py = t.mask(grow)
            flat = Image.new("RGBA", m.size, (*colour, 255))
            flat.putalpha(m)
            layer.alpha_composite(flat, (max(int(3 * wide + 6 - px + off), 0), max(int(3 * wide + 6 - py + off), 0)))
        if tilt:
            layer = layer.rotate(tilt, Image.BICUBIC, expand=True)
        x = a - 3 * wide - 6 if left else (a + c - layer.width) / 2
        self.im.paste(layer, (int(x), int((b + d - layer.height) / 2)), layer)

    def picture(self, name, x0, y0, x1, y1, tilt=0):
        a, b, c, d = self.px(x0, y0, x1, y1)
        im = art(name, self.rng) if isinstance(name, str) else name
        im = im.rotate(tilt, Image.BICUBIC, expand=True) if tilt else im
        k = min((c - a) / im.width, (d - b) / im.height)
        im = im.resize((max(int(im.width * k), 1), max(int(im.height * k), 1)), Image.LANCZOS)
        at = int((a + c - im.width) / 2), int((b + d - im.height) / 2)
        soft = Image.new("L", self.im.size)
        soft.paste(im.getchannel("A").point(lambda v: int(v * 0.45)), (at[0] + im.height // 40, at[1] + im.height // 26))
        self.im.paste((20, 14, 10), (0, 0), soft.filter(ImageFilter.GaussianBlur(max(im.height // 40, 2))))
        self.im.paste(im, at, im)

    def oval(self, x0, y0, x1, y1, fill, line=None, wide=6):
        self.d.ellipse(self.px(x0, y0, x1, y1), fill=fill, outline=line, width=wide)

    def rect(self, x0, y0, x1, y1, fill, r=0, line=None, wide=4):
        self.d.rounded_rectangle(self.px(x0, y0, x1, y1), r, fill=fill, outline=line, width=wide)

    def small(self, x0, y0, x1, y1, ink, rows):
        """Print that nobody reads: rows of short words."""
        a, b, c, d = self.px(x0, y0, x1, y1)
        step, r = (d - b) / rows, self.rng
        for k in range(rows):
            x = a
            while x < c - 6:
                w = min(r.uniform(6, 34), c - x)
                self.d.rectangle([x, b + step * k + step * 0.25, x + w, b + step * k + step * 0.68], fill=ink)
                x += w + 6

    def barcode(self, x0, y0, x1, y1):
        self.rect(x0, y0, x1, y1, WHITE)
        a, b, c, d = self.px(x0, y0, x1, y1)
        x = a + (c - a) * 0.08
        while x < c - (c - a) * 0.08:
            w = self.rng.choice([1, 2, 2, 3, 4])
            self.d.rectangle([x, b + (d - b) * 0.1, x + w, d - (d - b) * 0.22], fill=BLACK)
            x += w + self.rng.choice([2, 2, 3, 5])

    def fade(self, top, low, across=False):
        t = np.linspace(0, 1, self.w if across else self.h)
        t = t[None, :, None] if across else t[:, None, None]
        self.im = Image.fromarray(np.broadcast_to(np.array(top) * (1 - t) + np.array(low) * t, (self.h, self.w, 3)).astype(np.uint8))

    def done(self):
        return self.im.resize((self.w // 2, self.h // 2), Image.LANCZOS)


# ---------------------------------------------------------------- pictures on packs

def canvas(w=400, h=400):
    im = Image.new("RGBA", (w, h))
    return im, ImageDraw.Draw(im)


def heap(rng, colour, n=1100, size=(7, 4), w=460, h=300):
    """A pile of grains, with light from the upper left."""
    im, d = canvas(w, h)
    spots = sorted(((rng.gauss(0, 0.30), rng.random() ** 1.6) for _ in range(n)), key=lambda p: -p[1])
    for x, y in spots:
        if abs(x) > 0.98 - 0.95 * y:
            continue
        a, s = rng.uniform(0, math.pi), rng.uniform(0.75, 1.2)
        k = rng.uniform(0.62, 1.12) * (1.06 - 0.35 * (x + 0.5))
        c = tuple(int(min(255, v * k)) for v in colour)
        px, py = w / 2 + x * w / 2, h * 0.93 - y * h * 0.80
        pts = [(px + size[0] * s * math.cos(a) * math.cos(t) - size[1] * s * math.sin(a) * math.sin(t), py + size[0] * s * math.sin(a) * math.cos(t) + size[1] * s * math.cos(a) * math.sin(t))
               for t in np.linspace(0, math.tau, 9)[:-1]]
        d.polygon(pts, fill=(*c, 255), outline=(*(int(v * (0.6 if max(colour) < 230 else 0.86)) for v in c), 255))
    return im


def biscuit(kind, rng):
    im, d = canvas(520, 300)
    spots = {"round": [(150, 165, -8), (370, 165, 9), (260, 130, 0)], "cracker": [(150, 165, -14), (375, 165, 12), (262, 140, 3)], "puff": [(165, 170, -12), (355, 150, 10)], "wafer": [(160, 170, -18), (360, 170, -12), (260, 125, -15)]}[kind]
    base = {"round": (214, 156, 84), "cracker": (232, 190, 116), "puff": (206, 146, 74), "wafer": (222, 168, 96)}[kind]
    for x, y, tilt in spots:
        one, q = canvas(230, 230)
        if kind == "round":
            q.ellipse([12, 12, 218, 218], fill=(*mix(base, (90, 45, 10), 0.4), 255)), q.ellipse([16, 12, 214, 210], fill=(*base, 255)), q.ellipse([34, 30, 196, 192], outline=(*mix(base, (90, 45, 10), 0.28), 255), width=5)
            for k in range(36):
                a = k * math.tau / 36
                q.ellipse([113 + 96 * math.cos(a) - 4, 110 + 96 * math.sin(a) - 4, 113 + 96 * math.cos(a) + 4, 110 + 96 * math.sin(a) + 4], fill=(*mix(base, (90, 45, 10), 0.25), 255))
            holes = [(115 + 48 * math.cos(k * math.pi / 3), 111 + 48 * math.sin(k * math.pi / 3)) for k in range(6)] + [(115, 111)]
        elif kind == "wafer":
            q.rectangle([20, 70, 210, 160], fill=(*base, 255))
            for k in range(4):
                q.rectangle([20, 84 + k * 20, 210, 91 + k * 20], fill=(*(rng.choice([(92, 46, 22), (240, 150, 170)])), 255))
            for k in range(12):
                q.line([(20 + k * 17, 70), (20 + k * 17, 160)], fill=(*mix(base, (90, 45, 10), 0.3), 255), width=2)
            holes = []
        else:
            q.rounded_rectangle([14, 18, 216, 218], 20, fill=(*mix(base, (90, 45, 10), 0.45), 255)), q.rounded_rectangle([14, 12, 216, 210], 20, fill=(*base, 255))
            if kind == "puff":
                q.rounded_rectangle([14, 200, 216, 222], 8, fill=(70, 34, 16, 255))
            holes = [(40 + 37 * i, 38 + 36 * j) for i in range(5) for j in range(5)]
            for _ in range(24):
                a, b, r = rng.uniform(30, 200), rng.uniform(30, 190), rng.uniform(5, 14)
                q.ellipse([a - r, b - r, a + r, b + r], fill=(*mix(base, (150, 84, 30), 0.35), 110))
        for a, b in holes:
            q.ellipse([a - 5, b - 5, a + 5, b + 5], fill=(*mix(base, (70, 35, 10), 0.7), 255))
        one = one.rotate(tilt, Image.BICUBIC, expand=True)
        im.alpha_composite(one, (max(int(x - one.width / 2), 0), max(int(y - one.height / 2), 0)))
    return im


def art(name, rng):
    """A picture of what is in the pack: drawn here, or a render of a scanned object."""
    if name in ("round", "cracker", "puff", "wafer"):
        return biscuit(name, rng)
    heaps = {"rice": (244, 238, 222), "grain": rng.choice([(214, 92, 40), (206, 170, 96), (98, 120, 44)]), "curry": (150, 92, 40), "turmeric": (240, 168, 20), "pepper": (62, 52, 46), "soya": (178, 118, 62), "coffee": (72, 40, 22), "malt": (188, 126, 62),
             "cereal": (232, 160, 50), "chips": (240, 190, 70), "murukku": (206, 128, 44), "jelly": (226, 30, 80), "custard": (250, 214, 90), "wood": (170, 112, 60)}
    if name in heaps:
        big = name in ("cereal", "chips", "murukku", "soya")
        return heap(rng, heaps[name], 260 if big else 1300, (24, 17) if big else (6, 3))
    if name in ("lime", "ginger"):
        return goods({"lime": "food_lime_01", "ginger": "food_ginger_01"}[name])
    if name == "fruit":
        return goods(rng.choice(["food_apple_01", "food_pomegranate_01", "food_pears_asian_01"]))
    im, d = canvas()
    if name in ("tea", "malt_cup"):
        d.ellipse([30, 270, 330, 350], fill=(236, 232, 224, 255)), d.ellipse([50, 274, 310, 336], fill=(214, 208, 198, 255)), d.arc([252, 150, 372, 262], -80, 110, fill=(240, 237, 230, 255), width=22)
        d.pieslice([64, 10, 296, 316], 0, 180, fill=(248, 246, 240, 255)), d.ellipse([64, 128, 296, 200], fill=(228, 224, 214, 255)), d.ellipse([78, 136, 282, 192], fill=(166, 62, 14, 255)), d.ellipse([110, 142, 230, 170], fill=(206, 104, 34, 255))
        for k, a in ((0, -0.5), (1, 0.1), (2, 0.7)):
            leaf(d, 300 + 20 * k, 90, 120, a - 1.2, (58, 122 + 14 * k, 40))
    elif name == "milk":
        d.polygon([(110, 60), (290, 60), (270, 370), (130, 370)], fill=(226, 240, 248, 255)), d.polygon([(118, 110), (282, 110), (264, 360), (136, 360)], fill=(253, 253, 250, 255)), d.ellipse([110, 44, 290, 78], outline=(190, 214, 228, 255), width=6)
        d.polygon([(130, 120), (150, 120), (160, 350), (148, 350)], fill=(232, 240, 246, 255))
    elif name == "chilli":
        for k in range(5):
            a = -0.5 + 0.32 * k + rng.uniform(-0.08, 0.08)
            line = [(70 + 24 * k + 250 * t * math.cos(a), 110 + 34 * k + 250 * t * math.sin(a) + 40 * math.sin(t * 3)) for t in np.linspace(0, 1, 22)]
            for i, (x, y) in enumerate(line):
                r = 19 * (1 - i / 23) ** 0.6
                d.ellipse([x - r, y - r, x + r, y + r], fill=(196, 18, 12, 255))
            for i, (x, y) in enumerate(line[:16]):
                r = 5 * (1 - i / 20)
                d.ellipse([x - r, y - r - 7, x + r, y + r - 7], fill=(244, 120, 96, 255))
            x, y = line[0]
            d.line([(x, y), (x - 34, y - 14)], fill=(66, 120, 32, 255), width=11)
    elif name == "noodles":
        d.ellipse([20, 130, 380, 372], fill=(238, 236, 228, 255)), d.ellipse([44, 140, 356, 330], fill=(206, 200, 186, 255))
        for _ in range(130):
            x, y, r, a = rng.gauss(200, 56), rng.gauss(214, 28), rng.uniform(20, 66), rng.uniform(0, 360)
            c = rng.choice([(246, 208, 104), (236, 188, 80), (250, 222, 138), (222, 170, 62)])
            d.arc([x - r, y - r * 0.6, x + r, y + r * 0.6], a, a + rng.uniform(90, 220), fill=(*c, 255), width=8)
        for _ in range(16):
            x, y, c = rng.gauss(200, 60), rng.gauss(200, 24), rng.choice([(214, 60, 30), (70, 150, 50), (240, 130, 30)])
            d.rounded_rectangle([x - 11, y - 7, x + 11, y + 7], 4, fill=(*c, 255))
    elif name == "coconut":
        d.ellipse([20, 70, 250, 300], fill=(92, 58, 34, 255)), d.ellipse([150, 100, 380, 330], fill=(74, 46, 26, 255)), d.ellipse([164, 112, 368, 318], fill=(252, 252, 248, 255)), d.ellipse([204, 150, 330, 280], fill=(222, 226, 222, 255))
        leaf(d, 60, 330, 300, -0.7, (60, 130, 44)), leaf(d, 100, 360, 280, -0.2, (74, 146, 52))
    elif name == "papadam":
        for x, y, r in ((140, 160, 110), (260, 220, 120)):
            d.ellipse([x - r, y - r, x + r, y + r], fill=(246, 214, 134, 255), outline=(220, 170, 80, 255), width=5)
            for _ in range(60):
                a, b, s = rng.uniform(0, math.tau), r * 0.9 * rng.random() ** 0.5, rng.uniform(3, 11)
                d.ellipse([x + b * math.cos(a) - s, y + b * math.sin(a) - s, x + b * math.cos(a) + s, y + b * math.sin(a) + s], fill=(252, 228, 164, 255), outline=(226, 180, 96, 255))
    elif name == "dates":
        for _ in range(26):
            x, y, a = rng.gauss(200, 70), rng.gauss(230, 44), rng.uniform(0, math.pi)
            for k, c in ((0, (62, 28, 14)), (1, (108, 54, 28))):
                r = 30 - 14 * k
                d.polygon([(x - 6 * k + 1.7 * r * math.cos(a) * math.cos(t) - r * math.sin(a) * math.sin(t), y - 7 * k + 1.7 * r * math.sin(a) * math.cos(t) + r * math.cos(a) * math.sin(t)) for t in np.linspace(0, math.tau, 16)[:-1]], fill=(*c, 255))
    elif name == "tomato":
        for x, y, r in ((140, 220, 104), (270, 200, 112)):
            for k in range(12):
                s = r * (1 - k * 0.05)
                d.ellipse([x - s - k * 2, y - s * 0.9 - k * 3, x + s - k * 2, y + s * 0.9 - k * 3], fill=(*mix((150, 14, 8), (238, 62, 36), k / 11), 255))
            for k in range(5):
                leaf(d, x, y - r * 0.72, 58, k * math.tau / 5, (62, 130, 40))
    elif name == "fish":
        d.ellipse([40, 130, 310, 270], fill=(118, 150, 178, 255)), d.pieslice([40, 130, 310, 270], 0, 180, fill=(222, 230, 236, 255)), d.polygon([(290, 200), (380, 130), (360, 200), (380, 270)], fill=(96, 126, 152, 255)), d.ellipse([78, 176, 100, 198], fill=(250, 250, 250, 255)), d.ellipse([84, 182, 95, 193], fill=(10, 10, 12, 255))
        for k in range(9):
            d.arc([120 + k * 18, 150, 160 + k * 18, 200], 200, 330, fill=(60, 88, 112, 255), width=5)
    elif name == "butter":
        d.polygon([(60, 180), (270, 140), (350, 190), (140, 236)], fill=(255, 238, 150, 255)), d.polygon([(60, 180), (140, 236), (140, 316), (60, 256)], fill=(236, 200, 86, 255)), d.polygon([(140, 236), (350, 190), (350, 268), (140, 316)], fill=(248, 218, 108, 255))
    elif name == "honey":
        d.polygon([(90, 120), (310, 120), (330, 350), (70, 350)], fill=(196, 98, 14, 255)), d.polygon([(108, 140), (170, 140), (160, 330), (92, 330)], fill=(240, 160, 44, 255)), d.rectangle([80, 84, 320, 122], fill=(250, 240, 214, 255))
    elif name in ("cola", "orange", "cream", "water"):
        c = {"cola": (70, 22, 10), "orange": (250, 140, 16), "cream": (240, 90, 120), "water": (150, 208, 236)}[name]
        d.polygon([(110, 40), (290, 40), (268, 370), (132, 370)], fill=(*mix(c, (255, 255, 255), 0.35), 255)), d.polygon([(118, 100), (282, 100), (262, 362), (138, 362)], fill=(*c, 255))
        for _ in range(60):
            x, y, r = rng.uniform(140, 262), rng.uniform(110, 350), rng.uniform(2, 8)
            d.ellipse([x - r, y - r, x + r, y + r], outline=(*mix(c, (255, 255, 255), 0.6), 255), width=2)
        d.polygon([(132, 60), (152, 60), (164, 350), (150, 350)], fill=(*mix(c, (255, 255, 255), 0.5), 255))
    elif name == "flower":
        for x, y, r, c in ((130, 150, 88, (236, 90, 140)), (270, 220, 100, (248, 150, 184)), (150, 296, 66, (250, 214, 226))):
            for k in range(8):
                a = k * math.tau / 8
                d.ellipse([x + r * 0.6 * math.cos(a) - r * 0.42, y + r * 0.6 * math.sin(a) - r * 0.42, x + r * 0.6 * math.cos(a) + r * 0.42, y + r * 0.6 * math.sin(a) + r * 0.42], fill=(*c, 255), outline=(*mix(c, (120, 10, 60), 0.35), 255), width=3)
            d.ellipse([x - r * 0.26, y - r * 0.26, x + r * 0.26, y + r * 0.26], fill=(250, 206, 60, 255))
    elif name == "leaf":
        for k in range(7):
            leaf(d, 200, 340, 260, -math.pi / 2 + (k - 3) * 0.36, mix((40, 110, 36), (110, 176, 60), k / 6))
    elif name == "bubbles":
        for _ in range(38):
            x, y, r = rng.uniform(50, 350), rng.uniform(50, 350), rng.uniform(10, 52)
            d.ellipse([x - r, y - r, x + r, y + r], fill=(255, 255, 255, 90), outline=(255, 255, 255, 230), width=4), d.arc([x - r * 0.7, y - r * 0.7, x + r * 0.7, y + r * 0.7], 190, 260, fill=(255, 255, 255, 255), width=6)
    else:                                                      # plain: a swoosh
        d.pieslice([-120, 60, 420, 520], 200, 320, fill=(255, 255, 255, 70)), d.arc([-60, 90, 460, 560], 200, 320, fill=(255, 255, 255, 200), width=16)
    return im


def leaf(d, x, y, long, a, colour):
    pts = [(t, s * 0.20 * math.sin(math.pi * t ** 0.8)) for s in (1, -1) for t in (np.linspace(0, 1, 12) if s > 0 else np.linspace(1, 0, 12))]
    d.polygon([(x + long * (u * math.cos(a) - v * math.sin(a)), y + long * (u * math.sin(a) + v * math.cos(a))) for u, v in pts], fill=(*colour, 255))
    d.line([(x, y), (x + long * math.cos(a), y + long * math.sin(a))], fill=(*mix(colour, (240, 250, 200), 0.4), 255), width=4)


# ---------------------------------------------------------------- packs

def ground(b, look, a, c):
    """The background of a pack."""
    r = b.rng
    if look == 0:
        b.fade(mix(a, WHITE, 0.10), mix(a, BLACK, 0.25))
    elif look == 1:
        b.fade(a, a), b.d.polygon([(0, b.h * 0.52), (b.w, b.h * 0.36), (b.w, b.h), (0, b.h)], fill=mix(c, WHITE, 0.25)), b.d.line([(0, b.h * 0.52), (b.w, b.h * 0.36)], fill=c, width=max(b.h // 40, 4))
    elif look == 2:
        b.fade(mix(a, WHITE, 0.12), a)
        for k in range(18):
            t = k * math.tau / 18
            b.d.polygon([(b.w / 2, b.h * 0.62), (b.w / 2 + 2 * b.h * math.cos(t), b.h * 0.62 + 2 * b.h * math.sin(t)), (b.w / 2 + 2 * b.h * math.cos(t + 0.17), b.h * 0.62 + 2 * b.h * math.sin(t + 0.17))], fill=mix(a, c, 0.30))
    elif look == 3:
        b.fade(mix(c, WHITE, 0.45), mix(c, WHITE, 0.15)), b.rect(0, 0, 1, 0.40, a), b.d.ellipse([-b.w * 0.2, b.h * 0.28, b.w * 1.2, b.h * 0.50], fill=a)
    else:
        b.fade(a, mix(a, BLACK, 0.12)), b.rect(0, 0.46, 1, 0.86, mix(c, WHITE, 0.3)), b.rect(0, 0.445, 1, 0.46, c), b.rect(0, 0.86, 1, 0.875, c)
    return r


def logo(b, k, x0, y0, x1, y1, a, c):
    """The brand on its shield."""
    name = words.BRANDS[k % len(words.BRANDS)]
    text = name[0] if b.rng.random() < 0.62 else name[1]
    look, dark = b.rng.randrange(4), mix(a, BLACK, 0.35)
    light = mix(c, WHITE, 0.2) if bright(c) > 0.5 else WHITE
    if look == 0:
        b.oval(x0, y0, x1, y1, light, dark, 6), b.text(text, x0 + 0.10 * (x1 - x0), y0 + 0.2 * (y1 - y0), x1 - 0.10 * (x1 - x0), y1 - 0.2 * (y1 - y0), dark, k=k)
    elif look == 1:
        b.rect(x0, y0 + 0.08 * (y1 - y0), x1, y1 - 0.08 * (y1 - y0), dark, 14, light, 5), b.text(text, x0 + 0.05, y0 + 0.2 * (y1 - y0), x1 - 0.05, y1 - 0.2 * (y1 - y0), light, k=k)
    else:
        b.text(text, x0, y0, x1, y1, light if look == 2 else (255, 224, 70), k=k, edge=dark, shade=mix(dark, BLACK, 0.5), tilt=b.rng.choice([0, 0, 5]))


def names(b, item, x0, y0, x1, y1, on, k):
    """Sinhala large, then English and Tamil, in one colour that shows on `on`."""
    ink = mix(on, BLACK, 0.80) if bright(on) > 0.5 else WHITE
    y = lambda t: y0 + (y1 - y0) * t
    first, second = (item[5], item[4]) if b.rng.random() < 0.6 else (item[4], item[5])
    b.text(first, x0, y(0), x1, y(0.46), ink, k=k), b.text(second, x0, y(0.52), x1, y(0.75), ink, "small", k), b.text(item[6], x0 + 0.04, y(0.80), x1 - 0.04, y(1), ink, "small", k)


def star(b, x, y, r, fill, text):
    pts = [(x * b.w + (r if k % 2 else r * 0.8) * b.w * math.cos(k * math.pi / 14), y * b.h + (r if k % 2 else r * 0.8) * b.w * math.sin(k * math.pi / 14)) for k in range(28)]
    b.d.polygon(pts, fill=fill), b.text(text, x - r * 0.62, y - r * 0.4 * b.w / b.h, x + r * 0.62, y + r * 0.4 * b.w / b.h, WHITE, k=1, tilt=8)


def packet(item, w, h, k):
    """The front of an upright packet or carton."""
    pic, a, c, weight = item[0], rgb(item[1]), rgb(item[2] if len(item[2]) == 7 else "#ffffff"), item[3]
    b = Label(w, h, a, ("packet", k, item[4], w))
    low = h / w < 1.15
    look = b.rng.choice([0, 2]) if low else b.rng.randrange(5)
    ground(b, look, a, c)
    if low:
        logo(b, k, 0.05, 0.04, 0.60, 0.24, a, c), names(b, item, 0.05, 0.28, 0.62, 0.56, a, k), b.picture(pic, 0.36, 0.44, 0.98, 0.97)
    else:
        logo(b, k, 0.12, 0.035, 0.88, 0.175, a, c), names(b, item, 0.07, 0.195, 0.93, 0.415, a, k)
        if look in (0, 2) and b.rng.random() < 0.5:
            b.oval(0.10, 0.45, 0.90, 0.87, mix(c, WHITE, 0.5), c, 8)
        b.picture(pic, 0.12, 0.44, 0.88, 0.885, b.rng.choice([0, 0, -6, 6]))
    if b.rng.random() < 0.3:
        star(b, 0.84, 0.48, 0.14, (214, 24, 24), b.rng.choice(["NEW", "+20%", "FREE", "නව"]))
    foot = mix(a, BLACK, 0.35)
    b.rect(0, 0.92, 1, 1, foot), b.text(f"{weight}", 0.62, 0.932, 0.96, 0.985, WHITE, "small", 0), b.small(0.05, 0.935, 0.52, 0.985, mix(foot, WHITE, 0.6), 2)
    return b


def wide_pack(item, w, h, k):
    """A long pack lying on its side: biscuits, soap, tooth paste."""
    pic, a, c, weight = item[0], rgb(item[1]), rgb(item[2] if len(item[2]) == 7 else "#ffffff"), item[3]
    b = Label(w, h, a, ("wide", k, item[4], w))
    b.fade(mix(a, WHITE, 0.16), mix(a, BLACK, 0.22))
    t = 0.40 if w / h < 3.4 else 0.24
    if b.rng.random() < 0.6:
        b.d.polygon([(b.w * (1 - t - 0.06), 0), (b.w, 0), (b.w, b.h), (b.w * (1 - t - 0.16), b.h)], fill=mix(c, WHITE, 0.2))
    b.rect(0, 0, 1, 0.06, c), b.rect(0, 0.94, 1, 1, c)
    b.picture(pic, 1 - t - 0.02, 0.08, 0.985, 0.92)
    logo(b, k, 0.04, 0.10, 0.40, 0.44, a, c), names(b, item, 0.04, 0.48, 1 - t - 0.10, 0.90, a, k)
    b.text(weight, 1 - t - 0.15, 0.80, 1 - t - 0.02, 0.91, WHITE if bright(a) < 0.55 else BLACK, "small", 0)
    if b.rng.random() < 0.35:
        star(b, 0.52, 0.27, 0.055 * h / w * 2.6, (214, 24, 24), b.rng.choice(["NEW", "+15%", "FREE"]))
    return b


def wrap(item, w, h, k):
    """The paper round a tin, a jar or a bottle: the front in the middle, the small print at both ends."""
    pic, a, c, weight = item[0], rgb(item[1]), rgb(item[2] if len(item[2]) == 7 else "#ffffff"), item[3]
    b = Label(w, h, a, ("wrap", k, item[4], w))
    b.fade(mix(a, WHITE, 0.10), mix(a, BLACK, 0.18)), b.rect(0, 0, 1, 0.05, c), b.rect(0, 0.95, 1, 1, c)
    ink = WHITE if bright(a) < 0.55 else BLACK
    b.small(0.02, 0.12, 0.16, 0.62, mix(a, ink, 0.75), 9), b.barcode(0.03, 0.68, 0.15, 0.88), b.small(0.84, 0.12, 0.98, 0.88, mix(a, ink, 0.75), 14)
    if b.rng.random() < 0.5:
        b.oval(0.53, 0.38, 0.82, 0.93, mix(c, WHITE, 0.4))
    b.picture(pic, 0.54, 0.38, 0.81, 0.91), logo(b, k, 0.24, 0.09, 0.76, 0.36, a, c), names(b, item, 0.19, 0.42, 0.51, 0.80, a, k), b.text(weight, 0.22, 0.84, 0.40, 0.92, ink, "small", 0)
    return b


def side(w, h, k):
    """Small print on white: the sides of packs. The mesh gives it the colour of the pack."""
    b = Label(w, h, WHITE, ("side", k))
    b.rough = 0.5
    ink = (70, 68, 66)
    b.text(b.rng.choice(["Ingredients", "අන්තර්ගතය", "Directions", "උපදෙස්"]), 0.08, 0.05, 0.92, 0.09, ink, "small", 0), b.small(0.08, 0.10, 0.92, 0.36, (120, 118, 114), 11)
    for r in range(8):
        y = 0.42 + r * 0.035
        b.d.line([(0.08 * b.w, y * b.h), (0.92 * b.w, y * b.h)], fill=ink, width=2), b.small(0.10, y + 0.006, 0.45, y + 0.03, ink, 1), b.small(0.72, y + 0.006, 0.88, y + 0.03, ink, 1)
    b.barcode(0.12, 0.75, 0.88, 0.93)
    return b


# ---------------------------------------------------------------- the sheet

class Sheet:
    """Rows of pictures, the tallest first. Each has a margin of its own edge, so that small mip levels do not mix neighbours."""

    def __init__(self, name):
        self.name, self.items = name, []

    def add(self, name, label, group=None, metal=0.0):
        im = label.done()
        relief = None if label.relief is None else label.relief
        self.items.append((name, group or name.rstrip("0123456789"), im, relief, label.rough, metal))

    def pack(self):
        diff = np.zeros((SIDE, SIDE, 3), np.uint8) + 200
        nor, arm = np.zeros((SIDE, SIDE, 3), np.uint8), np.zeros((SIDE, SIDE, 3), np.uint8)
        nor[...], arm[...] = (128, 128, 255), (255, 120, 0)
        x = y = row = 0
        table = {}
        for name, group, im, relief, rough, metal in sorted(self.items, key=lambda i: (-i[2].height, -i[2].width, i[0])):
            w, h = im.width + 2 * GUTTER, im.height + 2 * GUTTER
            if x + w > SIDE:
                x, y, row = 0, y + row, 0
            if y + h > SIDE:
                raise SystemExit(f"{self.name}: no room left for {name}")
            a = np.pad(np.asarray(im), ((GUTTER, GUTTER), (GUTTER, GUTTER), (0, 0)), "edge")
            diff[y:y + h, x:x + w] = a
            grain = np.random.default_rng(zlib.crc32(name.encode())).normal(0, 4, (h, w))
            arm[y:y + h, x:x + w] = np.stack([np.full((h, w), 255.0), np.clip(rough * 255 + grain + (a.mean(2) < 60) * -12, 0, 255), np.full((h, w), metal * 255.0)], 2)
            if relief is not None:
                q = np.pad(relief, GUTTER, "edge")
                gy, gx = np.gradient(q)
                n = np.stack([-gx, gy, np.ones_like(q)], 2)    # y up, as in the scans
                nor[y:y + h, x:x + w] = np.clip((n / np.linalg.norm(n, axis=2, keepdims=True) * 0.5 + 0.5) * 255, 0, 255)
                arm[y:y + h, x:x + w, 0] = np.clip(160 + 95 * (q - q.min()) / max(np.ptp(q), 1e-6), 0, 255)
            line = np.concatenate([a[GUTTER, :], a[-1 - GUTTER, :], a[:, GUTTER], a[:, -1 - GUTTER]]) / 255
            table[name] = dict(sheet=self.name, group=group, box=[round(v / SIDE, 6) for v in (x + GUTTER, y + GUTTER, x + w - GUTTER, y + h - GUTTER)], aspect=round(im.width / im.height, 4),
                               edge=[round(float(v), 4) for v in np.median(np.where(line <= 0.04045, line / 12.92, ((line + 0.055) / 1.055) ** 2.4), 0)])
            x, row = x + w, max(row, h)
        print(f"{self.name}: {len(self.items)} pictures, {100 * (y + row) // SIDE} % of the sheet used", flush=True)
        save(self.name, diff, nor, arm)
        return table


def save(name, diff, nor, arm):
    folder = OUT / "textures" / name
    folder.mkdir(parents=True, exist_ok=True)
    for a, short, q in ((diff, "diff", 93), (nor, "nor", 92), (arm, "arm", 88)):
        Image.fromarray(a).save(folder / f"{short}.jpg", quality=q, subsampling=0)


def packets():
    s = Sheet("inside_packets")
    k = 0
    for turn in range(2):                                      # every product by two makers, in other colours
        for item in words.FOOD:
            a = item[1]
            if turn:
                r = random.Random(item[4])
                hh, ss, vv = colorsys.rgb_to_hsv(*(v / 255 for v in rgb(a)))
                hh = (hh + r.choice([0.04, 0.96, 0.5, 0.6, 0.08])) % 1
                a = "#%02x%02x%02x" % tuple(int(255 * v) for v in colorsys.hsv_to_rgb(hh, min(ss, 0.82), min(vv * r.uniform(0.85, 1.05), 0.78)))
            s.add(f"food{k}", packet((item[0], a, *item[2:]), 250, 334, k * 7 + turn * 3 + 1), "food")
            k += 1
    for k, item in enumerate(words.CARE):
        s.add(f"care{k}", packet(item, 250, 334, k * 5 + 2), "care")
    for k, item in enumerate(words.NOODLES):
        s.add(f"noodles{k}", packet(item, 300, 300, k * 3 + 4), "noodles")
    for k, item in enumerate(words.BISCUITS):
        s.add(f"biscuits{k}", wide_pack(item, 440, 160, k * 3 + 1), "biscuits")
    for k, item in enumerate(words.SOAPS):
        s.add(f"soap{k}", wide_pack(item, 250, 156, k * 7 + 3), "soap")
    for k, item in enumerate(words.TUBES):
        s.add(f"tube{k}", wide_pack(item, 440, 96, k * 3 + 5), "tube")
    for k, item in enumerate(words.WRAPS):
        s.add(f"wrap{k}", wrap(item, 420, 200, k * 3 + 2), "wrap")
    for k, item in enumerate(words.DRINKS):
        s.add(f"drink{k}", wrap(item, 420, 170, k * 9 + 1), "drink")
    for k, item in enumerate(words.SACHETS):
        s.add(f"sachet{k}", packet(item, 132, 176, k * 5 + 1), "sachet")
    for k, item in enumerate(words.RICE):
        s.add(f"ricebag{k}", packet(item, 330, 460, k * 3 + 6), "ricebag")
    for k in range(5):
        s.add(f"side{k}", side(120, 334, k), "side")
    white = Label(40, 40, (255, 255, 255), "white")
    s.add("white", white, "white")
    return s.pack()


# ---------------------------------------------------------------- the second sheet

def medicine(k, w, h, wraps=False):
    name, what, count = words.MEDICINE[k % len(words.MEDICINE)]
    b = Label(w, h, WHITE, ("medicine", k, w))
    c = rgb(b.rng.choice(["#1565c0", "#c62828", "#2e7d32", "#ef6c00", "#6a1b9a", "#00838f", "#ad1457", "#283593", "#558b2f"]))
    look = b.rng.randrange(4)
    if look == 0:
        b.rect(0, 0.70, 1, 1, c), b.rect(0, 0.64, 1, 0.68, mix(c, WHITE, 0.5))
    elif look == 1:
        b.rect(0, 0, 0.14, 1, c), b.rect(0.155, 0, 0.18, 1, mix(c, WHITE, 0.5))
    elif look == 2:
        b.d.pieslice([b.w * 0.55, -b.h * 0.5, b.w * 1.5, b.h * 1.5], 0, 360, fill=mix(c, WHITE, 0.25)), b.d.pieslice([b.w * 0.72, -b.h * 0.3, b.w * 1.5, b.h * 1.3], 0, 360, fill=c)
    else:
        b.rect(0, 0, 1, 0.36, c)
    ink = WHITE if look == 3 else mix(c, BLACK, 0.4)
    end = 0.52 if look == 2 else 0.95
    b.text(name, 0.20 if look == 1 else 0.06, 0.08, end, 0.32, ink, k=k * 3 + 6, left=True), b.text(what, 0.20 if look == 1 else 0.06, 0.44, end, 0.56, BLACK, "small", 0, left=True)
    b.text(count, 0.20, 0.78, 0.55, 0.92, WHITE if look == 0 else BLACK, "small", 1, left=True), b.text("Wellora Pharma", 0.62, 0.80, 0.96, 0.91, WHITE if look in (0, 2) else (90, 90, 90), "small", 2)
    return b


def herbal(k, w, h):
    name, si, ta = words.HERBAL[k]
    b = Label(w, h, (24, 84, 40), ("herbal", k))
    b.fade((38, 112, 54), (14, 58, 28)), b.oval(0.30, 0.06, 0.70, 0.94, (250, 240, 200), (214, 170, 50), 8), b.picture("leaf", 0.02, 0.10, 0.28, 0.9), b.picture("leaf", 0.72, 0.10, 0.98, 0.9)
    b.text(si, 0.33, 0.20, 0.67, 0.44, (30, 70, 24), k=k), b.text(name, 0.34, 0.50, 0.66, 0.64, (140, 30, 20), "small"), b.text(ta, 0.36, 0.68, 0.64, 0.80, (30, 70, 24), "small")
    return b


def phone_screen(w, h, k):
    b = Label(w, h, BLACK, ("screen", k))
    hue = b.rng.random()
    c = [tuple(int(255 * v) for v in colorsys.hsv_to_rgb((hue + d) % 1, s, v)) for d, s, v in ((0, 0.75, 0.95), (0.12, 0.8, 0.6), (0.3, 0.7, 0.9))]
    b.fade(c[0], c[1])
    for q in range(5):
        x, y, r = b.rng.random(), b.rng.random(), b.rng.uniform(0.2, 0.7)
        b.oval(x - r, y - r * b.w / b.h, x + r, y + r * b.w / b.h, mix(c[q % 3], c[(q + 1) % 3], b.rng.random()))
    b.im = b.im.filter(ImageFilter.GaussianBlur(w // 7))
    b.text("10:42", 0.22, 0.12, 0.78, 0.20, WHITE, "small", 1), b.text("Fri 25 Dec", 0.32, 0.215, 0.68, 0.24, WHITE, "small", 1)
    for q in range(12):
        x, y = 0.09 + 0.225 * (q % 4), 0.50 + 0.13 * (q // 4)
        b.rect(x, y, x + 0.15, y + 0.15 * b.w / b.h, tuple(int(255 * v) for v in colorsys.hsv_to_rgb(b.rng.random(), 0.7, 0.9)), 16)
    b.oval(0.47, 0.018, 0.53, 0.018 + 0.06 * b.w / b.h, BLACK)
    b.rough = 0.08
    return b


def phone_box(w, h, k):
    name = words.PHONES[k % len(words.PHONES)]
    b = Label(w, h, WHITE, ("phonebox", k))
    dark = k % 3 == 1
    b.fade((40, 42, 50), (18, 18, 22)) if dark else b.fade((252, 252, 252), (226, 229, 236))
    q = phone_screen(120, 250, k + 20).done()
    m = Image.new("L", (240, 500))
    ImageDraw.Draw(m).rounded_rectangle([0, 0, 239, 499], 30, fill=255)
    q = q.resize((240, 500), Image.LANCZOS)
    q.putalpha(m)
    b.rect(0.235, 0.115, 0.765, 0.745, BLACK, 26), b.picture(q, 0.255, 0.125, 0.745, 0.735)
    ink = WHITE if dark else BLACK
    b.text(name, 0.12, 0.79, 0.88, 0.86, ink, "fine", 3), b.text(b.rng.choice(["8 GB + 256 GB", "6 GB + 128 GB", "4 GB + 64 GB"]), 0.25, 0.89, 0.75, 0.925, ink, "small", 1), b.text("5G", 0.80, 0.03, 0.94, 0.07, ink, "small")
    return b


def blister(w, h, k):
    """A card with a small thing on it, for hooks."""
    name = words.ACCESSORIES[k % len(words.ACCESSORIES)]
    b = Label(w, h, WHITE, ("blister", k))
    c = rgb(b.rng.choice(["#e53935", "#1e88e5", "#43a047", "#fb8c00", "#8e24aa", "#00acc1", "#222831"]))
    b.fade(WHITE, (232, 234, 238)), b.rect(0, 0, 1, 0.27, c), b.oval(0.44, 0.03, 0.56, 0.03 + 0.12 * b.w / b.h, (120, 120, 124))
    b.text(["VIDULKA", "SENURO", "AMBIRO"][k % 3], 0.12, 0.115, 0.88, 0.20, WHITE, k=k), b.text(name, 0.08, 0.83, 0.92, 0.90, BLACK, "small", 0), b.small(0.1, 0.92, 0.9, 0.97, (130, 130, 134), 2)
    ink = b.rng.choice([(24, 24, 26), (240, 240, 242), (30, 30, 34)])
    b.rect(0.12, 0.31, 0.88, 0.79, (214, 218, 224), 22, (190, 194, 200), 3)
    if "Cable" in name or "Ear" in name or "Buds" in name:
        for q in range(5):
            r = 0.26 - q * 0.022
            b.d.ellipse(b.px(0.5 - r, 0.52 - r * 0.62, 0.5 + r, 0.52 + r * 0.62), outline=ink, width=7)
        b.rect(0.42, 0.68, 0.58, 0.75, ink, 6)
    elif "Glass" in name:
        b.rect(0.30, 0.35, 0.70, 0.76, (236, 242, 248), 14, (150, 160, 170), 4)
    elif "Card" in name:
        b.d.polygon([(b.w * 0.38, b.h * 0.40), (b.w * 0.56, b.h * 0.40), (b.w * 0.64, b.h * 0.47), (b.w * 0.64, b.h * 0.70), (b.w * 0.38, b.h * 0.70)], fill=(30, 30, 34)), b.rect(0.41, 0.55, 0.61, 0.66, c)
    else:
        b.rect(0.30, 0.38, 0.70, 0.64, ink, 20), b.rect(0.42, 0.64, 0.46, 0.72, (176, 176, 170)), b.rect(0.54, 0.64, 0.58, 0.72, (176, 176, 170))
    return b


def paint_wrap(w, h, k):
    brand, what, si, colour = words.PAINTS[k]
    c = rgb(colour)
    b = Label(w, h, WHITE, ("paint", k))
    b.fade(WHITE, (236, 238, 240)), b.rect(0, 0.62, 1, 1, c)
    for q, hue in enumerate((0.0, 0.08, 0.15, 0.33, 0.55, 0.65, 0.80)):
        b.d.polygon([(b.w * (0.30 + q * 0.058), b.h * 0.62), (b.w * (0.33 + q * 0.058), b.h * 0.50), (b.w * (0.388 + q * 0.058), b.h * 0.50), (b.w * (0.358 + q * 0.058), b.h * 0.62)], fill=tuple(int(255 * v) for v in colorsys.hsv_to_rgb(hue, 0.85, 0.92)))
    b.text(brand, 0.28, 0.08, 0.72, 0.38, c, k=k * 2 + 1), b.text(what, 0.30, 0.68, 0.70, 0.80, WHITE, "small"), b.text(si, 0.32, 0.84, 0.68, 0.95, WHITE, "small"), b.small(0.03, 0.12, 0.20, 0.56, (130, 130, 134), 8), b.barcode(0.80, 0.18, 0.95, 0.50)
    return b


def hardware_box(w, h, k):
    name = words.HARDWARE[k % len(words.HARDWARE)]
    b = Label(w, h, WHITE, ("hardware", k))
    c, d = (rgb(q) for q in b.rng.choice([("#f9a825", "#212121"), ("#1565c0", "#ffffff"), ("#c62828", "#ffffff"), ("#2e7d32", "#fff59d"), ("#455a64", "#ffb300"), ("#c49a6c", "#3e2723")]))
    b.fade(c, mix(c, BLACK, 0.15)), b.rect(0, 0.70, 1, 0.74, d), b.text(["TORNIVO", "STURDAVO", "LUMIVARA", "BOLTARU"][k % 4], 0.06, 0.08, 0.60, 0.32, d, k=k + 1, left=True), b.text(name, 0.06, 0.42, 0.94, 0.60, d, "small", 0, left=True)
    b.small(0.06, 0.80, 0.55, 0.94, mix(c, d, 0.7), 2), b.barcode(0.70, 0.78, 0.95, 0.95)
    if "Bulb" in name:
        b.oval(0.72, 0.06, 0.94, 0.06 + 0.22 * b.w / b.h, (255, 252, 236)), b.rect(0.79, 0.32, 0.87, 0.42, (190, 190, 186))
    return b


def oil(w, h, k):
    name, what, colour = words.OILS[k]
    c = rgb(colour)
    b = Label(w, h, c, ("oil", k))
    b.fade(mix(c, WHITE, 0.1), mix(c, BLACK, 0.3)), b.d.polygon([(0, b.h * 0.6), (b.w, b.h * 0.42), (b.w, b.h * 0.58), (0, b.h * 0.78)], fill=(250, 200, 40))
    b.text(name, 0.08, 0.12, 0.92, 0.36, WHITE, k=k * 2, edge=BLACK), b.text(what, 0.10, 0.82, 0.90, 0.94, WHITE, "small")
    return b


def appliance(w, h, k):
    name, si = words.APPLIANCES[k]
    b = Label(w, h, WHITE, ("appliance", k))
    c = rgb(b.rng.choice(["#1565c0", "#c62828", "#00838f", "#6a1b9a", "#ef6c00", "#263238"]))
    b.fade(WHITE, (228, 232, 238)), b.rect(0, 0, 1, 0.24, c), b.text(["VIDULKA", "GEDARIA", "SENURO"][k % 3], 0.05, 0.05, 0.50, 0.19, WHITE, k=k, left=True), b.text(name, 0.05, 0.80, 0.72, 0.89, BLACK, "small", left=True), b.text(si, 0.05, 0.905, 0.72, 0.975, c, "small", left=True)
    b.barcode(0.78, 0.80, 0.96, 0.96)
    x, d, dark, steel = b.px, b.d, (40, 42, 46), (196, 200, 204)
    if "Rice" in name or "Heater" in name:
        b.rect(0.32, 0.36, 0.68, 0.74, c, 60), b.oval(0.32, 0.30, 0.68, 0.46, steel), b.oval(0.47, 0.60, 0.53, 0.68, WHITE)
    elif "Kettle" in name or "Blender" in name:
        d.polygon([(b.w * 0.40, b.h * 0.30), (b.w * 0.60, b.h * 0.30), (b.w * 0.64, b.h * 0.64), (b.w * 0.36, b.h * 0.64)], fill=steel), b.rect(0.35, 0.64, 0.65, 0.75, dark, 14), d.arc(x(0.56, 0.32, 0.74, 0.62), -90, 90, fill=dark, width=18)
    elif "Fan" in name:
        b.oval(0.34, 0.28, 0.66, 0.28 + 0.32 * b.w / b.h, (236, 240, 244), dark, 8)
        for q in range(3):
            a = q * math.tau / 3
            leaf(d, b.w * 0.5, b.h * 0.485, b.w * 0.14, a, mix(c, WHITE, 0.3))
    elif "TV" in name:
        b.rect(0.22, 0.30, 0.78, 0.74, dark, 6), b.rect(0.235, 0.32, 0.765, 0.71, (60, 130, 200)), d.polygon([(b.w * 0.235, b.h * 0.71), (b.w * 0.42, b.h * 0.46), (b.w * 0.58, b.h * 0.60), (b.w * 0.70, b.h * 0.42), (b.w * 0.765, b.h * 0.55), (b.w * 0.765, b.h * 0.71)], fill=(40, 90, 60))
    else:
        b.rect(0.24, 0.46, 0.76, 0.72, dark, 10), b.oval(0.29, 0.40, 0.47, 0.56, steel, BLACK, 6), b.oval(0.53, 0.40, 0.71, 0.56, steel, BLACK, 6)
    return b


def book(w, h, k):
    title, small = words.BOOKS[k % len(words.BOOKS)]
    b = Label(w, h, WHITE, ("book", k))
    c = tuple(int(255 * v) for v in colorsys.hsv_to_rgb(b.rng.random(), b.rng.uniform(0.45, 0.9), b.rng.uniform(0.45, 0.95)))
    d = tuple(int(255 * v) for v in colorsys.hsv_to_rgb(b.rng.random(), 0.6, 0.95))
    b.fade(mix(c, WHITE, 0.15), c)
    look = b.rng.randrange(3)
    if look == 0:
        for q in range(7):
            x, y, r = b.rng.uniform(0, 1), b.rng.uniform(0.35, 1), b.rng.uniform(0.15, 0.5)
            b.oval(x - r, y - r * 0.7, x + r, y + r * 0.7, mix(c, d, b.rng.random()))
    elif look == 1:
        b.rect(0.08, 0.36, 0.92, 0.84, mix(d, WHITE, 0.4)), b.picture(b.rng.choice(["leaf", "flower", "tea"]), 0.2, 0.38, 0.8, 0.82)
    else:
        for q in range(9):
            b.d.line([(0, b.h * (0.36 + 0.07 * q)), (b.w, b.h * (0.30 + 0.07 * q))], fill=mix(c, d, q / 9), width=22)
    ink = WHITE if bright(c) < 0.6 else BLACK
    b.text(title, 0.08, 0.07, 0.92, 0.22, ink, k=k), b.text(small, 0.15, 0.245, 0.85, 0.305, ink, "small"), b.text(words.BRANDS[k % 20][1], 0.30, 0.90, 0.70, 0.95, ink, "small")
    b.rough = 0.35
    return b


def exercise(w, h, k):
    """The school exercise book: one strong colour, a label with lines."""
    b = Label(w, h, WHITE, ("exercise", k))
    c = rgb(["#1565c0", "#c62828", "#2e7d32", "#f9a825", "#6a1b9a", "#00838f"][k % 6])
    b.fade(c, mix(c, BLACK, 0.12)), b.rect(0, 0.72, 1, 0.75, mix(c, WHITE, 0.6)), b.text("අභ්‍යාස පොත", 0.12, 0.08, 0.88, 0.19, WHITE, k=0), b.text("Exercise Book", 0.2, 0.215, 0.8, 0.27, WHITE, "small")
    b.rect(0.14, 0.34, 0.86, 0.64, WHITE, 8)
    for q, t in enumerate(("නම", "පන්තිය", "විෂය")):
        b.text(t, 0.18, 0.375 + 0.085 * q, 0.36, 0.42 + 0.085 * q, BLACK, "small", left=True), b.d.line([(b.w * 0.40, b.h * (0.42 + 0.085 * q)), (b.w * 0.82, b.h * (0.42 + 0.085 * q))], fill=(120, 120, 124), width=3)
    b.text(f"{[40, 80, 120, 160, 200, 80][k % 6]} pages", 0.30, 0.80, 0.70, 0.86, WHITE, "small"), b.text(words.BRANDS[(k * 3 + 1) % 20][0], 0.30, 0.89, 0.70, 0.95, WHITE, "fine", k)
    return b


def paper(w, h, k):
    """The front page of a newspaper or a magazine. No faces."""
    b = Label(w, h, (238, 234, 222), ("paper", k))
    head = ["උදෑසන සටහන", "ගම්බිම් සටහන", "Coconut Coast Post", "தென்னை முரசு", "සතිඅග", "Village Star"][k % 6]
    c = rgb(["#b71c1c", "#0d47a1", "#111111", "#1b5e20", "#6a1b9a", "#e65100"][k % 6])
    if k % 6 >= 4:
        b.fade(mix(c, WHITE, 0.5), c), b.picture(b.rng.choice(["flower", "fruit", "leaf"]), 0.08, 0.28, 0.92, 0.80), b.text(head, 0.06, 0.05, 0.94, 0.20, WHITE, k=k, edge=BLACK), b.small(0.08, 0.84, 0.92, 0.96, WHITE, 3)
        return b
    b.text(head, 0.05, 0.03, 0.95, 0.13, c, k=k), b.d.line([(0.04 * b.w, 0.15 * b.h), (0.96 * b.w, 0.15 * b.h)], fill=BLACK, width=4)
    b.small(0.05, 0.17, 0.95, 0.29, BLACK, 2), b.rect(0.05, 0.32, 0.60, 0.58, (150, 170, 180)), b.d.polygon([(b.w * 0.05, b.h * 0.58), (b.w * 0.22, b.h * 0.44), (b.w * 0.40, b.h * 0.52), (b.w * 0.60, b.h * 0.42), (b.w * 0.60, b.h * 0.58)], fill=(90, 110, 80))
    for q in range(3):
        b.small(0.05 + 0.31 * q, 0.61, 0.33 + 0.31 * q, 0.97, (90, 88, 84), 24)
    b.small(0.64, 0.32, 0.95, 0.58, (90, 88, 84), 16)
    b.rough = 0.85
    return b


def landscape(b, x0, y0, x1, y1, kind):
    """A view: hills, sea or a tank at evening. For calendars and screens."""
    a, t, c, d = b.px(x0, y0, x1, y1)
    w, h = int(c - a), int(d - t)
    sky = {0: ((74, 142, 214), (206, 228, 240)), 1: ((236, 120, 60), (252, 214, 130)), 2: ((60, 110, 170), (240, 190, 170)), 3: ((30, 40, 90), (230, 110, 120))}[kind % 4]
    q = np.linspace(0, 1, h)[:, None, None]
    im = Image.fromarray(np.broadcast_to(np.array(sky[0]) * (1 - q) + np.array(sky[1]) * q, (h, w, 3)).astype(np.uint8))
    p = ImageDraw.Draw(im)
    if kind % 4 in (1, 3):
        p.ellipse([w * 0.62, h * 0.30, w * 0.62 + h * 0.18, h * 0.48], fill=(255, 240, 190))
    r = np.random.default_rng(kind)
    for layer in range(4):
        base, xs = 0.42 + 0.13 * layer, np.linspace(0, 1, 60)
        ys = base - 0.10 * (1 - layer * 0.2) * sum(np.sin(xs * f * 6.28 + r.uniform(0, 6)) / f for f in (1, 2, 5))
        shade = mix((40, 92, 52), sky[1], 0.62 - 0.2 * layer)
        p.polygon([(0, h), *[(w * u, h * v) for u, v in zip(xs, ys)], (w, h)], fill=shade)
    if kind % 2:
        p.rectangle([0, h * 0.80, w, h], fill=mix(sky[1], (40, 80, 110), 0.5))
        for _ in range(40):
            y = r.uniform(h * 0.81, h)
            x = r.uniform(0, w)
            p.line([(x, y), (x + r.uniform(10, 60), y)], fill=mix(sky[1], WHITE, 0.4), width=2)
    for s in (0.10, 0.9):                                      # a coconut palm at each side
        x0_, y0_ = w * s, h * 0.95
        top = (x0_ + (0.5 - s) * w * 0.12, h * 0.30)
        p.line([(x0_, y0_), ((x0_ + top[0]) / 2 - 4, h * 0.6), top], fill=(46, 36, 26), width=max(w // 90, 3))
        for f in range(9):
            g = f * math.tau / 9 + 0.2
            p.line([top, (top[0] + w * 0.05 * math.cos(g), top[1] + h * 0.05 * math.sin(g) - h * 0.02), (top[0] + w * 0.095 * math.cos(g), top[1] + h * 0.10 * math.sin(g) + h * 0.03)], fill=(24, 50, 26), width=max(w // 110, 3))
    b.im.paste(im, (int(a), int(t)))


def calendar(w, h, k):
    b = Label(w, h, WHITE, ("calendar", k))
    c = rgb(["#b71c1c", "#0d47a1", "#1b5e20", "#6a1b9a"][k % 4])
    landscape(b, 0.03, 0.02, 0.97, 0.46, k), b.rect(0.03, 0.465, 0.97, 0.565, c), b.text(["රන් ඔරු වෙළඳසැල", "Sevana Stores", "තිසර බේකරිය", "Pahan Hardware"][k % 4], 0.08, 0.475, 0.92, 0.535, WHITE, k=k)
    b.text("2026", 0.06, 0.578, 0.18, 0.612, c, "small"), b.text("දෙසැම්බර්", 0.20, 0.575, 0.46, 0.615, c, "small"), b.text("December", 0.48, 0.578, 0.70, 0.612, c, "small"), b.text("டிசம்பர்", 0.72, 0.575, 0.95, 0.615, c, "small")
    for q in range(35):
        x, y = 0.06 + 0.128 * (q % 7), 0.64 + 0.066 * (q // 7)
        number = q - 1                                          # 1 December 2026 is a Tuesday
        if 1 <= number <= 31:
            red = q % 7 in (0,) or number in (23, 25)
            b.text(str(number), x, y, x + 0.10, y + 0.04, c if not red else (206, 20, 20), "heavy", 5)
        b.d.rectangle(b.px(x - 0.008, y - 0.012, x + 0.118, y + 0.052), outline=(200, 200, 204), width=2)
    b.rough = 0.4
    return b


def clock_face(s):
    b = Label(s, s, WHITE, "clock")
    b.oval(0.0, 0.0, 1, 1, (248, 247, 240))
    for q in range(60):
        a, r0 = q * math.tau / 60, 0.44 if q % 5 else 0.41
        b.d.line([(b.w * (0.5 + r0 * math.sin(a)), b.h * (0.5 - r0 * math.cos(a))), (b.w * (0.5 + 0.465 * math.sin(a)), b.h * (0.5 - 0.465 * math.cos(a)))], fill=BLACK, width=3 if q % 5 else 9)
    for q in range(1, 13):
        a = q * math.tau / 12
        x, y = 0.5 + 0.34 * math.sin(a), 0.5 - 0.34 * math.cos(a)
        b.text(str(q), x - 0.06, y - 0.045, x + 0.06, y + 0.045, BLACK, "heavy", 5)
    b.text("QUARTZ", 0.42, 0.62, 0.58, 0.65, (90, 90, 90), "small")
    return b


def poster(w, h, k):
    """Offers and advertisements that hang inside. Things, never people."""
    b = Label(w, h, WHITE, ("poster", k))
    item = [words.DRINKS[0], words.WRAPS[3], words.FOOD[0], words.FOOD[4], words.WRAPS[13], words.BISCUITS[2], words.NOODLES[0], words.DRINKS[5]][k % 8]
    a, c = rgb(item[1]), rgb(item[2])
    ground(b, [2, 0, 1, 2, 3, 2, 1, 0][k % 8], a, c)
    b.picture(item[0], 0.06, 0.40, 0.94, 0.84), logo(b, k * 3 + 1, 0.10, 0.04, 0.90, 0.17, a, c), names(b, item, 0.08, 0.19, 0.92, 0.36, a, k)
    b.rect(0, 0.87, 1, 1, mix(a, BLACK, 0.4)), b.text(["දැන් අඩු මිලට", "විශේෂ දීමනාව", "රසම රස", "නැවුම් කිරි රස"][k % 4], 0.06, 0.885, 0.94, 0.945, (255, 226, 80), k=k), b.text(["Special offer", "Now in store", "Taste of home"][k % 3], 0.2, 0.955, 0.8, 0.985, WHITE, "small")
    b.rough = 0.3
    return b


def tyre_poster(w, h):
    b = Label(w, h, (20, 22, 26), "tyreposter")
    b.fade((52, 56, 64), (10, 10, 12)), b.d.polygon([(0, b.h * 0.62), (b.w, b.h * 0.50), (b.w, b.h * 0.74), (0, b.h * 0.86)], fill=(206, 26, 22)), b.picture(goods("old_tyre"), 0.12, 0.26, 0.88, 0.76)
    b.text("ROADORA", 0.08, 0.06, 0.92, 0.18, (255, 210, 40), k=0), b.text("ටයර් සහ ටියුබ්", 0.12, 0.87, 0.88, 0.94, WHITE, k=1)
    return b


def menu(w, h, k, rows, title, small):
    b = Label(w, h, (16, 60, 44), ("menu", k))
    c = [((120, 14, 14), (70, 6, 6)), ((250, 248, 240), (236, 230, 214)), ((22, 30, 60), (10, 14, 34))][k % 3]
    b.fade(*c)
    ink, gold = (WHITE, (255, 214, 70)) if bright(c[0]) < 0.5 else ((40, 30, 24), (176, 22, 22))
    b.rect(0.02, 0.015, 0.98, 0.985, None, 18, gold, 6), b.text(title, 0.08, 0.04, 0.92, 0.12, gold, k=k), b.text(small, 0.2, 0.13, 0.8, 0.165, ink, "small")
    step = 0.78 / len(rows)
    for q, (si, en, price) in enumerate(rows):
        y = 0.19 + step * q
        b.text(si, 0.07, y, 0.42, y + step * 0.62, ink, "small", 0, left=True), b.text(en, 0.45, y + step * 0.06, 0.74, y + step * 0.56, ink, "small", 1, left=True), b.text(f"{price}/-", 0.78, y, 0.94, y + step * 0.6, gold, "heavy", 5)
        b.d.line([(b.w * 0.07, b.h * (y + step * 0.80)), (b.w * 0.94, b.h * (y + step * 0.80))], fill=mix(ink, c[0], 0.75), width=2)
    return b


def notice(w, h, k):
    si, en, ta, a = [("ණයට බඩු දෙනු නොලැබේ", "No Credit", "கடன் இல்லை", "#b71c1c"), ("දුම් පානය තහනම්", "No Smoking", "புகைத்தல் தடை", "#b71c1c"), ("විවෘතයි", "Open", "திறந்துள்ளது", "#1b5e20"),
                     ("සුභ අනාගතයක්", "Business Registration", "வியாபாரப் பதிவு", "#6d4c41"), ("මිල දර්ශනය", "Price List", "விலைப்பட்டியல்", "#0d47a1"), ("කාඩ්පත් භාරගනිමු", "Cards Accepted", "அட்டைகள் ஏற்கப்படும்", "#4527a0")][k]
    b = Label(w, h, WHITE, ("notice", k))
    c = rgb(a)
    if k == 3:                                                  # the framed paper every shop has
        b.fade((250, 244, 222), (240, 230, 200)), b.rect(0.03, 0.04, 0.97, 0.96, None, 0, c, 6), b.rect(0.05, 0.065, 0.95, 0.935, None, 0, mix(c, WHITE, 0.4), 3), b.oval(0.44, 0.10, 0.56, 0.10 + 0.12 * b.w / b.h, (206, 166, 60)), b.text(en, 0.2, 0.32, 0.8, 0.42, c, "fine", 1)
        b.small(0.12, 0.48, 0.88, 0.78, (110, 100, 90), 6), b.d.line([(b.w * 0.62, b.h * 0.88), (b.w * 0.86, b.h * 0.88)], fill=(30, 40, 120), width=4)
    else:
        b.rect(0, 0, 1, 1, WHITE), b.rect(0.02, 0.03, 0.98, 0.97, None, 12, c, 10), b.text(si, 0.07, 0.10, 0.93, 0.46, c, k=k), b.text(en, 0.12, 0.52, 0.88, 0.72, BLACK, "small"), b.text(ta, 0.12, 0.77, 0.88, 0.90, c, "small")
    return b


def screen(w, h, k):
    """What a television in a shop shows: a view with a caption, or a cricket field from far away."""
    b = Label(w, h, BLACK, ("tv", k))
    if k == 2:
        b.fade((70, 150, 60), (40, 110, 40))
        for q in range(9):
            b.d.polygon([(b.w * q / 9, 0), (b.w * (q + 0.5) / 9, 0), (b.w * (q * 1.4 - 1.5) / 9, b.h), (b.w * (q * 1.4 - 2.2) / 9, b.h)], fill=(58, 136, 52))
        b.d.polygon([(b.w * 0.46, b.h * 0.28), (b.w * 0.54, b.h * 0.28), (b.w * 0.62, b.h * 0.86), (b.w * 0.38, b.h * 0.86)], fill=(196, 170, 116)), b.rect(0.04, 0.86, 0.60, 0.95, (20, 40, 110)), b.text("SL  182/4   OV 34.2", 0.06, 0.875, 0.56, 0.935, WHITE, "small")
    else:
        landscape(b, 0, 0, 1, 1, k), b.rect(0.05, 0.80, 0.55, 0.92, (190, 20, 30)), b.text(["4K VIVID", "නිල් දිය දහර", "ULTRA COLOUR", "Smart TV"][k % 4], 0.07, 0.82, 0.53, 0.90, WHITE, k=1)
    b.rough = 0.12
    return b


def desktop(w, h):
    b = Label(w, h, (244, 246, 248), "desktop")
    b.rect(0, 0, 1, 0.10, (32, 86, 150)), b.text("Billing - Invoice 004127", 0.02, 0.02, 0.45, 0.08, WHITE, "small", left=True), b.rect(0, 0.10, 0.18, 1, (222, 228, 236))
    for q in range(8):
        b.small(0.02, 0.14 + q * 0.09, 0.15, 0.19 + q * 0.09, (90, 100, 116), 1)
    for q in range(11):
        b.rect(0.20, 0.14 + q * 0.065, 0.98, 0.20 + q * 0.065, WHITE if q % 2 else (232, 238, 246)), b.small(0.22, 0.155 + q * 0.065, 0.60, 0.185 + q * 0.065, (70, 70, 76), 1), b.small(0.84, 0.155 + q * 0.065, 0.95, 0.185 + q * 0.065, (70, 70, 76), 1)
    b.rect(0.70, 0.89, 0.98, 0.97, (36, 130, 60)), b.text("Rs. 4,350.00", 0.73, 0.905, 0.95, 0.955, WHITE, "small")
    b.rough = 0.15
    return b


def keys(w, h, rows, cols, k):
    """The keys of a computer or a till."""
    b = Label(w, h, (34, 35, 38) if k == 0 else (206, 204, 196), ("keys", k))
    b.relief = np.zeros((h, w))
    for r in range(rows):
        for c in range(cols):
            x0, y0, x1, y1 = (c + 0.07) / cols, (r + 0.08) / rows, (c + 0.93) / cols, (r + 0.92) / rows
            colour = (54, 56, 60) if k == 0 else b.rng.choice([(246, 245, 240), (246, 245, 240), (246, 245, 240), (210, 60, 50), (70, 120, 190), (90, 160, 90)])
            b.rect(x0, y0, x1, y1, colour, 6), b.small(x0 + 0.2 / cols, y0 + 0.25 / rows, x0 + 0.5 / cols, y0 + 0.55 / rows, WHITE if bright(colour) < 0.5 else (60, 60, 64), 1)
            b.relief[int(y0 * h):int(y1 * h), int(x0 * w):int(x1 * w)] = 3
    b.relief = ndi.gaussian_filter(b.relief, 1.0)
    return b


def digits(w, h, text, ink, back):
    b = Label(w, h, back, ("digits", text))
    b.text(text, 0.08, 0.16, 0.92, 0.84, ink, "fine", 5), setattr(b, "rough", 0.15)
    return b


GRAINS = dict(rice_white=((236, 230, 212), 3.6, 1.1, 0.06), rice_red=((178, 96, 66), 3.4, 1.2, 0.14), dhal=((222, 104, 44), 2.4, 2.1, 0.08), gram=((104, 122, 48), 2.6, 2.1, 0.10), chickpea=((206, 164, 100), 5.6, 4.9, 0.08),
              chilli=((150, 22, 14), 13, 2.6, 0.22), sugar=((226, 206, 164), 1.0, 0.9, 0.08), coriander=((176, 140, 84), 2.0, 1.9, 0.12))


def grain(name, side_=384):
    """Grains from above, 16 cm of a sack: each one is an ellipse of its own height, so that the light finds an edge on it."""
    (colour, long, wide, spread), k = GRAINS[name], side_ / 160          # millimetres to dots
    long, wide = max(long * k, 1.5), max(wide * k, 1.3)
    rng = np.random.default_rng(zlib.crc32(name.encode()))
    n = int(side_ * side_ / (long * wide) * 2.6)
    top, tint = np.full((side_, side_), -9.0), np.zeros((side_, side_, 3))
    reach = int(math.ceil(max(long, wide))) + 1
    gx, gy = np.meshgrid(np.arange(-reach, reach + 1), np.arange(-reach, reach + 1))
    tilt = rng.uniform(0, math.pi, 48)
    stamps = []
    for a in tilt:
        u, v = gx * math.cos(a) + gy * math.sin(a), -gx * math.sin(a) + gy * math.cos(a)
        q = 1 - (u / long) ** 2 - (v / wide) ** 2
        stamps.append(np.where(q > 0, np.sqrt(np.maximum(q, 0)) * wide, -99))
    for i in range(n):
        x, y, s, z = int(rng.integers(0, side_)), int(rng.integers(0, side_)), stamps[int(rng.integers(48))], rng.uniform(0, wide * 1.4) * (0.3 + i / n)
        ys, xs = (np.arange(-reach, reach + 1) + y) % side_, (np.arange(-reach, reach + 1) + x) % side_
        cell = np.ix_(ys, xs)
        hit = s + z > top[cell]
        t, c = top[cell], tint[cell]
        t[hit] = (s + z)[hit]
        c[hit] = np.array(colour) * (1 + rng.normal(0, spread)) * (1, 1 + rng.normal(0, spread * 0.2), 1 + rng.normal(0, spread * 0.3))
        top[cell], tint[cell] = t, c
    top = np.maximum(top, 0)
    deep = ndi.gaussian_filter(top, wide * 1.2)
    b = Label(8, 8, WHITE, name)
    shade = np.clip(0.90 + 0.26 * (top - deep) / max(wide, 1), 0.45, 1.10)
    b.im = Image.fromarray(np.clip(tint * shade[..., None], 0, 255).astype(np.uint8)).resize((side_ * 2, side_ * 2), Image.BICUBIC)
    b.w = b.h = side_ * 2
    b.relief, b.rough = top * 0.55, 0.62
    return b


def wares():
    s = Sheet("inside_wares")
    for k in range(44):
        s.add(f"medicine{k}", medicine(k, 210, 118), "medicine")
    for k in range(8):
        s.add(f"syrup{k}", medicine(k * 3 + 8, 300, 124), "syrup")
    for k in range(4):
        s.add(f"herbal{k}", herbal(k, 300, 150), "herbal")
    for k in range(10):
        s.add(f"phonebox{k}", phone_box(166, 300, k), "phonebox"), s.add(f"phone{k}", phone_screen(140, 300, k), "phone")
    for k in range(12):
        s.add(f"blister{k}", blister(150, 240, k), "blister")
    for k in range(8):
        s.add(f"paint{k}", paint_wrap(420, 220, k), "paint")
    for k in range(14):
        s.add(f"parts{k}", hardware_box(210, 150, k), "parts")
    for k in range(6):
        s.add(f"oil{k}", oil(220, 200, k), "oil")
    for k in range(10):
        s.add(f"appliance{k}", appliance(270, 230, k), "appliance")
    for k in range(20):
        s.add(f"book{k}", book(200, 270, k), "book")
    for k in range(6):
        s.add(f"exercise{k}", exercise(190, 260, k), "exercise"), s.add(f"paper{k}", paper(210, 290, k), "paper"), s.add(f"notice{k}", notice(330, 230, k), "notice")
    for k in range(4):
        s.add(f"calendar{k}", calendar(330, 520, k), "calendar"), s.add(f"tv{k}", screen(480, 270, k), "tv")
    for k in range(6):
        s.add(f"poster{k}", poster(370, 520, k), "poster")
    s.add("tyreposter", tyre_poster(370, 520)), s.add("menu", menu(450, 600, 0, words.MENU, "අද මෙනු", "Today's Menu")), s.add("menuwhite", menu(450, 600, 1, words.MENU[::-1], "මිල දර්ශනය", "Price List"))
    s.add("salonprices", menu(450, 520, 2, words.SALON, "සැලෝන්", "Salon Price List")), s.add("clock", clock_face(300)), s.add("desktop", desktop(360, 220)), s.add("keyboard", keys(360, 120, 5, 15, 0)), s.add("tillkeys", keys(200, 160, 5, 6, 1))
    s.add("scale", digits(200, 60, "0.750  480.00", (20, 30, 20), (150, 176, 130))), s.add("tilltotal", digits(200, 70, "1,280.00", (60, 255, 150), (6, 16, 12)))
    for name in GRAINS:
        s.add(name, grain(name), "grain")
    s.add("whiteware", Label(40, 40, (255, 255, 255), "white"), "white")
    return s.pack()


# ---------------------------------------------------------------- cloth: 64 patterns, each 0.5 m

# What hangs in a real shop: mostly quiet colours, some strong ones.
DYES = np.array([(0.90, 0.89, 0.86), (0.86, 0.80, 0.68), (0.72, 0.62, 0.46), (0.48, 0.34, 0.22), (0.42, 0.10, 0.12), (0.72, 0.14, 0.12), (0.84, 0.42, 0.30), (0.82, 0.60, 0.16), (0.42, 0.42, 0.22), (0.10, 0.30, 0.20),
                 (0.52, 0.68, 0.82), (0.22, 0.38, 0.62), (0.09, 0.13, 0.28), (0.55, 0.56, 0.58), (0.20, 0.20, 0.22), (0.08, 0.08, 0.09), (0.10, 0.42, 0.44), (0.80, 0.56, 0.56), (0.44, 0.24, 0.42)])


def pattern(k, s=502):
    """Checks of sarongs, stripes, batik, flowers, saree borders and plain weave."""
    rng = np.random.default_rng(900 + k)
    y, x = np.mgrid[0:s, 0:s] / s
    pick = [k * 7 % len(DYES)]                                 # every dye is the ground of some cloth
    while len(pick) < 3:                                       # the others must show on it
        q = int(rng.integers(len(DYES)))
        if all(np.abs(DYES[q] - DYES[p]).sum() > 0.45 for p in pick):
            pick.append(q)
    c = [np.clip(DYES[p] * rng.uniform(0.9, 1.08) + rng.normal(0, 0.02, 3), 0.03, 0.95) for p in pick]
    kind, a = k % 8, np.zeros((s, s, 3)) + c[0]
    if kind == 0:                                              # a checked sarong
        n = int(rng.choice([4, 6, 9]))
        for axis in (x, y):
            for w, col in ((0.30, c[1]), (0.06, c[2])):
                on = (np.mod(axis * n + (0.5 if w < 0.1 else 0), 1) < w)[..., None]
                a = a + (col - a) * on * 0.5
    elif kind == 1:                                            # shirt stripes
        n = int(rng.choice([18, 26, 40]))
        a = np.where((np.mod(x * n, 1) < rng.uniform(0.15, 0.5))[..., None], c[1], a)
    elif kind == 2:                                            # flowers on a repeat
        for i in range(int(rng.integers(14, 26))):
            px, py, r = rng.random(), rng.random(), rng.uniform(0.04, 0.09)
            dx, dy = (x - px + 0.5) % 1 - 0.5, (y - py + 0.5) % 1 - 0.5
            d, t = np.hypot(dx, dy), np.arctan2(dy, dx)
            on = d < r * (0.65 + 0.35 * np.cos(t * 5 + i))
            a = np.where(on[..., None], c[1 + i % 2], a)
            a = np.where((d < r * 0.22)[..., None], np.array([0.95, 0.8, 0.3]), a)
    elif kind == 3:                                            # batik: rings with cracks of wax
        for i in range(9):
            px, py, r = rng.random(), rng.random(), rng.uniform(0.08, 0.2)
            d = np.hypot((x - px + 0.5) % 1 - 0.5, (y - py + 0.5) % 1 - 0.5)
            a = np.where((np.mod(d * 40, 1) < 0.35)[..., None] & (d < r)[..., None], c[1], np.where((d < r)[..., None], c[2] * 0.8, a))
        crack = ndi.gaussian_filter(rng.random((s, s)), 5, mode="wrap")
        a = np.where((np.abs(crack - np.median(crack)) < 0.0009)[..., None], np.array([0.9, 0.88, 0.8]), a)
    elif kind == 4:                                            # a saree: plain with a woven border along one side
        gold = np.array([0.85, 0.62, 0.22])
        on = y > 0.80
        zig = np.abs(np.mod(x * 14, 1) - 0.5) * 0.12
        a = np.where(on[..., None], c[1], a)
        a = np.where((on & ((np.abs(y - 0.83) < 0.012) | (np.abs(y - 0.97) < 0.012) | (np.abs(y - 0.87 - zig) < 0.014)))[..., None], gold, a)
        a = np.where((~on & (np.hypot(np.mod(x * 7, 1) - 0.5, np.mod(y * 7, 1) - 0.5) < 0.11))[..., None], gold, a)
    elif kind == 5:                                            # small dots
        n = int(rng.choice([14, 22]))
        a = np.where((np.hypot(np.mod(x * n + 0.5 * (np.floor(y * n) % 2), 1) - 0.5, np.mod(y * n, 1) - 0.5) < 0.22)[..., None], c[1], a)
    elif kind == 6:                                            # leaves that lean both ways
        n = 7
        u, v = np.mod(x * n, 1) - 0.5, np.mod(y * n, 1) - 0.5
        lean = np.where((np.floor(x * n) + np.floor(y * n)) % 2 > 0, 1, -1)
        p, q = (u + lean * v) * 0.707, (v - lean * u) * 0.707
        a = np.where(((p / 0.48) ** 2 + (q / 0.17) ** 2 < 1)[..., None], c[1], a)
        a = np.where(((np.abs(q) < 0.02) & (np.abs(p) < 0.44))[..., None], c[2], a)
    threads = s / 2.2
    weave = 0.5 * np.sin(x * threads * math.tau / 2.2) * np.sign(np.sin(y * threads * math.tau / 4.4)) + 0.5 * np.sin(y * threads * math.tau / 2.2)
    a = a * (1 + 0.05 * weave + ndi.gaussian_filter(rng.normal(0, 0.05, (s, s)), 1.2))[..., None]
    return np.clip(a * 255, 0, 255).astype(np.uint8), weave


def cloth():
    diff, nor, arm, table = np.zeros((SIDE, SIDE, 3), np.uint8), np.zeros((SIDE, SIDE, 3), np.uint8), np.zeros((SIDE, SIDE, 3), np.uint8), {}
    for k in range(64):
        a, weave = pattern(k)
        x, y = k % 8 * 512, k // 8 * 512
        diff[y:y + 512, x:x + 512] = np.pad(a, ((5, 5), (5, 5), (0, 0)), "edge")
        gy, gx = np.gradient(ndi.gaussian_filter(np.pad(weave, 5, "edge"), 0.6))
        n = np.stack([-gx * 0.35, gy * 0.35, np.ones_like(gx)], 2)
        nor[y:y + 512, x:x + 512] = (n / np.linalg.norm(n, axis=2, keepdims=True) * 0.5 + 0.5) * 255
        arm[y:y + 512, x:x + 512] = (255, 214, 0)
        line = a.reshape(-1, 3) / 255
        table[f"cloth{k}"] = dict(sheet="inside_cloth", group=["check", "stripe", "flower", "batik", "saree", "dot", "leaves", "plain"][k % 8], box=[(x + 5) / SIDE, (y + 5) / SIDE, (x + 507) / SIDE, (y + 507) / SIDE], aspect=1.0, edge=[round(float(v), 4) for v in (line ** 2.2).mean(0)])
    save("inside_cloth", diff, nor, arm)
    print("inside_cloth: 64 patterns")
    return table


# ---------------------------------------------------------------- the pictures of the scanned objects

LARGE = ("old_tyre", "plastic_monobloc_chair_01", "bananas", "cement_bag", "plastic_crate_02", "strawberry_chocolate_cake", "cardboard_box_01", "stationery_supplies")


def things():
    """8 pictures of 1024 dots and the rest of 512. UVs stay inside their cell."""
    diff, nor, arm, table = np.zeros((SIDE, SIDE, 3), np.uint8), np.zeros((SIDE, SIDE, 3), np.uint8), np.zeros((SIDE, SIDE, 3), np.uint8), {}
    names_ = sorted((p.stem for p in (OUT / "scans").glob("*.npz")), key=lambda n: (n not in LARGE, n))
    for k, name in enumerate(names_):
        big = name in LARGE
        s = 1024 if big else 512
        x, y = ((k % 4) * 1024, (k // 4) * 1024) if big else ((k - len(LARGE)) % 8 * 512, 2048 + (k - len(LARGE)) // 8 * 512)
        folder = HAVEN / name / "textures"
        find = lambda key: next((p for p in sorted(folder.glob(f"*{key}*"), key=lambda p: len(p.name))), None)
        read = lambda key: np.asarray(Image.open(find(key)).convert("RGB").resize((s, s), Image.LANCZOS))
        diff[y:y + s, x:x + s], nor[y:y + s, x:x + s] = read("_diff_"), read("_nor_gl_")
        if find("_arm_"):
            arm[y:y + s, x:x + s] = read("_arm_")
        else:
            arm[y:y + s, x:x + s] = np.stack([np.full((s, s), 255), read("_rough_")[..., 0], np.zeros((s, s))], 2)
        edge = (np.median(diff[y:y + s, x:x + s].reshape(-1, 3), 0) / 255) ** 2.2
        table[name] = dict(sheet="inside_things", group="scan", box=[x / SIDE, y / SIDE, (x + s) / SIDE, (y + s) / SIDE], aspect=1.0, edge=[round(float(v), 4) for v in edge])
    save("inside_things", diff, nor, arm)
    print(f"inside_things: {len(names_)} objects")
    return table


if __name__ == "__main__":
    need_shaping()
    assert GOODS.exists()
    listing = OUT / "sheets.json"
    made = json.loads(listing.read_text()) if listing.exists() else {}
    for fn in (packets, wares, cloth, things):
        if len(sys.argv) < 2 or fn.__name__ in sys.argv[1:]:
            made = {n: s for n, s in made.items() if s["sheet"] != "inside_" + fn.__name__} | fn()
    listing.write_text(json.dumps(made, indent=0))
