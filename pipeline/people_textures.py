"""Prepare the Rocketbox character textures: South Asian skin, black hair. Writes them into the game.

Colour pictures keep how much of each pixel is skin in their alpha channel. The second picture holds the normal (x, y) and the roughness.

Usage: python people_textures.py <rocketbox folder> [name ...]
"""
import glob
import json
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

from config import GAME, WORK

# Average skin colour wanted for each person (sRGB). The player gets larger pictures than the crowd.
PEOPLE = {
    "Male_Adult_01": (159, 108, 78), "Male_Adult_02": (148, 99, 71), "Male_Adult_04": (125, 81, 57), "Male_Adult_08": (154, 103, 74),
    "Male_Adult_10": (159, 110, 76), "Male_Adult_11": (135, 89, 62), "Male_Adult_14": (150, 100, 72), "Male_Adult_15": (142, 95, 65),
    "Male_Adult_17": (133, 87, 61), "Business_Male_06": (144, 95, 67), "Business_Male_07": (159, 109, 80),
    "Female_Adult_02": (165, 113, 83), "Female_Adult_03": (159, 108, 79), "Female_Adult_05": (171, 119, 89), "Female_Adult_06": (167, 116, 85),
    "Female_Adult_08": (154, 103, 75), "Female_Adult_10": (161, 110, 80), "Female_Adult_14": (146, 97, 71), "Female_Adult_15": (156, 106, 77),
    "Medical_Female_01": (137, 91, 64),
}
PLAYER = "Male_Adult_08"
HATS = ("Male_Adult_15", "Male_Adult_17")                     # the lower part of the picture of the head is a hat
SCARF = "Female_Adult_06"                                    # her strips are a white scarf, not hair
OUT = GAME / "assets" / "people"
IMPORT = """[remap]

importer="texture"
type="CompressedTexture2D"

[deps]

source_file="res://assets/people/{file}"

[params]

compress/mode=2
compress/high_quality=true
compress/normal_map=2
mipmaps/generate=true
detect_3d/compress_to=0
"""
BRIGHT = np.array([0.2126, 0.7152, 0.0722], np.float32)


def load(path, size):
    im = Image.open(path)
    return np.asarray(im.convert("RGBA" if im.mode == "RGBA" else "RGB").resize((size, size), Image.LANCZOS), np.float32) / 255.0


def linear(px):
    return np.power(np.clip(px, 0, 1), 2.2)


def picture(px):
    return np.power(np.clip(px, 0, 1), 1 / 2.2)


