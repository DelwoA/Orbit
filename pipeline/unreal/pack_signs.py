"""Packs the shops and their boards for the game: unreal/Content/World/signs.bin. Run after storefronts.py and sign_pages.py, from pipeline/:

uv run python unreal/pack_signs.py

The tables (docs/storefronts.md says what the fields mean; the reader is unreal/Source/Orbit/Private/OrbitSigns.cpp):
  boards   a row for each board: page, left, top, right, bottom of its picture (0 to 1), width, height, light
  squares  x, z of a square, its first shop and how many there are; shops lie in the order of the signs of that square
  shops    a row for each shop: board, lower edge, wear, hour when its light goes out, opens, closes, closed on Sunday, closed on poya,
           light of the room, red, green, blue of that light, kind (ShopKind in Inside.h), front, first extra, how many
  extras   a row for each small board: board, along the front, height, out of the wall, turn in radians, how it hangs (EHangs in OrbitSigns.h)
  streets  a row for each board beside a road: board, x, z, yaw, lower edge
"""
import json
import math
import re
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve()
sys.path.insert(0, str(HERE.parents[1]))
from binfile import write_arrays                      # noqa: E402

SIGNS = HERE.parents[2] / "data" / "work" / "unreal" / "signs"
OUT = HERE.parents[2] / "unreal" / "Content" / "World" / "signs.bin"
LIGHTS = ("none", "off", "lamps", "inside", "letters", "halo")
FRONTS = ("open", "glass", "wall", "shutter")
KINDS = HERE.parents[2] / "unreal" / "Source" / "OrbitCore" / "Private" / "Inside.cpp"
# How the small boards hang; all others hang on the wall.
HANGS = {"a_frame": 1, "pole_board": 1, "window_lettering": 2, "poster": 3, "sticker": 3, "hours_card": 3}
# These have no picture of their own, or need a place that only the game knows: a running text, a pole.
LEFT_OUT = {"led_text"}


def linear(colour):
    """#rrggbb to three numbers that light can be counted with."""
    c = np.array([int(colour[k:k + 2], 16) for k in (1, 3, 5)]) / 255
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def kinds():
    """The kinds of shop the game can furnish, in the order of its numbers."""
    return re.findall(r'"(\w+)"', re.search(r"ShopKindNames\[ShopKindCount\] = \{(.*?)\};", KINDS.read_text(), re.S)[1])


def pack(signs, fronts, chunks, rooms):
    size = signs["page_size"]
    number = {name: k for k, name in enumerate(signs["boards"])}
    boards = np.array([(b["page"], b["rect"][0] / size, b["rect"][1] / size, (b["rect"][0] + b["rect"][2]) / size, (b["rect"][1] + b["rect"][3]) / size,
                        b["w"], b["h"], LIGHTS.index(b["light"])) for b in signs["boards"].values()], np.float32)
    squares, shops, extras = [], [], []
    for key, ids in chunks.items():
        x, z = key.split("_")
        squares.append((int(x), int(z), len(shops), len(ids)))
        for name in ids:
            s = fronts[name]
            first = len(extras)
            for e in s["extras"]:
                if e["kind"] in LEFT_OUT:
                    continue
                pool = signs["pools"][e["pool"]]
                extras.append((number[pool[e["pick"] % len(pool)]], e["u"], e["y"], e["out"], math.radians(e["turn"]), HANGS.get(e["kind"], 0)))
            light, hours = s["light"], s["hours"] or (0, 0)
            shops.append((number[name], s["board"]["bottom"], s["board"]["wear"], light.get("board_until") or 0, *hours, "sunday" in s["closed"], "poya" in s["closed"],
                          light.get("room") or 0, *linear(light.get("room_colour") or "#ffffff"), rooms.index(s["room"]), FRONTS.index(s["front"]), first, len(extras) - first))
    streets = [(number[s["board"]], *s["at"], math.atan2(-s["facing"][0], s["facing"][1]), s["bottom"]) for s in signs["streets"]]
    return dict(boards=boards, squares=np.array(squares, np.int32), shops=np.array(shops, np.float32), extras=np.array(extras, np.float32), streets=np.array(streets, np.float32))


if __name__ == "__main__":
    load = lambda name: json.loads((SIGNS / name).read_text())
    tables = pack(load("signs.json"), load("storefronts.json")["storefronts"], load("chunks.json"), kinds())
    write_arrays(OUT, tables)
    print({k: v.shape for k, v in tables.items()}, OUT.stat().st_size // 1024, "KB")
