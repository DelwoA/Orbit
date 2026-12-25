"""Draw every board and pack them into pages of 4096 x 4096 for the game.

Usage, from pipeline/:
    export DYLD_FALLBACK_LIBRARY_PATH=/opt/homebrew/lib      (Raqm, which joins Sinhala and Tamil letters)
    uv run python unreal/storefronts.py                      (who is where)
    uv run python unreal/sign_pages.py [--workers 2]         (the pictures; pages that did not change are kept)

Writes data/work/unreal/signs/pages/ and data/work/unreal/signs/signs.json. The format is in docs/storefronts.md.
"""
import argparse
import hashlib
import json
import math
import os
import sys
import time
from multiprocessing import Pool
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sign_boards
import sign_extras
import sign_paint
import sign_streets
from config import ROOT, WORK, to_local

OUT = WORK / "unreal" / "signs"
PAGE, MARGIN, GRID = 4096, 8, 4
TOWER = tuple(float(v) for v in to_local(79.9229672, 6.8013784))
# name, up to this distance from the clock tower, dots per metre of board, side of the surface and normal pages
TIERS = [("tower", 260, 400, 2048), ("town", 900, 256, 2048), ("far", math.inf, 112, 1024)]
BOARD_CODE = ["sign_fonts.py", "sign_paint.py", "sign_boards.py", "sign_pages.py"]      # a change in these draws the shop pages again
EXTRA_CODE = [*BOARD_CODE, "sign_extras.py", "sign_roads.py", "storefront_words.py"]     # and in these the shared ones


