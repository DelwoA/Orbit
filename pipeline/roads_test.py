"""Tests of the road lines and of the network for traffic. Run: uv run python roads_test.py"""
import json
import tempfile
import unittest
from pathlib import Path
from unittest import mock

import numpy as np

import roads as rd


def road(points, nodes, width=4.4, deck=None):
    return rd.Road(id=1, cls="residential", pts=np.array(points, float), nodes=nodes, width=width, speed=28, rank=1, surface=0, oneway=False, name="",
                   bridge=False, deck=None if deck is None else np.array(deck, float))


def flat(x, z):
    return np.zeros_like(x)


def far_from(line, p):
    a, d = line[:-1], np.diff(line, axis=0)
    u = np.clip(((p - a) * d).sum(1) / np.maximum((d ** 2).sum(1), 1e-9), 0, 1)
    return np.hypot(*(a + d * u[:, None] - p).T).min()


class Roads(unittest.TestCase):
    def test_lights_from_street_photos_stay_out_when_they_are_not_wanted(self):
        x, z = rd.SEEN_LIGHTS[0]
        arms = [road([[x + dx, z + dz], [x, z]], [k, 9]) for k, (dx, dz) in enumerate(((80, 0), (-80, 0), (0, 80), (0, -80)))]
        for arm in arms:
            arm.rank = 3
        _, edges = rd.traffic_graph(arms, flat)
        self.assertEqual(len(rd.traffic_lights(edges, [])[1]), 4)
        self.assertEqual(len(rd.traffic_lights(edges, [], ())[1]), 0)
        self.assertEqual(len(rd.traffic_lights(edges, [(x, z)], ())[1]), 4)

    def test_a_street_that_is_one_way_against_its_line_is_turned_round(self):
        def way(number, oneway):
            return {"id": number, "nodes": [1, 2, 3], "tags": {"highway": "residential", "oneway": oneway},
                    "geometry": [{"lon": 79.92 + 0.001 * i, "lat": 6.80} for i in range(3)]}
        with tempfile.TemporaryDirectory() as folder, mock.patch.object(rd, "RAW", Path(folder)):
            (Path(folder) / "osm_roads.json").write_text(json.dumps({"elements": [way(1, "yes"), way(2, "-1"), way(3, "no")]}))
            along, against, both = rd.load()
        self.assertEqual([along.oneway, against.oneway, both.oneway], [True, True, False])
        self.assertEqual([along.nodes, against.nodes, both.nodes], [[1, 2, 3], [3, 2, 1], [1, 2, 3]])
        self.assertTrue(np.allclose(against.pts, along.pts[::-1]) and np.allclose(both.pts, along.pts))

    def test_a_smooth_line_stays_near_its_corners_and_keeps_its_ends(self):
        for bend in ([60, 60], [110, 20], [2, 6], [120, 0]):                  # a right angle, a gentle bend, a hairpin, straight on
            pts = np.array([[0, 0], [60, 0], bend], float)
            line = rd.smooth_line(pts)
            self.assertTrue(far_from(line, pts[1]) < 2.51)
            self.assertTrue((line[0] == pts[0]).all() and (line[-1] == pts[-1]).all())

    def test_a_lane_that_ends_in_a_bend_reaches_the_painted_road(self):
        # One side of the bend is much longer than the other, so the middle of the cut corner lies metres down the road from the junction.
        for bend in ([[0, 0], [60, 0], [63, 1], [120, 40]], [[0, 0], [60, 0], [60, 9], [90, 40]]):
            main, lane = road(bend, [1, 2, 3, 4]), road([[60, 0], [75, -30]], [2, 5])
            painted, corner = rd.smooth_line(main.pts), main.pts[1]
            nodes, edges = rd.traffic_graph([main, lane], flat)
            self.assertEqual(len(edges), 3)                                              # both halves of the road, and the lane
            ends = {tuple(np.round(e["pts"][k, [0, 2]], 6)) for e in edges for k, n in ((0, e["a"]), (-1, e["b"])) if n == edges[0]["b"]}
            self.assertEqual(len(ends), 1)                                               # the roads meet in one point
            meet = np.array(ends.pop())
            self.assertLess(far_from(painted, meet), 0.05)                               # which lies on the painted road
            self.assertLess(np.hypot(*(meet - corner)), far_from(painted, corner) + 0.05)         # and did not slide along it
            for e in edges[:2]:
                self.assertLess(max(far_from(painted, p) for p in e["pts"][:, [0, 2]]), 0.3)

    def test_roads_that_only_touch_at_their_ends_stay_where_they_are(self):
        a, b = road([[0, 0], [50, 0]], [1, 2]), road([[50, 0], [50, 50]], [2, 3])
        nodes, edges = rd.traffic_graph([a, b], flat)
        self.assertTrue(np.allclose(nodes[edges[0]["b"]], [50, 0, 0]) and edges[0]["b"] == edges[1]["a"])

    def test_a_raised_road_keeps_its_height_and_its_corners(self):
        e = rd.traffic_graph([road([[0, 0], [60, 0], [60, 60]], [1, 2, 3], deck=[0, 7, 7])], flat)[1][0]
        self.assertTrue(e["pts"][0, 1] == 0 and np.isclose(e["pts"][-1, 1], 7))
        self.assertTrue(far_from(e["pts"][:, [0, 2]], np.array([60.0, 0.0])) < 3.1)      # points lie 6 m apart


if __name__ == "__main__":
    unittest.main()
