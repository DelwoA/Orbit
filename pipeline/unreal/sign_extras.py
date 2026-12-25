"""The boards that belong to no single shop: brand boards, projecting signs, standing boards, window letters, posters, stickers, price and hours cards,
hoardings, road and town boards, bus boards and number plates.

everything() lists them as (id, width, height in metres, dots per metre, function that draws it). Shops point to a pool ("poster", "hanging/bakery").
"""
import json
import random
import sys
from pathlib import Path

from PIL import Image, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sign_paint as sp
from config import ROOT
from sign_boards import contrast, finish, rows
from sign_paint import Board, Words, mix, ramp, rgb
from sign_roads import MORE_PLACES, ROUTES, road_name
from storefront_words import BRANDS, PLACES, TRADES
from storefronts import PALETTES

GREEN, BLUE = (0, 98, 62), (12, 70, 148)


def start(w, h, ppm, back, rough=0.45, cut=False):
    b = Board(int(round(w * ppm)) * 2, int(round(h * ppm)) * 2, back, rough)
    if cut:
        b.solid = Image.new("L", (b.w, b.h), 0)
    return b


def end(b, ppm, kind, wear, rng, back="#808080"):
    return finish(b, b.w // 2, b.h // 2, ppm, kind, wear, rng, back)


def line(b, text, box, fill, look="heavy", k=0, centre=True, **how):
    """One line of text in a box, as large as it fits."""
    x0, y0, x1, y1 = box
    words = Words(text, sp.pick_font(text, look, k), x1 - x0, y1 - y0)
    b.write(words, x0 + ((x1 - x0) - words.w) / 2 if centre else x0, y0 + ((y1 - y0) - words.h) / 2, fill, **how)
    return words


def brand(i, w, h, ppm):
    """An enamelled tin plate that a maker gives to shops."""
    rng = random.Random(f"brand{i}")
    name, si, what, what_si, hue = BRANDS[i % len(BRANDS)]
    c = [rgb(q) for q in PALETTES[hue][0]]
    b = start(w, h, ppm, c[0], 0.3)
    W, H = b.w, b.h
    n = max(int(H * 0.02), 2)
    if w < h:
        b.shape(lambda d: d.ellipse([-W * 0.25, -H * 0.42, W * 1.25, H * 0.56], fill=255), mix(c[0], (255, 255, 255), 0.92) if hue != 8 else c[2], rise=1.0)
        ink = contrast(c[0], (250, 250, 250)) if hue != 8 else (255, 255, 255)
        line(b, si, (W * 0.1, H * 0.09, W * 0.9, H * 0.27), ink, "heavy", i, rise=1.5)
        line(b, name, (W * 0.08, H * 0.30, W * 0.92, H * 0.46), ink, "heavy", i, rise=1.5)
        line(b, what_si, (W * 0.12, H * 0.62, W * 0.88, H * 0.75), contrast(c[2], c[0]), "heavy", i + 1)
        line(b, what, (W * 0.15, H * 0.80, W * 0.85, H * 0.90), contrast(c[3], c[0]), "fine", i + 1)
    else:
        b.shape(lambda d: d.polygon([(W * 0.60, 0), (W, 0), (W, H), (W * 0.48, H)], fill=255), contrast(c[3], c[0]))
        line(b, name, (W * 0.05, H * 0.14, W * 0.52, H * 0.52), contrast(c[2], c[0]), "heavy", i, rise=1.5)
        line(b, si, (W * 0.05, H * 0.60, W * 0.46, H * 0.86), contrast(c[2], c[0]), "heavy", i, rise=1.0)
        side = contrast(c[3], c[0])
        line(b, what_si, (W * 0.62, H * 0.16, W * 0.95, H * 0.48), contrast(c[0], side), "heavy", i + 1)
        line(b, what, (W * 0.59, H * 0.58, W * 0.95, H * 0.80), contrast(c[0], side), "fine", i + 1)
    b.shape(lambda d: d.rounded_rectangle([n, n, W - n, H - n], n * 3, outline=255, width=n), contrast(c[2], c[0]), rise=2)
    return end(b, ppm, "painted", rng.uniform(0.15, 0.75), rng, PALETTES[hue][0][0])


def hanging(trade, i, w, h, ppm):
    """A small lit box that sticks out from the front."""
    rng = random.Random(f"hang{trade}{i}")
    t = TRADES[trade]
    pal = PALETTES[t.hues[i % len(t.hues)]][0]
    c = [rgb(q) for q in pal]
    b = start(w, h, ppm, c[0], 0.18)
    W, H = b.w, b.h
    b.light = Image.new("L", (W, H), 255)
    en, si, _ = t.after[i % len(t.after)]
    size = int(min(W * 0.62, H * 0.44))
    b.shape(lambda d: d.rectangle([0, 0, W, H * 0.52], fill=255), contrast(c[3], c[0]) if i % 2 else c[0])
    top = contrast(c[3], c[0]) if i % 2 else c[0]
    b.paste(contrast(c[2] if not i % 2 else c[4], top), ((W - size) / 2, H * 0.26 - size / 2), sp.icon(t.icon, size))
    line(b, si, (W * 0.08, H * 0.56, W * 0.92, H * 0.74), contrast(c[2], c[0]), "heavy", rng.randrange(20))
    line(b, en.upper(), (W * 0.08, H * 0.78, W * 0.92, H * 0.92), contrast(c[2], c[0]), "heavy", rng.randrange(20))
    e = max(int(min(W, H) * 0.035), 2)
    frame = Image.new("L", (W, H), 0)
    sp.ImageDraw.Draw(frame).rectangle([0, 0, W - 1, H - 1], outline=255, width=e)
    b.paste((172, 174, 176), (0, 0), frame, rise=6, rough=0.4, light=0)
    return end(b, ppm, "lightbox", rng.uniform(0.1, 0.7), rng, pal[0])


def stand(trade, i, w, h, ppm):
    """The printed face of an A-frame or of a board on a post, with an arrow to the shop."""
    rng = random.Random(f"stand{trade}{i}")
    t = TRADES[trade]
    pal = rng.choice(PALETTES[t.hues[i % len(t.hues)]])
    c = [rgb(q) for q in pal]
    b = start(w, h, ppm, c[0])
    W, H = b.w, b.h
    b.color.paste(ramp(W, H, c[0], c[1]))
    en, si, _ = t.line[0]
    line(b, si, (W * 0.06, H * 0.05, W * 0.94, H * 0.19), contrast(c[2], c[0]), "heavy", rng.randrange(20))
    line(b, en, (W * 0.06, H * 0.21, W * 0.94, H * 0.29), contrast(c[3], c[0]), "heavy", rng.randrange(20))
    b.shape(lambda d: d.rectangle([W * 0.05, H * 0.33, W * 0.95, H * 0.77], fill=255), (246, 246, 240))
    said = (t.si_services if i % 2 else t.services)[:4]
    for k, text in enumerate(said):
        y = H * (0.355 + 0.10 * k)
        b.shape(lambda d: d.ellipse([W * 0.09, y + H * 0.026, W * 0.13, y + H * 0.026 + W * 0.04], fill=255), contrast(c[0], (246, 246, 240)))
        line(b, text, (W * 0.17, y, W * 0.92, y + H * 0.075), contrast(c[0], (246, 246, 240)), "heavy", 3, centre=False)
    size = int(H * 0.17)
    arrow = sp.icon("arrow", size)
    if i % 2:
        arrow = arrow.transpose(Image.FLIP_LEFT_RIGHT)
    b.paste(contrast(c[3], c[1]), ((W - size) / 2, H * 0.795), arrow)
    return end(b, ppm, "flex", rng.uniform(0.15, 0.9), rng, pal[0])


def window(trade, i, w, h, ppm):
    """Cut film letters on the glass."""
    rng = random.Random(f"win{trade}{i}")
    t = TRADES[trade]
    ink = rng.choice([(245, 245, 242), (200, 24, 30), (250, 205, 20), (245, 245, 242)])
    b = start(w, h, ppm, ink, 0.4, cut=True)
    said = [rng.choice(t.line)[0 if i % 2 else 1]] + (t.services if i % 2 else t.si_services)[:3]
    rows(b, (b.w * 0.03, b.h * 0.03, b.w * 0.97, b.h * 0.97), [(s, 1.0 if k == 0 else 0.7, "fine", rng.randrange(9), dict(fill=ink)) for k, s in enumerate(said)], rng)
    return end(b, ppm, "lightbox", 0.0, rng)


POSTERS = [
    ("class", "උසස් පෙළ", "2027 A/L", "Combined Maths", "නව පන්ති ආරම්භය"), ("class", "සාමාන්‍ය පෙළ", "O/L Science", "Sinhala & English Medium", "සෑම සෙනසුරාදා"), ("class", "ශිෂ්‍යත්වය", "Grade 5", "Scholarship Class", "5 ශ්‍රේණිය"),
    ("class", "ඉංග්‍රීසි", "Spoken English", "New Batch", "කතා කරන ඉංග්‍රීසි"), ("class", "කොරියන් භාෂාව", "EPS TOPIK", "Korean Class", "නව කණ්ඩායම්"), ("class", "සංගීතය", "Music Class", "Violin / Guitar", "වාදන පන්ති"),
    ("land", "ඉඩම් විකිණීමට", "Land for Sale", "10 Perches", "පර්චස් 10"), ("land", "නිවස කුලියට", "House for Rent", "2 Bedrooms", "කාමර 2"), ("land", "වාහන විකිණීමට", "Van for Sale", "Good Condition", "හොඳ තත්ත්වයේ"),
    ("show", "සංගීත සන්ධ්‍යාව", "Live Music", "Sat 7.00 pm", "සෙනසුරාදා රාත්‍රී"), ("show", "බක් මහ උළෙල", "Avurudu Uthsawaya", "Kesbewa", "කැස්බෑව"), ("show", "ක්‍රීඩා උළෙල", "Sports Meet", "School Ground", "පාසල් ක්‍රීඩාංගණය"),
    ("good", "ලේ දන් දෙමු", "Blood Donation", "Sunday 9 am", "ඉරිදා පෙ.ව. 9"), ("good", "වෙසක් කලාපය", "Vesak Zone", "Piliyandala", "පිළියන්දල"), ("good", "ශ්‍රමදානය", "Shramadana", "All Welcome", "සැමට ආරාධනා"),
    ("job", "සේවක ඇබෑර්තු", "Vacancies", "Shop Assistants", "අයදුම් කරන්න"), ("job", "රියදුරන් අවශ්‍යයි", "Drivers Wanted", "Light Vehicle", "වහාම"), ("sale", "මහා වට්ටම්", "Mega Sale", "50% OFF", "සීමිත කාලයක්"),
    ("sale", "පහසු ගෙවීම්", "Easy Payment", "0% Interest", "පොලී රහිත"), ("sale", "නොමිලේ", "Buy 1 Get 1", "This Week", "මේ සතියේ"),
]


def poster(i, w, h, ppm):
    """Cheap printed or photocopied paper."""
    rng = random.Random(f"poster{i}")
    kind, si, en, more, more_si = POSTERS[i % len(POSTERS)]
    pal = rng.choice(PALETTES[rng.choice([0, 1, 2, 3, 4, 5, 6, 8])])
    copy = kind in ("land", "job") or rng.random() < 0.15        # black toner on coloured paper
    back = rng.choice([(250, 240, 120), (250, 250, 246), (180, 235, 170), (250, 180, 200), (250, 250, 246)]) if copy else rgb(pal[0])
    b = start(w, h, ppm, back, 0.8 if copy else 0.5)
    W, H = b.w, b.h
    ink = (24, 24, 26) if copy else contrast(rgb(pal[2]), back)
    if not copy:
        b.color.paste(ramp(W, H, rgb(pal[0]), rgb(pal[1])))
        if kind in ("show", "sale"):
            star(b, W / 2, H * 0.585, W * 0.34, contrast(rgb(pal[3]), rgb(pal[0])), 18)
    line(b, si, (W * 0.06, H * 0.06, W * 0.94, H * 0.24), ink, "heavy", i, outline=None if copy else (contrast((255, 255, 255), ink), max(W // 90, 1)))
    burst = kind in ("show", "sale") and not copy
    line(b, en, (W * 0.06, H * 0.26, W * 0.94, H * (0.335 if burst else 0.39)), ink, "heavy", i + 1)
    middle = contrast(rgb(pal[4]), contrast(rgb(pal[3]), rgb(pal[0]))) if burst else ink
    x0, x1 = (0.24, 0.76) if burst else (0.12, 0.88)
    line(b, more, (W * x0, H * 0.46, W * x1, H * 0.57), middle, "heavy", i + 2)
    line(b, more_si, (W * x0, H * 0.60, W * x1, H * 0.70), middle, "heavy", i + 2)
    b.shape(lambda d: d.rectangle([0, H * 0.82, W, H * 0.96], fill=255), (24, 24, 26) if copy else contrast(rgb(pal[3]), rgb(pal[0])))
    line(b, f"{rng.choice(['073', '079'])} {rng.randrange(1000):03d} {rng.randrange(10000):04d}", (W * 0.1, H * 0.845, W * 0.9, H * 0.935), back if copy else contrast(rgb(pal[4]), contrast(rgb(pal[3]), rgb(pal[0]))), "heavy", 2)
    pic = end(b, ppm, "flex", rng.uniform(0.2, 1.0), rng)
    return torn(pic, rng) if rng.random() < 0.4 else pic


def star(b, x, y, r, fill, points=14):
    import math
    b.shape(lambda d: d.polygon([(x + math.cos(k * math.pi / points) * r * (1 if k % 2 else 0.82), y + math.sin(k * math.pi / points) * r * (1 if k % 2 else 0.82)) for k in range(points * 2)], fill=255), fill)


def torn(pic, rng):
    """Paper with corners and strips gone."""
    import numpy as np
    from sign_boards import weather
    h, w = pic["rough"].shape
    cut = weather().cut("cloud", np.random.default_rng(rng.randrange(1 << 30)), w, h, 700)
    y, x = np.mgrid[0:h, 0:w]
    corner = np.hypot((x - w * rng.choice([0, 1])) / w, (y - h * rng.choice([0, 1])) / h)
    pic["alpha"] = np.where(cut * 0.5 + corner < rng.uniform(0.3, 0.75), 0, 255).astype(np.uint8)
    return pic


STICKERS = [("OPEN", "විවෘතයි", (12, 122, 60)), ("PUSH", "තල්ලු කරන්න", (30, 60, 140)), ("PULL", "අදින්න", (30, 60, 140)), ("CCTV", "CCTV කැමරා ඇත", (245, 200, 20)), ("NO SMOKING", "දුම් පානය තහනම්", (200, 24, 30)),
            ("NO CREDIT", "ණය දෙනු නොලැබේ", (200, 24, 30)), ("SCAN & PAY", "QR මගින් ගෙවන්න", (90, 40, 140)), ("RELOAD", "රීලෝඩ්", (240, 120, 20)), ("WI-FI", "නොමිලේ Wi-Fi", (20, 110, 190)), ("MIND YOUR HEAD", "හිස ආරක්ෂා කරගන්න", (245, 200, 20)),
            ("CARDS ACCEPTED", "කාඩ්පත් භාර ගැනේ", (20, 60, 120)), ("FIRE", "ගින්න", (200, 24, 30)), ("PARKING", "රථ ගාල", (20, 70, 150)), ("NO PARKING", "වාහන නවත්වන්න එපා", (200, 24, 30)), ("BEWARE OF DOG", "සැර බල්ලෙක් ඇත", (245, 200, 20)), ("THANK YOU", "ස්තුතියි", (200, 40, 90))]


def sticker(i, w, h, ppm):
    rng = random.Random(f"sticker{i}")
    en, si, back = STICKERS[i % len(STICKERS)]
    b = start(w, h, ppm, back, 0.35)
    W, H = b.w, b.h
    ink = contrast((255, 255, 255), back)
    n = max(int(H * 0.03), 2)
    b.shape(lambda d: d.rounded_rectangle([n * 2, n * 2, W - n * 2, H - n * 2], n * 4, outline=255, width=n), ink)
    line(b, en, (W * 0.12, H * 0.15, W * 0.88, H * 0.52), ink, "heavy", i)
    line(b, si, (W * 0.12, H * 0.58, W * 0.88, H * 0.84), ink, "heavy", i)
    return end(b, ppm, "flex", rng.uniform(0.05, 0.8), rng)


PRICES = {
    "grocery": [("සම්බා", 260), ("නාඩු", 235), ("පරිප්පු", 330), ("සීනි", 245), ("බිත්තර", 38), ("පොල්", 145), ("ලොකු ලූනු", 280), ("අල", 320)], "vegetables": [("කැරට්", 380), ("බෝංචි", 420), ("තක්කාලි", 300), ("කෙසෙල්", 220), ("පැපොල්", 180), ("අඹ", 350), ("ගෝවා", 260), ("වම්බටු", 290)],
    "bakery": [("පාන්", 130), ("මාළු පාන්", 80), ("රෝල්ස්", 100), ("කේක්", 120), ("බනිස්", 70), ("පැටිස්", 90)], "hardware": [("සිමෙන්ති", 1950), ("තීන්ත 4L", 5400), ("බල්බ", 350), ("ඇණ 1kg", 480), ("බට 1/2\"", 390)],
    "textiles": [("සාරි", 2450), ("කමිස", 1850), ("ළමා ඇඳුම්", 990), ("සරම්", 1250), ("තුවා", 650)], "shoes": [("සෙරෙප්පු", 890), ("සපත්තු", 3450), ("බෑග්", 2250), ("මේස්", 250)]}


def price(room, i, w, h, ppm):
    """Written with a marker on fluorescent card."""
    rng = random.Random(f"price{room}{i}")
    what, cost = PRICES[room][i % len(PRICES[room])]
    back = rng.choice([(252, 236, 60), (255, 140, 60), (170, 240, 90), (255, 130, 170), (250, 250, 245)])
    b = start(w, h, ppm, back, 0.85, cut=True)
    W, H = b.w, b.h
    if i % 3 == 0:
        star(b, W / 2, H / 2, min(W, H) * 0.70, back, 12)
    else:
        b.shape(lambda d: d.rectangle([0, 0, W, H], fill=255), back)
    ink = rng.choice([(200, 20, 30), (20, 30, 130), (20, 20, 22)])
    line(b, what, (W * 0.18, H * 0.16, W * 0.82, H * 0.42), (20, 20, 24), "hand", i)
    line(b, f"රු. {cost}/=", (W * 0.14, H * 0.47, W * 0.86, H * 0.80), ink, "hand", i + 1)
    return end(b, ppm, "wall_painting", 0.0, rng)


def clock(t):
    h, m = int(t) % 24, int(round((t % 1) * 60))
    return f"{(h - 1) % 12 + 1}.{m:02d} {'am' if h < 12 else 'pm'}"


def hours_card(key, w, h, ppm):
    a, z = (float(q) for q in key.split("-"))
    rng = random.Random(key)
    back = rng.choice([(246, 246, 242), (16, 70, 150), (190, 22, 30), (12, 110, 60)])
    b = start(w, h, ppm, back, 0.4)
    W, H, ink = b.w, b.h, contrast((255, 255, 255), back)
    line(b, "විවෘතව ඇත", (W * 0.08, H * 0.08, W * 0.92, H * 0.28), ink, "heavy", 1)
    line(b, "OPEN", (W * 0.2, H * 0.33, W * 0.8, H * 0.55), ink, "heavy", 5)
    line(b, f"{clock(a)} - {clock(z)}", (W * 0.06, H * 0.64, W * 0.94, H * 0.84), ink, "heavy", 3)
    return end(b, ppm, "flex", 0.2, rng)


def hoarding(i, w, h, ppm):
    """A large advertisement beside the road, for an invented brand."""
    rng = random.Random(f"hoard{i}")
    name, si, what, what_si, hue = BRANDS[i % len(BRANDS)]
    pal = PALETTES[hue][-1 if i >= len(BRANDS) else 0]
    c = [rgb(q) for q in pal]
    b = start(w, h, ppm, c[0], 0.5)
    W, H = b.w, b.h
    b.color.paste(ramp(W, H, c[0], c[1], across=True))
    pictures = {"Ceylon Tea": "tea_set_01", "Lime Drink": "food_lime_01", "Cream Crackers": "croissant", "Milk Powder": "long_life_food", "Bath Soap": "bleach_bottle", "Cement": "cement_bag", "Engine Oil": "lubricant_spray", "LED Bulbs": "desk_lamp_arm_01",
                "LP Gas": "small_lpg_tank", "Spices": "food_ginger_01", "Ice Cream": "strawberry_chocolate_cake"}
    right = 0.56 if what in pictures else 0.95
    if what in pictures:
        star(b, W * 0.80, H * 0.5, H * 0.62, mix(c[0], (255, 255, 255), 0.25), 24)
        show_goods(b, sp.goods(pictures[what]))
    ink = contrast(c[2], c[0])
    n = max(int(H * 0.012), 2)
    line(b, si, (W * 0.05, H * 0.10, W * right, H * 0.42), ink, "heavy", i, outline=(contrast((20, 20, 24), ink), n))
    line(b, name, (W * 0.05, H * 0.47, W * right, H * 0.68), ink, "heavy", i)
    line(b, f"{what_si}  •  {what}", (W * 0.05, H * 0.77, W * right, H * 0.90), contrast(c[3], c[0]), "heavy", i + 1)
    return end(b, ppm, "flex", rng.uniform(0.05, 0.6), rng, pal[0])


def show_goods(b, pic):
    W, H = b.w, b.h
    k = min(H * 0.78 / pic.height, W * 0.34 / pic.width)
    pic = pic.resize((int(pic.width * k), int(pic.height * k)), Image.LANCZOS)
    at = (W * 0.80 - pic.width / 2, H * 0.5 - pic.height / 2)
    b.paste((20, 20, 24), (at[0] + 8, at[1] + 12), pic.getchannel("A").filter(ImageFilter.GaussianBlur(10)).point(lambda v: v // 3))
    b.paste(pic.convert("RGB"), at, pic.getchannel("A"))


def road_sign(texts, w, h, ppm, back, seed, wear=(0.1, 0.6), arrow=None, number=None):
    """White on green or blue with a white edge: Sinhala, Tamil, English from the top, as the law asks."""
    rng = random.Random(seed)
    b = start(w, h, ppm, back, 0.4)
    W, H = b.w, b.h
    n = max(int(min(W, H) * 0.022), 2)
    white = (238, 240, 238)
    b.shape(lambda d: d.rounded_rectangle([n * 2, n * 2, W - n * 2, H - n * 2], n * 4, outline=255, width=n), white, rough=0.35)
    box = [W * 0.06, H * 0.09, W * 0.94, H * 0.91]
    if arrow:
        size = int(H * 0.5)
        pic = sp.icon("arrow", size)
        if arrow == "left":
            pic = pic.transpose(Image.FLIP_LEFT_RIGHT)
        x = W - size - n * 6 if arrow == "right" else n * 6
        b.paste(white, (x, (H - size) / 2), pic, rough=0.35)
        box[0 if arrow == "left" else 2] = x + size + W * 0.03 if arrow == "left" else x - W * 0.03
    if number:
        b.shape(lambda d: d.rounded_rectangle([W * 0.36, H * 0.05, W * 0.64, H * 0.22], n * 3, outline=255, width=n), white)
        line(b, number, (W * 0.40, H * 0.08, W * 0.60, H * 0.19), white, "small", 0)
        box[1] = H * 0.27
    shares = [1.0, 0.74, 0.8]
    fonts = {"si": ("small", 0), "ta": ("small", 0), "en": ("small", 1)}
    rows(b, box, [(t, s if len(texts) == 3 else 1.0, *fonts[sp.script_of(t)], dict(fill=white, rough=0.35)) for t, s in zip(texts, shares)], rng)
    return end(b, ppm, "painted" if wear[1] > 0.3 else "lightbox", rng.uniform(*wear), rng, "#%02x%02x%02x" % back)


def bus_board(number, a, z, w, h, ppm):
    """The board behind the windscreen: number at the left, both ends in the three languages."""
    rng = random.Random(f"bus{number}{a}{z}")
    back, ink = rng.choice([((250, 215, 20), (20, 20, 22)), ((250, 250, 246), (190, 20, 28)), ((20, 50, 130), (255, 255, 255)), ((200, 24, 30), (255, 255, 255))])
    b = start(w, h, ppm, back, 0.35)
    W, H = b.w, b.h
    b.shape(lambda d: d.rectangle([0, 0, W * 0.24, H], fill=255), ink)
    line(b, number, (W * 0.02, H * 0.14, W * 0.22, H * 0.86), back, "heavy", 4)
    words = {n: (*PLACES.get(n, MORE_PLACES.get(n)),) for n in (a, z)}
    line(b, f"{words[a][0]} - {words[z][0]}", (W * 0.27, H * 0.08, W * 0.98, H * 0.46), ink, "heavy", 0)
    line(b, f"{words[a][1]} - {words[z][1]}", (W * 0.27, H * 0.52, W * 0.98, H * 0.70), ink, "heavy", 0)
    line(b, f"{a} - {z}".upper(), (W * 0.27, H * 0.75, W * 0.98, H * 0.93), ink, "heavy", 4)
    return end(b, ppm, "flex", rng.uniform(0.05, 0.4), rng)


def plate_number(i):
    """Three letters that begin with X, Y or Z: no class of vehicle has been given such a series, so no real vehicle carries one."""
    rng = random.Random(f"plate{i}")
    letters = "ABCDEFGHJKLMNPRSTUVWXYZ"
    return f"{'XYZ'[i % 3]}{rng.choice(letters)}{rng.choice(letters)}-{rng.randrange(1000, 10000)}"


def plate(i, rear, square, w, h, ppm):
    """Black on white in front, black on yellow behind; the province and a plain disc where the state emblem would be."""
    b = start(w, h, ppm, (242, 190, 20) if rear else (240, 240, 236), 0.3)
    W, H = b.w, b.h
    n = max(int(min(W, H) * 0.03), 2)
    ink = (18, 18, 20)
    b.shape(lambda d: d.rounded_rectangle([n, n, W - n, H - n], n * 3, outline=255, width=n), ink, rise=0.7)
    letters, digits = plate_number(i).split("-")
    if square:
        b.shape(lambda d: d.ellipse([W * 0.08, H * 0.10, W * 0.08 + H * 0.2, H * 0.30], outline=255, width=n), (110, 90, 50))
        line(b, "WP", (W * 0.07, H * 0.32, W * 0.24, H * 0.47), ink, "small", 0, rise=1.0)
        line(b, letters, (W * 0.28, H * 0.10, W * 0.93, H * 0.47), ink, "small", 0, rise=1.2)
        line(b, digits, (W * 0.08, H * 0.54, W * 0.92, H * 0.91), ink, "small", 0, rise=1.2)
    else:
        b.shape(lambda d: d.ellipse([W * 0.035, H * 0.14, W * 0.035 + H * 0.38, H * 0.52], outline=255, width=n), (110, 90, 50))
        line(b, "WP", (W * 0.025, H * 0.58, W * 0.125, H * 0.86), ink, "small", 0, rise=1.0)
        line(b, f"{letters}-{digits}", (W * 0.15, H * 0.13, W * 0.97, H * 0.87), ink, "small", 0, rise=1.2)
    rng = random.Random(f"plate{i}{rear}")
    return end(b, ppm, "lightbox", rng.uniform(0.05, 0.6), rng)


def led_texts():
    """Running lights as data: the game draws the dots. Red and green are what the shops buy, white and blue are rarer."""
    out, colours = {}, ["#ff2a1a", "#ff2a1a", "#34ff4a", "#ffb020", "#f4f6ff", "#3a7bff"]
    for trade, t in TRADES.items():
        rng = random.Random(f"led{trade}")
        out[f"led/{trade}"] = [dict(text=text, colour=rng.choice(colours), rows=16, dot_mm=10, w=round(rng.choice([0.96, 1.28, 1.6]), 2), h=0.16, moves=rng.random() < 0.8)
                               for text in (f"{t.line[0][0].upper()}   {t.services[0].upper()}", f"{t.line[0][1]}   {t.si_services[0]}", "OPEN")]
    return out


def road_names():
    world = json.loads((ROOT / "unreal" / "Content" / "World" / "world.json").read_text())
    return {n: road_name(n) for n in world["roads"] if n and road_name(n)[0]}


def everything(hours):
    """hours: the names of the hours cards that shops ask for."""
    out = []

    def add(name, w, h, ppm, draw, *args):
        out.append((name, w, h, ppm, draw, args))

    for i in range(len(BRANDS)):
        add(f"brand/{i}", 0.46, 0.62, 500, brand, i)
        add(f"brand/{i + len(BRANDS)}", 0.92, 0.46, 400, brand, i)
    for trade in TRADES:
        for i in range(2):
            add(f"hanging/{trade}/{i}", 0.6, 0.8, 320, hanging, trade, i)
            add(f"stand/{trade}/{i}", 0.6, 0.95, 320, stand, trade, i)
            add(f"window/{trade}/{i}", 1.2, 0.7, 280, window, trade, i)
    for i in range(60):
        add(f"poster/{i}", 0.3, 0.42, 800, poster, i)
    for i in range(32):
        add(f"sticker/{i}", 0.20 if i % 2 else 0.14, 0.13 if i % 2 else 0.1, 1200, sticker, i)
    for room, cards in PRICES.items():
        for i in range(len(cards)):
            add(f"price/{room}/{i}", 0.21, 0.16, 1000, price, room, i)
    for key in sorted(hours):
        add(key, 0.24, 0.18, 1000, hours_card, key.split("/")[1])
    for i in range(24):
        add(f"hoarding/{i}", 6.0, 3.0, 170, hoarding, i)
    for number, a, z in ROUTES:
        add(f"bus/{number}/{z}", 1.3, 0.32, 600, bus_board, number, a, z)
    for i in range(120):
        for rear in (False, True):
            add(f"plate/long/{i}/{'rear' if rear else 'front'}", 0.52, 0.11, 900, plate, i, rear, False)
            add(f"plate/square/{i}/{'rear' if rear else 'front'}", 0.28, 0.18, 900, plate, i + 1000, rear, True)
    for en, (si, ta) in PLACES.items():
        add(f"town/{en}", 2.0, 1.1, 260, road_sign, (si, ta, en))
        for side in ("left", "right"):
            add(f"direction/{en}/{side}", 1.9, 0.62, 260, road_sign, (si, ta, en))
    for name, (en, si, ta) in road_names().items():
        add(f"road/{name}", 1.1 if si else 1.0, 0.52 if si else 0.3, 300, road_sign, (si, ta, en) if si else (en,))
    return out


def is_cut_out(name):
    """Boards with holes or torn edges need a page with transparency."""
    return name.split("/")[0] in ("window", "price", "poster")


def draw(item):
    name, w, h, ppm, function, args = item
    if function is road_sign:
        if name.startswith("direction/"):
            return road_sign(*args, w, h, ppm, GREEN, name, arrow=name.rsplit("/", 1)[1])
        return road_sign(*args, w, h, ppm, GREEN if name.startswith("town/") else BLUE, name)
    return function(*args, w, h, ppm)
