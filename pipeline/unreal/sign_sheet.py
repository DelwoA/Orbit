"""A contact sheet of boards, to look at our own work.

Usage: DYLD_FALLBACK_LIBRARY_PATH=/opt/homebrew/lib uv run python unreal/sign_sheet.py out.jpg [--type flex] [--n 24] [--seed 1] [--ppm 200] [--ids a,b]
"""
import argparse
import json
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sign_boards
import sign_paint
from config import ROOT, WORK

if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("out")
    p.add_argument("--type")
    p.add_argument("--n", type=int, default=24)
    p.add_argument("--seed", type=int, default=1)
    p.add_argument("--ppm", type=int, default=200)
    p.add_argument("--columns", type=int, default=3)
    p.add_argument("--ids")
    a = p.parse_args()
    sign_paint.need_shaping()
    fronts = json.loads((WORK / "unreal" / "signs" / "storefronts.json").read_text())["storefronts"]
    ids = a.ids.split(",") if a.ids else random.Random(a.seed).sample([k for k, f in fronts.items() if not a.type or f["board"]["type"] == a.type], a.n)
    pictures = [sign_boards.lit(sign_boards.render(fronts[k]["board"], k, a.ppm, ROOT), per_metre=a.ppm) for k in ids]
    cell_w, cell_h = max(q.width for q in pictures) + 14, max(q.height for q in pictures) + 26
    sheet = Image.new("RGB", (cell_w * a.columns, cell_h * -(-len(pictures) // a.columns)), (96, 98, 96))
    d = ImageDraw.Draw(sheet)
    for i, (k, q) in enumerate(zip(ids, pictures)):
        x, y = (i % a.columns) * cell_w + 7, (i // a.columns) * cell_h + 4
        sheet.paste(q, (x, y))
        d.text((x, y + q.height + 2), f"{k} {fronts[k]['board']['type']} wear {fronts[k]['board']['wear']}", fill="white")
    sheet.save(a.out, quality=90)
    print(sheet.size)
