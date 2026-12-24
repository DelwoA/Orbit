"""Reserve open ground for the clock tower, stupas, bo trees and fuel station canopies, and draw the clock face."""
import math

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage as ndi

import buildings as bld
import terrain as tr
from config import GAME

TOWER, STUPA, BO_TREE, CANOPY = range(4)
LOOK = 70                                                   # metres searched around each place


def _window(free, x, z):
    """Distance in metres to the nearest road, building or water for every metre around a point."""
    i, j = int(x - tr.X0), int(z - tr.Z0)
    x0, x1 = max(i - LOOK, 0), min(i + LOOK, free.shape[1])
    z0, z1 = max(j - LOOK, 0), min(j + LOOK, free.shape[0])
    gap = ndi.distance_transform_edt(np.pad(free[z0:z1, x0:x1], 1)).astype(np.float32)[1:-1, 1:-1]
    gz, gx = np.mgrid[z0:z1, x0:x1]
    return gap, gx + tr.X0 + 0.5, gz + tr.Z0 + 0.5


def _best(free, x, z, least, most):
    """The spot near (x, z) with the most room, as (x, z, room), or None when nothing is wide enough."""
    if abs(x) > -tr.X0 - 20 or abs(z) > -tr.Z0 - 20:         # some places in the list lie outside the map
        return None
    gap, gx, gz = _window(free, x, z)
    score = np.minimum(gap, most) - 0.10 * np.hypot(gx - x, gz - z)
    score[gap < least] = -1e9
    k = np.unravel_index(np.argmax(score), score.shape)
    return None if score[k] < -1e8 else (float(gx[k]), float(gz[k]), float(min(gap[k], most)))


def _claim(free, x, z, r):
    j, i = np.ogrid[:free.shape[0], :free.shape[1]]
    x0, z0 = int(x - tr.X0 - r) - 1, int(z - tr.Z0 - r) - 1
    size = int(2 * r) + 4
    win = np.s_[max(z0, 0):z0 + size, max(x0, 0):x0 + size]
    free[win] &= np.hypot(i[:, win[1]] + tr.X0 + 0.5 - x, j[win[0]] + tr.Z0 + 0.5 - z) > r


def _spread(points, apart):
    """Drop points that lie close to an earlier one: the same temple is often listed twice."""
    kept = []
    for p in points:
        if all(math.hypot(p["x"] - q["x"], p["z"] - q["z"]) > apart for q in kept):
            kept.append(p)
    return kept


def sites(free, houses, places, tower, ground):
    """Rows of (kind, x, y, z, angle, size). `free` is a 1 m grid, True on open ground; claimed ground is cleared in it."""
    rows = []

    def put(kind, x, z, angle, size, room):
        _claim(free, x, z, room)
        rows.append((kind, x, float(ground(x, z)), z, angle, size))

    spot = _best(free, *tower, 2.9, 4.0)
    if spot is None:
        raise RuntimeError("No room for the clock tower")
    put(TOWER, spot[0], spot[1], 0.0, 4.9, 3.6)
    for p in _spread([p for p in places if p["kind"] == "buddhist_place_of_worship"], 130):
        spot = _best(free, p["x"], p["z"], 5.5, 11.0)
        if spot:
            put(STUPA, spot[0], spot[1], 0.0, spot[2] - 1.2, spot[2])
        spot = _best(free, p["x"], p["z"], 4.0, 6.5)
        if spot:
            put(BO_TREE, spot[0], spot[1], 0.0, min(spot[2] - 0.6, 4.2), spot[2])
    pumps = [b for b in houses if b["kind"] == bld.FUEL]
    known = [dict(x=b["x"], z=b["z"]) for b in pumps]
    known += [p for p in places if p["kind"] in ("fuel", "gas_station", "fueling_station")]
    for p in _spread(known, 60):
        spot = _best(free, p["x"], p["z"], 5.0, 7.5)
        if spot is None:
            continue
        gap, _, _ = _window(free, spot[0], spot[1])          # turn the long side towards the closest obstacle, usually the road
        gz, gx = np.gradient(ndi.gaussian_filter(gap, 3))
        c = gap.shape[0] // 2, gap.shape[1] // 2
        put(CANOPY, spot[0], spot[1], math.atan2(gz[c], gx[c]) + math.pi / 2, spot[2], spot[2])
    return np.array(rows, np.float32)


def clear_trees(trees, rows):
    """Take away trees that stand where a landmark goes."""
    keep = np.ones(len(trees), bool)
    for kind, x, _, z, _, size in rows:
        keep &= np.hypot(trees[:, 0] - x, trees[:, 2] - z) > max(size, 4.0) + 1.6
    return trees[keep]


def clock_face(size=512):
    im = Image.new("RGB", (size * 2, size * 2), "#d9d6c6")
    d = ImageDraw.Draw(im)
    c = size
    font = ImageFont.truetype(str(GAME / "assets" / "fonts" / "Yaldevi_wght.ttf"), 190)
    font.set_variation_by_axes([700])
    for k in range(60):
        a = k / 60 * 2 * math.pi
        r0, w = (0.86, 14) if k % 5 == 0 else (0.91, 6)
        d.line([(c + math.sin(a) * c * r0, c - math.cos(a) * c * r0), (c + math.sin(a) * c * 0.96, c - math.cos(a) * c * 0.96)], fill="#1b1b1a", width=w)
    for n in range(1, 13):
        a = n / 12 * 2 * math.pi
        d.text((c + math.sin(a) * c * 0.70, c - math.cos(a) * c * 0.70), str(n), font=font, fill="#1b1b1a", anchor="mm")
    im.resize((size, size), Image.LANCZOS).save(GAME / "assets" / "clock_face.png")
