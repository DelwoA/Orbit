"""Models what stands in the shops one can walk into, and writes what the game must know about it.

  cd pipeline
  export DYLD_FALLBACK_LIBRARY_PATH=/opt/homebrew/lib
  uv run python unreal/inside_sheets.py         the label sheets (after inside_scans.py, which runs in Blender)
  uv run python unreal/inside_build.py [Name ...]     every part, or those whose name contains a word

It writes data/work/unreal/inside/<Name>.glb and inside.json (as street.json: slots and their surfaces), and InsideTable.cpp with the sizes.
The list of parts and its order are in Inside.h. All goods, brands and signs are invented (class D); the 32 scanned objects are from Poly Haven (CC0).
"""
import json
import multiprocessing
import re
import sys
import urllib.request

import numpy as np
from PIL import Image

import inside_floor  # noqa: F401  registers its parts
import inside_small  # noqa: F401
import kit
from inside_mesh import OUT, ROOT, SLOTS, Mesh
from inside_walls import PARTS

CORE = ROOT / "unreal" / "Source" / "OrbitCore"
LAMPS = {"lamp": (1.0, 0.98, 0.94), "lamp_warm": (1.0, 0.78, 0.48), "lamp_green": (0.05, 1.0, 0.30), "screen": (0.45, 0.45, 0.45)}        # as "light" in street.json
PLACES = (OUT / "textures", ROOT / "data" / "work" / "unreal" / "textures", ROOT / "game" / "assets" / "textures")


def fetch(name):
    """A scanned surface from Poly Haven (CC0) that no other part of the game has."""
    ask = lambda url: urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "asset-tool/1.0"}), timeout=120).read()
    to = OUT / "textures" / name
    to.mkdir(parents=True, exist_ok=True)
    for kind, theirs in (("diff", "diff"), ("nor", "nor_gl"), ("arm", "arm")):
        if not (to / f"{kind}.jpg").exists():
            (to / f"{kind}.jpg").write_bytes(ask(f"https://dl.polyhaven.org/file/ph-assets/Textures/jpg/2k/{name}/{name}_{theirs}_2k.jpg"))


def names():
    """The parts of Inside.h, in their order."""
    text = (CORE / "Public" / "OrbitCore" / "Inside.h").read_text()
    return re.findall(r"^\tX\((\w+)\)", text, re.M)


def make(name):
    fn, k = PARTS[name]
    m = Mesh(name)
    fn(m, k)
    return name, kit.write_glb(OUT / f"{name}.glb", name, m)


def folder(texture):
    return next(p / texture for p in PLACES if (p / texture / "diff.jpg").exists())


def mean_colour(texture):
    c = np.asarray(Image.open(folder(texture) / "diff.jpg").convert("RGB").resize((64, 64), Image.BOX), float) / 255
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4).reshape(-1, 3).mean(0)


def mean_roughness(texture):
    rough = np.asarray(Image.open(folder(texture) / "arm.jpg").convert("RGB").resize((64, 64), Image.BOX), float)[..., 1].mean() / 255
    return round(float(rough), 3)


def slot(name):
    texture, metres, _, tint, colour, rough, metal, vertex = SLOTS[name]
    sheet = bool(texture and texture.startswith("inside_"))
    about = dict(texture=texture, metres=metres, tint=tint, roughness=rough, metalness=metal, vertex=vertex, mapping="own" if sheet else "uv")
    if texture:
        about["folder"] = str(folder(texture).relative_to(ROOT))
        about["mean_roughness"] = mean_roughness(texture)
    about["colour"] = colour or (1.0, 1.0, 1.0)
    if texture and colour:
        about["colour"] = [round(want / have, 3) for want, have in zip(colour, mean_colour(texture))]
    if name in LAMPS:
        about["light"] = LAMPS[name]
    return about


def table(made, order):
    rows = "\n".join("\t{{" + ", ".join(f"{v:.3f}f" for v in made[n]["lo"]) + "}, {" + ", ".join(f"{v:.3f}f" for v in made[n]["hi"]) + "}},   // " + n for n in order)
    return f"""// Made by pipeline/unreal/inside_build.py. Do not edit: run it again.
#include "OrbitCore/Inside.h"

namespace orbit
{{
#define X(name) #name,
const char* const InsideNames[InsideCount] = {{ORBIT_INSIDE_PARTS(X)}};
#undef X

const InsideBounds InsideSizes[InsideCount] = {{
{rows}
}};
}}
"""


def main():
    asked, order = sys.argv[1:], names()
    if set(order) != set(PARTS):
        raise SystemExit(f"Inside.h and the scripts differ: {sorted(set(order) ^ set(PARTS))}")
    fetch(SLOTS["wood"][0])
    listing = OUT / "inside.json"
    made = json.loads(listing.read_text())["parts"] if asked and listing.exists() else {}
    todo = [n for n in order if not asked or any(a.lower() in n.lower() for a in asked)]
    with multiprocessing.get_context("spawn").Pool(4) as pool:
        for name, about in pool.imap_unordered(make, todo):
            made[name] = about
            if asked:
                print(f"{name:22} {about['triangles']:8} {about['lo']} {about['hi']}")
    for old in OUT.glob("*.glb"):
        if old.stem not in order:
            old.unlink()
    used = sorted({s for n in order for s in made[n]["slots"]})
    parts = {n: dict(slots=made[n]["slots"], lo=made[n]["lo"], hi=made[n]["hi"], min=made[n]["lo"], max=made[n]["hi"], triangles=made[n]["triangles"], stretched="") for n in order}
    listing.write_text(json.dumps(dict(parts=parts, slots={s: slot(s) for s in used}), indent=1))
    (CORE / "Private" / "InsideTable.cpp").write_text(table(made, order))
    size = sum((OUT / f"{n}.glb").stat().st_size for n in order)
    print(f"{len(order)} parts, {sum(made[n]['triangles'] for n in order) / 1e6:.2f} million triangles, {size / 1e6:.0f} MB; most: " +
          ", ".join(f"{n} {made[n]['triangles'] // 1000}k" for n in sorted(order, key=lambda n: -made[n]["triangles"])[:8]))


if __name__ == "__main__":
    main()
