"""Shared constants for the world pipeline.

World axes match Godot: x is east, z is south, y is up, all in metres.
The origin is the centre of the play area.
"""
from pathlib import Path

import numpy as np
from pyproj import Transformer

ROOT = Path(__file__).resolve().parent.parent
RAW = ROOT / "data" / "raw"
WORK = ROOT / "data" / "work"
GAME = ROOT / "game"

OVERTURE_RELEASE = "2026-12-16.0"

# Covers Piliyandala, Mavittara, Kesbewa, Polgasowita and the Weras Ganga / Bolgoda water.
WEST, EAST = 79.8980, 79.9900
SOUTH, NORTH = 6.7700, 6.8230
ORIGIN_LON, ORIGIN_LAT = (WEST + EAST) / 2, (SOUTH + NORTH) / 2

CHUNK = 256.0  # metres per side

_PROJ = f"+proj=tmerc +lat_0={ORIGIN_LAT} +lon_0={ORIGIN_LON} +k=1 +x_0=0 +y_0=0 +ellps=WGS84 +units=m"
_to_local = Transformer.from_crs("EPSG:4326", _PROJ, always_xy=True)
_to_wgs = Transformer.from_crs(_PROJ, "EPSG:4326", always_xy=True)


def to_local(lon, lat):
    """lon/lat to world (x, z)."""
    x, y = _to_local.transform(np.asarray(lon, float), np.asarray(lat, float))
    return x, -y


def to_lonlat(x, z):
    """World (x, z) to lon/lat."""
    return _to_wgs.transform(np.asarray(x, float), -np.asarray(z, float))
