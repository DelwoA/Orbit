"""The plants for Unreal: palms, trees, shrubs, weeds, grass and what lies under them.

Run from pipeline/:  uv run python unreal/trees.py [words]     only plants whose name holds one of the words are made again

Writes data/work/unreal/trees/<Name>.glb for every name in Trees.h, trees.json, the pictures in trees/textures, and TreesTable.cpp with the
size and reach of each model. The models are written straight from numbers. Blender only draws the pictures (trees_preview.py).

Leaves are cut out as triangles, so nothing here needs a mask. A tree with a light version writes that one too: <Name>Far.
"""
import json
import re
import sys
import urllib.request
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import trees_leaf  # noqa: E402
from trees_mesh import PLANTS, Plant, write_glb  # noqa: E402
import trees_broad  # noqa: E402, F401
import trees_palms  # noqa: E402, F401
import trees_small  # noqa: E402, F401

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "data" / "work" / "unreal" / "trees"
TEXTURES = OUT / "textures"
CORE = ROOT / "unreal" / "Source" / "OrbitCore"

# slot: texture, metres per repeat, tinted by the instance, colour (None: as the picture is), roughness, two sided, light that shines through, what it is
SLOTS = {
    "leaf": ("leaves", 1, True, None, 0.52, True, 0.38, "leaves, petals and blades of grass, cut out as triangles: opaque, no mask"),
    "stem": ("leaves", 1, False, None, 0.58, False, 0, "green stalks, ribs, false trunks of bananas, bamboo"),
    "fruit": ("leaves", 1, False, None, 0.42, False, 0, "nuts, fruit, buds"),
    "pot": ("leaves", 1, True, None, 0.75, False, 0, "pots of clay, cement, plastic or tin"),
    "bark_palm": ("palm_tree_bark", 1.3, False, (0.30, 0.265, 0.215), 0.9, False, 0, "coconut"),
    "bark_smooth": ("chinese_hackberry_bark", 1.8, False, (0.235, 0.205, 0.165), 0.88, False, 0, "smooth and grey with pale lichen: jak, ficus, rubber, areca"),
    "bark_cracked": ("trident_maple_bark", 1.8, False, (0.150, 0.115, 0.085), 0.92, False, 0, "mango, rambutan, small garden trees"),
    "bark_rough": ("bark_willow_02", 2.15, False, (0.165, 0.130, 0.100), 0.93, False, 0, "rain tree, mahogany, teak"),
}
ABOUT = dict(
    tint="base colour = texture / mean * colour * instance colour * 2 * vertex colour. Leave out the instance colour where tint is false, and colour where it is absent",
    vertex="COLOR_0: 0.5 is one. Linear numbers, not sRGB",
    metres="metres for one repeat of the texture. The picture `leaves` is an atlas and is not repeated: its UVs go from 0 to 1, v down",
    wind="TEXCOORD_1.x: how far the point moves, from 0 at the foot to 1 at the tip of the outermost leaf. TEXCOORD_1.y: a phase from 0 to 1, the same for one branch or leaf. "
         "Move by about x * x * (gust of 0.10 of the height of the plant) and add a quick flutter of about 0.02 m * x at that phase",
    through="the share of the light that shines through a leaf: for the subsurface colour of a two sided foliage material, which is the base colour made a little yellower",
    wear="0 fresh and green, 1 dry: mix the colour of leaves towards (0.30, 0.22, 0.06) by up to 0.6 * wear, more at their tips",
    light="the light version of a tree, for far away. It is drawn from the distance at which the full one stops",
)


def names_in_header():
    return re.findall(r"^\s*X\((\w+),", (CORE / "Public" / "OrbitCore" / "Trees.h").read_text(), re.M)


def fetch():
    ask = lambda url: urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "asset-tool/1.0"}), timeout=120).read()
    for t in {s[0] for s in SLOTS.values()} - {"leaves"}:
        files, folder = None, TEXTURES / t
        folder.mkdir(parents=True, exist_ok=True)
        for key, short in (("Diffuse", "diff"), ("nor_gl", "nor"), ("arm", "arm")):
            if not (folder / f"{short}.jpg").exists():
                files = files or json.loads(ask(f"https://api.polyhaven.com/files/{t}"))
                (folder / f"{short}.jpg").write_bytes(ask(files[key]["2k"]["jpg"]["url"]))


