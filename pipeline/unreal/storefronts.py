"""Give every shop unit on the Unreal map an identity of its own: name, trade, board, extras, hours, light and room.

Reads the buildings that build_world.py --unreal made (its cache and unreal/Content/World/chunks) and writes to data/work/unreal/signs/:
  storefronts.json   one entry per shop unit, by a stable id
  chunks.json        for each map square, the storefront of every number in its `signs` array, in the same order
How an entry looks, and how to replace one shop by hand: docs/storefronts.md.

Usage: uv run python unreal/storefronts.py
"""
import datetime
import json
import math
import pickle
import random
import re
import struct
import sys
import unicodedata
import zlib
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import pyarrow.parquet as pq

import buildings as bld
import inside
from config import OVERTURE_RELEASE, RAW, ROOT, WORK, to_local, to_lonlat
from storefront_words import (FAMILIES, GIVEN, KINDS, LUCKY, MODERN, PLACES, TRADES, VACANT)

OUT = WORK / "unreal" / "signs"
WORLD = ROOT / "unreal" / "Content" / "World"
OVERRIDES = Path(__file__).resolve().parent / "storefronts.d"
TOWER = (79.9229672, 6.8013784)

# (background, second background, letters, accent, letters on the accent) for each hue of storefront_words
PALETTES = {
    0: [("#c4161c", "#8a0c12", "#ffffff", "#ffd500", "#201a10"), ("#d81f26", "#a30f18", "#ffe100", "#16337a", "#ffffff"), ("#b01218", "#d9341f", "#ffffff", "#ffffff", "#b01218")],
    1: [("#ffd200", "#f7a800", "#c4161c", "#c4161c", "#ffffff"), ("#ffdf1b", "#ffc400", "#14348c", "#14348c", "#ffffff"), ("#fbc800", "#ffe45c", "#1c1c1c", "#d01c1f", "#ffffff")],
    2: [("#12449c", "#0a2a66", "#ffffff", "#ffd500", "#12254d"), ("#1a63b8", "#0d3d80", "#ffffff", "#e2231a", "#ffffff"), ("#0b2f7c", "#1f7fcb", "#ffe100", "#ffffff", "#0b2f7c")],
    3: [("#0d7a3d", "#07502a", "#ffffff", "#ffd500", "#103b20"), ("#1b8f3a", "#0b6428", "#ffffff", "#e2231a", "#ffffff"), ("#5da423", "#2f7d1c", "#ffffff", "#ffffff", "#2f7d1c")],
    4: [("#f07818", "#d44a0c", "#ffffff", "#1c2f6b", "#ffffff"), ("#f58a1f", "#ffb000", "#1c1c1c", "#c4161c", "#ffffff")],
    5: [("#d6216f", "#8f1457", "#ffffff", "#ffd9ea", "#8f1457"), ("#ef8fb8", "#fbd3e2", "#7a1248", "#7a1248", "#ffffff")],
    6: [("#5a2a86", "#371357", "#ffffff", "#f7c600", "#371357"), ("#7b2d8f", "#b0338e", "#ffffff", "#ffffff", "#5a2a86")],
    7: [("#1b1b1d", "#343438", "#f3f3f0", "#d9a521", "#1b1b1d"), ("#202124", "#0f1012", "#ffcf33", "#c4161c", "#ffffff"), ("#26282c", "#3a3d42", "#ffffff", "#e2231a", "#ffffff")],
    8: [("#f4f4f0", "#dfe6ee", "#14348c", "#c4161c", "#ffffff"), ("#f6f5f0", "#ecebe2", "#c4161c", "#0d7a3d", "#ffffff"), ("#f3f4f2", "#e4e8e6", "#0f6b38", "#0f6b38", "#ffffff"), ("#f5f5f3", "#e6e6e6", "#1d1d1f", "#f07818", "#1d1d1f")],
    9: [("#5b3318", "#3a1f0e", "#ffe6b0", "#e8a92c", "#3a1f0e"), ("#7a4a22", "#53300f", "#ffffff", "#ffd500", "#3a1f0e")],
    10: [("#0c7f86", "#075158", "#ffffff", "#ffd500", "#063c41"), ("#16a0a0", "#0b6f7d", "#ffffff", "#ffffff", "#0b6f7d")],
}
# Known chains: colours only, in plain letters. (pattern, background, letters, stripe, Sinhala, Tamil, trade)
CHAINS = [
    (r"^keel+s", "#0a7a3b", "#ffffff", "#7ac143", "කීල්ස්", "கீல்ஸ்", "supermarket"), (r"^cargil+s", "#d71920", "#ffffff", "#ffd200", "කාගිල්ස් ෆුඩ් සිටි", "கார்கில்ஸ் பூட் சிட்டி", "supermarket"),
    (r"arpico (daily|super)", "#ffffff", "#e2231a", "#1f4e9e", "ආපිකෝ", "ஆர்பிகோ", "supermarket"), (r"sathosa", "#ffffff", "#d81f26", "#1b3f94", "ලංකා සතොස", "லங்கா சதொச", "supermarket"),
    (r"^laugfs", "#ffffff", "#e87511", "#5b2d86", "ලාෆ්ස්", "லாஃப்ஸ்", "supermarket"), (r"^pizza hut", "#c8102e", "#ffffff", "#1a1a1a", "පීසා හට්", "பீட்சா ஹட்", "cafe"),
    (r"^domino", "#0b648f", "#ffffff", "#e31837", "ඩොමිනෝස්", "டொமினோஸ்", "cafe"), (r"^perera (&|and) sons", "#f7b500", "#7a1f12", "#7a1f12", "පෙරේරා සහ පුත්‍රයෝ", "பெரேரா அன் சன்ஸ்", "bakery"),
    (r"^kfc", "#c8102e", "#ffffff", "#ffffff", "", "", "cafe"), (r"^singer", "#d3122a", "#ffffff", "#ffffff", "සිංගර්", "சிங்கர்", "electronics"),
    (r"^damro", "#0b3f94", "#ffffff", "#e31b23", "ඩැම්රෝ", "டம்ரோ", "furniture"), (r"^abans", "#e3000f", "#ffffff", "#ffffff", "ඒබන්ස්", "அபான்ஸ்", "electronics"),
    (r"^softlogic", "#00539f", "#ffffff", "#f58220", "සොෆ්ට්ලොජික්", "சொப்ட்லொஜிக்", "electronics"), (r"^dialog", "#8c1d6b", "#ffffff", "#e21c79", "ඩයලොග්", "டயலொக்", "mobile"),
    (r"^(slt|mobitel)", "#0a4da2", "#ffffff", "#76b82a", "ශ්‍රී ලංකා ටෙලිකොම්", "ஸ்ரீலங்கா டெலிகொம்", "mobile"), (r"^hutch", "#f36f21", "#ffffff", "#ffffff", "හච්", "ஹட்ச்", "mobile"),
    (r"^(ceypetco|cypetco|cpc$)", "#e31b23", "#ffffff", "#ffd400", "ලංකා ඛනිජ තෙල්", "இலங்கை பெற்றோலியம்", "garage"), (r"lanka ioc", "#ffffff", "#f15a22", "#002f6c", "ලංකා අයිඕසී", "லங்கா ஐஓசி", "garage"),
    (r"^commercial bank", "#0072bc", "#ffffff", "#ffffff", "කොමර්ෂල් බැංකුව", "கொமர்ஷல் வங்கி", "office"), (r"^sampath", "#f58220", "#ffffff", "#ffffff", "සම්පත් බැංකුව", "சம்பத் வங்கி", "office"),
    (r"^bank of ceylon", "#fdb913", "#231f20", "#231f20", "ලංකා බැංකුව", "இலங்கை வங்கி", "office"), (r"^people.?s ", "#ffffff", "#c8102e", "#fdb913", "මහජන බැංකුව", "மக்கள் வங்கி", "office"),
    (r"^(hatton|hnb)", "#0b2e6b", "#ffffff", "#fdb913", "හැටන් නැෂනල් බැංකුව", "ஹட்டன் நெஷனல் வங்கி", "office"), (r"^seylan", "#d71920", "#ffffff", "#ffffff", "සෙලාන් බැංකුව", "செலான் வங்கி", "office"),
    (r"^nations trust", "#12284c", "#ffffff", "#c49a3a", "නේෂන්ස් ට්‍රස්ට් බැංකුව", "நேஷன்ஸ் டிரஸ்ட் வங்கி", "office"), (r"^ndb", "#c8102e", "#ffffff", "#ffffff", "එන්ඩීබී බැංකුව", "என்டிபி வங்கி", "office"),
    (r"^dfcc", "#ffffff", "#b5121b", "#1d1d1b", "ඩීඑෆ්සීසී බැංකුව", "டிஎப்சிசி வங்கி", "office"), (r"^nsb", "#0066b3", "#ffffff", "#ffd200", "ජාතික ඉතිරිකිරීමේ බැංකුව", "தேசிய சேமிப்பு வங்கி", "office"),
    (r"^union bank", "#003a70", "#ffffff", "#6cb33f", "යූනියන් බැංකුව", "யூனியன் வங்கி", "office"), (r"^pan asia", "#7a1f3d", "#ffffff", "#c49a3a", "පෑන් ඒෂියා බැංකුව", "பான் ஏசியா வங்கி", "office"),
    (r"^hdfc", "#ffffff", "#c8102e", "#0b3f94", "එච්ඩීඑෆ්සී බැංකුව", "எச்டிஎப்சி வங்கி", "office"), (r"^lolc", "#00529b", "#ffffff", "#ed1c24", "", "", "office"),
    (r"^rocell", "#1d1d1b", "#ffffff", "#c8102e", "රොසෙල්", "ரொசெல்", "tiles"), (r"police", "#1b2f66", "#ffffff", "#ffffff", "පොලිස් ස්ථානය", "பொலிஸ் நிலையம்", "office"),
]
# Public places: the trade line on their board, by a word in the name or kind.
PUBLIC = [(r"post office", ("Post Office", "තැපැල් කාර්යාලය", "தபால் அலுவலகம்")), (r"urban council|municipal", ("Urban Council", "නගර සභාව", "நகர சபை")),
          (r"divisional secretariat", ("Divisional Secretariat", "ප්‍රාදේශීය ලේකම් කාර්යාලය", "பிரதேச செயலகம்")), (r"hospital", ("Hospital", "රෝහල", "வைத்தியசாலை")),
          (r"pre.?school|montessori|kindergarten|nursery school|day care", ("Pre School", "පෙර පාසල", "முன்பள்ளி")), (r"vidyalaya|primary school|high school|central college", ("School", "විද්‍යාලය", "வித்தியாலயம்")),
          (r"library", ("Library", "පුස්තකාලය", "நூலகம்")), (r"electricity|ceb", ("Electricity Board", "විදුලිබල මණ්ඩලය", "மின்சார சபை")), (r"filling station|fuel", ("Filling Station", "ඉන්ධන පිරවුම්හල", "எரிபொருள் நிரப்பு நிலையம்")),
          (r"wine stores|alcohol", ("Wine Stores", "වයින් ස්ටෝර්ස්", "வைன் ஸ்டோர்ஸ்")), (r"reception hall", ("Reception Hall", "උත්සව ශාලාව", "மண்டபம்")), (r"funeral", ("Funeral Directors", "මල් ශාලාව", "மலர்ச்சாலை"))]
