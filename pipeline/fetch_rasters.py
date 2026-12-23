"""Download elevation (Copernicus GLO-30) and tree canopy height (Meta/WRI, 1 m) for the play area."""
import json
import urllib.request

import rasterio
from rasterio.merge import merge
from rasterio.warp import transform_bounds
from rasterio.windows import from_bounds
from shapely.geometry import box, shape

from config import EAST, NORTH, RAW, SOUTH, WEST

PAD = 0.006
BOUNDS = (WEST - PAD, SOUTH - PAD, EAST + PAD, NORTH + PAD)

CANOPY = "https://dataforgood-fb-data.s3.amazonaws.com/forests/v1/alsgedi_global_v6_float"
DEM = ("https://copernicus-dem-30m.s3.amazonaws.com/Copernicus_DSM_COG_10_N06_00_E079_00_DEM/"
       "Copernicus_DSM_COG_10_N06_00_E079_00_DEM.tif")


def save_window(url, bounds_wgs, out):
    with rasterio.open(url) as src:
        b = transform_bounds("EPSG:4326", src.crs, *bounds_wgs)
        win = from_bounds(*b, transform=src.transform).round_offsets().round_lengths()
        win = win.intersection(rasterio.windows.Window(0, 0, src.width, src.height))
        data = src.read(1, window=win)
        profile = src.profile | dict(driver="GTiff", height=data.shape[0], width=data.shape[1],
                                     transform=src.window_transform(win), compress="deflate")
        with rasterio.open(out, "w", **profile) as dst:
            dst.write(data, 1)
    print(out.name, data.shape, float(data.min()), float(data.max()), flush=True)


if not (RAW / "dem.tif").exists():
    save_window(DEM, BOUNDS, RAW / "dem.tif")

if not (RAW / "canopy.tif").exists():
    index = json.load(urllib.request.urlopen(f"{CANOPY}/tiles.geojson"))
    area = box(*BOUNDS)
    tiles = [f["properties"]["tile"] for f in index["features"] if shape(f["geometry"]).intersects(area)]
    print("canopy tiles", tiles, flush=True)
    parts = []
    for t in tiles:
        part = RAW / f"canopy_{t}.tif"
        save_window(f"{CANOPY}/chm/{t}.tif", BOUNDS, part)
        parts.append(part)
    if len(parts) == 1:
        parts[0].rename(RAW / "canopy.tif")
    else:
        data, tf = merge([str(p) for p in parts])
        with rasterio.open(parts[0]) as s:
            profile = s.profile | dict(height=data.shape[1], width=data.shape[2], transform=tf)
        with rasterio.open(RAW / "canopy.tif", "w", **profile) as dst:
            dst.write(data)
