"""Pictures for the people of the Unreal game, from the Rocketbox originals in full size: every skin brought to one shade, black hair.

Usage, from pipeline/:  uv run python unreal/people_skin.py [part of a name ...]
Before it: fetch_people.py and people_read.py. It writes to data/work/unreal/people/textures, for each model and for head and body:
  <name>_<part>_color.png    colour; alpha is how much of it is skin. The game gives each person their own shade, see SKIN.
  <name>_<part>_normal.png   relief
  <name>_<part>_mask.png     red: roughness, green: cloth of the upper body, blue: cloth of the legs. The game dyes both. On a head green is hair.
  <name>_hair.png            strands with alpha
and cloth.json: how bright the cloth is on average, so that a dye gives the wanted colour.
"""
import json
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from scipy import ndimage
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from config import ROOT  # noqa: E402
from people_textures import BRIGHT, blacken, blurred, linear, load, picture, skin_mask, tan  # noqa: E402

SOURCE = ROOT / "data/work/rocketbox/Avatars"
WORK = ROOT / "data/work/unreal/people"
SIZE = 2048
SKIN = (150, 102, 73)                                         # sRGB; the material multiplies it
HATS = ("Male_Adult_15", "Police_Male_01")                    # the lower part of the picture of the head is a cap
SCARF = "Female_Adult_06"
BALD = "Business_Male_07"
FAIR = ("Female_Adult_01", "Male_Adult_16")                   # their hair has the hue of skin, so its place in the picture decides
LEFT_OUT = ("Male_Adult_17", "Male_Adult_04")                 # a maker's mark on the jacket; clothes for the cold
LEGS, FEET = ("Thigh", "Calf"), ("Foot", "Toe0")
FRINGE = ("Male_Adult_01", "Female_Adult_08", "Female_Adult_14", "Female_Adult_15")     # brown hair that hangs over the forehead


def islands(uv):
    """A number for each triangle: triangles that hang together in the picture have the same one."""
    key = np.round(uv.reshape(-1, 2) * 8192).astype(np.int64)
    corner = np.unique(key[:, 0] * 100003 + key[:, 1], return_inverse=True)[1].reshape(-1)
    n = len(uv)
    m = coo_matrix((np.ones(3 * n), (np.repeat(np.arange(n), 3), corner)), (n, corner.max() + 1)).tocsr()
    return connected_components(m @ m.T, directed=False)[1]


def tail_of(name):
    """Where the hair that hangs from the head is in the picture of the head: pieces of their own behind the ears."""
    d = np.load(WORK / "read" / f"{name}.npz")
    facts = json.loads((WORK / "read" / f"{name}.json").read_text())
    pick = d["slot"] == next(i for i, s in enumerate(facts["slots"]) if s.endswith("_head"))
    uv, v, group = d["uv"][pick], d["v"][d["tri"][pick]].mean(1), islands(d["uv"][pick])
    out = Image.new("L", (SIZE, SIZE))
    for g in np.unique(group):
        own = group == g
        if own.sum() < 1000 and v[own][:, 1].mean() > 0.06:
            for t in uv[own]:
                ImageDraw.Draw(out).polygon([(float(x) * SIZE, (1 - float(y)) * SIZE) for x, y in t], fill=255, outline=255)
    return np.asarray(out.filter(ImageFilter.MaxFilter(5)), np.float32) / 255


def plainer(px, goal, share):
    """Skin with less of its own hue: red knees and yellow arms come nearer to the shade that everybody has."""
    light = (px @ BRIGHT)[..., None]
    return px * (1 - share) + share * light * goal / float(goal @ BRIGHT)


def regions(name):
    """Pictures, 0 to 1, of the cloth of the upper body, of the legs, and of the shoes."""
    d = np.load(WORK / "read" / f"{name}.npz")
    facts = json.loads((WORK / "read" / f"{name}.json").read_text())
    pick = d["slot"] == next(i for i, s in enumerate(facts["slots"]) if s.endswith("_body"))
    uv, tri = d["uv"][pick], d["tri"][pick]
    main = d["w"][tri].sum(1).argmax(1)
    leg = np.array([any(k in b for k in LEGS) for b in facts["bones"]])[main]
    foot = np.array([any(k in b for k in FEET) for b in facts["bones"]])[main]
    group = islands(uv)
    out = [Image.new("L", (SIZE, SIZE)) for _ in range(3)]
    for g in np.unique(group):
        own = group == g
        draw = ImageDraw.Draw(out[2 if foot[own].mean() > 0.4 else 1 if leg[own].mean() > 0.45 else 0])
        for t in uv[own]:
            draw.polygon([(float(x) * SIZE, (1 - float(y)) * SIZE) for x, y in t], fill=255, outline=255)
    return [np.asarray(i.filter(ImageFilter.MaxFilter(5)), np.float32) / 255 for i in out]