# Entries in the place data that are not shops, so no board carries them.
NOT_A_SHOP = re.compile(r"(junction|\broad|cemet\w*|play ?ground|beach|auditorium|bus stand|hostel.*|public well|airforce base|earth station|control tower|nilaweli|post|resthouse|'s residence|\bhome|children's village.*|canteen"
                        r"|town|batuwandara|bokundara|katuwawala|makuludoowa|miriswatta|jaliyagoda)$", re.I)
PERSON = re.compile(r"^(dr|prof|attorney)\b\.? (?!mobil|fitness)", re.I)
SURNAME = re.compile(r"(rath?na|rath?ne|singhe|sinha|wardh?ana|wardena|sekara|nayak[ea]|vinayaka|th?ilak[ea]|pala|dasa|perera|fernando|silva|mendis|p[ie]+ris|kumara|soysa|suriya|sooriya|arachchi|gamage|"
                     r"liyanage|fonseka|cooray|rodrigo|alwis|herath|nandana)$", re.I)
TOWNS = r"(pil+i?y?[ao]?n[dt]?al?a|pilliyanala|kesbe?w?a|kesbea|pan+i?pi?ti?y?i?a|moratuwa|mattegoda|bokundara|polgasowita|boralesgamuwa|colombo|sri lanka)"
# Combinations that are, or sound like, well known companies in Sri Lanka.
KNOWN = {"asirimedicalcentre", "lankahospital", "lankahardware", "pereraandsons", "ceylontravels", "lankamobile", "royalbakers", "royalbakery", "greencabs", "metrohardware", "swarnajewellers", "citymotors",
         "staraquarium", "lankaelectronics", "ceylonbakehouse", "samudrahotel", "ceylonhotel", "goldengoldhouse", "familysuper", "lankalands", "primelands", "primelandsassociates", "royaltravels", "cityhardware"}
