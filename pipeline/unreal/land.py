"""The land for Unreal, from the squares that build_world.py --unreal wrote.

Writes data/work/unreal/land/:
  height.r16    heights for the landscape: 5041 x 3025 numbers of 16 bits, (v - 32768) / 512 metres
  wide.png      the whole map, 4096 x 2048: red road, green yard or town pavement, blue tree cover
  wide2.png     the same size: red paddy, green bare soil, blue gravel road, for what lies beyond the loaded squares
  low.png       heights at 4 m in 16 bits, for materials that ask how far they are above the ground (LAND_LOW to LAND_HIGH metres)
  land.json     sizes, and how far the finer heights are from those of the map
"""
import json
import struct
import sys
import zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image
from scipy import ndimage as ndi

ROOT = Path(__file__).resolve().parents[2]
WORLD = ROOT / "unreal" / "Content" / "World"
OUT = ROOT / "data" / "work" / "unreal" / "land"

COLS, ROWS = 40, 24                          # squares of 256 m
QUADS = 126                                  # landscape quads on each side of a square: 2 x 2 sections of 63
STEP = 256 / QUADS
UNITS = 512                                  # height steps in a metre: plus and minus 64 m
WIDE = (4096, 2048)
LAND_LOW, LAND_HIGH = -10, 54                # has to agree with unreal/Shaders/Surface.ush


def read(path):
    raw = zlib.decompress(path.read_bytes()[4:])
    size, = struct.unpack_from("<I", raw)
    head, body = json.loads(raw[4:4 + size]), raw[4 + size:]
    return {name: np.frombuffer(body, a["type"], offset=a["at"], count=a["size"] // np.dtype(a["type"]).itemsize).reshape(a["shape"])
            for name, a in head.items()}


def main():
    info = json.loads((WORLD / "world.json").read_text())
    assert (info["x1"] - info["x0"], info["z1"] - info["z0"]) == (COLS, ROWS), "the size of the map has changed"
    OUT.mkdir(parents=True, exist_ok=True)
    height = np.zeros((ROWS * 64 + 1, COLS * 64 + 1), np.float32)
    small = 8                                # control pixels (0.5 m) that become one pixel here: 4 m
    side = 512 // small
    wide = np.zeros((ROWS * side, COLS * side, 6), np.float32)

    def square(at):
        i, j = at
        a = read(WORLD / "chunks" / f"{i + info['x0']}_{j + info['z0']}.bin")
        height[j * 64:j * 64 + 65, i * 64:i * 64 + 65] = a["height"]
        ctrl = a["ctrl"].astype(np.float32)
        road = np.clip((ctrl[..., 0] - 128) * 4 / 127 / 0.5 + 0.5, 0, 1)
        yard = np.clip((ctrl[..., 2] - 128) * 4 / 127 / 0.5 + 0.5, 0, 1) * (1 - road)
        gravel = road * (ctrl[..., 1] > 150)
        soil = np.repeat(np.repeat(a["soil"].astype(np.float32) / 255, 8, 0), 8, 1)
        every = np.dstack([road, yard, soil[..., 0], soil[..., 1], soil[..., 2], gravel])
        wide[j * side:(j + 1) * side, i * side:(i + 1) * side] = every.reshape(side, small, side, small, 6).mean((1, 3))

    with ThreadPoolExecutor(4) as pool:
        list(pool.map(square, [(i, j) for j in range(ROWS) for i in range(COLS)]))

    # Cubic between the 4 m heights, so that hills have no creases. Houses and walls stand on the 4 m heights: see how far off that is.
    z, x = np.mgrid[0:ROWS * QUADS + 1, 0:COLS * QUADS + 1].astype(np.float32) * (STEP / 4)
    fine = ndi.map_coordinates(height, [z, x], order=3, mode="nearest")
    plain = ndi.map_coordinates(height, [z, x], order=1, mode="nearest")
    off = np.abs(fine - plain)
    if not (-60 < fine.min() and fine.max() < 60):
        sys.exit(f"heights from {fine.min():.1f} to {fine.max():.1f} m do not fit")
    np.clip(np.round(fine * UNITS) + 32768, 0, 65535).astype("<u2").tofile(OUT / "height.r16")

    z, x = np.mgrid[0:ROWS * 64, 0:COLS * 64].astype(np.float32) + 0.5            # the middle of each pixel
    low = (ndi.map_coordinates(height, [z, x], order=1) - LAND_LOW) / (LAND_HIGH - LAND_LOW)
    if low.min() < 0 or low.max() > 1:
        sys.exit("the heights do not fit between LAND_LOW and LAND_HIGH")
    Image.fromarray(np.round(low * 65535).astype(np.uint16)).save(OUT / "low.png")

    for name, bands in (("wide.png", (0, 1, 2)), ("wide2.png", (3, 4, 5))):
        im = [Image.fromarray(wide[..., b]).resize(WIDE, Image.BOX if WIDE[0] < wide.shape[1] else Image.BILINEAR) for b in bands]
        Image.fromarray((np.dstack([np.asarray(q) for q in im]).clip(0, 1) * 255).round().astype(np.uint8)).save(OUT / name)
    facts = dict(width=fine.shape[1], depth=fine.shape[0], step=STEP, units=UNITS, low=float(fine.min()), high=float(fine.max()),
                 off_median=float(np.median(off)), off_99=float(np.percentile(off, 99)), off_most=float(off.max()))
    (OUT / "land.json").write_text(json.dumps(facts, indent=1))
    print(facts)


if __name__ == "__main__":
    main()
