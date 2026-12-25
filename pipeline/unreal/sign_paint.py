"""The tools the boards are drawn with: shaped text, icons, pictures of goods, and what sun, rain and rust do to a board."""
import functools
import math
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont, features
from scipy import ndimage as ndi

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from config import WORK

FONTS = WORK / "unreal" / "signs" / "fonts"
GOODS = WORK / "goods"                                       # renders of Poly Haven models (CC0), made by blender/goods.py
LATIN = {
    "heavy": [("Anton-Regular", None), ("BebasNeue-Regular", None), ("ArchivoBlack-Regular", None), ("PassionOne-Bold", None), ("Oswald_wght", 700), ("Poppins-Bold", None), ("Montserrat_wght", 850),
              ("Arimo_wght", 700), ("Rubik_wght", 800), ("AlfaSlabOne-Regular", None), ("RussoOne-Regular", None), ("Poppins-ExtraBoldItalic", None)],
    "fine": [("Montserrat_wght", 650), ("PlayfairDisplay_wght", 800), ("Cinzel_wght", 750), ("Poppins-Medium", None), ("Lobster-Regular", None), ("Righteous-Regular", None), ("KaushanScript-Regular", None),
             ("Oswald_wght", 500), ("Arimo_wght", 600), ("GreatVibes-Regular", None)],
    "hand": [("Arimo_wght", 700), ("PassionOne-Bold", None), ("AlfaSlabOne-Regular", None), ("Lobster-Regular", None), ("Oswald_wght", 650), ("ArchivoNarrow_wght", 700), ("BebasNeue-Regular", None), ("Pacifico-Regular", None)],
    "small": [("Arimo_wght", 650), ("Poppins-Medium", None), ("ArchivoNarrow_wght", 650), ("Oswald_wght", 500)],
}
SINHALA = {"heavy": [("GemunuLibre_wght", 800), ("Yaldevi_wght", 700), ("StickNoBills_wght", 800), ("NotoSansSinhala_wdth_wght", (85, 850)), ("AbhayaLibre-ExtraBold", None), ("NotoSerifSinhala_wdth_wght", (90, 850))],
           "fine": [("Yaldevi_wght", 600), ("NotoSansSinhala_wdth_wght", (100, 600)), ("GemunuLibre_wght", 600), ("NotoSerifSinhala_wdth_wght", (100, 700))],
           "hand": [("AbhayaLibre-ExtraBold", None), ("StickNoBills_wght", 700), ("GemunuLibre_wght", 700), ("NotoSerifSinhala_wdth_wght", (85, 800))],
           "small": [("NotoSansSinhala_wdth_wght", (90, 650)), ("GemunuLibre_wght", 650)]}
TAMIL = {"heavy": [("NotoSansTamil_wdth_wght", (85, 850)), ("MuktaMalar-ExtraBold", None), ("BalooThambi2_wght", 800), ("Coiny-Regular", None), ("Catamaran_wght", 850)],
         "fine": [("Catamaran_wght", 650), ("HindMadurai-Bold", None)], "hand": [("NotoSerifTamil_wdth_wght", (90, 800)), ("HindMadurai-Bold", None)], "small": [("NotoSansTamil_wdth_wght", (90, 650)), ("HindMadurai-Bold", None)]}


def need_shaping():
    """Sinhala and Tamil vowels join their letters only with Raqm. Without it the words fall apart, so rather stop."""
    if not features.check("raqm"):
        raise SystemExit("Sinhala and Tamil need Raqm: export DYLD_FALLBACK_LIBRARY_PATH=/opt/homebrew/lib")


@functools.lru_cache(4096)
def font(spec, size):
    f = ImageFont.truetype(str(FONTS / f"{spec[0]}.ttf"), size, layout_engine=ImageFont.Layout.RAQM)
    if spec[1]:
        names = [a["name"] for a in f.get_variation_axes()]
        want = spec[1] if isinstance(spec[1], tuple) else (spec[1],)
        if len(want) == 2 and names[0] in (b"Weight", "Weight"):
            want = want[::-1]
        f.set_variation_by_axes(list(want))
    return f


def script_of(text):
    return "si" if any("\u0d80" <= c <= "\u0dff" for c in text) else "ta" if any("\u0b80" <= c <= "\u0bff" for c in text) else "en"


def pick_font(text, look, k):
    group = {"si": SINHALA, "ta": TAMIL, "en": LATIN}[script_of(text)][look]
    return group[k % len(group)]


