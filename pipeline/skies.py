"""Turn two CC0 sky captures from Poly Haven into cloud pictures the game lights itself.

Each picture covers the upper half of the sky: red = brightness of the cloud, green = how much sky it hides.
The sun of the capture is turned to the middle, so the game can turn the picture until it matches its own sun.
"""
import json
import subprocess

import numpy as np
from PIL import Image
from scipy import ndimage as ndi

from config import GAME, RAW

SKIES = {"fair": "kloofendal_48d_partly_cloudy_puresky", "overcast": "overcast_soil_puresky"}
OUT = GAME / "assets" / "sky"


def fetch(name):
    path = RAW / "skies" / f"{name}_4k.hdr"
    if not path.exists():
        path.parent.mkdir(parents=True, exist_ok=True)
        agent = ["-A", "asset-tool/1.0"]
        listing = json.loads(subprocess.check_output(["curl", "-sf", *agent, f"https://api.polyhaven.com/files/{name}"]))
        subprocess.check_call(["curl", "-sf", *agent, listing["hdri"]["4k"]["hdr"]["url"], "-o", str(path)])
    return read_hdr(path)


def read_hdr(path):
    """Radiance RGBE picture with run length coding, as linear floats."""
    data = path.read_bytes()
    at = data.index(b"\n\n") + 2
    end = data.index(b"\n", at)
    words = data[at:end].split()
    h, w = int(words[1]), int(words[3])
    buf, p = np.frombuffer(data, np.uint8), end + 1
    out = np.empty((h, 4, w), np.uint8)
    for y in range(h):
        if not (buf[p] == 2 and buf[p + 1] == 2 and int(buf[p + 2]) << 8 | int(buf[p + 3]) == w):
            raise ValueError(f"{path} is not coded as expected")
        p += 4
        for c in range(4):
            x = 0
            while x < w:
                n = int(buf[p])
                if n > 128:
                    out[y, c, x:x + n - 128] = buf[p + 1]
                    x, p = x + n - 128, p + 2
                else:
                    out[y, c, x:x + n] = buf[p + 1:p + 1 + n]
                    x, p = x + n, p + 1 + n
    scale = np.ldexp(1.0, out[:, 3].astype(int) - 136)
    return (out[:, :3].transpose(0, 2, 1) * scale[..., None]).astype(np.float32)


def clouds(rgb, whole):
    h, w = rgb.shape[:2]
    lum = rgb @ np.array([0.2126, 0.7152, 0.0722], np.float32)
    sy, sx = np.unravel_index(np.argmax(ndi.gaussian_filter(lum, 3)), lum.shape)
    rgb, lum = np.roll(rgb, w // 2 - sx, 1)[: h // 2], np.roll(lum, w // 2 - sx, 1)[: h // 2]
    v, u = np.mgrid[0:h // 2, 0:w]
    up, turn = (0.5 - v / h) * np.pi, (u / w - 0.5) * 2 * np.pi
    s_up = (0.5 - sy / h) * np.pi
    to_sun = np.degrees(np.arccos(np.clip(np.sin(up) * np.sin(s_up) + np.cos(up) * np.cos(s_up) * np.cos(turn), -1, 1)))
    if whole:                                                 # a closed cloud deck hides everything
        cover = np.ones_like(lum)
        shade = lum / np.percentile(lum, 97)
    else:
        white = rgb[..., 0] / np.maximum(rgb[..., 2], 1e-6)       # blue sky is low, cloud is close to one
        clear = ndi.gaussian_filter1d(np.percentile(white, 12, axis=1), 12)[:, None] + 0.30 * np.exp(-to_sun / 9)
        cover = np.clip((white - clear - 0.06) / np.maximum(0.86 - clear, 0.12), 0, 1)
        cover = cover ** 0.8
        cover *= np.clip((to_sun - 5.0) / 8.0, 0, 1)               # the capture's own sun is taken out
        sky = ndi.gaussian_filter1d(np.percentile(lum, 20, axis=1), 12)[:, None]
        body = np.clip((lum - sky * (1 - cover)) / np.maximum(cover, 0.08), 0, None)
        # Clouds near the sun are photographed far brighter than those behind the camera: level that out.
        ring = np.clip(to_sun / 6, 0, 29).astype(int)
        top = np.array([np.percentile(body[(ring == k) & (cover > 0.6)], 94) if ((ring == k) & (cover > 0.6)).sum() > 500 else np.nan for k in range(30)])
        known = np.nonzero(np.isfinite(top))[0]
        top = ndi.gaussian_filter1d(np.interp(np.arange(30), known, top[known]), 1.5)
        shade = body / np.interp(to_sun / 6 - 0.5, np.arange(30), top)
        solid = cover > 0.25                                       # spread the brightness outwards so edges do not go dark
        near = ndi.distance_transform_edt(~solid, return_distances=False, return_indices=True)
        shade = np.where(solid, shade, shade[tuple(near)])
    shade = np.clip(shade / 1.25, 0, 1) ** (1 / 1.6)
    return (np.dstack([shade, cover, np.zeros_like(cover)]) * 255).astype(np.uint8), s_up


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    for short, name in SKIES.items():
        picture, sun = clouds(fetch(name), short == "overcast")
        im = Image.fromarray(picture).resize((4096, 1024) if short == "fair" else (2048, 512), Image.LANCZOS)
        im.save(OUT / f"{short}.png")
        print(f"{short}: {im.size}, sun {np.degrees(sun):.0f} degrees up, covers {picture[..., 1].mean() / 255:.0%}")
