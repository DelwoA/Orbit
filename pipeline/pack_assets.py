"""Pack textures into arrays and trees into one binary, so each kind of thing draws with one material."""
import io
import json
import struct
import sys
from concurrent.futures import ThreadPoolExecutor

import numpy as np
from PIL import Image

from binfile import write_arrays
from config import GAME, WORK
from inside import ROOMS

Image.MAX_IMAGE_PIXELS = None
ASSETS = GAME / "assets"
OUT = ASSETS / "arrays"
SHOPS = ASSETS / "rooms"

# The order is the layer number used by the shaders and in the world files.
GROUND = ["asphalt_02", "asphalt_04", "concrete_floor_worn_001", "red_laterite_soil_stones", "sparse_grass", "leafy_grass",
          "brown_mud_leaves_01", "brown_mud_02", "dirty_concrete", "concrete_pavers", "forest_leaves_03"]
WALLS = ["plastered_wall_04", "white_plaster_02", "worn_mossy_plasterwall", "grey_plaster_02", "concrete_block_wall",
         "dirty_concrete", "clay_roof_tiles", "clay_roof_tiles_02", "asbestos_sheet_02", "corrugated_iron_02",
         "worn_corrugated_iron", "box_profile_metal_sheet", "painted_metal_shutter", "granite_tile", "rusty_metal", "concrete_floor_worn_001"]
# Average brightness (linear). Textures that lie next to each other need the same one, or every blend between them draws hard blotches.
LEVEL = {"asphalt_02": 0.080, "asphalt_04": 0.105, "sparse_grass": 0.115, "leafy_grass": 0.125, "dirty_concrete": 0.19}
METRES = [3.0, 3.0, 3.2, 2.6, 2.0, 3.0, 2.4, 2.4, 2.6, 2.2, 2.4, 2.2, 2.0, 1.2, 1.6, 3.0]     # real size of one repeat of each wall texture
TREES = ["coconut", "coconut_b", "broad_a", "broad_b", "broad_c", "banana", "shrub_a", "shrub_b", "banyan"]

IMPORT = """[remap]

importer="2d_array_texture"
type="CompressedTexture2DArray"

[deps]

source_file="res://assets/arrays/{file}"

[params]

compress/mode=2
compress/high_quality={hq}
compress/lossy_quality=0.7
compress/uastc_level=0
compress/rdo_quality_loss=0.0
compress/hdr_compression=1
compress/channel_pack=1
mipmaps/generate=true
mipmaps/limit=-1
slices/horizontal={h}
slices/vertical={v}
"""