def rgb(h):
    return tuple(int(h[i:i + 2], 16) for i in (1, 3, 5))


def mix(a, b, t):
    return tuple(int(round(p + (q - p) * t)) for p, q in zip(a, b))


def bright(c):
    return (0.3 * c[0] + 0.59 * c[1] + 0.11 * c[2]) / 255


class Words:
    """A line of text as a mask, cropped to its ink, with the same line drawn thicker on demand for outlines."""

    def __init__(self, text, spec, box_w, box_h, narrow=0.78, wide=1.12):
        l, t, r, b = font(spec, 200).getbbox(text)
        w, h = max(r - l, 1) / 200, max(b - t, 1) / 200
        size = min(box_h / h, box_w / w / narrow)
        self.text, self.spec, self.size = text, spec, max(int(size), 4)
        l, t, r, b = font(spec, self.size).getbbox(text)
        self.stretch = min(max(box_w / max(r - l, 1), narrow), wide) if r - l > box_w else 1.0
        self.box = (l, t, r, b)
        self.w, self.h = int(round((r - l) * self.stretch)), b - t

    def mask(self, grow=0):
        """The mask and its margin on every side."""
        l, t, r, b = self.box
        pad = grow + 2
        im = Image.new("L", (r - l + 2 * pad, b - t + 2 * pad))
        ImageDraw.Draw(im).text((pad - l, pad - t), self.text, font=font(self.spec, self.size), fill=255, stroke_width=grow, stroke_fill=255)
        if self.stretch != 1.0:
            im = im.resize((max(int(round(im.width * self.stretch)), 1), im.height), Image.LANCZOS)
        return im, int(round(pad * self.stretch)), pad