JOIN = {"Sons": ("& Sons", "සහ පුත්‍රයෝ", "அன் சன்ஸ்"), "Brothers": ("Brothers", "බ්‍රදර්ස්", "பிரதர்ஸ்"), "New": ("New", "නිව්", "நியூ")}


def read_chunk(path):
    raw = zlib.decompress(path.read_bytes()[4:])
    n = struct.unpack("<I", raw[:4])[0]
    head, body = json.loads(raw[4:4 + n]), raw[4 + n:]
    return {k: np.frombuffer(body, h["type"], int(np.prod(h["shape"])), h["at"]).reshape(h["shape"]) for k, h in head.items()}


def load_buildings():
    found = sorted((WORK / "cache_unreal").glob("buildings_*.pkl"))
    if not found:
        raise SystemExit("The map for Unreal is not built yet: run `uv run python build_world.py --unreal` first.")
    houses, _, _, _ = pickle.loads(found[-1].read_bytes())
    tower = [float(v) for v in to_local(*TOWER)]                       # build_world.py leaves out the house under the clock tower
    return [b for b in houses if math.hypot(b["x"] - tower[0], b["z"] - tower[1]) > 6]


def raw_places():
    """The source of each place, by its shortened name and position."""
    out = {}
    overture = pq.read_table(RAW / "place.parquet", columns=["id", "names", "geometry", "sources"])
    import shapely
    for row, p in zip(overture.drop(["geometry"]).to_pylist(), shapely.from_wkb(overture.column("geometry").to_numpy(zero_copy_only=False))):
        if row["names"] and row["names"]["primary"]:
            s = row["sources"][0]
            out[bld.tidy(row["names"]["primary"]), round(p.x, 6), round(p.y, 6)] = dict(
                full=row["names"]["primary"], dataset=f"Overture Maps places ({s['dataset']})", id=row["id"], date=(s["update_time"] or "")[:10], licence=s["license"])
    osm = json.loads((RAW / "osm_poi.json").read_text())
    for e in osm["elements"]:
        t = e["tags"]
        name = t.get("name:en") or t.get("name") or t.get("brand")
        c = e.get("center") or e
        if name:
            out[bld.tidy(name), round(c["lon"], 6), round(c["lat"], 6)] = dict(
                full=name, dataset="OpenStreetMap", id=f"{e['type']}/{e['id']}", date=osm["osm3s"]["timestamp_osm_base"][:10], licence="ODbL-1.0", si=t.get("name:si"), ta=t.get("name:ta"))
    return out


