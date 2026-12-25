"""How far the map is off, measured at 22 well known points. Part of register.py.

The ruler is Sentinel-2: open satellite pictures of 10 m a dot (Copernicus, free for any use with credit) that the map was not drawn from. Around each
point we lay the map's buildings, roads and water over the picture and look for the shift, up to 40 m each way, at which both agree best. Three
pictures from different months give three answers; how much they differ shows how far the measurement itself can be trusted.
"""
import math
import pickle
import sys
from pathlib import Path

import numpy as np
import pyarrow.parquet as pq
import rasterio
import shapely
from pyproj import Transformer
from rasterio.features import rasterize
from rasterio.transform import from_origin
from rasterio.windows import from_bounds
from scipy import ndimage as ndi
from shapely.affinity import rotate

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from config import EAST, NORTH, RAW, SOUTH, WEST, WORK, to_local, to_lonlat

STORE = WORK / "unreal" / "register" / "sentinel2"
PICTURES = ["2026/1/S2B_44NLN_20260129_0_L2A", "2026/3/S2B_44NLN_20260310_0_L2A", "2026/11/S2C_44NLN_20261120_0_L2A"]      # under 2 % cloud over the whole tile
CLOUD = "https://sentinel-cogs.s3.us-west-2.amazonaws.com/sentinel-s2-l2a-cogs/44/N/LN"
STEP, HALF, REACH = 2.0, 450.0, 40.0                          # metres: grid, half the window, largest shift


def read_picture(name):
    """Red, near infrared and green over the play area, kept in data/work after the first time."""
    kept = STORE / (name.replace("/", "_") + ".npz")
    if not kept.exists():
        bands = {}
        for band in ("B04", "B08", "B03"):
            with rasterio.Env(GDAL_DISABLE_READDIR_ON_OPEN="EMPTY_DIR"), rasterio.open(f"{CLOUD}/{name}/{band}.tif") as f:
                to_utm = Transformer.from_crs("EPSG:4326", f.crs, always_xy=True)
                x0, y0 = to_utm.transform(WEST - 0.01, SOUTH - 0.01)
                x1, y1 = to_utm.transform(EAST + 0.01, NORTH + 0.01)
                window = from_bounds(x0, y0, x1, y1, f.transform).round_offsets().round_lengths()
                bands[band] = f.read(1, window=window).astype(np.float32)
                corner, crs = f.window_transform(window), f.crs.to_epsg()
        STORE.mkdir(parents=True, exist_ok=True)
        np.savez_compressed(kept, corner=np.array([corner.c, corner.f, corner.a]), crs=crs, **bands)
    return dict(np.load(kept))


def map_shapes():
    """Buildings, roads and water of the map, in world metres."""
    found = sorted((WORK / "cache_unreal").glob("buildings_*.pkl"))[-1]
    houses = pickle.loads(found.read_bytes())[0]
    built = []
    for b in houses:                                           # a square of the right size and turn is enough at 10 m a dot
        r = math.sqrt(b["area"]) / 2
        built.append(rotate(shapely.box(b["x"] - r, b["z"] - r, b["x"] + r, b["z"] + r), b["angle"], use_radians=True))
    move = lambda g: shapely.transform(g, lambda p: np.column_stack(to_local(p[:, 0], p[:, 1])))
    water = [move(g) for g in shapely.from_wkb(pq.read_table(RAW / "water.parquet", columns=["geometry"]).column(0).to_pylist()) if g.geom_type in ("Polygon", "MultiPolygon")]
    roads = [move(g).buffer(3) for g in shapely.from_wkb(pq.read_table(RAW / "segment.parquet", columns=["geometry"]).column(0).to_pylist())]
    return dict(built=shapely.STRtree(built), roads=shapely.STRtree(roads), water=shapely.STRtree(water))


def paint(tree, x, z, half):
    """Share of the ground covered, on a grid of STEP metres; the first row is the northern one (smallest z)."""
    n = int(round(2 * half / STEP))
    box = shapely.box(x - half, z - half, x + half, z + half)
    shapes = [tree.geometries[i] for i in tree.query(box, "intersects")]
    if not shapes:
        return np.zeros((n, n), np.float32)
    flip = [shapely.transform(s, lambda p: p * (1, -1)) for s in shapes]                # rasterio wants north upwards
    return rasterize(flip, (n, n), transform=from_origin(x - half, -(z - half), STEP, STEP)).astype(np.float32)


def look(pic, x, z, half):
    """The picture on the same grid: how green (vegetation) and how wet each spot is."""
    n = int(round(2 * half / STEP))
    axis = (np.arange(n) + 0.5) * STEP - half
    gx, gz = np.meshgrid(x + axis, z + axis)
    lon, lat = to_lonlat(gx, gz)
    e, no = Transformer.from_crs("EPSG:4326", int(pic["crs"]), always_xy=True).transform(lon, lat)
    left, top, size = pic["corner"]
    at = [(top - no) / size - 0.5, (e - left) / size - 0.5]
    red, nir, green = (ndi.map_coordinates(pic[b], at, order=1) for b in ("B04", "B08", "B03"))
    return (nir - red) / (nir + red + 1), (green - nir) / (green + nir + 1)


def best_shift(model, seen):
    """The shift (east, south) of the picture against the map, in metres, and how well they agree there. The model is larger than the picture by REACH."""
    r = int(REACH / STEP)
    n = seen.shape[0]
    s = (seen - seen.mean()) / (seen.std() + 1e-9)
    score = np.empty((2 * r + 1, 2 * r + 1))
    for i in range(2 * r + 1):
        for j in range(2 * r + 1):
            part = model[i:i + n, j:j + n]
            score[i, j] = ((part - part.mean()) * s).mean() / (part.std() + 1e-9)
    i, j = np.unravel_index(score.argmax(), score.shape)

    def fine(a, b, c):
        return 0.0 if a + c - 2 * b == 0 else 0.5 * (a - c) / (a + c - 2 * b)

    di = fine(score[i - 1, j], score[i, j], score[i + 1, j]) if 0 < i < 2 * r else 0
    dj = fine(score[i, j - 1], score[i, j], score[i, j + 1]) if 0 < j < 2 * r else 0
    return -(j + dj - r) * STEP, -(i + di - r) * STEP, float(score[i, j])


def measure(points):
    """points: [(name, x, z)]. Returns a row for each, with metres east and south that the picture lies from the map."""
    pictures, shapes, rows = [read_picture(p) for p in PICTURES], map_shapes(), []
    for name, x, z in points:
        water = paint(shapes["water"], x, z, HALF + REACH)
        wet = 0.06 < water.mean() < 0.94
        model = water if wet else np.maximum(paint(shapes["built"], x, z, HALF + REACH), paint(shapes["roads"], x, z, HALF + REACH))
        model = ndi.gaussian_filter(model, 5.0 / STEP)                                 # a dot of the satellite is 10 m wide
        found = [best_shift(model, look(p, x, z, HALF)[1] if wet else -look(p, x, z, HALF)[0]) for p in pictures]
        east, south = (float(np.median([f[k] for f in found])) for k in (0, 1))
        rows.append(dict(name=name, against="water" if wet else "buildings and roads", east=round(east, 1), north=round(-south, 1), off=round(math.hypot(east, south), 1),
                         spread=round(max(math.hypot(f[0] - east, f[1] - south) for f in found), 1), agree=round(float(np.median([f[2] for f in found])), 2)))
    return rows