def bleed(px, inside):
    """Colours run on beyond the edge of what is used, so that smaller copies of the picture have no dark seams."""
    near = ndimage.distance_transform_edt(~inside, return_distances=False, return_indices=True)
    return px[near[0], near[1]]


def smaller(a, size):
    return np.asarray(Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8)).resize((size, size), Image.BOX), np.float32) / 255


def store(px, name):
    Image.fromarray((np.clip(px, 0, 1) * 255 + 0.5).astype(np.uint8)).save(WORK / "textures" / f"{name}.png", compress_level=2)


def head_of(name, head, goal, tone):
    """The picture of the head with its skin and hair changed; how much is skin, and how much is hair."""
    s = SIZE / 1024
    y, x = np.mgrid[0:SIZE, 0:SIZE].astype(np.float32) / SIZE
    face = np.clip((1.15 - np.hypot((x - 0.5) / 0.185, (y - 0.33) / 0.215)) / 0.2, 0, 1) if name != BALD else np.ones_like(x)
    ears = np.clip((1.2 - np.hypot(np.abs(x - 0.5) - 0.255, (y - 0.36) * 0.8) / 0.055) / 0.3, 0, 1)
    scalp = blurred(((y < 0.47) | (y > 0.62)).astype(np.float32), SIZE / 60) * (1 - np.maximum(face, ears))
    skin = skin_mask(head, tone, 0.30, 0.10 + 0.42 * scalp)
    corner = (x < 0.37) & (y > 0.58)                          # the mouth from inside and the eyeball
    red = (head[..., 0] > head[..., 1] * 4.0) & (head @ BRIGHT < 0.5 * float(tone @ BRIGHT))
    mouth = corner & (blurred((red | (y > 0.84) & (x > 0.19)).astype(np.float32), SIZE / 80) > 0.3)
    skin = np.where(mouth, 0, skin)
    covered = (y < 0.60) if name in HATS else np.ones_like(skin, bool)
    reddish = (head[..., 0] >= head[..., 2] * 0.98) | ((head @ BRIGHT) < 0.03)
    hair = blurred(((skin < 0.5) & ~mouth & covered & reddish & (scalp > 0.4)).astype(np.float32), SIZE / 700) * (1 - skin)
    if name in (SCARF, BALD):
        hair[:] = 0
    if name in FRINGE:
        fringe = np.clip((0.72 - (head @ BRIGHT) / float(tone @ BRIGHT)) / 0.15, 0, 1) * np.clip((0.275 - y) / 0.02, 0, 1)
        hair = np.maximum(hair, blurred(fringe, SIZE / 900))
        skin = np.minimum(skin, 1 - hair)
    if name in FAIR:
        above = np.clip((0.40 - y + 0.10 * np.abs(x - 0.5)) / 0.03, 0, 1) * np.clip((np.hypot((x - 0.5) / 0.20, (y - 0.36) / 0.215) - 1) / 0.12, 0, 1)
        tail = tail_of(name) if name == "Female_Adult_01" else 0
        hair = np.maximum(above * (1 - ears), tail)
        skin = np.minimum(skin, 1 - hair)
    lips = np.zeros_like(skin)
    lips[int(300 * s):int(470 * s), int(395 * s):int(630 * s)] = 1
    lips = blurred(lips, 10 * s)
    skin = np.maximum(skin, lips)
    hair *= 1 - lips
    new = plainer(tan(head, tone, goal), goal, 0.2) * skin[..., None] + head * (1 - skin[..., None])
    new = new * (1 - hair[..., None]) + blacken(head, 0.016) * hair[..., None]
    # Fair people have brown brows, beards and lashes: the darker a place is against the face round it, the blacker it gets. Not the lips.
    around = ndimage.gaussian_filter(new @ BRIGHT, 26 * s)
    dark = np.clip((0.80 - (new @ BRIGHT) / np.maximum(around, 1e-4)) / 0.35, 0, 1) * face * np.clip((np.hypot((x - 0.5) / 0.07, (y - 0.40) / 0.028) - 0.9) / 0.3, 0, 1)
    new = new * (1 - 0.6 * dark * skin)[..., None]
    cloth = np.zeros_like(skin)
    if name in HATS:
        cloth = ((y > 0.60) & ~corner).astype(np.float32)
    if name == SCARF:
        cloth = ((skin < 0.3) & ~corner).astype(np.float32)
    return new, skin, hair, cloth