def plain(text):
    return re.sub(r"[^a-z0-9]", "", text.lower().replace("&", "and"))


def words_key(text):
    return tuple(sorted(re.findall(r"[a-z0-9]+", text.lower().replace("&", "and"))))


def script_of(text):
    return "si" if any("\u0d80" <= c <= "\u0dff" for c in text) else "ta" if any("\u0b80" <= c <= "\u0bff" for c in text) else "en"


def dictionary():
    """English words whose Sinhala form is known, to write a real name in Sinhala only when every word of it is known."""
    out = {}
    for group in (FAMILIES, GIVEN, LUCKY, MODERN):
        out.update({en.lower(): si for en, si, _ in group})
    out.update({en.lower(): si for en, (si, _) in PLACES.items()})
    for t in TRADES.values():
        out.update({en.lower(): si for en, si, _ in t.after})
    out.update({"new": "නිව්", "& sons": "සහ පුත්‍රයෝ", "brothers": "බ්‍රදර්ස්", "stores": "ස්ටෝර්ස්", "store": "ස්ටෝර්", "enterprises": "එන්ටර්ප්‍රයිසස්", "traders": "ට්‍රේඩර්ස්", "saloon": "සැලෝන්",
                "furnitures": "ෆර්නිචර්", "electronic": "ඉලෙක්ට්‍රොනික්", "hardware": "හාඩ්වෙයාර්", "bridal": "බ්‍රයිඩල්", "computer": "කොම්පියුටර්", "restaurant": "රෙස්ටුරන්ට්", "bookshop": "පොත්හල", "food": "ෆුඩ්", "center": "සෙන්ටර්",
                "tyre works": "ටයර් වර්ක්ස්", "wine stores": "වයින් ස්ටෝර්ස්", "filling station": "ෆිලින් ස්ටේෂන්"})
    return out


def to_sinhala(name, known):
    words, out, i = name.lower().replace(".", " ").split(), [], 0
    while i < len(words):
        for n in (3, 2, 1):
            part = " ".join(words[i:i + n])
            if part in known:
                out.append(known[part])
                i += n
                break
        else:
            return ""
    return " ".join(out)


def clean_name(full):
    """A listing's title as a sign maker would paint it: (name, the rest of the title)."""
    name = unicodedata.normalize("NFKC", full)
    name = "".join(c for c in name if ord(c) < 0x250 or c in "’‘–\u200d" or 0x0d80 <= ord(c) <= 0x0dff or 0x0b80 <= ord(c) <= 0x0bff)
    name = re.sub(r"\s+", " ", name.replace("’", "'").replace("‘", "'").replace("_", " ")).strip(" -|,.–#")
    name, _, rest = re.sub(r"\s+[-|–/:]+\s+|\s*\|\s*", "\x00", name).partition("\x00")
    name = re.sub(r"\s*\(?(pvt|private)\.?\)?\.?\s*(ltd|limited)\.?|\s+(ltd|plc)\.?$|\s*\([^)]*$", "", name, flags=re.I)
    short = re.sub(rf"[\s,]+{TOWNS}\.?$", "", name, flags=re.I).strip(" -|,.")
    name = short if len(short) > 3 else name
    if name == name.lower():
        name = name.title().replace("'S", "'s")
    return name.strip(), rest.replace("\x00", ", ").strip(" -|,.")


def is_person(name):
    """A listing that is only somebody's name. People's names stay off the boards."""
    if PERSON.match(name) or re.search(r"\bwith \w+ \w+$", name):
        return True
    trade_words = any(re.search(rf"(?<![a-z]){re.escape(w)}", name.lower()) for _, words in KINDS for w in words)
    return 2 <= len(name.split()) <= 3 and bool(SURNAME.search(name)) and not trade_words


def trade_of(name, kind):
    """The trade of a real shop, and whether that is known well enough to write it on the board under the real name."""
    for by_name, text in ((True, name.lower()), (False, (kind or "").lower())):
        for trade, words in KINDS:
            if any(re.search(rf"(?<![a-z]){re.escape(w)}", text) for w in words):
                eats = trade == "hotel" and not re.search(r"restaurant|eatery|kitchen|food", f"{name} {kind}".lower())
                vague = ("office", "tuition", "clinic", "printing", "welding", "gifts") if by_name else ("office", "tuition", "clinic", "printing", "welding", "gifts", "hardware", "electronics", "furniture")
                return trade, trade not in vague and not eats
    room = inside.ROOMS[inside.room_of(name, kind)]
    return next(t for t, v in TRADES.items() if v.room == room), False


