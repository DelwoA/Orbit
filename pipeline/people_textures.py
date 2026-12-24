"""Prepare Rocketbox character textures: South Asian skin tones, dark hair, khaki police uniform, 1K size.

Usage: python people_textures.py <rocketbox folder>
"""
import glob
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image

from config import WORK

# Average skin colour wanted for each person (sRGB)
PEOPLE = {
    "Male_Adult_09": (164, 113, 82), "Male_Adult_01": (150, 101, 73), "Male_Adult_02": (139, 92, 66),
    "Male_Adult_04": (126, 82, 57), "Male_Adult_08": (156, 107, 78), "Male_Adult_11": (132, 87, 61),
    "Male_Adult_14": (146, 98, 70), "Male_Adult_16": (158, 109, 80), "Business_Male_06": (136, 90, 64),
    "Police_Male_01": (140, 94, 67), "Female_Adult_01": (168, 118, 88), "Female_Adult_03": (158, 109, 81),
    "Female_Adult_06": (163, 113, 84), "Female_Adult_08": (150, 102, 74), "Female_Adult_14": (142, 95, 69),
    "Female_Adult_17": (161, 111, 82),
}


def load(path, size=1024):
    im = Image.open(path)
    return np.asarray(im.convert("RGBA" if im.mode == "RGBA" else "RGB").resize((size, size), Image.LANCZOS), np.float32)


def skin_mask(px, tone, width):
    """How closely each pixel shares the chroma of the skin sample, 0 to 1."""
    total = px[..., :3].sum(-1, keepdims=True) + 1
    chroma, want = px[..., :3] / total, np.asarray(tone) / (np.sum(tone) + 1)
    d = np.abs(chroma - want).max(-1)
    lit = np.clip((px[..., :3].max(-1) - 45) / 40, 0, 1)
    return np.clip(1.6 - d / width, 0, 1) * lit


def recolour(px, mask, source, target):
    gain = np.asarray(target, np.float32) / np.maximum(np.asarray(source, np.float32), 1)
    return px[..., :3] * (1 - mask[..., None]) + np.clip(px[..., :3] * gain, 0, 255) * mask[..., None]


def convert(folder, target):
    name = Path(folder).name
    tex = {k: glob.glob(f"{folder}/Textures/*{k}.tga") for k in ("body_color", "head_color", "body_normal", "head_normal", "opacity_color")}
    out = WORK / "people" / name
    out.mkdir(parents=True, exist_ok=True)
    head, body = load(tex["head_color"][0]), load(tex["body_color"][0])
    face = head[330:420, 460:560, :3].reshape(-1, 3)        # cheeks and nose
    tone = np.median(face, 0)
    mask = skin_mask(head, tone, 0.035)
    lum = head[..., :3].mean(-1)
    red, green, blue = head[..., 0], head[..., 1], head[..., 2]
    blond = (green / np.maximum(red, 1) > 0.76) & (blue / np.maximum(red, 1) < 0.66) & (lum > 60)
    keep = np.zeros(mask.shape, bool)
    keep[250:900, 330:690] = True                          # never treat the face itself as hair
    new = recolour(head, mask, tone, target)
    hair = (blond & ~keep).astype(np.float32)
    new = new * (1 - hair[..., None]) + (lum[..., None] * np.array([0.20, 0.15, 0.12])) * hair[..., None]
    hands = np.concatenate([body[-150:, :190, :3].reshape(-1, 3), body[:150, :190, :3].reshape(-1, 3)])
    near = skin_mask(hands[None], tone, 0.05)[0] > 0.6
    hand_tone = np.median(hands[near], 0) if near.sum() > 500 else tone
    skin = recolour(body, skin_mask(body, hand_tone, 0.03), hand_tone, np.asarray(target) * 0.97)
    if name.startswith("Police"):
        for px in (skin, new):
            is_blue = px[..., 2] > px[..., 0] * 1.12
            px[is_blue] = px[is_blue].mean(-1, keepdims=True) * np.array([1.28, 1.08, 0.74])
    Image.fromarray(skin.clip(0, 255).astype(np.uint8)).save(out / "body.jpg", quality=92)
    Image.fromarray(new.clip(0, 255).astype(np.uint8)).save(out / "head.jpg", quality=92)
    for k in ("body_normal", "head_normal"):
        Image.fromarray(load(tex[k][0])[..., :3].astype(np.uint8)).save(out / f"{k}.jpg", quality=90)
    if tex["opacity_color"]:
        o = load(tex["opacity_color"][0], 512)
        o[..., :3] = o[..., :3].mean(-1, keepdims=True) * np.array([0.42, 0.33, 0.27])
        Image.fromarray(o.astype(np.uint8)).save(out / "hair.png")
    return name


if __name__ == "__main__":
    folders = {Path(f).name: f for f in glob.glob(f"{sys.argv[1]}/Avatars/*/*")}
    with ThreadPoolExecutor(5) as pool:
        for done in pool.map(lambda n: convert(folders[n], PEOPLE[n]), PEOPLE):
            print(done, flush=True)
