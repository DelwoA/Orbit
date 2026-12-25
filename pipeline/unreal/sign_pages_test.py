"""Tests of the board pictures and their pages. Run sign_pages.py first, then:
    export DYLD_FALLBACK_LIBRARY_PATH=/opt/homebrew/lib && uv run python unreal/sign_pages_test.py"""
import json
import math
import random
import sys
import unittest
from pathlib import Path

import numpy as np
from PIL import Image, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sign_boards
import sign_extras
import sign_fonts
import sign_pages as sp
import sign_paint
import sign_streets
from config import ROOT

SIGNS = json.loads((sp.OUT / "signs.json").read_text())
FRONTS = json.loads((sp.OUT / "storefronts.json").read_text())["storefronts"]


def clash(rects, gap):
    """The first two rectangles that come closer than `gap`, or None. Sorted by x, so it is quick for thousands."""
    rects = sorted(rects)
    for i, (x, y, w, h) in enumerate(rects):
        for x2, y2, w2, h2 in rects[i + 1:]:
            if x2 >= x + w + gap:
                break
            if y2 < y + h + gap and y < y2 + h2 + gap:
                return (x, y, w, h), (x2, y2, w2, h2)
    return None


class Packing(unittest.TestCase):
    def test_boards_never_touch(self):
        """Two boards nearer than two margins bleed into each other when seen from far away."""
        rng = random.Random(3)
        sizes = [(rng.randrange(20, 1800), rng.randrange(20, 500)) for _ in range(35)]
        corners = sp.pack(sizes)
        self.assertIsNone(clash([(*c, *s) for c, s in zip(corners, sizes)], 2 * sp.MARGIN))
        for (x, y), (w, h) in zip(corners, sizes):
            self.assertTrue(x >= sp.MARGIN and y >= sp.MARGIN and x + w + sp.MARGIN <= sp.PAGE and y + h + sp.MARGIN <= sp.PAGE)

    def test_too_much_for_one_page(self):
        self.assertIsNone(sp.pack([(3000, 3000)] * 2))
        with self.assertRaises(ValueError):
            sp.pack([(5000, 10)])

    def test_neighbours_share_a_page_and_none_is_lost(self):
        items = [dict(id=str(i), at=(i * 10.0, 0.0), size=(1500, 900)) for i in range(40)]
        parts = sp.split(items)
        self.assertEqual(sorted(i["id"] for p in parts for i, _ in p), sorted(i["id"] for i in items))
        spans = sorted((min(i["at"][0] for i, _ in p), max(i["at"][0] for i, _ in p)) for p in parts)
        self.assertTrue(all(a[1] < b[0] for a, b in zip(spans, spans[1:])), spans)


class Letters(unittest.TestCase):
    def test_the_long_o_keeps_its_hook(self):
        """Some fonts draw it like the short one: every hotel (\u0dc4\u0ddd\u0da7\u0dbd\u0dba) would be spelled wrong on its board."""
        for path in sign_fonts.FONTS["sinhala"]:
            font = ImageFont.truetype(sign_fonts.FOLDER / sign_fonts.file_name(path), 60, layout_engine=ImageFont.Layout.RAQM)
            self.assertNotEqual(bytes(font.getmask("\u0dc4\u0ddd")), bytes(font.getmask("\u0dc4\u0ddc")), path)