class Board:
    """A board while it is drawn, at twice its final size: colour, height in millimetres, roughness, and what shines at night."""

    def __init__(self, w, h, back, rough=0.45):
        self.w, self.h = w, h
        self.color = Image.new("RGB", (w, h), back)
        self.height = Image.new("L", (w, h), 128)                  # 128 is the face, three steps to a millimetre: PIL cannot blend floats
        self.rough = Image.new("L", (w, h), int(rough * 255))
        self.light = Image.new("L", (w, h), 0)
        self.solid = None                                     # a mask when the board is only letters on something else

    def paste(self, fill, at, mask, rise=None, rough=None, light=None):
        at = (int(at[0]), int(at[1]))
        if isinstance(fill, Image.Image):
            self.color.paste(fill, at, mask)
        else:
            self.color.paste(fill, (*at, at[0] + mask.width, at[1] + mask.height), mask)
        area = (*at, at[0] + mask.width, at[1] + mask.height)
        if rise is not None:
            self.height.paste(128 + int(round(rise * 3)), area, mask)
        if rough is not None:
            self.rough.paste(int(rough * 255), area, mask)
        if light is not None:
            self.light.paste(int(light * 255), area, mask)
        if self.solid is not None:
            self.solid.paste(255, area, mask)

    def write(self, words, x, y, fill, outline=None, outline2=None, shade=None, drop=None, rise=None, rough=None, light=None):
        """outline: (colour, dots), shade: (colour, dots to the right, dots down) for painted block shadows, drop: (dots, softness) for a soft one."""
        if drop:
            m, px, py = words.mask(outline[1] if outline else 0)
            big = Image.new("L", (m.width + 6 * drop[1], m.height + 6 * drop[1]))
            big.paste(m, (3 * drop[1], 3 * drop[1]))
            big = big.filter(ImageFilter.GaussianBlur(drop[1])).point(lambda v: int(v * 0.55))
            solid, self.solid = self.solid, None
            self.paste((10, 10, 14), (x - px - 3 * drop[1] + drop[0], y - py - 3 * drop[1] + drop[0]), big)
            self.solid = solid
        if shade:
            m, px, py = words.mask(outline[1] if outline else 0)
            steps = max(abs(shade[1]), abs(shade[2]), 1)
            for s in range(steps, 0, -max(steps // 14, 1)):
                self.paste(shade[0], (x - px + shade[1] * s / steps, y - py + shade[2] * s / steps), m)
        for line in (outline2, outline):
            if line:
                m, px, py = words.mask(line[1])
                self.paste(line[0], (x - px, y - py), m, rise=rise)
        m, px, py = words.mask()
        if isinstance(fill, tuple) and isinstance(fill[0], tuple):
            fill = ramp(m.width, m.height, fill[0], fill[1])
        self.paste(fill, (x - px, y - py), m, rise=rise, rough=rough, light=light)

    def shape(self, draw, fill, **how):
        """Paints whatever draw(ImageDraw) covers."""
        m = Image.new("L", (self.w, self.h))
        draw(ImageDraw.Draw(m))
        self.paste(fill, (0, 0), m, **how)


def ramp(w, h, a, b, across=False):
    t = np.linspace(0, 1, w if across else h)[None, :, None] if across else np.linspace(0, 1, h)[:, None, None]
    return Image.fromarray((np.array(a) + (np.array(b) - np.array(a)) * np.broadcast_to(t, (h, w, 1))).astype(np.uint8))


@functools.lru_cache(400)
def goods(name):
    im = Image.open(GOODS / f"{name}.png").convert("RGBA")
    im = im.crop(im.getchannel("A").getbbox())
    lit = im.convert("RGB").point(lambda v: int(255 * (v / 255) ** 0.72))       # printers brighten their pictures
    lit.putalpha(im.getchannel("A"))
    return lit


@functools.lru_cache(256)
def icon(name, size, back=False):
    """A plain sign for a trade as a mask, `size` dots high. Drawn four times as large, then made smaller."""
    s = 256
    im = Image.new("L", (s, s))
    d = ImageDraw.Draw(im)

    def line(*p, w=20):
        d.line(p, fill=255, width=w, joint="curve")
        for q in (p[0], p[-1]):
            d.ellipse([q[0] - w / 2, q[1] - w / 2, q[0] + w / 2, q[1] + w / 2], fill=255)

    def hole(*box):
        d.ellipse(box, fill=0)

    if name == "cross":
        d.rounded_rectangle([98, 26, 158, 230], 8, fill=255), d.rounded_rectangle([26, 98, 230, 158], 8, fill=255)
    elif name == "scissors":
        line((70, 30), (168, 176), w=20), line((186, 30), (88, 176), w=20)
        for x in (62, 194):
            d.ellipse([x - 38, 160, x + 38, 236], fill=255), hole(x - 18, 180, x + 18, 216)
    elif name == "phone":
        d.rounded_rectangle([74, 16, 182, 240], 20, fill=255), d.rectangle([88, 44, 168, 196], fill=0), hole(116, 206, 140, 230)
    elif name == "cup":
        d.polygon([(48, 96), (184, 96), (166, 214), (66, 214)], fill=255), d.arc([160, 108, 232, 184], -90, 100, fill=255, width=18), d.rectangle([34, 222, 198, 236], fill=255)
        for x in (86, 116, 146):
            line((x, 78), (x + 10, 56), (x, 36), w=9)
    elif name == "cake":
        d.rounded_rectangle([36, 128, 220, 222], 14, fill=255), d.rectangle([36, 164, 220, 176], fill=0), d.rounded_rectangle([64, 76, 192, 130], 12, fill=255)
        line((128, 70), (128, 40), w=12), d.ellipse([116, 14, 140, 44], fill=255)
    elif name == "book":
        d.polygon([(122, 62), (36, 38), (36, 200), (122, 226)], fill=255), d.polygon([(134, 62), (220, 38), (220, 200), (134, 226)], fill=255)
    elif name == "wrench":
        line((78, 178), (166, 90), w=36), d.ellipse([132, 24, 232, 124], fill=255), d.polygon([(182, 74), (236, 0), (256, 60)], fill=0), d.ellipse([30, 150, 106, 226], fill=255), hole(52, 172, 84, 204)
    elif name == "gear":
        for k in range(8):
            a = k * math.pi / 4
            line((128 + 60 * math.cos(a), 128 + 60 * math.sin(a)), (128 + 98 * math.cos(a), 128 + 98 * math.sin(a)), w=36)
        d.ellipse([52, 52, 204, 204], fill=255), hole(94, 94, 162, 162)
    elif name == "tyre":
        d.ellipse([16, 16, 240, 240], fill=255), hole(62, 62, 194, 194), d.ellipse([80, 80, 176, 176], fill=255), hole(112, 112, 144, 144)
        for k in range(5):
            a = k * 2 * math.pi / 5
            hole(128 + 34 * math.cos(a) - 8, 128 + 34 * math.sin(a) - 8, 128 + 34 * math.cos(a) + 8, 128 + 34 * math.sin(a) + 8)
    elif name == "shirt":
        d.polygon([(92, 40), (164, 40), (236, 84), (208, 130), (184, 116), (184, 224), (72, 224), (72, 116), (48, 130), (20, 84)], fill=255), d.pieslice([98, 14, 158, 70], 0, 180, fill=0)
    elif name == "shoe":
        d.polygon([(28, 84), (96, 76), (150, 132), (226, 152), (236, 184), (28, 184)], fill=255), d.rectangle([24, 192, 238, 210], fill=255)
    elif name == "glasses":
        for x in (72, 184):
            d.ellipse([x - 50, 90, x + 50, 182], fill=255), hole(x - 34, 106, x + 34, 166)
        line((112, 124), (144, 124), w=14)
    elif name == "gem":
        d.polygon([(70, 46), (186, 46), (236, 106), (128, 226), (20, 106)], fill=255), d.line([(20, 106), (236, 106)], fill=0, width=9), d.line([(90, 106), (128, 220), (166, 106), (128, 48), (90, 106)], fill=0, width=9)
    elif name == "leaf":
        d.pieslice([20, -60, 300, 220], 90, 180, fill=255), d.pieslice([-60, 20, 220, 300], -90, 0, fill=255), d.line([(20, 236), (190, 66)], fill=0, width=9), line((16, 240), (54, 202), w=12)
    elif name == "flower":
        for k in range(6):
            a = k * math.pi / 3
            d.ellipse([128 + 58 * math.cos(a) - 46, 128 + 58 * math.sin(a) - 46, 128 + 58 * math.cos(a) + 46, 128 + 58 * math.sin(a) + 46], fill=255)
        hole(98, 98, 158, 158), d.ellipse([108, 108, 148, 148], fill=255)
    elif name == "fish":
        d.ellipse([22, 74, 188, 182], fill=255), d.polygon([(168, 128), (238, 70), (222, 128), (238, 186)], fill=255), hole(56, 106, 76, 126)
    elif name == "chicken":
        d.ellipse([66, 96, 214, 216], fill=255), d.ellipse([34, 52, 110, 128], fill=255), d.polygon([(40, 84), (8, 96), (42, 106)], fill=255), d.polygon([(190, 130), (244, 66), (212, 180)], fill=255)
        line((120, 210), (116, 244), w=10), line((156, 210), (158, 244), w=10), d.ellipse([56, 32, 82, 62], fill=255), d.ellipse([74, 32, 98, 62], fill=255), hole(56, 76, 68, 88)
    elif name == "bolt":
        d.polygon([(150, 12), (56, 144), (118, 144), (98, 244), (204, 104), (138, 104)], fill=255)
    elif name == "basket":
        d.polygon([(24, 104), (232, 104), (204, 226), (52, 226)], fill=255), line((66, 100), (108, 32), w=14), line((190, 100), (148, 32), w=14)
        for x in (84, 114, 144, 174):
            d.rectangle([x - 5, 130, x + 5, 204], fill=0)
    elif name == "hammer":
        d.rounded_rectangle([44, 40, 180, 96], 10, fill=255), d.polygon([(180, 44), (232, 74), (180, 92)], fill=255), line((112, 96), (112, 226), w=28)
    elif name == "brush":
        d.rounded_rectangle([60, 24, 196, 96], 10, fill=255), d.rectangle([60, 104, 196, 142], fill=255), line((128, 150), (128, 230), w=28)
    elif name == "window":
        d.rectangle([36, 28, 220, 228], fill=255)
        for x in (54, 136):
            for y in (46, 136):
                d.rectangle([x, y, x + 66, y + 74], fill=0)
    elif name == "chair":
        d.rounded_rectangle([68, 20, 188, 134], 16, fill=255), d.rounded_rectangle([54, 142, 202, 174], 10, fill=255), line((72, 180), (64, 236), w=14), line((184, 180), (192, 236), w=14)
    elif name == "camera":
        d.rounded_rectangle([20, 70, 236, 214], 18, fill=255), d.polygon([(84, 72), (100, 42), (156, 42), (172, 72)], fill=255), hole(80, 94, 176, 190), d.ellipse([98, 112, 158, 172], fill=255)
    elif name == "gift":
        d.rectangle([40, 112, 216, 228], fill=255), d.rectangle([28, 76, 228, 106], fill=255), d.rectangle([118, 76, 138, 228], fill=0), d.arc([66, 20, 130, 82], 90, 360, fill=255, width=14), d.arc([126, 20, 190, 82], 180, 450, fill=255, width=14)
    elif name == "lamp":
        d.pieslice([40, 90, 216, 222], 0, 180, fill=255), d.rectangle([110, 206, 146, 236], fill=255), d.rectangle([76, 230, 180, 244], fill=255), d.polygon([(128, 16), (156, 100), (128, 136), (100, 100)], fill=255)
    elif name == "key":
        d.ellipse([24, 70, 132, 178], fill=255), hole(54, 100, 102, 148), d.rectangle([124, 112, 236, 136], fill=255), d.rectangle([184, 130, 200, 170], fill=255), d.rectangle([214, 130, 230, 164], fill=255)
    elif name == "car":
        d.polygon([(28, 142), (62, 134), (88, 84), (176, 84), (206, 134), (236, 146), (236, 184), (28, 184)], fill=255), d.polygon([(82, 132), (100, 98), (128, 98), (128, 132)], fill=0), d.polygon([(138, 98), (168, 98), (188, 132), (138, 132)], fill=0)
        for x in (78, 188):
            d.ellipse([x - 30, 156, x + 30, 216], fill=0), d.ellipse([x - 23, 163, x + 23, 209], fill=255)
    elif name == "computer":
        d.rounded_rectangle([24, 36, 232, 178], 12, fill=255), d.rectangle([42, 54, 214, 160], fill=0), d.polygon([(104, 178), (152, 178), (164, 216), (92, 216)], fill=255), d.rectangle([70, 214, 186, 228], fill=255)
    elif name == "call":
        d.arc([40, 40, 216, 216], 100, 170, fill=255, width=34), d.ellipse([24, 60, 84, 130], fill=255), d.ellipse([128, 172, 200, 232], fill=255)
    elif name == "arrow":
        d.polygon([(24, 100), (140, 100), (140, 48), (236, 128), (140, 208), (140, 156), (24, 156)], fill=255)
    else:
        raise ValueError(f"no icon called {name}")
    return im.resize((size, size), Image.LANCZOS)


class Weather:
    """Sheets of noise in metres (200 dots each metre), made once and cut at a random place for each board."""

    DOTS = 200

    def __init__(self, seed=5):
        rng = np.random.default_rng(seed)
        h, w = 1024, 4096

        def cloud(sizes, stretch=1.0):
            out = np.zeros((h, w), np.float32)
            for k, s in enumerate(sizes):
                small = rng.random((max(int(h / (s * stretch)), 2), max(int(w / s), 2)), np.float32)
                big = np.asarray(Image.fromarray(small).resize((w, h), Image.BICUBIC))
                out += big / (k * 0.6 + 1)
            out -= out.min()
            ranks = np.interp(out.ravel(), np.quantile(out[::4, ::4], np.linspace(0, 1, 257)), np.linspace(0, 1, 257))
            return ranks.reshape(h, w).astype(np.float32)     # every value equally common, so a threshold is a share of the surface

        self.cloud, self.fine = cloud([260, 110, 40, 14]), cloud([22, 9, 4, 2])
        self.streak = cloud([34, 13, 5], 26.0)
        self.blot = cloud([90, 30, 12, 5, 2.5])
        self.grain = rng.normal(0, 1, (h, w)).astype(np.float32)

    def cut(self, sheet, rng, w, h, per_metre):
        a = getattr(self, sheet)
        k = self.DOTS / per_metre
        sw, sh = min(max(int(w * k), 2), a.shape[1]), min(max(int(h * k), 2), a.shape[0])
        x, y = int(rng.integers(0, a.shape[1] - sw + 1)), int(rng.integers(0, a.shape[0] - sh + 1))
        part = a[y:y + sh, x:x + sw]
        return part if part.shape == (h, w) else np.asarray(Image.fromarray(part).resize((w, h), Image.BICUBIC if k < 1 else Image.BOX))


def soft(a, low, high):
    t = np.clip((a - low) / (high - low), 0, 1)
    return t * t * (3 - 2 * t)


def age_board(color, height, rough, kind, wear, rng, weather, per_metre, back):
    """What years outside do. Arrays at final size: colour 0 to 1 (h, w, 3), height in mm, roughness 0 to 1. Returns them and how worn each dot is."""
    h, w = height.shape
    cut = functools.partial(weather.cut, rng=rng, w=w, h=h, per_metre=per_metre)
    y = np.linspace(0, 1, h, dtype=np.float32)[:, None]
    edge = np.minimum(np.minimum(np.arange(w), np.arange(w)[::-1])[None, :], np.minimum(np.arange(h), np.arange(h)[::-1])[:, None]).astype(np.float32) / per_metre
    cloud, streak, fine, blot = cut("cloud"), cut("streak"), cut("fine"), cut("blot")
    worn = np.zeros((h, w), np.float32)
    sun = np.clip(wear * {"flex": 0.55, "painted": 0.42, "lightbox": 0.3, "raised": 0.15, "wall_painting": 0.5}[kind] * (0.75 + 0.5 * cloud), 0, 0.75)[..., None]
    grey = color.mean(2, keepdims=True)
    pale = 0.55 * grey + 0.45 * color
    lost = np.array([1.0, 0.72, 0.5], np.float32)             # red ink goes first, blue lasts
    color = color + (pale * 0.8 + 0.2 - color) * sun * (0.45 + 0.55 * lost * (color / np.maximum(color.max(2, keepdims=True), 0.05)))
    if kind == "painted" and wear > 0.25:                      # rust comes through at the edges and in spots, and runs down
        spots = soft(blot, 1 - 0.10 * wear * wear, 1 - 0.05 * wear * wear) + soft(blot + 0.55 * np.exp(-edge / 0.03) * wear, 1.0, 1.12)
        spots = np.clip(spots, 0, 1)
        n = max(int(0.16 * per_metre), 1)
        run = ndi.uniform_filter1d(spots, 2 * n + 1, axis=0, origin=-n + 0, mode="constant") * 2.2 * soft(streak, 0.35, 0.9)
        rust = np.stack([0.36 + 0.14 * fine, 0.17 + 0.07 * fine, 0.07 + 0.03 * fine], 2)
        a = np.clip(spots + 0.55 * np.clip(run, 0, 1), 0, 1)[..., None] * 0.92
        color, rough, worn = color + (rust - color) * a, rough + (0.92 - rough) * a[..., 0], np.maximum(worn, a[..., 0])
        height = height - spots * 0.5 + (fine - 0.5) * spots * 0.8
    if kind in ("painted", "wall_painting") and wear > 0.35:   # paint that came off
        gone = soft(cloud * 0.4 + blot * 0.6, 0.98 - 0.17 * wear, 1.0 - 0.17 * wear)[..., None]
        under = np.array(mix(rgb(back), (205, 203, 196), 0.7), np.float32) / 255
        color, height, worn = color + (under * (0.85 + 0.25 * fine[..., None]) - color) * gone, height - gone[..., 0] * 0.25, np.maximum(worn, gone[..., 0])
    if kind in ("flex", "lightbox", "raised") and wear > 0.75 and rng.random() < 0.5:   # printed film that flakes off
        gone = soft(blot * 0.6 + cloud * 0.4, 0.965 - 0.05 * wear, 0.975 - 0.05 * wear)[..., None]
        color, worn = color + (0.84 - color) * gone, np.maximum(worn, gone[..., 0])
    dust = np.clip(wear * (0.18 * cloud + 0.30 * np.exp(-edge / 0.05) * (0.4 + fine) + 0.42 * soft(streak, 0.55, 1.0) * np.exp(-y * 1.6) + 0.22 * soft(y + 0.35 * cloud, 0.85, 1.25)), 0, 0.7)
    soil = np.array([0.40, 0.35, 0.28], np.float32)
    color, rough, worn = color + (soil - color) * dust[..., None] * 0.8, rough + (0.88 - rough) * dust, np.maximum(worn, dust)
    if wear > 0.4:                                            # black mould, as everywhere in this climate
        damp = {"flex": 0.35, "painted": 0.7, "lightbox": 0.35, "raised": 0.3, "wall_painting": 1.0}[kind] * wear
        mould = soft(fine * 0.45 + blot * 0.35 + 0.35 * np.exp(-edge / 0.06) + 0.12 * (y > 0.8), 1.02 - 0.16 * damp, 1.24 - 0.10 * damp) * 0.75
        color, rough, worn = color + (np.array([0.10, 0.11, 0.09], np.float32) - color) * mould[..., None], rough + (0.95 - rough) * mould, np.maximum(worn, mould)
    color = color * (1 + 0.012 * cut("grain"))[..., None]
    color = color.mean(2, keepdims=True) + (color - color.mean(2, keepdims=True)) * 0.90        # printing ink and enamel are never as strong as a screen
    return np.clip(color * 0.96, 0.012, 0.90), height, np.clip(rough, 0.05, 1), np.clip(worn, 0, 1)