def write_sheet(name, layers, across=4, hq=True):
    """Put equally sized layers on one sheet that Godot cuts into an array."""
    down = -(-len(layers) // across)
    w, h = layers[0].size
    sheet = Image.new(layers[0].mode, (w * across, h * down))
    for i, layer in enumerate(layers):
        assert layer.size == (w, h), f"{name}: layer {i} is {layer.size}, expected {(w, h)}"
        sheet.paste(layer, (i % across * w, i // across * h))
    file = f"{name}.png"
    sheet.save(OUT / file, compress_level=3)
    target = OUT / f"{file}.import"
    text = IMPORT.format(file=file, h=across, v=down, hq=str(hq).lower())
    if not target.exists() or f"slices/vertical={down}\n" not in target.read_text():
        target.write_text(text)
    print(f"{file}: {len(layers)} layers of {w}x{h}")


def surface_layers(names, size):
    """Colour, and a second picture with normal x, normal y, roughness and ambient occlusion."""
    def one(name):
        d = ASSETS / "textures" / name
        colour = Image.open(d / "diff.jpg").convert("RGB").resize((size, size), Image.LANCZOS)
        if name in LEVEL:
            light = (np.asarray(colour, np.float32) / 255.0) ** 2.2
            light *= LEVEL[name] / float((light.reshape(-1, 3).mean(0) * (0.2126, 0.7152, 0.0722)).sum())
            colour = Image.fromarray((np.clip(light, 0, 1) ** (1 / 2.2) * 255.0 + 0.5).astype(np.uint8))
        normal = np.asarray(Image.open(d / "nor.jpg").convert("RGB").resize((size, size), Image.LANCZOS))
        arm = np.asarray(Image.open(d / "arm.jpg").convert("RGB").resize((size, size), Image.LANCZOS))
        return colour, Image.fromarray(np.dstack([normal[..., 0], normal[..., 1], arm[..., 1], arm[..., 0]]), "RGBA")
    with ThreadPoolExecutor(4) as pool:
        return zip(*pool.map(one, names))


class Glb:
    TYPES = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
    WIDTH = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}

    def __init__(self, path):
        raw = path.read_bytes()
        n = struct.unpack("<I", raw[12:16])[0]
        self.j = json.loads(raw[20:20 + n])
        self.b = raw[28 + n:]

    def array(self, index):
        a = self.j["accessors"][index]
        view = self.j["bufferViews"][a["bufferView"]]
        kind, width = self.TYPES[a["componentType"]], self.WIDTH[a["type"]]
        at = view.get("byteOffset", 0) + a.get("byteOffset", 0)
        out = np.frombuffer(self.b, kind, a["count"] * width, at).reshape(-1, width)
        if a.get("normalized"):
            out = out / np.iinfo(kind).max
        return out

    def image(self, texture):
        t = self.j["textures"][texture["index"]]
        source = t.get("extensions", {}).get("EXT_texture_webp", t).get("source")
        view = self.j["bufferViews"][self.j["images"][source]["bufferView"]]
        at = view.get("byteOffset", 0)
        return Image.open(io.BytesIO(self.b[at:at + view["byteLength"]]))


def square(im, mode, size):
    return im.convert(mode).resize((size, size), Image.LANCZOS)


def pack_trees(size=1024):
    colours, normals, arrays = [], [], {}
    flat = Image.new("RGB", (size, size), (128, 128, 255))
    for name in TREES:
        glb = Glb(ASSETS / "trees" / f"{name}.glb")
        layer_of = {}
        for i, m in enumerate(glb.j["materials"]):
            base = square(glb.image(m["pbrMetallicRoughness"]["baseColorTexture"]), "RGBA", size)
            if m.get("alphaMode") is None:
                base.putalpha(255)
            leaf_normal = ASSETS / "trees" / f"{name}_leaf_normal.png"
            try:
                normal = square(Image.open(leaf_normal) if m["name"] == "LEAF" else glb.image(m["normalTexture"]), "RGB", size)
            except (KeyError, OSError) as err:
                print(f"  {name}/{m['name']}: no usable normal map ({err!r}), using a flat one")
                normal = flat
            layer_of[i] = len(colours)
            colours.append(base)
            normals.append(normal)
        for node in glb.j["nodes"]:
            parts = {k: [] for k in ("v", "n", "uv", "c", "i")}
            count = 0
            for p in glb.j["meshes"][node["mesh"]]["primitives"]:
                at = p["attributes"]
                v = glb.array(at["POSITION"])
                parts["v"].append(v)
                parts["n"].append(glb.array(at["NORMAL"]))
                uv = glb.array(at["TEXCOORD_0"])
                parts["uv"].append(np.column_stack([uv, np.full(len(v), layer_of[p["material"]], np.float32)]))
                parts["c"].append(np.clip(glb.array(at["COLOR_0"])[:, :3], 0, 1))
                parts["i"].append(glb.array(p["indices"]).ravel().astype(np.int64) + count)
                count += len(v)
            for k, chunks in parts.items():
                kind = np.int32 if k == "i" else np.float32
                arrays[f"{name}/{node['name']}/{k}"] = np.concatenate(chunks).astype(kind)
    write_sheet("tree_color", colours, across=6)
    write_sheet("tree_normal", normals, across=6)
    write_sheet("far_color", [Image.open(ASSETS / "trees" / f"{n}_far_color.png").convert("RGBA") for n in TREES], across=3)
    write_sheet("far_normal", [Image.open(ASSETS / "trees" / f"{n}_far_normal.png").convert("RGB") for n in TREES], across=3)
    return arrays


def keep_rooms():
    """Store the rooms from blender/shops.py in the repository, a fifth of the size. The distances in the alpha channel stay exact."""
    SHOPS.mkdir(exist_ok=True)
    (SHOPS / ".gdignore").touch()
    for r in ROOMS:
        Image.open(WORK / "shops" / f"{r}.png").convert("RGBA").save(SHOPS / f"{r}.webp", quality=93, alpha_quality=100, exact=True, method=6)


def main(jobs):
    OUT.mkdir(parents=True, exist_ok=True)
    if "ground" in jobs:
        colour, nra = surface_layers(GROUND, 2048)
        write_sheet("ground_color", colour)
        write_sheet("ground_nra", nra)
    if "walls" in jobs:
        colour, nra = surface_layers(WALLS, 1024)
        write_sheet("wall_color", colour)
        write_sheet("wall_nra", nra)
        linear = [((np.asarray(c.resize((64, 64))) / 255.0) ** 2.2).reshape(-1, 3).mean(0) for c in colour]
        info = [[*np.round(m, 4).tolist(), size] for m, size in zip(linear, METRES, strict=True)]
        (GAME / "world" / "layers.json").write_text(json.dumps(info))
    if "signs" in jobs:
        pages = sorted((GAME / "world" / "signs").glob("page_*.jpg"))
        pages += sorted((GAME / "world" / "signs").glob("ads_*.jpg"))    # drawn by labels.py; the game expects them last
        write_sheet("signs", [Image.open(p).convert("RGB") for p in pages], hq=False)     # half the memory, and flat colours hide it
    if "new_rooms" in jobs:
        keep_rooms()
    if "rooms" in jobs:                       # colour, and in alpha the distance behind the opening
        write_sheet("rooms", [Image.open(SHOPS / f"{r}.webp").convert("RGBA") for r in ROOMS])
    if "trees" in jobs:
        write_arrays(GAME / "world" / "trees.bin", pack_trees())


if __name__ == "__main__":
    main(sys.argv[1:] or ["ground", "walls", "signs", "rooms", "trees"])
