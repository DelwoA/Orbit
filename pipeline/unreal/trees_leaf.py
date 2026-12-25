"""Paints the picture that all leaves, stems, flowers and fruits share: 4 by 4 tiles of 512 pixels, made from numbers and noise.

In a tile, u runs across the leaf (0 and 1 are its edges, the midrib is at one half) and v from the foot of the leaf at the top row to its
tip at the bottom row. Colours are what the surface reflects in linear light, for a common dark green leaf; plants tint them.
"""
import numpy as np
from PIL import Image
from scipy import ndimage as ndi

SIDE, ACROSS = 512, 4
PAD = 10 / SIDE                                            # tiles do not run into each other in the smaller copies
TILES = "leaf palm blade banana heart big pinna croton petal dry drypalm stem round skin clump plain".split()
ROUGH = dict(leaf=0.42, palm=0.45, blade=0.6, banana=0.4, heart=0.45, big=0.62, pinna=0.6, croton=0.35, petal=0.6, dry=0.85, drypalm=0.85, stem=0.55,
             round=0.5, skin=0.45, clump=0.65, plain=0.6)


def tile_uv(tile, u, v):
    """From a place in a tile (0 to 1) to the whole picture, v down."""
    k = TILES.index(tile)
    u, v = np.clip(u, 0, 1), np.clip(v, 0, 1)
    return np.stack([(k % ACROSS + PAD + u * (1 - 2 * PAD)) / ACROSS, (k // ACROSS + PAD + v * (1 - 2 * PAD)) / ACROSS], -1)


def _noise(rng, *sizes, stretch=(1, 1)):
    """Soft noise between about -1 and 1, the sum of blurred grains of the given sizes in pixels. stretch: down, across."""
    out = 0
    for k, s in enumerate(sizes):
        a = ndi.gaussian_filter(rng.normal(size=(SIDE, SIDE)), (s * stretch[0], s * stretch[1]), mode="wrap")
        out = out + a / a.std() * 0.6 ** k
    return out / np.std(out) / 2.2


def _line(d, w):
    return np.exp(-(d / w) ** 2)


def _veins(x, v, count, slope, w):
    """Side veins that leave the midrib and bend towards the tip. Gives how much of a vein is here, and a bulge between them."""
    p = v * count - (np.abs(x) * slope - 0.35 * np.abs(x) ** 2 * slope) * count / 10
    d = np.abs((p + 0.5) % 1 - 0.5)
    return _line(d, w) * np.clip(1.15 - np.abs(x), 0, 1), np.cos(d * 2 * np.pi)


def _spots(rng, count, small, big):
    out = np.zeros((SIDE, SIDE))
    y, x = np.mgrid[:SIDE, :SIDE]
    for _ in range(count):
        a, b, r = rng.uniform(0, SIDE), rng.uniform(0, SIDE), rng.uniform(small, big)
        w = np.s_[max(int(a - 3 * r), 0):int(a + 3 * r) + 1, max(int(b - 3 * r), 0):int(b + 3 * r) + 1]
        out[w] = np.maximum(out[w], np.clip(1.6 - np.hypot(y[w] - a, x[w] - b) / r, 0, 1))
    return out


def _tile(name, rng):
    """Colour (linear), height and roughness of one tile."""
    v, u = (np.mgrid[:SIDE, :SIDE] + 0.5) / SIDE
    v, u = np.clip((v - PAD) / (1 - 2 * PAD), 0, 1), np.clip((u - PAD) / (1 - 2 * PAD), 0, 1)
    x = u * 2 - 1
    mid = _line(x, 0.035 * (1.25 - v))
    wide, fine = _noise(rng, 60, 24, 9), _noise(rng, 3, 1.2)
    rough = np.full(v.shape, ROUGH[name])
    green, vein, yellow, brown = (np.array(c) for c in ((0.058, 0.112, 0.020), (0.16, 0.21, 0.055), (0.34, 0.27, 0.035), (0.13, 0.065, 0.025)))
    lay = lambda a, b, t: a + (b - a) * np.clip(t, 0, 1)[..., None]
    edge = np.clip((np.abs(x) - 0.72) / 0.28 + wide * 0.35, 0, 1)

    if name in ("leaf", "big", "croton", "heart"):
        count, slope, w = dict(leaf=(13, 5.5, 0.06), big=(9, 5, 0.075), croton=(12, 4, 0.10), heart=(7, 7, 0.07))[name]
        side, bulge = _veins(x, v, count, slope, w)
        small = np.abs(_noise(rng, 5)) < 0.09
        c = np.tile(green, (SIDE, SIDE, 1)) * (1 + 0.20 * wide + 0.07 * fine)[..., None]
        height = bulge * (0.9 if name == "big" else 0.35) - side * 0.8 - mid * 1.5 + fine * 0.12
        if name == "croton":                               # painted by hand it seems: yellow veins, red where the leaf is old
            c = lay(c, np.array([0.50, 0.34, 0.02]), np.maximum(side * 1.1, mid * 1.4) + np.clip(wide - 0.35, 0, 1) * 1.6)
            c = lay(c, np.array([0.34, 0.035, 0.015]), np.clip(_noise(rng, 70, 30) * 1.4 - 0.25, 0, 0.85))
        else:
            c = lay(c, vein, side * 0.55 + mid * 0.95)
            c = lay(c, vein * 0.8, small * 0.16)
            c = lay(c, yellow, np.clip((np.abs(x) - 0.90 + wide * 0.10) * 7, 0, 1) * 0.6)
            c = lay(c, brown, np.clip((np.abs(x) - 0.97 + wide * 0.05) * 20, 0, 1) * 0.7)
            s = _spots(rng, 12, 2, 5)
            c = lay(lay(c, yellow, s * 0.7), brown, np.clip(s - 0.55, 0, 1) * 3)
        rough = rough + side * 0.1 + 0.05 * wide
    elif name in ("palm", "blade", "drypalm"):
        lines = _noise(rng, 1.6, 5, stretch=(60, 1))
        c = np.tile(np.array([0.092, 0.150, 0.026]) if name != "drypalm" else np.array([0.24, 0.165, 0.085]), (SIDE, SIDE, 1))
        c = c * (1 + 0.16 * lines + 0.14 * wide)[..., None]
        height = lines * 0.7 - mid * (2.2 if name != "blade" else 0.8)
        if name == "drypalm":
            c = lay(c, np.array([0.10, 0.075, 0.05]), np.clip(_noise(rng, 40, 14, stretch=(3, 1)) * 0.9 + 0.1, 0, 0.8))
        else:
            c = lay(c, np.array([0.26, 0.26, 0.07]), mid * 0.8)
            c = lay(c, yellow, np.clip((v - 0.86) * 5 + wide * 0.5, 0, 1) * 0.8)
            c = lay(c, brown * 1.4, np.clip((v - 0.95) * 14 + wide * 0.6, 0, 1))
            s = _spots(rng, 14, 1.5, 4)
            c = lay(c, brown * 1.5, s * 0.6)
    elif name == "banana":                                  # u is the way from the midrib to the edge, the veins run along it
        lines = _noise(rng, 1.6, 5, stretch=(1, 60))
        c = np.tile(np.array([0.085, 0.165, 0.026]), (SIDE, SIDE, 1)) * (1 + 0.10 * lines + 0.12 * wide)[..., None]
        c = lay(c, vein * 1.3, np.clip(1 - u * 14, 0, 1))
        c = lay(c, yellow, np.clip((u - 0.90) * 6 + wide * 0.5, 0, 1) * 0.9)
        c = lay(c, brown * 1.3, np.clip((u - 0.955) * 16 + wide * 0.8, 0, 1))
        c = lay(c, brown * 1.2, _spots(rng, 6, 2, 6) * 0.6)
        height = lines * 0.8
    elif name == "pinna":                                   # a stalk with a row of small leaves on each side, the gaps in deep shade
        n = 17
        p = v * n - np.abs(x) * 1.1
        d = np.abs((p + 0.5) % 1 - 0.5) * 2
        body = np.clip((0.90 - d) * 6, 0, 1) * np.clip((0.985 - np.abs(x)) * 14, 0, 1)
        shade = 1 + 0.35 * (ndi.zoom(rng.normal(size=(n + 3, 2)), (SIDE / (n + 3), SIDE / 2), order=0)) * 0.5
        c = np.tile(green * 1.15, (SIDE, SIDE, 1)) * (shade * (1 + 0.12 * wide))[..., None]
        c = lay(c, vein, _line(d, 0.10) * 0.5)
        c = lay(np.tile(green * 0.22, (SIDE, SIDE, 1)), c, body)
        c = lay(c, vein * 0.9, mid * 0.9)
        height = body * 2 - _line(d, 0.12) * 0.5
    elif name == "petal":
        lines = _noise(rng, 2, 6, stretch=(30, 1))
        c = np.tile(np.array([0.72, 0.72, 0.70]), (SIDE, SIDE, 1)) * (1 + 0.07 * lines + 0.05 * wide - 0.10 * edge)[..., None]
        height = lines * 0.5
    elif name == "dry":
        side, bulge = _veins(x, v, 11, 5.5, 0.07)
        c = np.tile(np.array([0.20, 0.105, 0.042]), (SIDE, SIDE, 1)) * (1 + 0.28 * wide + 0.12 * fine)[..., None]
        c = lay(c, np.array([0.30, 0.19, 0.09]), side * 0.5 + mid)
        c = lay(c, np.array([0.07, 0.042, 0.025]), np.clip(_noise(rng, 26, 9) - 0.2, 0, 1) * 1.3)
        height = bulge * 0.7 - side + wide
    elif name == "stem":                                    # the false trunk of a banana, or a crown shaft: fibres, dry brown patches
        lines = _noise(rng, 1.8, 7, stretch=(50, 1))
        c = np.tile(np.array([0.16, 0.20, 0.055]), (SIDE, SIDE, 1)) * (1 + 0.14 * lines + 0.10 * wide)[..., None]
        patch = np.clip(_noise(rng, 34, 12, stretch=(4, 1)) * 1.4 - 0.45, 0, 1)
        c = lay(c, np.array([0.075, 0.042, 0.022]), patch * 0.85)
        height = lines + patch * 2
    elif name == "round":                                   # a lotus pad: veins from the middle
        y2 = v * 2 - 1
        r, a = np.hypot(x, y2), np.arctan2(y2, x)
        d = np.abs((a / (2 * np.pi) * 21 + 0.5) % 1 - 0.5)
        ray = _line(d * np.maximum(r, 0.05), 0.022) * np.clip(1.1 - r, 0, 1)
        c = np.tile(np.array([0.085, 0.155, 0.045]), (SIDE, SIDE, 1)) * (1 + 0.16 * wide + 0.05 * fine)[..., None]
        c = lay(c, vein * 1.2, ray * 0.8 + _line(r, 0.05))
        c = lay(c, yellow * 0.8, np.clip((r - 0.92) * 9 + wide * 0.5, 0, 1) * 0.7)
        c = lay(c, brown, _spots(rng, 9, 3, 9) * 0.6)
        height = -ray * 1.4 + wide * 0.4
    elif name == "skin":
        c = np.tile(np.array([0.5, 0.5, 0.5]), (SIDE, SIDE, 1)) * (1 + 0.12 * wide + 0.10 * fine)[..., None]
        c = lay(c, np.array([0.20, 0.17, 0.12]), np.clip(_noise(rng, 14, 5) - 0.75, 0, 1) * 1.2)
        height = fine * 0.8
    elif name == "clump":                                   # many leaves seen from far away: lit ones over dark gaps
        c, height, depth = np.tile(green * 0.35, (SIDE, SIDE, 1)), np.zeros((SIDE, SIDE)), 0
        yy, xx = np.mgrid[:SIDE, :SIDE]
        for k in range(1500):
            a, b, t = rng.uniform(0, SIDE), rng.uniform(0, SIDE), rng.uniform(0, 2 * np.pi)
            long, wide_ = rng.uniform(13, 24), rng.uniform(5, 9)
            w = np.s_[max(int(a - 25), 0):int(a + 26), max(int(b - 25), 0):int(b + 26)]
            dy, dx = yy[w] - a, xx[w] - b
            p, q = (dx * np.cos(t) + dy * np.sin(t)) / long, (-dx * np.sin(t) + dy * np.cos(t)) / wide_
            m = p * p + np.abs(q) < 1
            up = 0.35 + 0.65 * k / 1500
            c[w][m] = green * up * rng.uniform(0.75, 1.45) * np.array([rng.uniform(0.9, 1.25), 1, 1])
            height[w][m] = k / 1500 * 2 + (q[m] * rng.uniform(-1, 1))
    else:
        c = np.tile(np.array([0.5, 0.5, 0.5]), (SIDE, SIDE, 1)) * (1 + 0.10 * wide + 0.05 * fine)[..., None]
        height = wide * 0.4 + fine * 0.3
    return np.clip(c, 0.002, 0.95), height, np.clip(rough, 0.2, 1)


def paint(folder):
    """Writes diff.jpg, nor.jpg (green up, as OpenGL has it) and arm.jpg. Gives the mean colour of each tile in linear light."""
    folder.mkdir(parents=True, exist_ok=True)
    size = SIDE * ACROSS
    colour, normal, arm, mean = np.zeros((size, size, 3)), np.zeros((size, size, 3)), np.ones((size, size, 3)), {}
    for k, name in enumerate(TILES):
        c, h, r = _tile(name, np.random.default_rng(100 + k))
        at = np.s_[k // ACROSS * SIDE:(k // ACROSS + 1) * SIDE, k % ACROSS * SIDE:(k % ACROSS + 1) * SIDE]
        h = ndi.gaussian_filter(h, 0.8)
        dy, dx = np.gradient(h)
        n = np.stack([-dx * 1.6, dy * 1.6, np.ones_like(h)], -1)
        colour[at], normal[at] = c, n / np.linalg.norm(n, axis=-1, keepdims=True)
        arm[at] = np.stack([np.ones_like(r), r, np.zeros_like(r)], -1)
        mean[name] = c.mean((0, 1))
    srgb = np.where(colour <= 0.0031308, colour * 12.92, 1.055 * np.maximum(colour, 1e-6) ** (1 / 2.4) - 0.055)
    for name, a in (("diff", srgb), ("nor", normal * 0.5 + 0.5), ("arm", arm)):
        Image.fromarray((np.clip(a, 0, 1) * 255).round().astype(np.uint8)).save(folder / f"{name}.jpg", quality=95, subsampling=0)
    return mean