class Namer:
    """Invents shop names that no real business in the data has, and does not repeat one nearby."""

    def __init__(self, real):
        self.real_plain, self.real_words = {plain(n) for n in real}, {words_key(n) for n in real}
        self.used = {}

    def allowed(self, english):
        return plain(english) not in self.real_plain | KNOWN and words_key(english) not in self.real_words

    def make(self, rng, trade, at, place):
        t = TRADES[trade]
        for attempt in range(60):
            after = rng.choices(t.after, [3] + [1] * (len(t.after) - 1))[0]
            roll = rng.random()
            group = FAMILIES if roll < 0.26 else GIVEN if roll < 0.56 else LUCKY if roll < 0.78 else MODERN
            name = rng.choice(group)
            if rng.random() < 0.06 and place in PLACES:
                name = (place, *PLACES[place])
            roll = rng.random()
            if group is FAMILIES and roll < 0.12 and t.room in ("grocery", "hardware", "textiles", "bakery", "shoes", "tyre_shop"):
                parts = [name, JOIN["Sons"]] if roll < 0.08 else [name, JOIN["Brothers"]]
            elif roll < 0.14:
                parts = [JOIN["New"], name, after]
            else:
                parts = [name, after]
            en, si, ta = (" ".join(p[k] for p in parts) for k in range(3))
            near = [q for q in self.used.get(en, []) if math.dist(q, at) < (3500 if attempt < 25 else 1200)]
            if self.allowed(en) and not near:
                self.used.setdefault(en, []).append(at)
                return en, si, ta
        raise RuntimeError(f"no free name left for {trade}")


def stable_id(b, taken):
    """From the start of the id that Overture gives the building, so it stays the same in later releases."""
    base = f"{b['seed']:08x}"
    if base in taken and taken[base] is not b:
        base += f"x{int(b['x']) & 0xffff:04x}"
    taken[base] = b
    return base


def phone(rng):
    """Numbers nobody has: 073 and 079 were never given out, and no Colombo number starts with 0 after the 011."""
    if rng.random() < 0.72:
        return f"{rng.choice(['073', '079'])} {rng.randrange(1000):03d} {rng.randrange(10000):04d}"
    return f"011 0{rng.randrange(100):02d} {rng.randrange(10000):04d}"


def front_frame(b):
    """The middle of the front at the wall, the way it looks, and the way from left to right for somebody who stands before it."""
    x, z, hw, hd = b["rects"][0]
    u, v = bld.SIDES[b["side"]]
    c, s = math.cos(b["angle"]), math.sin(b["angle"])
    out = (c * u - s * v, s * u + c * v)
    reach = hd if b["side"] in (0, 2) else hw
    return (float(x) + out[0] * reach, float(z) + out[1] * reach), out, (out[1], -out[0])


BOARD_TYPES = ["flex", "painted", "lightbox", "raised", "wall_painting"]


def choose_board(rng, trade, town, real, chain, width):
    t = TRADES[trade]
    if chain:
        kind = "lightbox" if rng.random() < 0.6 else "raised"
    else:
        weights = [0.50, 0.17 if town < 0.5 else 0.10, 0.13 + 0.08 * town, (0.05 + 0.13 * town) * (1.8 if t.front == "glass" else 0.4), 0.06 if town < 0.5 else 0.015]
        kind = rng.choices(BOARD_TYPES, weights)[0]
    low, high = {"flex": (0.85, 1.3), "painted": (0.6, 0.95), "lightbox": (0.7, 1.0), "raised": (0.7, 1.1), "wall_painting": (0.6, 0.9)}[kind]
    w = min(width - rng.uniform(0.12, 0.4), 9.0)
    if rng.random() < 0.18 and not chain:
        w *= rng.uniform(0.6, 0.85)
    h = min(rng.uniform(low, high), w / 2.2)
    age = min(rng.expovariate(1 / (3.0 if kind in ("flex", "raised", "lightbox") else 8.0)), 25) if not chain else rng.uniform(0, 5)
    wear = min(1.0, (age / {"flex": 7, "painted": 16, "lightbox": 12, "raised": 14, "wall_painting": 14}[kind]) ** 0.8 * rng.uniform(0.7, 1.2) + 0.04)
    return kind, round(w, 2), round(h, 2), round(age, 1), round(wear, 2)


def choose_languages(rng, public, chain):
    if public or chain:
        return ["si", "ta", "en"]
    return rng.choices([["en", "si"], ["si", "en"], ["en"], ["si"], ["si", "ta", "en"], ["en", "si", "ta"]], [30, 25, 20, 8, 11, 6])[0]


def make_lights(rng, kind, trade, hours):
    if kind == "lightbox":
        board = "inside" if rng.random() < 0.82 else "off"            # some tubes are dead
    elif kind == "raised":
        board = rng.choices(["letters", "halo", "lamps", "off"], [35, 25, 20, 20])[0]
    else:
        board = rng.choices(["lamps", "off"], [40, 60])[0]
    return dict(board=board, colour=rng.choice(["#fff4e0", "#f4f8ff", "#e9f1ff", "#fff9ee"]), room=round(rng.uniform(0.5, 1.0), 2), room_colour=rng.choice(["#eef4ff", "#f4f7ff", "#fff1d6", "#ffe3b8"]),
                board_until=round(min(hours[1] + rng.choice([0, 0.25, 1, 2.5]), 24.0), 2))