def body_of(name, body, goal, tone, cloth):
    upper, lower, shoes = cloth
    s = SIZE / 1024
    y, x = np.mgrid[0:SIZE, 0:SIZE].astype(np.float32) / SIZE
    # Hands and arms: the sample is whatever in the lower or upper corners looks most like the face.
    corners = np.concatenate([body[-int(150 * s):, :int(190 * s)].reshape(-1, 3), body[:int(150 * s), :int(190 * s)].reshape(-1, 3)])
    near = np.abs(np.log(np.maximum(corners[:, 0], 0.004) / np.maximum(corners[:, 2], 0.004)) - np.log(tone[0] / tone[2])) < 0.5
    near &= (corners @ BRIGHT) > 0.08
    hand = np.median(corners[near], 0) if near.sum() > 500 else tone
    bare = skin_mask(body, hand, 0.24)
    if name == "Male_Adult_14":                               # his trousers have nearly the hue of skin
        bare *= 1 - np.maximum(lower, shoes)
    if name == "Male_Adult_01":                               # shorts of the same hue: above them cloth, below them legs
        bare = np.where(lower > 0.5, np.clip((y - 0.235) / 0.006, 0, 1), np.where(y > 0.60, 1, bare) * (upper + shoes < 0.5) + bare * (upper + shoes >= 0.5))
    if name in ("Female_Adult_01", "Female_Adult_05"):        # and so have their blouses: only hands, arms and feet
        arms = (np.abs(x - 0.5) > 0.30) & (y > 0.27) & (y < 0.55) if name.endswith("01") else np.zeros_like(bare, bool)
        bare *= ndimage.gaussian_filter((arms | (y < 0.27) & (np.abs(x - 0.5) > 0.2)).astype(np.float32), 5)
    if name == "Police_Male_01":                              # the badges of another country
        usual = np.median(body[(upper > 0.5) & (bare < 0.2)], 0)
        off = np.abs(np.log(np.maximum(body, 0.004)) - np.log(np.maximum(usual, 0.004)))
        odd = blurred(((np.abs(off[..., 0] - off[..., 2]) > 0.35) & (y > 0.52) & (y < 0.80) & (upper > 0.5)).astype(np.float32), 6 * s) > 0.12
        body = np.where(odd[..., None], usual, body)
        bare = np.where(odd, 0, bare)
    out = plainer(tan(body, hand, goal * 0.95), goal, 0.65) * bare[..., None] + body * (1 - bare[..., None])
    used = np.maximum(np.maximum(upper, lower), shoes) > 0.5
    return bleed(out, used), bleed(bare[..., None], used)[..., 0]


def convert(folder):
    name, half = folder.name, SIZE // 2

    def one(k):
        found = sorted(folder.glob(f"Textures/*{k}.tga"))
        return str(found[0]) if found else None

    head, body = linear(load(one("head_color"), SIZE)[..., :3]), linear(load(one("body_color"), SIZE)[..., :3])
    goal, s = linear(np.asarray(SKIN, np.float32) / 255.0), SIZE / 1024
    tone = np.median(head[int(330 * s):int(420 * s), int(460 * s):int(560 * s)].reshape(-1, 3), 0)      # cheeks and nose
    upper, lower, shoes = regions(name)
    ys, xs = np.mgrid[0:half, 0:half] / half
    usual = {}
    for part in ("head", "body"):
        if part == "head":
            colour, skin, green, blue = head_of(name, head, goal, tone)
        else:
            colour, skin = body_of(name, body, goal, tone, (upper, lower, shoes))
            green, blue = upper * (1 - skin), lower * (1 - skin)
            for key, area in (("upper", green), ("lower", blue)):
                on = area > 0.9
                usual[key] = round(float(np.median((colour @ BRIGHT)[on])), 4) if on.sum() > 1000 else 0.2
        store(np.dstack([picture(colour), skin]), f"{name}_{part}_color")
        store(load(one(f"{part}_normal"), SIZE if part == "head" else half)[..., :3], f"{name}_{part}_normal")
        shine = load(one(f"{part}_specular"), half)[..., :3].mean(-1)
        rough = np.clip(np.where(smaller(skin, half) > 0.5, 0.62, 0.90) - shine * 0.5, 0.30, 0.95)
        green, blue = smaller(green, half), smaller(blue, half)
        if part == "head":
            rough = rough * (1 - green) + 0.48 * green
            rough = np.where((xs > 0.17) & (xs < 0.35) & (ys > 0.83), 0.08, rough)                      # the eyeball is wet
        store(np.dstack([rough, green, blue]), f"{name}_{part}_mask")
    if one("opacity_color"):
        o = load(one("opacity_color"), 1024)
        strands = o[..., :3] if name == SCARF else picture(blacken(linear(o[..., :3]), 0.020))
        strands = bleed(strands, o[..., 3] > 0.5)             # no light edge where the picture round the strands was light
        store(np.dstack([strands, o[..., 3]]), f"{name}_hair")
    return name, usual


if __name__ == "__main__":
    (WORK / "textures").mkdir(parents=True, exist_ok=True)
    words = [w.lower() for w in sys.argv[1:]]
    folders = [f for f in sorted(SOURCE.glob("*/*")) if f.name not in LEFT_OUT and (not words or any(w in f.name.lower() for w in words))]
    notes = WORK / "textures/cloth.json"
    known = json.loads(notes.read_text()) if notes.exists() else {}
    with ProcessPoolExecutor(3) as pool:
        for name, usual in pool.map(convert, folders):
            known[name] = usual
            print(name, usual, flush=True)
    notes.write_text(json.dumps(known, indent=1, sort_keys=True))
