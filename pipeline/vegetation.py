"""Place a tree where the canopy height map shows one, plus garden planting around houses."""
import numpy as np
import rasterio
from pyproj import Transformer
from scipy import ndimage as ndi

from config import RAW, to_lonlat
from terrain import CELL, NX, NZ, X0, Z0, sample

COCONUT, ARECA, BROAD_A, BROAD_B, BROAD_C, BANANA, SHRUB_A, SHRUB_B, BANYAN = range(9)
_merc = Transformer.from_crs("EPSG:4326", "EPSG:3857", always_xy=True)


def canopy_on_grid(step=1.0):
    """Canopy height resampled to a world aligned grid."""
    n_x, n_z = int((NX - 1) * CELL / step), int((NZ - 1) * CELL / step)
    with rasterio.open(RAW / "canopy.tif") as src:
        chm, tf = src.read(1).astype(np.float32), src.transform
    out = np.zeros((n_z, n_x), np.float32)
    xs = X0 + (np.arange(n_x) + 0.5) * step
    for j0 in range(0, n_z, 512):                        # in strips, to keep memory low
        zs = Z0 + (np.arange(j0, min(j0 + 512, n_z)) + 0.5) * step
        gx, gz = np.meshgrid(xs, zs)
        lon, lat = to_lonlat(gx.ravel(), gz.ravel())
        mx, my = _merc.transform(lon, lat)
        col, row = (np.asarray(mx) - tf.c) / tf.a - 0.5, (np.asarray(my) - tf.f) / tf.e - 0.5
        out[j0:j0 + len(zs)] = ndi.map_coordinates(chm, [row, col], order=1, mode="constant").reshape(gx.shape)
    return out


def tree_tops(chm):
    """Local maxima of the canopy, with spacing that grows with height."""
    soft = ndi.gaussian_filter(chm, 0.9)
    found = []
    for lo, hi, size in ((1.6, 5, 5), (5, 9, 7), (9, 40, 9)):
        peak = (soft == ndi.maximum_filter(soft, size=size)) & (soft > lo) & (soft <= hi)
        j, i = np.nonzero(peak)
        found.append(np.column_stack([X0 + i + 0.5, Z0 + j + 0.5, chm[j, i]]))
    return np.vstack(found)


def place(chm, blocked, paddy, ground, houses, rng):
    """Return an array of [x, y, z, height, rotation, species]."""
    tops = tree_tops(chm)
    tops[:, :2] += rng.uniform(-0.4, 0.4, (len(tops), 2))
    # The canopy model reads low over palms, so stretch it a little.
    tall = tops[:, 2] * rng.uniform(1.15, 1.5, len(tops))
    roll = rng.random(len(tops))
    kind = np.full(len(tops), BROAD_A)
    kind = np.select(
        [(tall > 11) & (roll < 0.46), (tall > 7) & (roll < 0.36), (tall > 7) & (roll < 0.42),
         (tall < 4.2) & (roll < 0.3), (tall < 3.4) & (roll < 0.7), (tall < 3.4), roll < 0.62, roll < 0.82],
        [COCONUT, COCONUT, ARECA, BANANA, SHRUB_A, SHRUB_B, BROAD_A, BROAD_B], BROAD_C)
    height = np.where(kind == COCONUT, np.maximum(tall * 1.15, 9.5), tall)

    # Gardens: coconut, banana, areca and shrubs close to houses, which the 1 m map often misses.
    hx, hz, radius = houses[:, 0], houses[:, 1], houses[:, 2]
    extra = []
    for prob, species, lo, hi, near, far in (
            (0.55, COCONUT, 10, 17, 3, 8), (0.30, COCONUT, 9, 15, 4, 11), (0.42, BANANA, 2.6, 4.4, 2, 7),
            (0.28, BANANA, 2.4, 4.0, 2.5, 8), (0.30, ARECA, 7, 11, 2, 6), (0.45, BROAD_B, 4.5, 9, 4, 10),
            (0.35, BROAD_C, 4, 8, 4, 11), (0.9, SHRUB_A, 0.9, 2.0, 1.2, 5), (0.8, SHRUB_B, 0.8, 1.8, 1.2, 6),
            (0.6, SHRUB_A, 0.8, 1.7, 1.4, 7)):
        pick = rng.random(len(hx)) < prob
        n = pick.sum()
        a, r = rng.uniform(0, 2 * np.pi, n), radius[pick] + rng.uniform(near, far, n)
        extra.append(np.column_stack([hx[pick] + np.cos(a) * r, hz[pick] + np.sin(a) * r, rng.uniform(lo, hi, n),
                                      np.full(n, species)]))
    extra = np.vstack(extra)
    x = np.r_[tops[:, 0], extra[:, 0]]
    z = np.r_[tops[:, 1], extra[:, 1]]
    h, k = np.r_[height, extra[:, 2]], np.r_[kind, extra[:, 3]].astype(int)

    i = np.clip(((x - X0) / 1.0).astype(int), 0, blocked.shape[1] - 1)
    j = np.clip(((z - Z0) / 1.0).astype(int), 0, blocked.shape[0] - 1)
    clear = np.where(np.isin(k, (SHRUB_A, SHRUB_B)), 0.4, np.where(k == BANANA, 0.8, 1.1))
    ok = (blocked[j, i] > clear) & (x > X0) & (z > Z0) & (x < -X0) & (z < -Z0)
    in_field = paddy[np.clip(((z - Z0) / CELL).astype(int), 0, NZ - 1), np.clip(((x - X0) / CELL).astype(int), 0, NX - 1)] > 0
    ok &= ~in_field | (h > 5)
    x, z, h, k = x[ok], z[ok], h[ok], k[ok]
    return np.column_stack([x, ground(x, z), z, h, rng.uniform(0, 2 * np.pi, len(x)), k]).astype(np.float32)