def make_extras(rng, trade, kind, town, width, hours):
    """Smaller things round the front. u: from the middle of the unit to the right, y: height of the lower edge, out: from the wall, all in metres."""
    t, out, side = TRADES[trade], [], rng.choice([-1, 1])

    def add(what, pool, u, y, off=0.03, turn=0):
        out.append(dict(kind=what, pool=pool, pick=rng.randrange(1 << 16), u=round(u, 2), y=round(y, 2), out=off, turn=turn))

    if rng.random() < (0.30 if t.room in ("grocery", "eating_house", "phone_shop", "bakery") else 0.06):
        add("brand_board", "brand", side * (width / 2 - 0.45), rng.uniform(1.5, 1.9))
    if rng.random() < 0.14 + 0.16 * town:
        add("projecting", f"hanging/{trade}", -side * (width / 2 - 0.1), rng.uniform(2.5, 3.0), 0.55, 90)
    if rng.random() < 0.05 + 0.05 * town:
        add("a_frame", f"stand/{trade}", side * rng.uniform(0.4, width / 2 - 0.4), 0, rng.uniform(1.0, 1.6), rng.randrange(-20, 21))
    if rng.random() < 0.05 + 0.06 * (1 - town):
        add("pole_board", f"stand/{trade}", side * (width / 2 - 0.2), 1.9, 2.2, 90)
    if t.front == "glass" and rng.random() < 0.5:
        add("window_lettering", f"window/{trade}", rng.uniform(-0.6, 0.6), 1.25, 0.005)
    if rng.random() < 0.10 + 0.12 * town and hours[1] > 18:
        add("led_text", f"led/{trade}", rng.uniform(-0.5, 0.5), 2.25, 0.06)
    for _ in range(rng.choices([0, 1, 2, 4], [55, 22, 15, 8])[0]):
        add("poster", "poster", side * rng.uniform(width / 2 - 0.55, width / 2 - 0.25), rng.uniform(0.9, 1.6), 0.004)
    for _ in range(rng.choices([0, 1, 3, 6], [35, 25, 25, 15])[0]):
        add("sticker", "sticker", rng.uniform(-width / 2 + 0.2, width / 2 - 0.2), rng.uniform(0.9, 1.9), 0.003)
    if t.room in ("grocery", "vegetables", "bakery", "hardware", "textiles", "shoes") and rng.random() < 0.7:
        for _ in range(rng.randrange(2, 7)):
            add("price_card", f"price/{t.room}", rng.uniform(-width / 2 + 0.4, width / 2 - 0.4), rng.uniform(0.6, 1.4), -0.4)
    if rng.random() < 0.75:
        add("hours_card", f"hours/{hours[0]:g}-{hours[1]:g}", side * 0.5, 1.45, 0.004)
    return out


def make_hours(rng, trade):
    a, b = TRADES[trade].hours
    jitter = rng.choice([-0.5, 0, 0, 0, 0.5])
    closed = []
    if TRADES[trade].room in ("office", "hardware", "tyre_shop") and rng.random() < 0.6:
        closed.append("sunday")
    if trade in ("fish", "chicken") or rng.random() < 0.15:
        closed.append("poya")                                        # full moon days, when no meat is sold
    return [round(max(a + jitter, 0), 2), round(min(b + rng.choice([-1, -0.5, 0, 0, 0.5, 1]), 24), 2)], closed


def describe(rng, trade, langs, name, width, town, chain, public, real, sure, place):
    """Board, colours, words and light of one shop."""
    t = TRADES[trade]
    kind, w, h, age, wear = choose_board(rng, trade, town, real, chain, width)
    if chain:
        colours = dict(back=chain[1], back2=chain[1], letters=chain[2], accent=chain[3], on_accent=chain[1] if chain[3] != chain[1] else chain[2])
    else:
        c = rng.choice(PALETTES[rng.choice(t.hues[:2] * 2 + t.hues)])
        if kind == "wall_painting" and c[0] < "#d":                  # on a pale wall the letters are what is dark
            c = (c[2], c[2], c[0], c[3], c[4])
        colours = dict(zip(("back", "back2", "letters", "accent", "on_accent"), c))
    line = public or rng.choice(t.line)
    lines = [dict(lang=l, text=name[l]) for l in langs if name.get(l)]
    said = {q["lang"] for q in lines}
    for k, l in enumerate(("en", "si", "ta")):
        if l in langs and l not in said and (sure or public):
            lines.append(dict(lang=l, text=line[k], role="trade"))
    services = t.services if langs[0] == "en" else t.si_services
    show = {"flex": 0.75, "painted": 0.4, "lightbox": 0.35, "raised": 0.12, "wall_painting": 0.4}[kind]
    board = dict(type=kind, w=w, h=h, bottom=round(rng.uniform(2.65, 3.0), 2), style=rng.randrange(1 << 16), colours=colours, lines=lines, age=age, wear=wear,
                 trade=dict(zip(("en", "si", "ta"), line)), icon=t.icon)
    if not chain and not public and sure:
        if rng.random() < show:
            board["services"] = rng.sample(services, min(len(services), rng.choice([2, 3, 4])))
        if rng.random() < show * 0.95 and not real:                   # never an invented number under a real name
            board["phone"] = phone(rng)
        if kind == "flex" and t.goods and rng.random() < 0.7:
            board["goods"] = rng.sample(t.goods, min(len(t.goods), rng.choice([1, 2, 3])))
        if rng.random() < 0.3 and kind in ("flex", "painted"):
            board["place"] = place if langs[0] == "en" else PLACES[place][0]
    return board


