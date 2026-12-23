"""Ground height on a 4 m grid, with lakes, rivers and canals carved in."""
import numpy as np
import pyarrow.parquet as pq
import rasterio
import shapely
from rasterio.features import rasterize
from rasterio.transform import Affine
from scipy import ndimage as ndi
from shapely.ops import transform

from config import RAW, to_local, to_lonlat

CELL = 4.0
CX0, CX1, CZ0, CZ1 = -20, 20, -12, 12           # chunk index range, end exclusive
X0, Z0 = CX0 * 256.0, CZ0 * 256.0
NX, NZ = (CX1 - CX0) * 64 + 1, (CZ1 - CZ0) * 64 + 1
XS = X0 + np.arange(NX) * CELL
ZS = Z0 + np.arange(NZ) * CELL
GRID_TF = Affine(CELL, 0, X0 - CELL / 2, 0, CELL, Z0 - CELL / 2)


def local_geoms(path, columns):
    """Read an Overture layer and return (rows, geometries in world x/z)."""
    table = pq.read_table(path, columns=columns + ["geometry"])
    geoms = shapely.from_wkb(table.column("geometry").to_numpy(zero_copy_only=False))
    geoms = shapely.transform(geoms, lambda c: np.column_stack(to_local(c[:, 0], c[:, 1])))
    return table.drop(["geometry"]).to_pylist(), geoms


def base_height():
    """Bare ground from the 30 m surface model.

    The source measures treetops and roofs, so take a low percentile of the
    neighbourhood before smoothing.
    """
    with rasterio.open(RAW / "dem.tif") as src:
        dem, tf = src.read(1).astype(np.float32), src.transform
    low = ndi.percentile_filter(dem, 25, size=7)
    smooth = ndi.gaussian_filter(low, 2.2)
    gx, gz = np.meshgrid(XS, ZS)
    lon, lat = to_lonlat(gx.ravel(), gz.ravel())
    col, row = (np.asarray(lon) - tf.c) / tf.a - 0.5, (np.asarray(lat) - tf.f) / tf.e - 0.5
    h = ndi.map_coordinates(smooth, [row, col], order=3, mode="nearest").reshape(NZ, NX)
    return np.maximum(h, 0.6).astype(np.float32)


def raster(shapes, dtype="uint8", all_touched=True):
    shapes = [(g, v) for g, v in shapes if not g.is_empty]
    if not shapes:
        return np.zeros((NZ, NX), dtype)
    return rasterize(shapes, out_shape=(NZ, NX), transform=GRID_TF, fill=0, dtype=dtype, all_touched=all_touched)


def sample(grid, x, z):
    """Height at world points, matching the triangles of the terrain mesh.

    Each quad is split from its (x0, z1) corner to its (x1, z0) corner.
    """
    fx = np.clip((np.asarray(x) - X0) / CELL, 0, NX - 1.001)
    fz = np.clip((np.asarray(z) - Z0) / CELL, 0, NZ - 1.001)
    i, j = fx.astype(int), fz.astype(int)
    u, v = fx - i, fz - j
    a, b, c, d = grid[j, i], grid[j, i + 1], grid[j + 1, i], grid[j + 1, i + 1]
    return np.where(u + v <= 1, a + (b - a) * u + (c - a) * v, d + (c - d) * (1 - u) + (b - d) * (1 - v))


def build(road_mask_near):
    """Return (height, water level or NaN, paddy/wetland mask, water polygons).

    road_mask_near is 1 where a road needs dry ground, fading to 0 a few metres away.
    """
    h = base_height()
    level = np.full((NZ, NX), np.nan, np.float32)
    rows, geoms = local_geoms(RAW / "water.parquet", ["subtype", "class"])
    area = shapely.box(X0, Z0, -X0, -Z0)
    polys, lines = [], []
    for r, g in zip(rows, geoms):
        if r["subtype"] in ("ocean", "physical") or not g.intersects(area):
            continue
        if g.geom_type in ("Polygon", "MultiPolygon"):
            polys.append(g.intersection(area.buffer(50)))
        elif g.geom_type in ("LineString", "MultiLineString"):
            lines.append((g, 5.0 if r["subtype"] == "river" else 3.4))

    # Narrow channels follow the land, one metre down.
    channel = raster([(g.buffer(w), 1) for g, w in lines]).astype(bool)
    soft = ndi.gaussian_filter(h, 12)
    level[channel] = soft[channel] - 1.1
    h = np.where(channel, np.minimum(h, soft - 2.4), h)

    for g in polys:
        m = raster([(g, 1)]).astype(bool)
        if not m.any():
            continue
        lvl = max(float(np.percentile(h[m], 20)) - 0.5, 0.25)
        level[m] = lvl
        depth = np.minimum(ndi.distance_transform_edt(m) * CELL * 0.35, 3.0)
        h = np.where(m, lvl - 0.25 - depth, h)
        ring = ndi.binary_dilation(m, iterations=5) & ~m
        h = np.where(ring, np.maximum(h, lvl + 0.35), h)       # banks stay above the surface

    # Roads cross water on causeways.
    lifted = np.where(np.isnan(level), h, np.maximum(h, level + 1.3))
    near = np.clip(road_mask_near, 0, 1)
    h = h * (1 - near) + lifted * near

    # Let the water surface run under its banks so no gap shows at the shoreline.
    wet = ~np.isnan(level)
    idx = ndi.distance_transform_edt(~wet, return_distances=False, return_indices=True)
    grow = ndi.binary_dilation(wet, iterations=2)
    level = np.where(grow, level[tuple(idx)], np.nan)

    rows, geoms = local_geoms(RAW / "land_use.parquet", ["subtype", "class"])
    paddy = [(g, 1) for r, g in zip(rows, geoms) if r["class"] in ("farmland", "meadow") and "Polygon" in g.geom_type]
    rows, geoms = local_geoms(RAW / "land_cover.parquet", ["subtype"])
    paddy += [(g, 1) for r, g in zip(rows, geoms) if r["subtype"] == "wetland" and "Polygon" in g.geom_type]
    fields = raster(paddy).astype(np.float32)
    return h.astype(np.float32), level.astype(np.float32), fields, polys
