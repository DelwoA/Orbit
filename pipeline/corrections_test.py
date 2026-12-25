"""Tests of the corrections by hand. Run: uv run python corrections_test.py"""
import json
import tempfile
import unittest
from pathlib import Path

import numpy as np

import buildings as bld
import corrections
import roads as rd
from config import to_lonlat
from roads_test import road


def house(x, z, angle=0.0, rank=1):
    return dict(x=x, z=z, angle=angle, rects=[(x, z, 6.0, 4.0)], seed=12345, floors=0, cls=None, area=96.0, side=0, gap=30.0, rank=rank, signs=[], names=[])


class Corrections(unittest.TestCase):
    def written(self, **fields):
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / "one.json").write_text(json.dumps(fields))
            return corrections.read(Path(d))

    def test_a_house_gets_what_somebody_knows_and_keeps_the_rest(self):
        here, other = house(100, 50, 0.7), house(130, 50)
        before = [dict(house(100, 50, 0.7)), dict(house(130, 50))]
        for b in before:
            bld.decide(b, 0, lambda p: 0, lambda u: 0)
        at = [float(v) for v in to_lonlat(103, 52)]                                                     # inside, but not in the middle
        corrections.houses([here, other], self.written(building=at, floors=3, roof="flat", note="from the road"))
        for b in (here, other):
            bld.decide(b, 0, lambda p: 0, lambda u: 0)
        self.assertEqual((here["floors"], here["roof"], here["kind"]), (3, bld.FLAT, before[0]["kind"]))
        self.assertEqual((other["floors"], other["roof"], other["kind"]), tuple(before[1][k] for k in ("floors", "roof", "kind")))

    def test_a_house_that_became_a_shop_gets_units_like_one(self):
        b = house(0, 0)
        corrections.houses([b], self.written(building=[float(v) for v in to_lonlat(0, 0)], kind="shop"))
        bld.decide(b, 0, lambda p: 0, lambda u: 7)
        self.assertEqual((b["kind"], len(b["signs"])), (bld.SHOP, bld.capacity(b)))

    def test_a_road_gets_what_somebody_knows(self):
        r = road([[0, 0], [50, 0]], [1, 2])
        corrections.ways([r], self.written(road=1, width=6.5, surface="gravel", name="Temple Road"))
        self.assertEqual((r.width, r.surface, r.name, r.oneway), (6.5, rd.GRAVEL, "Temple Road", False))

    def test_mistakes_stop_the_run(self):
        for fields in ({"floors": 2}, {"building": [0, 0], "road": 1}, {"road": 1, "floors": 2}, {"building": [0, 0], "floors": 0}, {"building": [0, 0], "roof": "straw"},
                       {"road": 1, "width": 0}, {"building": [0, 0], "wall": "red"}):
            with self.assertRaises(ValueError, msg=str(fields)):
                self.written(**fields)
        with self.assertRaises(ValueError):
            corrections.ways([road([[0, 0], [50, 0]], [1, 2])], self.written(road=2, width=5))
        with self.assertRaises(ValueError):                                                              # in the garden
            corrections.houses([house(0, 0)], self.written(building=[float(v) for v in to_lonlat(0, 8)], floors=2))


if __name__ == "__main__":
    unittest.main()