def merge(entry, change, path=""):
    for k, v in change.items():
        if k not in entry and k not in ("picture", "services", "phone", "goods", "place", "name", "note"):
            raise ValueError(f"unknown field {path}{k}")
        if isinstance(v, dict) and isinstance(entry.get(k), dict):
            merge(entry[k], v, f"{path}{k}.")
        else:
            entry[k] = v


def apply_overrides(fronts, folder=OVERRIDES):
    done = []
    for f in sorted(folder.glob("*.json")) if folder.exists() else []:
        if f.stem not in fronts:
            raise ValueError(f"{f.name}: there is no storefront with this id")
        change = json.loads(f.read_text())
        picture = (change.get("board") or {}).get("picture")
        if picture and picture.replace("\\", "/").startswith("data/photos"):
            raise ValueError(f"{f.name}: use the blurred copy that photos.py made, not the picture in data/photos")
        if picture and not (ROOT / picture).exists():
            raise ValueError(f"{f.name}: the picture {picture} is not there")
        merge(fronts[f.stem], change)
        fronts[f.stem]["replaced"] = f.name
        done.append(f.stem)
    return done


def nearest_place(x, z, spots):
    return min(spots, key=lambda q: math.hypot(q[1] - x, q[2] - z))[0]


def build(houses):
    shops = [b for b in houses if b["signs"]]
    sources, known = raw_places(), dictionary()
    everything = [s["full"] for s in sources.values()] + [clean_name(s["full"])[0] for s in sources.values()]
    namer = Namer(everything)
    centres = np.array([(b["x"], b["z"]) for b in shops for _ in b["signs"]], float)
    from scipy.spatial import cKDTree
    crowd = cKDTree(centres)
    world = json.loads((WORLD / "world.json").read_text())
    spots = [(n["name"].split(",")[0].replace(" Junction", ""), n["x"], n["z"]) for n in world["landmarks"]]
    spots = [("Piliyandala" if n.startswith("Piliyandala") else n, x, z) for n, x, z in spots if n.startswith("Piliyandala") or n in PLACES]
    fronts, slots, taken, trades_near = {}, {}, {}, {}
    for b in shops:
        base, (middle, out, right) = stable_id(b, taken), front_frame(b)
        n = len(b["signs"])
        width = bld.frontage(b) / n
        town = min(len(crowd.query_ball_point((b["x"], b["z"]), 110)) / 70, 1.0)
        place = nearest_place(b["x"], b["z"], spots)
        named = sorted(b["names"], key=lambda p: -p["conf"])[:n]
        last = None
        for k in range(n):
            key = f"{base}-{k}"
            rng = random.Random(key)
            off = ((k + 0.5) / n - 0.5) * width * n
            at = (middle[0] + right[0] * off, middle[1] + right[1] * off)
            entry = dict(at=[round(float(at[0]), 2), round(float(at[1]), 2)], facing=[round(out[0], 4), round(out[1], 4)], unit=k, units=n, width=round(float(width), 2), place=place)
            lon, lat = to_lonlat(*at)
            entry["lonlat"] = [round(float(lon), 6), round(float(lat), 6)]
            chain = public = None
            sure = True
            name, why = None, None
            if k < len(named):
                p = named[k]
                src = sources.get((p["name"], round(p["lon"], 6), round(p["lat"], 6)))
                if src is None:
                    raise RuntimeError(f"{p['name']}: its source record is not in data/raw")
                shown, rest = clean_name(src["full"])
                if NOT_A_SHOP.search(shown) or len(shown) < 2:
                    why = "the listing is not a shop"
                elif is_person(shown):
                    why = "the listing is a private person"
                else:
                    chain = next((c for c in CHAINS if re.search(c[0], shown, re.I)), None)
                    public = next((line for pattern, line in PUBLIC if re.search(pattern, shown, re.I)), None)
                    trade, sure = (chain[6], False) if chain else trade_of(shown, p["kind"])
                    if re.search(r"filling station|fuel mart", shown, re.I):
                        trade = "garage"
                    name = {script_of(shown): shown}
                    if chain:
                        name.update({l: s for l, s in (("si", chain[4]), ("ta", chain[5])) if s and l not in name})
                    if src.get("si") and "si" not in name:
                        name["si"] = src["si"]
                    if src.get("ta") and "ta" not in name:
                        name["ta"] = src["ta"]
                    if "si" not in name:
                        si = to_sinhala(shown, known)
                        if si:
                            name["si"] = si
                    entry["name"], entry["more"] = name, rest
                    entry["source"] = {q: src[q] for q in ("dataset", "id", "date", "licence")} | dict(confidence=round(float(p["conf"]), 2), title=src["full"])
                    entry["class"] = dict(name="B", place="C", look="D")
            if name is None:
                if last and last[3] and rng.random() < 0.2:          # a shop that takes two units: the second board says what it sells
                    trade, name, part, _ = last
                    entry["part_of"] = part
                elif rng.random() < 0.045 and town > 0.1:
                    trade, name = "office", dict(zip(("en", "si", "ta"), rng.choice(VACANT)))
                    entry["vacant"] = True
                else:
                    cell = (int(at[0] // 45), int(at[1] // 45))
                    close = {q for i in (-1, 0, 1) for j in (-1, 0, 1) for q in trades_near.get((cell[0] + i, cell[1] + j), [])}
                    weights = [(t.town * town + t.lane * (1 - town)) * (0.12 if q in close else 1) * (0 if last and last[0] == q else 1) for q, t in TRADES.items()]
                    trade = rng.choices(list(TRADES), weights)[0]
                    trades_near.setdefault(cell, []).append(trade)
                    name = dict(zip(("en", "si", "ta"), namer.make(rng, trade, at, place)))
                entry["name"], entry["class"] = name, dict(name="D", place="C", look="D")
                if why:
                    entry["note"] = why
            langs = choose_languages(rng, public, chain)
            if entry.get("source") and not chain and "en" not in name:
                langs = ["si"] + [l for l in langs if l != "si"]
            elif entry.get("source") and not chain and "si" not in name:
                langs = ["en"] + [l for l in langs if l != "en"]       # the name leads, the trade follows in the other languages
            board = describe(rng, trade, langs, name, width, town, chain, public, bool(entry.get("source")), sure, place)
            if entry.get("vacant"):
                board = dict(type="flex", w=1.8, h=0.75, bottom=1.6, style=rng.randrange(1 << 16), colours=dict(back="#f6f5f0", back2="#f6f5f0", letters="#c4161c", accent="#c4161c", on_accent="#ffffff"),
                             lines=[dict(lang=l, text=name[l]) for l in ("si", "en")], age=0.5, wear=0.2, trade=name, icon="key", phone=phone(rng))
            elif entry.get("part_of"):
                first = fronts[entry["part_of"]]["board"]
                board = dict(json.loads(json.dumps(first)), second=True, services=rng.sample(TRADES[trade].services, min(3, len(TRADES[trade].services))))
                board["w"] = min(board["w"], round(width - 0.15, 2))
            hours, closed = make_hours(rng, trade)
            entry.update(trade=trade, board=board, hours=hours, closed=closed, light=make_lights(rng, board["type"], trade, hours), room=TRADES[trade].room,
                         room_layer=inside.ROOMS.index(TRADES[trade].room), front="shutter" if entry.get("vacant") else TRADES[trade].front,
                         extras=[] if entry.get("vacant") else make_extras(rng, trade, board["type"], town, width, hours), town=round(town, 2), replaced=None)
            fronts[key] = entry
            last = (trade, name, entry.get("part_of", key), not entry.get("vacant") and not entry.get("source"))
            square = f"{math.floor(b['x'] / 256)}_{math.floor(b['z'] / 256)}"
            slots.setdefault(square, []).append(key)
    return fronts, slots


def check_against_chunks(slots):
    """The numbers must line up with the map files, or every shop would get the board of another one."""
    for f in sorted((WORLD / "chunks").glob("*.bin")):
        have = len(read_chunk(f).get("signs", []))
        if have != len(slots.get(f.stem, [])):
            raise RuntimeError(f"square {f.stem}: the map has {have} shop units, this run {len(slots.get(f.stem, []))}. Build the map and the storefronts from the same data.")


def keep_on_the_map(fronts, slots):
    """The downloads reach a little past the squares one can drive in. Shops out there would only fill picture pages."""
    there = {f.stem for f in (WORLD / "chunks").glob("*.bin")}
    slots = {square: keys for square, keys in slots.items() if square in there}
    keep = {key for keys in slots.values() for key in keys}
    return {k: f for k, f in fronts.items() if k in keep}, slots


def main():
    houses = load_buildings()
    fronts, slots = build(houses)
    check_against_chunks(slots)
    fronts, slots = keep_on_the_map(fronts, slots)
    replaced = apply_overrides(fronts)
    OUT.mkdir(parents=True, exist_ok=True)
    head = dict(format=1, made=datetime.date.today().isoformat(), overture=OVERTURE_RELEASE, method="pipeline/unreal/storefronts.py", rooms=inside.ROOMS,
                classes=dict(A="surveyed or official", B="open map data", C="worked out from B", D="invented"))
    lines = ",\n".join(f"{json.dumps(k)}:{json.dumps(v, ensure_ascii=False, separators=(',', ':'))}" for k, v in fronts.items())
    (OUT / "storefronts.json").write_text(json.dumps(head, separators=(",", ":"))[:-1] + ',"storefronts":{\n' + lines + "\n}}\n")
    (OUT / "chunks.json").write_text(json.dumps(slots, separators=(",", ":")))
    real = sum("source" in f for f in fronts.values())
    print(f"{len(fronts)} shop units: {real} with a real name, {sum('vacant' in f for f in fronts.values())} empty, {len(replaced)} replaced by hand")


if __name__ == "__main__":
    main()