class Pages(unittest.TestCase):
    def test_every_shop_has_a_board_and_every_extra_exists(self):
        self.assertEqual(set(FRONTS) - set(SIGNS["boards"]), set())
        for f in FRONTS.values():
            for e in f["extras"]:
                self.assertTrue(SIGNS["pools"].get(e["pool"]) or SIGNS["led"].get(e["pool"]), e["pool"])
        for names in SIGNS["pools"].values():
            self.assertTrue(all(n in SIGNS["boards"] for n in names))
        self.assertTrue(all(s["board"] in SIGNS["boards"] for s in SIGNS["streets"]))

    def test_rectangles_lie_apart_inside_their_page(self):
        pages = {}
        for b in SIGNS["boards"].values():
            pages.setdefault(b["page"], []).append(tuple(b["rect"]))
        for n, rects in pages.items():
            self.assertIsNone(clash(rects, 2 * sp.MARGIN), n)
            self.assertTrue(all(x >= 0 and y >= 0 and x + w <= sp.PAGE and y + h <= sp.PAGE for x, y, w, h in rects), n)
            self.assertEqual(len(rects), SIGNS["pages"][n]["boards"])

    def test_the_shape_of_a_board_is_the_shape_of_its_picture(self):
        """Letters would look stretched in the game."""
        for k, b in SIGNS["boards"].items():
            self.assertLess(abs(math.log((b["w"] / b["h"]) / (b["rect"][2] / b["rect"][3]))), 0.04, k)

    def test_the_picture_at_the_rectangle_is_that_board(self):
        """Would catch rows and columns mixed up, or an index that points to the page of another board."""
        for n in (0, len(SIGNS["pages"]) - 3):
            page = SIGNS["pages"][n]
            key = next(k for k, b in SIGNS["boards"].items() if b["page"] == n)
            x, y, w, h = SIGNS["boards"][key]["rect"]
            with Image.open(sp.OUT / "pages" / page["files"]["color"]) as whole:
                self.assertEqual(whole.size, (sp.PAGE, sp.PAGE))
                there = np.asarray(whole.convert("RGB").crop((x, y, x + w, y + h)), float)
            again = sign_boards.render(FRONTS[key]["board"], key, page["dots_per_metre"], ROOT)["color"]
            self.assertLess(np.abs(there - again).mean(), 4, key)

    def test_the_clock_tower_comes_first_and_sharpest(self):
        first = SIGNS["pages"][0]
        self.assertEqual((first["group"], first["dots_per_metre"]), ("tower", 400))
        self.assertLess(SIGNS["megabytes"], 600)


class Words(unittest.TestCase):
    def test_no_plate_or_number_can_be_real(self):
        for i in range(2000):
            self.assertRegex(sign_extras.plate_number(i), r"^[XYZ][A-Z]{2}-\d{4}$")

    def test_every_letter_is_in_its_font(self):
        """A missing letter shows as an empty box on the board."""
        seen = {}
        for f in FRONTS.values():
            for line in f["board"]["lines"]:
                seen.setdefault(sign_paint.script_of(line["text"]), set()).update(line["text"])
        for en, si, ta in sign_extras.road_names().values():
            seen["si"].update(si)
            seen["ta"].update(ta)
        for script, table in (("en", sign_paint.LATIN), ("si", sign_paint.SINHALA), ("ta", sign_paint.TAMIL)):
            letters = {c for c in seen[script] if sign_paint.script_of(c) == script and c.isalpha()}
            for spec in {s for group in table.values() for s in group}:
                font = sign_paint.font(spec, 40)
                empty = bytes(font.getmask("\U0010fffd"))
                missing = [c for c in letters if bytes(font.getmask(c)) == empty]
                self.assertEqual(missing, [], (script, spec))


class Streets(unittest.TestCase):
    def test_boards_stand_on_the_left(self):
        """Sri Lanka drives on the left. Going north (z falls), left is west (x falls)."""
        s = sign_streets.stand("town/Kesbewa", (0, 0), (0, -1), 5, 2, "town")
        self.assertEqual((s["at"], s["facing"]), ([-5, 0], [0, 1]))

    def test_along_a_line(self):
        self.assertEqual(sign_streets.along([(0, 0), (10, 0), (10, 10)], 14), ((10.0, 4.0), (0.0, 1.0)))
        self.assertIsNone(sign_streets.along([(0, 0), (1, 0)], 5))


if __name__ == "__main__":
    unittest.main()
