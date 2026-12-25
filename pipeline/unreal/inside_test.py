"""Tests of the shapes that furnish the shops. Run: uv run python unreal/inside_test.py"""
import sys
import unittest
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import inside_goods
import inside_mesh
import inside_walls
from inside_build import PARTS
from inside_mesh import Mesh


def corners(piece):
    v, f, _, uv, _ = piece
    return [v[f[:, i]] for i in range(3)], [uv[f[:, i]] for i in range(3)]


def outside(piece):
    """How much of a body's surface looks away from its middle, 0 to 1."""
    (a, b, c), _ = corners(piece)
    front = np.cross(b - a, c - a)
    middle = (piece[0].min(0) + piece[0].max(0)) / 2
    away = (front * ((a + b + c) / 3 - middle)).sum(1) > 0
    area = np.linalg.norm(front, axis=1)
    return area[away].sum() / area.sum()


def mirrored(piece):
    """How much of its area shows its picture as in a mirror, in square metres, and the area with a picture."""
    (a, b, c), (ua, ub, uc) = corners(piece)
    p, q = ub - ua, uc - ua
    turn = p[:, 0] * q[:, 1] - p[:, 1] * q[:, 0]
    area = np.linalg.norm(np.cross(b - a, c - a), axis=1) / 2
    return area[turn < -1e-12].sum(), area[np.abs(turn) > 1e-12].sum()


def drawn(draw):
    m = Mesh("test")
    made = draw(m)
    return made[0] if isinstance(made, tuple) else made or m


class Shapes(unittest.TestCase):
    def test_a_body_shows_its_outside(self):
        """Unreal draws only the front of a triangle, so of a body that is inside out one sees the far wall from within."""
        bodies = {
            "ball": lambda m: m.ball("skin", 0.05, (1, 0, 0)),
            "cushion": lambda m: m.cushion("satin", 0, 0, 0, 0.4, 0.6, 0.2),
            "packet": lambda m: inside_mesh.pillow("sachet0", 0.066, 0.010),
            "roll": lambda m: inside_mesh.roll("cloth1", 0.05, 1.0),
            "shirt": lambda m: inside_goods.garment("cloth1", "shirt", 0.1),
            "loaf": lambda m: inside_walls.loaf(0),
        }
        for name, draw in bodies.items():
            pieces = [p for some in drawn(draw).slots.values() for p in some if np.ptp(p[0], 0).min() > 0.004]
            for k, piece in enumerate(pieces if name in ("ball", "packet", "loaf") else sorted(pieces, key=lambda p: -np.prod(np.ptp(p[0], 0)))[:2]):
                with self.subTest(name, piece=k):
                    self.assertGreater(outside(piece), 0.8)

    def test_print_reads_from_left_to_right(self):
        for name, (draw, k) in PARTS.items():
            m = Mesh(name)
            draw(m, k)
            for slot in ("packets", "wares"):
                if m.slots.get(slot):
                    with self.subTest(name, slot=slot):
                        bad, printed = np.sum([mirrored(p) for p in m.slots[slot]], 0)
                        self.assertLessEqual(bad, printed * 0.001)


if __name__ == "__main__":
    unittest.main()
