"""Draw shop signs for real businesses into texture pages."""
import colorsys
import json

from PIL import Image, ImageDraw, ImageFont, features

from buildings import u01
from config import GAME, RAW
from inside import room_of
import boards

W, H, PAGE = 512, 112, 2048
COLS, ROWS = PAGE // W, PAGE // H
FONTS = RAW / "fonts"
LATIN = [("Anton-Regular.ttf", None), ("BebasNeue-Regular.ttf", None), ("Poppins-Bold.ttf", None),
         ("Oswald_wght.ttf", 600), ("Montserrat_wght.ttf", 800), ("ArchivoBlack-Regular.ttf", None),
         ("Rubik_wght.ttf", 700), ("Lobster-Regular.ttf", None)]
SINHALA = [("GemunuLibre_wght.ttf", 700), ("Yaldevi_wght.ttf", 700), ("StickNoBills_wght.ttf", 700),
           ("NotoSansSinhala_wdth_wght.ttf", None)]

# Colours only, in the style people know these chains by: (match, background, text, stripe)
BRANDS = [
    ("keells", "#0a7a3b", "#ffffff", "#7ac143"), ("cargills", "#d71920", "#ffffff", "#ffd200"),
    ("arpico", "#ffffff", "#e2231a", "#1f4e9e"), ("sathosa", "#ffffff", "#d81f26", "#1b3f94"),
    ("laugfs", "#ffffff", "#e87511", "#5b2d86"), ("pizza hut", "#c8102e", "#ffffff", "#000000"),
    ("domino", "#0b648f", "#ffffff", "#e31837"), ("perera", "#f7b500", "#7a1f12", "#7a1f12"),
    ("kfc", "#c8102e", "#ffffff", "#ffffff"), ("singer", "#d3122a", "#ffffff", "#ffffff"),
    ("damro", "#0b3f94", "#ffffff", "#e31b23"), ("abans", "#e3000f", "#ffffff", "#ffffff"),
    ("softlogic", "#00539f", "#ffffff", "#f58220"), ("dialog", "#8c1d6b", "#ffffff", "#e21c79"),
    ("mobitel", "#0a4da2", "#ffffff", "#76b82a"), ("hutch", "#f36f21", "#ffffff", "#ffffff"),
    ("ceypetco", "#e31b23", "#ffffff", "#ffd400"), ("cypetco", "#e31b23", "#ffffff", "#ffd400"),
    ("cpc", "#e31b23", "#ffffff", "#ffd400"), ("ioc", "#ffffff", "#f15a22", "#002f6c"),
    ("commercial bank", "#0072bc", "#ffffff", "#ffffff"), ("sampath", "#f58220", "#ffffff", "#ffffff"),
    ("bank of ceylon", "#fdb913", "#231f20", "#231f20"), ("people", "#ffffff", "#c8102e", "#fdb913"),
    ("hatton", "#0b2e6b", "#ffffff", "#fdb913"), ("seylan", "#d71920", "#ffffff", "#ffffff"),
    ("nations trust", "#12284c", "#ffffff", "#c49a3a"), ("ndb", "#c8102e", "#ffffff", "#ffffff"),
    ("dfcc", "#ffffff", "#b5121b", "#1d1d1b"), ("nsb", "#0066b3", "#ffffff", "#ffd200"),
    ("union bank", "#003a70", "#ffffff", "#6cb33f"), ("pan asia", "#7a1f3d", "#ffffff", "#c49a3a"),
    ("lolc", "#00529b", "#ffffff", "#ed1c24"), ("rocell", "#1d1d1b", "#ffffff", "#c8102e"),
    ("sarasavi", "#b5121b", "#ffffff", "#fdb913"), ("susiko", "#6b3f1d", "#ffe9b0", "#ffe9b0"),
    ("ktm", "#ff6600", "#111111", "#111111"), ("police", "#1b2f66", "#ffffff", "#ffffff"),
]
# Everyday shops for units with no mapped business: (English, Sinhala)
GENERIC = [("Grocery", "සිල්ලර බඩු"), ("Pharmacy", "ෆාමසි"), ("Bakery", "බේකරි"), ("Hardware", "හාඩ්වෙයාර්"),
           ("Communication", "සන්නිවේදන"), ("Textiles", "රෙදිපිළි"), ("Tailors", "ටේලර්ස්"), ("Salon", "සැලෝන්"),
           ("Vegetables & Fruits", "එළවළු පලතුරු"), ("Hotel", "හෝටලය"), ("Book Shop", "පොත් සාප්පුව"),
           ("Phone Repair", "දුරකථන අලුත්වැඩියාව"), ("Electricals", "විදුලි උපකරණ"), ("Tyre Works", "ටයර් වැඩපළ"),
           ("Motor Spares", "අමතර කොටස්"), ("Furniture", "ගෘහ භාණ්ඩ"), ("Jewellers", "ස්වර්ණාභරණ"),
           ("Studio", "ස්ටුඩියෝ"), ("Fish Market", "මාළු වෙළඳසැල"), ("Tea Centre", "තේ මධ්‍යස්ථානය"),
           ("Flower Shop", "මල් සාප්පුව"), ("Opticians", "ඇස් කණ්ණාඩි"), ("Cushion Works", "කුෂන් වැඩපළ"),
           ("Cool Spot", "කූල් ස්පොට්")]


