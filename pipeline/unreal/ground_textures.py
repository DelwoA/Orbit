"""The scanned surfaces of the ground (Poly Haven, CC0), packed for the ground shader.

Writes data/work/unreal/ground/<nn>_<name>_color.png (red, green, blue, height) and _surface.png (normal x, normal y with y down,
roughness, light in the gaps), and ground.json with the size of each in metres. The order is that of the layers in unreal/Shaders/Ground.ush.
"""
import json
import sys
import urllib.request
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
RAW = ROOT / "data" / "work" / "unreal" / "textures"
OUT = ROOT / "data" / "work" / "unreal" / "ground"
LAYERS = ("asphalt_02 asphalt_04 road_damaged concrete_floor_worn_001 red_laterite_soil_stones red_dirt_mud_01 sparse_grass leafy_grass "
          "brown_mud_leaves_01 brown_mud_02 dirty_concrete concrete_pavers forest_leaves_03 gravel_road sandy_gravel_02 grass_path_2").split()
SIZE = 2048


def get(url):
    return urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "asset-tool/1.0"}), timeout=120).read()


def fetch(name):
    """Downloads what is missing and returns the size of one repeat in metres."""
    out = RAW / name
    out.mkdir(parents=True, exist_ok=True)
    wanted = {"Diffuse": "diff.jpg", "nor_dx": "nor_dx.jpg", "arm": "arm.jpg", "Displacement": "height.jpg"}
    if not (out / "info.json").exists() or any(not (out / f).exists() for f in wanted.values()):
        files = json.loads(get(f"https://api.polyhaven.com/files/{name}"))
        for key, file in wanted.items():
            if not (out / file).exists():
                (out / file).write_bytes(get(files[key]["2k"]["jpg"]["url"]))
        (out / "info.json").write_bytes(get(f"https://api.polyhaven.com/info/{name}"))
    return json.loads((out / "info.json").read_text())["dimensions"][0] / 1000


def pack(job):
    k, name = job
    metres = fetch(name)
    read = lambda f, mode: np.asarray(Image.open(RAW / name / f).convert(mode).resize((SIZE, SIZE), Image.LANCZOS))
    height = read("height.jpg", "L").astype(np.float32)
    low, high = np.percentile(height, (1, 99))                  # every surface uses the whole range, so that they mix evenly
    height = np.clip((height - low) / max(high - low, 1) * 255, 0, 255).astype(np.uint8)
    color, normal, arm = read("diff.jpg", "RGB"), read("nor_dx.jpg", "RGB"), read("arm.jpg", "RGB").copy()
    if arm[..., 1].mean() < 10:                                 # gravel_road has an empty roughness here; its own file is right
        if not (RAW / name / "rough.jpg").exists():
            (RAW / name / "rough.jpg").write_bytes(get(json.loads(get(f"https://api.polyhaven.com/files/{name}"))["Rough"]["2k"]["jpg"]["url"]))
        arm[..., 1] = read("rough.jpg", "L")
    Image.fromarray(np.dstack([color, height])).save(OUT / f"{k:02d}_{name}_color.png", compress_level=1)
    Image.fromarray(np.dstack([normal[..., :2], arm[..., 1], arm[..., 0]])).save(OUT / f"{k:02d}_{name}_surface.png", compress_level=1)
    linear = np.where(color / 255 <= 0.04045, color / 255 / 12.92, ((color / 255 + 0.055) / 1.055) ** 2.4)
    return dict(name=name, metres=metres, mean=[round(float(v), 4) for v in linear.mean((0, 1))], rough=round(float(arm[..., 1].mean() / 255), 3))


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(3) as pool:
        facts = list(pool.map(pack, enumerate(LAYERS)))
    (OUT / "ground.json").write_text(json.dumps(facts, indent=1))
    for k, f in enumerate(facts):
        print(k, f)
    sys.exit(0)
