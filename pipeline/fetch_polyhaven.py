"""Download the CC0 Poly Haven textures and models used by the game."""
import concurrent.futures as cf
import json
import urllib.request

from config import GAME, WORK

HEADERS = {"User-Agent": "asset-tool/1.0"}
TEX_2K = ("asphalt_02 asphalt_04 sparse_grass leafy_grass brown_mud_leaves_01 red_laterite_soil_stones "
          "clay_roof_tiles clay_roof_tiles_02 asbestos_sheet_02 plastered_wall_04 white_plaster_02 "
          "worn_mossy_plasterwall concrete_floor_worn_001").split()
TEX_1K = ("forest_leaves_03 concrete_pavers concrete_block_wall grey_plaster_02 corrugated_iron_02 "
          "worn_corrugated_iron box_profile_metal_sheet painted_metal_shutter granite_tile rusty_metal "
          "brown_mud_02 dirty_concrete").split()
MODELS = ("island_tree_01 island_tree_02 island_tree_03 jacaranda_tree shrub_01 shrub_02 shrub_03 shrub_04 "
          "pachira_aquatica_01 grass_medium_01 fern_02 weed_plant_02 street_lamp_01 exterior_aircon_unit "
          "plastic_monobloc_chair_01 concrete_road_barrier large_iron_gate anthurium_botany_01").split()


def get(url):
    for attempt in range(4):
        try:
            return urllib.request.urlopen(urllib.request.Request(url, headers=HEADERS), timeout=120).read()
        except OSError as err:
            last = err
    raise last


def save(url, path):
    if not path.exists():
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(get(url))


def texture(name, res):
    files = json.loads(get(f"https://api.polyhaven.com/files/{name}"))
    out = GAME / "assets" / "textures" / name
    # diffuse, OpenGL normal, and packed AO/roughness/metal
    for key, short in (("Diffuse", "diff"), ("nor_gl", "nor"), ("arm", "arm")):
        save(files[key][res]["jpg"]["url"], out / f"{short}.jpg")
    return name


def model(name):
    files = json.loads(get(f"https://api.polyhaven.com/files/{name}"))["gltf"]["1k"]["gltf"]
    out = WORK / "polyhaven" / name
    save(files["url"], out / f"{name}.gltf")
    for rel, meta in files["include"].items():
        save(meta["url"], out / rel)
    return name


with cf.ThreadPoolExecutor(8) as pool:
    jobs = [pool.submit(texture, n, "2k") for n in TEX_2K] + [pool.submit(texture, n, "1k") for n in TEX_1K]
    jobs += [pool.submit(model, n) for n in MODELS]
    for job in cf.as_completed(jobs):
        print(job.result(), flush=True)