def font(spec, size):
    f = ImageFont.truetype(str(FONTS / spec[0]), size, layout_engine=ImageFont.Layout.RAQM)
    if spec[1]:
        f.set_variation_by_axes([spec[1]])
    return f


def need_shaping():
    """Sinhala vowels join their letters only with Raqm. Without it the words fall apart, so rather stop."""
    if not features.check("raqm"):
        raise RuntimeError("Sinhala text needs Raqm. Install fribidi and set DYLD_FALLBACK_LIBRARY_PATH=/opt/homebrew/lib.")


def is_sinhala(text):
    return any("\u0d80" <= c <= "\u0dff" for c in text)


class SignBook:
    def __init__(self):
        self.ids, self.entries = {}, []

    def add(self, key, entry):
        if key not in self.ids:
            self.ids[key] = len(self.entries)
            self.entries.append(entry)
        return self.ids[key]

    def place(self, p):
        return self.add(p["name"].lower(), dict(name=p["name"], kind=p["kind"] or "", sub=""))

    def generic(self, roll):
        i = int(roll * len(GENERIC) * 3)
        en, si = GENERIC[i % len(GENERIC)]
        return self.add(f"generic {i}", dict(name=si if i // len(GENERIC) != 1 else en,
                                             sub=en if i // len(GENERIC) != 1 else si, kind="generic", seed=i))

    def real(self, k, reading, w, h):
        """A board read from a photo; w and h in metres."""
        return self.add(f"board {k}", dict(name=reading["name"], sub="", kind=reading["kind"], board=reading, number=k, metres=(w, h)))

    def draw(self, i):
        e = self.entries[i]
        low, seed = e["name"].lower(), i * 7 + 3
        for match, bg, fg, stripe in BRANDS:
            if low.startswith(match) or f" {match}" in low:
                break
        else:
            hue = [0.0, 0.02, 0.58, 0.62, 0.33, 0.12, 0.08, 0.75, 0.52, 0.95][int(u01(seed, 1) * 10)]
            style = u01(seed, 2)
            deep = "#%02x%02x%02x" % tuple(int(255 * c) for c in colorsys.hsv_to_rgb(hue, 0.85, 0.35 + 0.4 * u01(seed, 3)))
            pale = ["#ffffff", "#fff6d6", "#f4f4f0", "#ffe34d"][int(u01(seed, 4) * 4)]
            bg, fg, stripe = (deep, pale, pale) if style < 0.62 else (pale, deep, deep) if style < 0.9 else \
                ("#17181a", "#f2c14e", "#f2c14e")
        im = Image.new("RGB", (W, H), bg)
        d = ImageDraw.Draw(im)
        look = u01(seed, 5)
        top, bottom = 8, H - 8
        if look < 0.35:
            d.rectangle([0, H - 13, W, H], fill=stripe)
            bottom = H - 17
        elif look < 0.6:
            d.rectangle([5, 5, W - 6, H - 6], outline=stripe, width=3)
            top, bottom = 13, H - 13
        elif look < 0.72:
            d.polygon([(0, 0), (70, 0), (26, H), (0, H)], fill=stripe)
        name = e["name"] if is_sinhala(e["name"]) or u01(seed, 6) < 0.45 else e["name"].upper()
        sub = e["sub"]
        split = bottom - 30 if sub else bottom
        left = 78 if 0.6 <= look < 0.72 else 16
        self.fit(d, name, (left, top, W - 16, split), fg, seed)
        if sub:
            self.fit(d, sub, (left, split + 1, W - 16, bottom), fg, seed + 1)
        return im

    @staticmethod
    def fit(d, text, box, fill, seed):
        x0, y0, x1, y1 = box
        spec = (SINHALA if is_sinhala(text) else LATIN)
        spec = spec[int(u01(seed, 7) * len(spec))]
        lines, size = [text], int((y1 - y0) * 0.95)
        while size > 11:
            f = font(spec, size)
            boxes = [d.textbbox((0, 0), t, font=f) for t in lines]
            w, h = max(b[2] - b[0] for b in boxes), sum(b[3] - b[1] for b in boxes) + 6 * (len(lines) - 1)
            if w <= x1 - x0 and h <= y1 - y0:
                break
            if len(lines) == 1 and size < (y1 - y0) * 0.42 and " " in text:
                words = text.split(" ")
                k = min(range(1, len(words)), key=lambda k: abs(len(" ".join(words[:k])) - len(text) / 2))
                lines, size = [" ".join(words[:k]), " ".join(words[k:])], int((y1 - y0) * 0.5)
                continue
            size -= 2
        y = (y0 + y1 - h) / 2
        for t, b in zip(lines, boxes):
            d.text(((x0 + x1 - (b[2] - b[0])) / 2 - b[0], y - b[1]), t, font=f, fill=fill)
            y += b[3] - b[1] + 6

    def save(self):
        need_shaping()
        out = GAME / "world" / "signs"
        out.mkdir(parents=True, exist_ok=True)
        for old in out.glob("page_*.jpg"):
            old.unlink()
        made = [i for i, e in enumerate(self.entries) if "board" not in e]
        read = [i for i, e in enumerate(self.entries) if "board" in e]
        rects = [None] * len(self.entries)                       # page, left, top, right, bottom, lit by its own lamps, height in metres
        per = COLS * ROWS
        pages = -(-len(made) // per)
        for page in range(pages):
            im = Image.new("RGB", (PAGE, PAGE), "#808080")
            for k, i in enumerate(made[page * per:(page + 1) * per]):
                x, y = (k % COLS) * W, (k // COLS) * H
                im.paste(self.draw(i), (x, y))
                rects[i] = (page, x, y, x + W, y + H, int(u01(i, 41) < 0.55), 0.9)
            im.save(out / f"page_{page:02d}.jpg", quality=90)
        drawn = [boards.draw(self.entries[i]["board"], self.entries[i]["number"], self.entries[i]["metres"], font, is_sinhala) for i in read]
        spots, more = boards.pack([im.size for im in drawn], PAGE)
        sheets = [Image.new("RGB", (PAGE, PAGE), "#808080") for _ in range(more if drawn else 0)]
        for i, im, (page, x, y) in zip(read, drawn, spots):
            sheets[page].paste(im, (x, y))
            rects[i] = (pages + page, x, y, x + im.width, y + im.height, int(self.entries[i]["board"]["lit"]), round(self.entries[i]["metres"][1], 2))
        for page, sheet in enumerate(sheets):
            sheet.save(out / f"page_{pages + page:02d}.jpg", quality=92)
        rooms = [room_of(e["name"] + " " + e["sub"], e["kind"]) for e in self.entries]
        (GAME / "world" / "signs.json").write_text(json.dumps(dict(page=PAGE, rooms=rooms, rects=rects), separators=(",", ":")))
        return len(self.entries)