def mean_of(texture):
    a = np.asarray(Image.open(TEXTURES / texture / "diff.jpg").convert("RGB").resize((256, 256), Image.BOX), float) / 255
    return [round(float(v), 4) for v in np.where(a <= 0.04045, a / 12.92, ((a + 0.055) / 1.055) ** 2.4).mean((0, 1))]


def slot_table():
    out = {}
    for name, (texture, metres, tint, colour, rough, two, through, what) in SLOTS.items():
        s = dict(texture=texture, folder=str((TEXTURES / texture).relative_to(ROOT)), uv="metres", metres=metres, tint=tint, vertex=True, roughness=rough, metalness=0,
                 mean=[1, 1, 1] if texture == "leaves" else mean_of(texture), two_sided=two, through=through, what=what,
                 source="made by trees_leaf.py" if texture == "leaves" else f"https://polyhaven.com/a/{texture} (CC0)")
        if colour:
            s["colour"] = colour
        out[name] = s
    return out


HEIGHTS = 12                                               # rows in the table of how far a plant reaches


def reach_of(plant):
    """How far a plant reaches from its foot below each of 12 equal steps of its height: the rules keep crowns out of houses and off the road."""
    v = np.vstack([p[0] for s in plant.slots.values() for p in s])
    top, r = v[:, 1].max(), np.hypot(v[:, 0], v[:, 2])
    out = [float(np.quantile(r[v[:, 1] <= top * (k + 1) / HEIGHTS], 0.995)) if (v[:, 1] <= top * (k + 1) / HEIGHTS).any() else 0.0 for k in range(HEIGHTS)]
    return [round(a, 3) for a in np.maximum.accumulate(out)]


def model(name):
    fn, facts = PLANTS[name]
    p = Plant(name)
    far = fn(p)
    row = write_glb(OUT / f"{name}.glb", p) | dict(trunk=facts.get("trunk", 0.0), reach=reach_of(p))
    if not facts.get("light"):
        return {name: row}
    row["light"] = f"{name}Far"
    return {name: row, f"{name}Far": write_glb(OUT / f"{name}Far.glb", far) | dict(trunk=0.0, reach=reach_of(far))}


def main():
    words = [w.lower() for w in sys.argv[1:]]
    names = names_in_header()
    made = [n for name, (_, facts) in PLANTS.items() for n in ([name, f"{name}Far"] if facts.get("light") else [name])]
    assert len(set(names)) == len(names), "a name stands twice in Trees.h"
    assert set(names) == set(made), f"only in Trees.h: {set(names) - set(made)}; only here: {set(made) - set(names)}"
    TEXTURES.mkdir(parents=True, exist_ok=True)
    fetch()
    if not words or "leaves" in words or not (TEXTURES / "leaves" / "diff.jpg").exists():
        trees_leaf.paint(TEXTURES / "leaves")
    table = OUT / "trees.json"
    parts = json.loads(table.read_text())["parts"] if table.exists() else {}
    there = lambda n: n in parts and (OUT / f"{n}.glb").exists() and (not PLANTS[n][1].get("light") or f"{n}Far" in parts)
    wanted = [n for n in PLANTS if not (words and there(n)) or any(w in n.lower() for w in words)]
    with ProcessPoolExecutor(3) as pool:
        for rows in pool.map(model, wanted):
            parts |= rows
            for name, r in rows.items():
                print(f"{name:22} {r['triangles']:7} triangles  {r['hi'][1]:5.1f} m high  {r['reach'][-1]:4.1f} m wide  {', '.join(r['slots'])}", flush=True)
    for old in OUT.glob("*.glb"):
        if old.stem not in names:
            old.unlink()
    table.write_text(json.dumps(dict(about=ABOUT, slots=slot_table(), parts={n: parts[n] for n in names}), indent=1))
    rows = "\n".join("\t{%.3ff, %.3ff, %.3ff, {%s}},   // %s" % (parts[n]["hi"][1], max(-parts[n]["lo"][1], 0), parts[n]["trunk"], ", ".join(f"{a:.2f}f" for a in parts[n]["reach"]), n) for n in names)
    (CORE / "Private" / "TreesTable.cpp").write_text(f"""// Made by pipeline/unreal/trees.py. Do not edit: run it again.
#include "OrbitCore/Trees.h"

namespace orbit
{{
const TreeShape TreeShapes[TreeCount] = {{
{rows}
}};
}}
""")
    print(f"{len(names)} parts, {sum(parts[n]['triangles'] for n in names):,} triangles, {sum(f.stat().st_size for f in OUT.glob('*.glb')) / 1e6:.0f} MB")


if __name__ == "__main__":
    main()
