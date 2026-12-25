"""Where road name boards, town boards and direction boards could stand.

The road graph gives the junctions, so the places are worked out (class C): no survey says that a board stands there. Sri Lanka drives on
the left, so each board stands on the left of the driver it speaks to and faces that driver.
"""
import json
import math
import struct
import sys
import zlib
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from config import ROOT
from storefront_words import PLACES
from storefronts import nearest_place

WORLD = ROOT / "unreal" / "Content" / "World"


def read_arrays(path):
    raw = zlib.decompress(path.read_bytes()[4:])
    size = struct.unpack("<I", raw[:4])[0]
    head, body = json.loads(raw[4:4 + size]), raw[4 + size:]
    return {k: np.frombuffer(body, h["type"], count=int(np.prod(h["shape"])), offset=h["at"]).reshape(h["shape"]) for k, h in head.items()}


def left_of(d):
    """Left of a driver who goes in direction d (x east, z south)."""
    return d[1], -d[0]


def along(points, metres):
    """The point that far along a line, and the direction of travel there."""
    for a, b in zip(points[:-1], points[1:]):
        step = math.dist(a, b)
        if step > 0 and metres <= step:
            d = ((b[0] - a[0]) / step, (b[1] - a[1]) / step)
            return (a[0] + d[0] * metres, a[1] + d[1] * metres), d
        metres -= step
    return None


def stand(board, p, travel, side, bottom, why):
    left = left_of(travel)
    return dict(board=board, at=[round(p[0] + left[0] * side, 2), round(p[1] + left[1] * side, 2)], facing=[round(-travel[0], 4), round(-travel[1], 4)], bottom=bottom, why=why)


def load():
    g, world = read_arrays(WORLD / "graph.bin"), json.loads((WORLD / "world.json").read_text())
    pts, edges = g["pts"], []
    for k, (a, b, start, count, rank, _, name, elevated) in enumerate(g["edges"].tolist()):
        if not elevated:
            edges.append(dict(a=a, b=b, rank=rank, name=world["roads"][name], half=float(g["shape"][k][0]) / 2, line=[(float(p[0]), float(p[2])) for p in pts[start:start + count]]))
    spots = [(n["name"].split(",")[0].replace(" Junction", ""), n["x"], n["z"]) for n in world["landmarks"]]
    spots = [("Piliyandala" if n.startswith("Piliyandala") else n, x, z) for n, x, z in spots if n.startswith("Piliyandala") or n in PLACES]
    return edges, spots


def boards(known):
    """known: the ids of the boards that were drawn."""
    edges, spots = load()
    ends = {}                                                  # junction -> [(edge, its line seen from the junction)]
    for e in edges:
        ends.setdefault(e["a"], []).append((e, e["line"]))
        ends.setdefault(e["b"], []).append((e, e["line"][::-1]))
    out, used = [], {}

    def far_from_same(board, p, metres):
        if any(math.dist(p, q) < metres for q in used.get(board, [])):
            return False
        used.setdefault(board, []).append(p)
        return True

    for here in ends.values():                                 # a road's name where it leaves a road that is at least as important
        for e, line in here:
            others = [o for o, _ in here if o["name"] != e["name"] and o["rank"] >= e["rank"]]
            board = f"road/{e['name']}"
            if e["name"] and others and board in known:
                spot = along(line, max(o["half"] for o in others) + 1.6)
                if spot and far_from_same(board, spot[0], 150):
                    into = (-spot[1][0], -spot[1][1])
                    out.append(stand(board, spot[0], into, e["half"] + 0.7, 1.7, "road name"))
                    out[-1]["facing"] = [round(into[0], 4), round(into[1], 4)]     # read from the road one comes from
    for e in edges:                                            # a town's name where its area begins on a larger road
        if e["rank"] < 3:
            continue
        names = [nearest_place(*p, spots) for p in e["line"]]
        for i in range(1, len(names)):
            if names[i] != names[i - 1]:
                a, b = e["line"][i - 1], e["line"][i]
                step = math.dist(a, b)
                if step == 0:
                    continue
                d = ((b[0] - a[0]) / step, (b[1] - a[1]) / step)
                for town, travel in ((names[i], d), (names[i - 1], (-d[0], -d[1]))):
                    if f"town/{town}" in known and far_from_same(f"town/{town}", b, 250):
                        out.append(stand(f"town/{town}", b, travel, e["half"] + 1.3, 1.9, "town"))
    done = []
    for here in ends.values():                                 # the way to other towns, before junctions of larger roads
        roads = [(e, line) for e, line in here if e["rank"] >= 3 and along(line, 40)]
        if len(roads) < 3 or any(math.dist(roads[0][1][0], q) < 130 for q in done):
            continue
        node = roads[0][1][0]
        done.append(node)
        for e, line in roads:
            p, away = along(line, 38)
            travel, stack = (-away[0], -away[1]), {}
            for o, exit_line in roads:
                if o is e:
                    continue
                way = along(exit_line, 38)[1]
                turn = math.degrees(math.atan2(travel[0] * way[1] - travel[1] * way[0], travel[0] * way[0] + travel[1] * way[1]))      # to the right when positive: z points south
                if not 30 < abs(turn) < 150:
                    continue
                ahead = [(math.dist(node, (x, z)), n) for n, x, z in spots if 600 < math.dist(node, (x, z)) < 7000
                         and ((x - node[0]) * way[0] + (z - node[1]) * way[1]) / math.dist(node, (x, z)) > 0.80]
                side = "right" if turn > 0 else "left"
                if ahead and side not in stack:
                    stack[side] = f"direction/{min(ahead)[1]}/{side}"
            for n, board in enumerate(b for b in stack.values() if b in known):
                out.append(stand(board, p, travel, e["half"] + 1.3, round(2.1 + 0.66 * n, 2), "direction"))
    return out
