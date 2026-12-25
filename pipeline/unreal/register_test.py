"""Tests of register.py and register_points.py. Run: uv run python unreal/register_test.py"""
import sys
import unittest
from pathlib import Path

import numpy as np
import shapely
from scipy import ndimage as ndi

sys.path.insert(0, str(Path(__file__).resolve().parent))
import register
import register_points as rp


class Measuring(unittest.TestCase):
    def scene(self, east, south):
        """A map of houses, and a picture of the same houses that lies `east` and `south` of it."""
        rng = np.random.default_rng(4)
        spots = rng.uniform(-480, 480, (400, 2))
        paint = lambda dx, dz, half: ndi.gaussian_filter(rp.paint(shapely.STRtree([shapely.box(x + dx - 7, z + dz - 5, x + dx + 7, z + dz + 5) for x, z in spots]), 0, 0, half), 2.5)
        seen = paint(east, south, rp.HALF)
        return paint(0, 0, rp.HALF + rp.REACH), seen + rng.normal(0, 0.05, seen.shape)

    def test_a_known_shift_is_found_with_the_right_sign(self):
        """Would catch east and west or north and south the wrong way round, and a grid that starts in the wrong place."""
        for east, south in ((0, 0), (8, 0), (0, -12), (-5, 17)):
            found = rp.best_shift(*self.scene(east, south))
            self.assertAlmostEqual(found[0], east, delta=1.1)
            self.assertAlmostEqual(found[1], south, delta=1.1)
            self.assertGreater(found[2], 0.7)

    def test_a_picture_without_the_houses_agrees_badly(self):
        """The number that tells a good measurement from a guess must be low when there is nothing to find."""
        model, _ = self.scene(0, 0)
        noise = ndi.gaussian_filter(np.random.default_rng(1).normal(size=(int(rp.HALF), int(rp.HALF))), 2.5)
        self.assertLess(rp.best_shift(model, noise)[2], 0.2)


class Listing(unittest.TestCase):
    good = dict(kind="road", **{"class": "B"}, count=1, source="OpenStreetMap", date="2026-12-23", licence="ODbL-1.0", credit="x")

    def test_a_good_row_passes(self):
        self.assertEqual(register.problems([self.good]), [])

    def test_bad_rows_are_named(self):
        """The register must not let a forbidden licence, a missing date, or our own invention as class A slip through."""
        for change, word in ((dict(licence="CC BY-SA 4.0"), "not allowed"), (dict(licence="CC BY-NC 4.0"), "not allowed"), (dict(date=None), "no date"), ({"class": "E"}, "class E"),
                             (dict(source="made for Orbit"), "never class B")):
            found = register.problems([self.good | change])
            self.assertTrue(found and word in found[0], (change, found))


if __name__ == "__main__":
    unittest.main()