def cell(size):
    """Room for one side of a board: the board, a margin on both sides, and up to the next multiple of four."""
    return -(-(size + 2 * MARGIN) // GRID) * GRID


def pack(sizes):
    """Shelves: tallest first, each board on the shelf that wastes the least height. Returns the corner of every board, or None if they do not fit."""
    shelves, top, out = [], 0, [None] * len(sizes)
    for i in sorted(range(len(sizes)), key=lambda i: (-sizes[i][1], -sizes[i][0], i)):
        w, h = cell(sizes[i][0]), cell(sizes[i][1])
        if w > PAGE or h > PAGE:
            raise ValueError(f"a board of {sizes[i]} dots is larger than a page")
        room = [s for s in shelves if s["x"] + w <= PAGE and s["h"] >= h]
        if room:
            shelf = min(room, key=lambda s: (s["h"] - h, s["y"]))
        elif top + h <= PAGE:
            shelf = dict(x=0, y=top, h=h)
            shelves.append(shelf)
            top += h
        else:
            return None
        out[i] = (shelf["x"] + MARGIN, shelf["y"] + MARGIN)
        shelf["x"] += w
    return out


def halve(items, pages):
    """Cut the boards into that many pages of neighbours, along the longer side of the area each time. None when a part does not fit its page."""
    if pages == 1:
        corners = pack([i["size"] for i in items])
        return corners and [list(zip(items, corners))]
    xs, zs = [i["at"][0] for i in items], [i["at"][1] for i in items]
    axis = 0 if max(xs) - min(xs) >= max(zs) - min(zs) else 1
    items = sorted(items, key=lambda i: (i["at"][axis], i["id"]))
    area = [cell(i["size"][0]) * cell(i["size"][1]) for i in items]
    first, run, cut = pages // 2, 0, 0
    while run < sum(area) * first / pages:
        run += area[cut]
        cut += 1
    cut = min(max(cut, 1), len(items) - 1)
    a = halve(items[:cut], first)
    b = a and halve(items[cut:], pages - first)
    return a + b if a and b else None


def split(items):
    """The fewest pages for these boards."""
    pages = max(1, math.ceil(sum(cell(i["size"][0]) * cell(i["size"][1]) for i in items) / PAGE ** 2))
    while pages <= len(items):
        if done := halve(items, pages):
            return done
        pages += 1
    raise RuntimeError("these boards do not fit, one to a page")


def plan(fronts, extras):
    """Every page with its boards, those at the clock tower first."""
    pages = []

    def add(group, items, per_metre, surface, cut_out):
        for part in split(items) if items else []:
            xs, zs = [i["at"][0] for i, _ in part], [i["at"][1] for i, _ in part]
            middle = ((min(xs) + max(xs)) / 2, (min(zs) + max(zs)) / 2)
            pages.append(dict(group=group, per_metre=per_metre, surface=surface, cut_out=cut_out, centre=[round(v, 1) for v in middle],
                              radius=round(max(math.dist(middle, i["at"]) for i, _ in part), 1), items=part))

    near = 0
    for group, far, per_metre, surface in TIERS:
        for cut_out in (False, True):
            here = [dict(id=k, at=f["at"], per_metre=per_metre, size=sign_boards.dots(f["board"], per_metre), board=f["board"]) for k, f in fronts.items()
                    if near <= math.dist(f["at"], TOWER) < far and (f["board"]["type"] == "wall_painting") == cut_out]
            add(group, here, per_metre, surface, cut_out)
        near = far
        if group == "tower":                                   # the shared boards are seen everywhere, so they come next
            for cut_out in (False, True):
                here = [dict(id=e[0], at=(n * 0.001, 0), per_metre=e[3], size=(round(e[1] * e[3]), round(e[2] * e[3])), extra=e) for n, e in enumerate(extras)
                        if sign_extras.is_cut_out(e[0]) == cut_out]
                add("common", here, None, 2048, cut_out)
    for n, page in enumerate(pages):
        page["name"] = f"{n:03d}_{page['group']}{'_cut' if page['cut_out'] else ''}"
        if page["group"] == "common":
            page["centre"], page["radius"] = None, None
    return pages


def code_print(files):
    here = Path(__file__).resolve().parent
    return hashlib.sha256(b"".join((here / f).read_bytes() for f in files)).hexdigest()


def fingerprint(page, code):
    """Changes when a board, the layout, the owner's picture or the drawing code changes."""
    said = [(i["id"], i["size"], at, i.get("board"), i["extra"][:4] + (i["extra"][5],) if "extra" in i else None) for i, at in page["items"]]
    pictures = [(ROOT / i["board"]["picture"]).read_bytes() for i, _ in page["items"] if i.get("board", {}).get("picture")]
    return hashlib.sha256(b"".join([json.dumps([said, page["surface"], page["cut_out"], code], ensure_ascii=False, default=str).encode(), *pictures])).hexdigest()[:20]


def files_of(page):
    n = page["name"]
    return dict(color=f"{n}_color.{'png' if page['cut_out'] else 'jpg'}", surface=f"{n}_surface.png", normal=f"{n}_normal.jpg")


def shrink(a, side):
    k = a.shape[0] // side
    return a.reshape(side, k, side, k, -1).mean((1, 3))


def draw(page):
    """Draw one page and write its three pictures."""
    os.nice(10)
    color = np.full((PAGE, PAGE, 3), 128, np.uint8)
    alpha = np.zeros((PAGE, PAGE), np.uint8)
    surface = np.zeros((PAGE, PAGE, 4), np.uint8)              # roughness, height, light, 255 - wear
    surface[:] = (128, 128, 0, 255)
    normal = np.zeros((PAGE, PAGE, 3), np.float32)
    normal[:] = (0, 0, 1)
    for item, (x, y) in page["items"]:
        pic = sign_extras.draw(item["extra"]) if "extra" in item else sign_boards.render(item["board"], item["id"], item["per_metre"], ROOT)
        w, h = item["size"]
        if pic["rough"].shape != (h, w):
            raise RuntimeError(f"{item['id']} came out as {pic['rough'].shape[::-1]}, not {(w, h)}")
        there = (slice(y - MARGIN, y + h + MARGIN), slice(x - MARGIN, x + w + MARGIN))
        around = ((MARGIN, MARGIN), (MARGIN, MARGIN))
        color[there] = np.pad(pic["color"], (*around, (0, 0)), "edge")
        if page["cut_out"]:
            alpha[there] = np.pad(pic["alpha"] if pic["alpha"] is not None else np.full((h, w), 255, np.uint8), around)
        tall = np.clip(pic["height"] * 4 + 128, 0, 255).astype(np.uint8)
        surface[there] = np.pad(np.dstack([pic["rough"], tall, pic["light"], 255 - pic["wear"]]), (*around, (0, 0)), "edge")
        dy, dx = np.gradient(pic["height"] / 1000 * item["per_metre"])
        n = np.dstack([-dx, -dy, np.ones_like(dx)])            # green points down the picture, as Unreal wants it
        normal[there] = np.pad(n / np.linalg.norm(n, axis=2, keepdims=True), (*around, (0, 0)), "edge")
    files, side, folder = files_of(page), page["surface"], OUT / "pages"
    if page["cut_out"]:
        Image.fromarray(np.dstack([color, alpha])).save(folder / files["color"], compress_level=6)
    else:
        Image.fromarray(color).save(folder / files["color"], quality=90, subsampling=0)
    Image.fromarray((shrink(surface, side) + 0.5).astype(np.uint8)).save(folder / files["surface"], compress_level=6)
    small = shrink(normal, side)
    small /= np.linalg.norm(small, axis=2, keepdims=True)
    Image.fromarray(((small * 0.5 + 0.5) * 255 + 0.5).astype(np.uint8)).save(folder / files["normal"], quality=92, subsampling=0)
    return page["name"]


def pools_of(extras):
    """Shops ask for "poster" or "hanging/bakery" and take pool[pick % length]."""
    pools = {}
    for name, *_ in extras:
        parts = name.split("/")
        pool = {"brand": "brand", "poster": "poster", "sticker": "sticker", "hoarding": "hoarding", "bus": "bus", "town": "town", "direction": "direction", "road": "road"}.get(parts[0], "/".join(parts[:2]))
        pools.setdefault(pool, []).append(name)
    return pools


def missing_pools(fronts, pools, led):
    return sorted({e["pool"] for f in fronts.values() for e in f["extras"]} - set(pools) - set(led))


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--workers", type=int, default=2)
    p.add_argument("--only", help="draw only pages whose name contains this, to try something")
    a = p.parse_args()
    sign_paint.need_shaping()
    began = time.time()
    whole = json.loads((OUT / "storefronts.json").read_text())
    fronts = whole["storefronts"]
    hours = {e["pool"] for f in fronts.values() for e in f["extras"] if e["pool"].startswith("hours/")}
    extras, led = sign_extras.everything(hours), sign_extras.led_texts()
    pools = pools_of(extras)
    if missing := missing_pools(fronts, pools, led):
        raise SystemExit(f"shops ask for boards that nobody draws: {missing}")
    pages, board_code, extra_code = plan(fronts, extras), code_print(BOARD_CODE), code_print(EXTRA_CODE)
    (OUT / "pages").mkdir(parents=True, exist_ok=True)
    seen_at = OUT / "pages" / "made.json"
    seen = json.loads(seen_at.read_text()) if seen_at.exists() else {}
    todo = []
    for page in pages:
        page["print"] = fingerprint(page, extra_code if page["group"] == "common" else board_code)
        if (seen.get(page["name"]) != page["print"] or not all((OUT / "pages" / f).exists() for f in files_of(page).values())) and (not a.only or a.only in page["name"]):
            todo.append(page)
    print(f"{len(pages)} pages, {len(todo)} to draw", flush=True)
    prints = {page["name"]: page["print"] for page in pages}
    with Pool(a.workers, maxtasksperchild=6) as pool:
        for n, name in enumerate(pool.imap_unordered(draw, todo), 1):
            seen[name] = prints[name]
            seen_at.write_text(json.dumps(seen, indent=0))
            print(f"{n}/{len(todo)} {name} {time.time() - began:.0f} s", flush=True)
    if a.only:
        return
    wanted = {f for page in pages for f in files_of(page).values()} | {"made.json"}
    for f in (OUT / "pages").iterdir():                        # this folder holds only what this script wrote
        if f.name not in wanted:
            f.unlink()
    boards = {}
    for n, page in enumerate(pages):
        for item, (x, y) in page["items"]:
            w, h = item["size"]
            if "extra" in item:
                boards[item["id"]] = dict(page=n, rect=[x, y, w, h], w=item["extra"][1], h=item["extra"][2], type=item["id"].split("/")[0], light="inside" if item["id"].startswith("hanging/") else "none")
            else:
                light = fronts[item["id"]]["light"]["board"]
                boards[item["id"]] = dict(page=n, rect=[x, y, w, h], w=item["board"]["w"], h=item["board"]["h"], type=item["board"]["type"], light=light)
    size = sum((OUT / "pages" / f).stat().st_size for page in pages for f in files_of(page).values())
    out = dict(format=1, made=time.strftime("%Y-%m-%d"), page_size=PAGE, margin=MARGIN, clock_tower=[round(v, 1) for v in TOWER], megabytes=round(size / 1e6),
               surface="red roughness, green height (128 is the face, 4 steps a millimetre), blue light at night, alpha 255 minus wear", normal="tangent space, green points down the picture (DirectX, as Unreal)",
               pages=[dict(name=q["name"], group=q["group"], cut_out=q["cut_out"], centre=q["centre"], radius=q["radius"], dots_per_metre=q["per_metre"], boards=len(q["items"]), files=files_of(q)) for q in pages],
               pools=pools, led=led, streets=sign_streets.boards(set(boards)), boards=boards)
    text = json.dumps({k: v for k, v in out.items() if k != "boards"}, ensure_ascii=False, separators=(",", ":"))[:-1] + ',"boards":{\n'
    text += ",\n".join(f"{json.dumps(k, ensure_ascii=False)}:{json.dumps(v, separators=(',', ':'))}" for k, v in boards.items()) + "\n}}\n"
    (OUT / "signs.json").write_text(text)
    print(f"{len(boards)} boards on {len(pages)} pages, {size / 1e6:.0f} MB, {time.time() - began:.0f} s")


if __name__ == "__main__":
    main()