def blurred(mask, radius):
    im = Image.fromarray((mask * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(radius))
    return np.asarray(im, np.float32) / 255.0


def skin_mask(px, tone, width, darkest=0.18):
    """How much each pixel looks like skin: a shade of the sample, down to `darkest`, a little redder or paler. Smooth, so no speckles appear."""
    size = px.shape[0]
    def hue(c):
        c = np.maximum(c, 0.004)
        return np.stack([np.log(c[..., 0] / c[..., 1]), np.log(c[..., 1] / c[..., 2])], -1)
    off = np.abs(hue(px) - hue(np.asarray(tone, np.float32))).max(-1)
    light = (px @ BRIGHT) / float(np.dot(tone, BRIGHT))
    raw = np.clip(1.8 - off / width, 0, 1) * np.clip((light - darkest) / 0.16 + 0.5, 0, 1)
    soft = blurred(raw, size / 340)
    return np.clip((soft - 0.25) / 0.5, 0, 1)


def tan(px, tone, target):
    """Move skin to the wanted colour and keep its shading, lips and blemishes."""
    ratio = np.maximum(px, 1e-4) / np.asarray(tone, np.float32)
    light = (ratio @ BRIGHT)[..., None]
    return np.asarray(target, np.float32) * np.power(light, 0.92) * np.power(ratio / light, 0.6)


def blacken(px, dark):
    """Hair: keep the strands, lose the colour, and bring the brightness down to `dark` on average."""
    light = (px @ BRIGHT)[..., None]
    usual = np.median(light[light > 0.004]) if (light > 0.004).any() else 0.05
    strands = np.power(light / max(usual, 0.01), 0.85) * dark
    return strands * np.array([1.08, 0.98, 0.94], np.float32)


def surface(normal, gloss, skin, size):
    """Normal x and y, and roughness from the gloss picture."""
    out = load(normal, size)[..., :3].copy() if normal else np.full((size, size, 3), 0.5, np.float32)
    shine = load(gloss, size)[..., :3].mean(-1) if gloss else np.zeros((size, size), np.float32)
    out[..., 2] = np.clip(np.where(skin > 0.5, 0.66, 0.90) - shine * 0.55, 0.28, 0.95)
    return out


def save(px, name, part, quality=90):
    path = OUT / f"{name.lower()}_{part}.webp"
    note = path.with_name(path.name + ".import")
    if not note.exists():
        note.write_text(IMPORT.format(file=path.name))
    Image.fromarray((np.clip(px, 0, 1) * 255 + 0.5).astype(np.uint8)).save(path, quality=quality, method=4, exact=True)


def convert(folder, target):
    name = Path(folder).name
    size = 2048 if name == PLAYER else 1024
    def one(k):
        found = glob.glob(f"{folder}/Textures/*{k}.tga")
        return found[0] if found else None
    (WORK / "people" / name).mkdir(parents=True, exist_ok=True)   # people.py makes a model for each of these
    head, body = linear(load(one("head_color"), size)[..., :3]), linear(load(one("body_color"), size)[..., :3])
    goal = linear(np.asarray(target, np.float32) / 255.0)
    s = size / 1024
    tone = np.median(head[int(330 * s):int(420 * s), int(460 * s):int(560 * s)].reshape(-1, 3), 0)      # cheeks and nose
    y, x = np.mgrid[0:size, 0:size] / size
    face = np.clip((1.15 - np.hypot((x - 0.5) / 0.185, (y - 0.33) / 0.215)) / 0.2, 0, 1) if name != "Business_Male_07" else np.ones_like(x)
    ears = np.clip((1.2 - np.hypot(np.abs(x - 0.5) - 0.255, (y - 0.36) * 0.8) / 0.055) / 0.3, 0, 1)
    scalp = blurred(((y < 0.47) | (y > 0.62)).astype(np.float32), size / 60) * (1 - np.maximum(face, ears))     # brown hair has the hue of skin, but is darker
    skin = skin_mask(head, tone, 0.30, 0.10 + 0.42 * scalp)
    corner = (x < 0.37) & (y > 0.58)                             # tongue, teeth and eyeballs share this picture
    red = (head[..., 0] > head[..., 1] * 4.0) & (head @ BRIGHT < 0.5 * float(tone @ BRIGHT))
    inside_mouth = corner & (blurred((red | (y > 0.84) & (x > 0.19)).astype(np.float32), size / 80) > 0.3)
    skin = np.where(inside_mouth, 0, skin)
    covered = (y < 0.60) if name in HATS else np.ones_like(skin, bool)   # below: a hat
    reddish = (head[..., 0] >= head[..., 2] * 0.98) | ((head @ BRIGHT) < 0.03)
    hair = blurred(((skin < 0.5) & ~inside_mouth & covered & reddish & (scalp > 0.4)).astype(np.float32), size / 700) * (1 - skin)
    if name == SCARF:
        hair[:] = 0
    lips = np.zeros_like(skin)
    lips[int(300 * s):int(470 * s), int(395 * s):int(630 * s)] = 1        # eyelids, nostrils and lips are never hair
    lips = blurred(lips, 10 * s)
    skin = np.maximum(skin, lips)
    hair *= 1 - lips
    new = tan(head, tone, goal) * skin[..., None] + head * (1 - skin[..., None])
    new = new * (1 - hair[..., None]) + blacken(head, 0.016) * hair[..., None]
    # Hands and arms: the sample is whatever in the lower or upper corners looks most like the face.
    corners = np.concatenate([body[-int(150 * s):, :int(190 * s)].reshape(-1, 3), body[:int(150 * s), :int(190 * s)].reshape(-1, 3)])
    near = np.abs(np.log(np.maximum(corners[:, 0], 0.004) / np.maximum(corners[:, 2], 0.004)) - np.log(tone[0] / tone[2])) < 0.5
    near &= (corners @ BRIGHT) > 0.08
    hand = np.median(corners[near], 0) if near.sum() > 500 else tone
    bare = skin_mask(body, hand, 0.24)
    clothed = tan(body, hand, goal * 0.95) * bare[..., None] + body * (1 - bare[..., None])
    save(np.dstack([picture(new), skin]), name, "head")
    save(np.dstack([picture(clothed), bare]), name, "body")
    save(surface(one("head_normal"), one("head_specular"), skin, size), name, "head_surface", 92)
    save(surface(one("body_normal"), one("body_specular"), bare, size), name, "body_surface", 92)
    if one("opacity_color"):
        o = load(one("opacity_color"), 1024 if name == PLAYER else 512)
        strands = np.dstack([o[..., :3] if name == SCARF else picture(blacken(linear(o[..., :3]), 0.020)), o[..., 3]])
        save(strands, name, "hair")
    # The usual brightness of the shirt and of the trousers, so the game can dye them. The same areas are used in person.gdshader.
    side = np.abs(x - 0.5) > 0.18
    sleeve = (y > 0.28) & (y < 0.56) if "Female" in name else (y > 0.42) & (y < 0.82)
    leg = y > 0.56 if "Female" in name else y < 0.42
    cloth = (bare < 0.3) & (clothed @ BRIGHT > 0.002)
    usual = [float(np.median((clothed @ BRIGHT)[cloth & area])) for area in (~side | sleeve & side, leg & side)]
    return name, [round(v, 4) for v in usual]


if __name__ == "__main__":
    folders = {Path(f).name: f for f in glob.glob(f"{sys.argv[1]}/Avatars/*/*")}
    names = sys.argv[2:] or list(PEOPLE)
    notes = OUT / "cloth.json"
    known = json.loads(notes.read_text()) if notes.exists() and sys.argv[2:] else {}
    with ThreadPoolExecutor(4) as pool:
        for name, usual in pool.map(lambda n: convert(folders[n], PEOPLE[n]), names):
            known[name.lower()] = usual
            print(name, usual, flush=True)
    notes.write_text(json.dumps(known, indent=1, sort_keys=True) + "\n")
