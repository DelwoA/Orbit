"""Draw packets, posters and advertisements with made-up brands: for the shelves of the shops and for the boards on their walls.

Writes data/work/shops/labels.png (8 x 8 packet fronts of 256 x 384) and posters.png (4 x 3 of 512 x 704), which pipeline/blender/shops.py
puts into the rooms, and three pages of advertisements (see ad_pages), game/world/signs/ads_*.jpg, that follow the pages of shop signs.
Pictures of things come from pipeline/blender/goods.py. No real brand, person or telephone number appears on any of them.
"""
import colorsys
import random

from PIL import Image, ImageDraw, ImageFilter

from config import GAME, WORK
from signs import LATIN, SINHALA, font, is_sinhala, need_shaping
from words import CARE, FOOD, NAMES, SI, THINGS

GOODS = WORK / "goods"
OUT = WORK / "shops"


def rgb(h, s, v):
    return tuple(int(255 * c) for c in colorsys.hsv_to_rgb(h % 1.0, s, v))


def write(d, text, box, fill, rng, bold=None, edge=None, left=False):
    """Text as large as fits into the box."""
    if not text:
        return
    x0, y0, x1, y1 = [int(v) for v in box]
    fonts = SINHALA if is_sinhala(text) else LATIN
    spec = bold or fonts[rng.randrange(len(fonts))]
    size = max(8, int((y1 - y0) * 1.1))
    while size > 7:
        f = font(spec, size)
        b = d.textbbox((0, 0), text, font=f, stroke_width=max(1, size // 14) if edge else 0)
        if b[2] - b[0] <= x1 - x0 and b[3] - b[1] <= y1 - y0:
            break
        size = int(size * 0.93)
    x = x0 - b[0] if left else (x0 + x1 - b[2] + b[0]) / 2 - b[0]
    d.text((x, (y0 + y1 - b[3] + b[1]) / 2 - b[1]), text, font=f, fill=fill, stroke_width=max(1, size // 14) if edge else 0, stroke_fill=edge)


def fade(size, a, b, side=False):
    ramp = Image.linear_gradient("L").resize(size) if not side else Image.linear_gradient("L").rotate(90).resize(size)
    return Image.composite(Image.new("RGB", size, b), Image.new("RGB", size, a), ramp)


def paste(im, name, box, shadow=True):
    """A thing, cut out, as large as fits into the box."""
    path = GOODS / f"{name}.png"
    if not name or not path.exists():
        return False
    thing = Image.open(path).convert("RGBA")
    thing = thing.crop(thing.getchannel("A").getbbox())
    x0, y0, x1, y1 = [int(v) for v in box]
    k = min((x1 - x0) / thing.width, (y1 - y0) / thing.height)
    thing = thing.resize((max(1, int(thing.width * k)), max(1, int(thing.height * k))), Image.LANCZOS)
    at = ((x0 + x1 - thing.width) // 2, (y0 + y1 - thing.height) // 2)
    if shadow:
        dark = Image.new("RGBA", im.size, (0, 0, 0, 0))
        dark.paste((0, 0, 0, 120), (at[0] + 4, at[1] + 7), thing.getchannel("A"))
        im.paste(Image.new("RGB", im.size), (0, 0), dark.filter(ImageFilter.GaussianBlur(7)).getchannel("A"))
    im.paste(thing, at, thing)
    return True


def powder(im, box, hue, rng):
    """A heap of grain, powder or tablets for things nobody photographed."""
    x0, y0, x1, y1 = [int(v) for v in box]
    layer = Image.new("RGBA", im.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    mid, w, h = (x0 + x1) / 2, (x1 - x0) / 2, y1 - y0
    for i in range(420):
        t = rng.random() ** 0.6
        x = mid + rng.gauss(0, 0.40) * w * t
        y = y0 + h * (0.25 + 0.72 * t) - abs(x - mid) / w * h * 0.1
        r = max(2, w * 0.045)
        d.ellipse([x - r, y - r * 0.6, x + r, y + r * 0.6], fill=rgb(hue + rng.uniform(-0.015, 0.015), 0.75, 0.45 + 0.5 * rng.random()) + (255,))
    im.paste(layer, (0, 0), layer)


def packet(rng, what, w=256, h=384):
    words, sinhala, picture, hue = what
    i = rng.randrange(len(NAMES))
    pale = rng.random() < 0.3
    a = rgb(hue, 0.12 if pale else 0.85, 0.95 if pale else 0.75)
    b = rgb(hue + rng.uniform(-0.05, 0.05), 0.25 if pale else 0.95, 0.88 if pale else 0.38)
    im = fade((w, h), a, b)
    d = ImageDraw.Draw(im)
    ink = rgb(hue, 0.95, 0.35) if pale else (255, 255, 255)
    second = rgb(hue + 0.5, 0.85, 0.85) if pale else rgb(0.13, 0.75, 1.0)
    shape = rng.randrange(4)
    if shape == 0:
        d.ellipse([-w * 0.3, h * 0.42, w * 1.3, h * 1.25], fill=(250, 246, 232))
    elif shape == 1:
        d.polygon([(0, h * 0.52), (w, h * 0.40), (w, h * 0.86), (0, h * 0.94)], fill=(252, 250, 242))
    elif shape == 2:
        d.ellipse([w * 0.1, h * 0.40, w * 0.9, h * 0.40 + w * 0.8], fill=(253, 250, 240), outline=second, width=5)
    else:
        d.rectangle([0, h * 0.40, w, h * 0.44], fill=second)
    if not paste(im, picture, (w * 0.14, h * 0.46, w * 0.86, h * 0.84)):
        powder(im, (w * 0.16, h * 0.46, w * 0.84, h * 0.84), hue if hue not in (0.55, 0.58) else 0.12, rng)
    d = ImageDraw.Draw(im)
    if rng.random() < 0.5:
        d.rounded_rectangle([w * 0.08, h * 0.05, w * 0.92, h * 0.23], 18, fill=second if not pale else ink)
        write(d, NAMES[i], (w * 0.12, h * 0.07, w * 0.88, h * 0.21), (255, 255, 255) if pale else rgb(hue, 0.9, 0.3), rng)
    else:
        write(d, NAMES[i], (w * 0.08, h * 0.05, w * 0.92, h * 0.22), ink, rng, edge=None if pale else rgb(hue, 1, 0.25))
    write(d, words.upper() if rng.random() < 0.5 else words, (w * 0.10, h * 0.26, w * 0.90, h * 0.34), ink, rng)
    write(d, sinhala, (w * 0.16, h * 0.86, w * 0.84, h * 0.93), ink if shape != 0 else rgb(hue, 0.95, 0.35), rng)
    d.text((w * 0.70, h * 0.945), rng.choice(["400 g", "1 kg", "250 g", "80 g", "500 ml", "200 g"]), font=font(("Poppins-Bold.ttf", None), 13), fill=ink if shape != 0 else rgb(hue, 0.95, 0.35))
    if rng.random() < 0.35:
        d.ellipse([w * 0.68, h * 0.36, w * 0.95, h * 0.36 + w * 0.27], fill=(225, 30, 30))
        write(d, rng.choice(["NEW", "+20%", "FREE"]), (w * 0.71, h * 0.38, w * 0.92, h * 0.36 + w * 0.22), (255, 255, 255), rng, ("Poppins-Bold.ttf", None))
    return im


def phone_box(rng, w=256, h=384):
    hue = rng.random()
    im = Image.new("RGB", (w, h), rng.choice([(244, 244, 246), (20, 20, 24), (236, 240, 246)]))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([w * 0.27, h * 0.12, w * 0.73, h * 0.74], 20, fill=(12, 12, 14))
    im.paste(fade((int(w * 0.42), int(h * 0.58)), rgb(hue, 0.7, 0.95), rgb(hue + 0.25, 0.9, 0.5)), (int(w * 0.29), int(h * 0.14)))
    ink = (30, 30, 34) if im.getpixel((2, 2))[0] > 128 else (235, 235, 238)
    write(d, rng.choice(NAMES) + " " + rng.choice(["X5", "A20", "Note 9", "Pro", "S3"]), (w * 0.14, h * 0.79, w * 0.86, h * 0.88), ink, rng, ("Montserrat_wght.ttf", 800))
    return im


def packets():
    rng = random.Random(11)
    page = Image.new("RGB", (2048, 3072))
    for i in range(64):
        kind = i // 8                                       # rows: 0 to 3 food, 4 and 5 care and medicine, 6 things, 7 phones
        im = packet(rng, FOOD[i % len(FOOD)]) if kind < 4 else packet(rng, CARE[i % len(CARE)]) if kind < 6 else packet(rng, THINGS[1 + i % 6]) if kind == 6 else phone_box(rng)
        page.paste(im, (i % 8 * 256, i // 8 * 384))
    page.save(OUT / "labels.png")


def advert(rng, w, h, theme):
    """One advertisement in any shape: (English, Sinhala, line below, picture, hue)."""
    en, si, line, picture, hue = theme
    wide = w > h
    light = rng.random() < 0.35
    a = rgb(hue, 0.10 if light else 0.88, 0.97 if light else 0.80)
    b = rgb(hue + 0.04, 0.22 if light else 0.95, 0.90 if light else 0.35)
    im = fade((w, h), a, b, side=wide)
    layer = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    for k in range(5):                                     # large soft circles and slanted bands
        r = rng.uniform(0.2, 0.7) * max(w, h) * 0.5
        x, y = rng.uniform(0, w), rng.uniform(0, h)
        d.ellipse([x - r, y - r, x + r, y + r], fill=rgb(hue + rng.uniform(-0.08, 0.08), 0.7, 0.95) + (36,))
    im.paste(layer, (0, 0), layer)
    ink = rgb(hue, 0.95, 0.32) if light else (255, 255, 255)
    warm = rgb(0.0, 0.9, 0.8) if light else rgb(0.14, 0.85, 1.0)
    brand = NAMES[rng.randrange(len(NAMES))]
    if wide:
        left = rng.random() < 0.5
        box = (w * 0.02, h * 0.06, w * 0.30, h * 0.94) if left else (w * 0.70, h * 0.06, w * 0.98, h * 0.94)
        shown = paste(im, picture, box)
        x0, x1 = (w * 0.33, w * 0.97) if left and shown else (w * 0.04, w * 0.67) if shown else (w * 0.05, w * 0.95)
        d = ImageDraw.Draw(im)
        write(d, si, (x0, h * 0.07, x1, h * 0.52), ink, rng, edge=None if light else rgb(hue, 1, 0.2))
        write(d, en.upper(), (x0, h * 0.55, x1, h * 0.75), warm, rng)
        d.rectangle([x0, h * 0.79, x1, h * 0.94], fill=ink)
        write(d, brand + "  |  " + line, (x0 + 8, h * 0.80, x1 - 8, h * 0.93), a if not light else (255, 255, 255), rng, ("Poppins-SemiBold.ttf", None))
    else:
        d = ImageDraw.Draw(im)
        d.rectangle([0, 0, w, h * 0.13], fill=warm)
        write(d, brand, (w * 0.06, h * 0.015, w * 0.94, h * 0.115), (255, 255, 255) if light else rgb(hue, 0.95, 0.3), rng)
        shown = paste(im, picture, (w * 0.08, h * 0.17, w * 0.92, h * 0.50))
        d = ImageDraw.Draw(im)
        top = 0.53 if shown else 0.20
        words = si.split(" ")
        step = min(0.13, (0.80 - top) / max(1, len(words)))
        for k, word in enumerate(words):
            write(d, word, (w * 0.05, h * (top + step * k), w * 0.95, h * (top + step * (k + 0.88))), ink, rng, SINHALA[0], None if light else rgb(hue, 1, 0.2))
        write(d, en.upper(), (w * 0.06, h * 0.82, w * 0.94, h * 0.89), warm, rng)
        write(d, line, (w * 0.06, h * 0.91, w * 0.94, h * 0.97), ink, rng, ("Poppins-SemiBold.ttf", None))
    return im


THEMES = [("Ceylon Tea", "සුවඳ තේ කෝප්පයක්", "Fresh from the hills", "tea_set_01", 0.30), ("Fresh Bakes", "උණු උණු පාන්", "Every morning from 5", "croissant", 0.07),
          ("Paint", "ගෙදරට අලුත් පාටක්", "2,000 colours", "spray_paint_bottles", 0.60), ("Tyres", "ටයර් අඩු මිලට", "All sizes", "old_tyre", 0.12),
          ("Cooking Gas", "ගෑස් ගෙදරටම", "Free delivery", "small_lpg_tank", 0.58), ("Air Condition", "සිසිල් ගෙදරක්", "Fixed in one day", "exterior_aircon_unit", 0.53),
          ("Televisions", "අලුත්ම රූපවාහිනී", "Easy payments", "Television_01", 0.75), ("Class 6 to 11", "ගණිතය විද්‍යාව", "New classes in January", "binder_notebook", 0.62),
          ("Fruit", "නැවුම් පලතුරු", "From the farm", "food_pomegranate_01", 0.96), ("Hardware", "බිල්ඩින් මැටීරියල්", "Cement, steel, tiles", "cement_bag", 0.05),
          ("Engine Oil", "එන්ජිමට රැකවරණය", "Change today", "oil_tin", 0.00), ("Plants", "මල් පැල", "Garden and landscape", "potted_plant_04", 0.33),
          ("Laptops", "ලැප්ටොප් අලුත්වැඩියාව", "While you wait", "classic_laptop", 0.57), ("Photo Studio", "මංගල ඡායාරූප", "Weddings and passports", "Camera_01", 0.85),
          ("Land for Sale", "ඉඩම් විකිණීමට", "Bank loans arranged", None, 0.36), ("Cakes", "උපන්දින කේක්", "Made to order", "strawberry_chocolate_cake", 0.92)]


def posters():
    rng = random.Random(5)
    page = Image.new("RGB", (2048, 2112))
    for i in range(12):
        page.paste(advert(rng, 512, 704, THEMES[(i * 5 + 2) % 16]), (i % 4 * 512, i // 4 * 704))
    page.save(OUT / "posters.png")


def ad_pages():
    """Two pages with 8 wide banners (1024 x 256) above 8 tall boards (256 x 1024) each, and one page of 8 x 5 paper posters."""
    rng = random.Random(3)
    for p in range(2):
        page = Image.new("RGB", (2048, 2048))
        for i in range(8):
            page.paste(advert(rng, 1024, 256, THEMES[p * 8 + i]), (i % 2 * 1024, i // 2 * 256))
            page.paste(advert(rng, 256, 1024, THEMES[(p * 8 + i + 5) % 16]), (i * 256, 1024))
        yield page
    page = Image.new("RGB", (2048, 2048))
    for i in range(40):
        page.paste(advert(rng, 256, 408, THEMES[(i * 7) % 16]), (i % 8 * 256, i // 8 * 409))
    yield page


if __name__ == "__main__":
    need_shaping()
    OUT.mkdir(parents=True, exist_ok=True)
    packets()
    posters()
    for i, page in enumerate(ad_pages()):
        page.save(GAME / "world" / "signs" / f"ads_{i}.jpg", quality=92)
