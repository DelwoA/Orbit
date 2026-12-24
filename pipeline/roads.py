"""Road network: centrelines, widths, surfaces, expressway heights and the traffic graph."""
import json
from collections import defaultdict
from dataclasses import dataclass, field

import networkx as nx
import numpy as np
import shapely

from config import RAW, to_local

# class: (carriageway width in metres, speed in km/h, rank for signs and shops)
CLASSES = {
    "motorway": (11.0, 100, 6), "motorway_link": (6.5, 50, 5), "trunk": (10.0, 60, 5),
    "primary": (9.6, 55, 5), "primary_link": (5.5, 35, 4), "secondary": (8.6, 50, 4), "secondary_link": (5.5, 30, 3),
    "tertiary": (6.8, 45, 3), "tertiary_link": (5.0, 30, 3), "unclassified": (5.4, 40, 2),
    "residential": (4.4, 28, 1), "living_street": (3.4, 20, 1), "service": (3.8, 20, 1),
    "track": (2.8, 15, 0), "pedestrian": (3.0, 8, 0), "footway": (1.6, 5, 0), "path": (1.4, 5, 0), "steps": (1.6, 5, 0),
}
ASPHALT, CONCRETE, GRAVEL = 0, 1, 2
DECK_HEIGHT = 7.2


@dataclass
class Road:
    id: int
    cls: str
    pts: np.ndarray                     # (n, 2) world x, z
    nodes: list
    width: float
    speed: float
    rank: int
    surface: int
    oneway: bool
    name: str
    bridge: bool
    deck: np.ndarray | None = None      # height above ground per point, expressway only
    line: object = field(default=None, repr=False)

    @property
    def elevated(self):
        return self.deck is not None

    @property
    def drivable(self):
        return self.cls not in ("footway", "path", "steps", "pedestrian", "track")


def surface_of(tags, cls, way_id):
    s = tags.get("surface")
    if s in ("concrete", "paving_stones", "concrete:plates"):
        return CONCRETE
    if s in ("gravel", "unpaved", "dirt", "ground", "compacted"):
        return GRAVEL
    if s or cls not in ("residential", "living_street", "service", "track", "path", "footway"):
        return ASPHALT
    if cls in ("track", "path"):
        return GRAVEL
    # Untagged lanes: mostly carpeted, some concrete, a few still gravel.
    roll = (way_id * 2654435761 % 2**32) / 2**32
    return ASPHALT if roll < 0.62 else CONCRETE if roll < 0.86 else GRAVEL


def load():
    ways = json.load(open(RAW / "osm_roads.json"))["elements"]
    roads = []
    for w in ways:
        t, cls = w["tags"], w["tags"]["highway"]
        if cls not in CLASSES or t.get("area") == "yes":
            continue
        width, speed, rank = CLASSES[cls]
        oneway = t.get("oneway") in ("yes", "1", "true") or t.get("junction") == "roundabout"
        if oneway and cls in ("primary", "secondary", "trunk"):
            width = 7.4
        x, z = to_local([p["lon"] for p in w["geometry"]], [p["lat"] for p in w["geometry"]])
        pts = np.column_stack([x, z])
        keep = np.r_[True, np.hypot(*np.diff(pts, axis=0).T) > 0.05]
        nodes = [n for n, k in zip(w["nodes"], keep) if k]
        if keep.sum() < 2:
            continue
        roads.append(Road(w["id"], cls, pts[keep], nodes, width, speed, rank, surface_of(t, cls, w["id"]), oneway,
                          t.get("name:en") or t.get("name") or "", t.get("bridge") not in (None, "no")))
    set_deck_heights(roads)
    for r in roads:
        r.line = shapely.LineString(r.pts)
    return roads


def set_deck_heights(roads):
    """The expressway runs on a viaduct; its links ramp down to the ground roads."""
    fixed, links = {}, nx.Graph()
    ground_nodes = {n for r in roads if not r.cls.startswith("motorway") for n in r.nodes}
    for r in roads:
        if r.cls == "motorway":
            fixed.update({n: DECK_HEIGHT for n in r.nodes})
    for r in roads:
        if r.cls == "motorway_link":
            seg = np.hypot(*np.diff(r.pts, axis=0).T)
            for a, b, d in zip(r.nodes, r.nodes[1:], seg):
                links.add_edge(a, b, length=max(float(d), 0.1))
    for n in links:
        if n in ground_nodes and n not in fixed:
            fixed[n] = 0.0
    heights = dict(fixed)
    for comp in nx.connected_components(links):
        anchors = [n for n in comp if n in fixed]
        dist = {a: nx.single_source_dijkstra_path_length(links, a, weight="length") for a in anchors}
        for n in comp:
            if n in fixed:
                continue
            w = {a: 1 / max(dist[a].get(n, 1e9), 0.1) ** 1.5 for a in anchors}
            heights[n] = sum(w[a] * fixed[a] for a in anchors) / sum(w.values()) if w else 0.0
    for r in roads:
        if r.cls.startswith("motorway"):
            r.deck = np.array([heights[n] for n in r.nodes])


def resample(pts, step, extra=None):
    """Points along a polyline every `step` metres, with unit tangents and distance."""
    d = np.r_[0, np.cumsum(np.hypot(*np.diff(pts, axis=0).T))]
    n = max(int(round(d[-1] / step)), 1)
    s = np.linspace(0, d[-1], n + 1)
    x, z = np.interp(s, d, pts[:, 0]), np.interp(s, d, pts[:, 1])
    p = np.column_stack([x, z])
    t = np.gradient(p, axis=0) if len(p) > 2 else np.repeat(np.diff(p, axis=0), len(p), 0)
    t /= np.maximum(np.hypot(*t.T), 1e-6)[:, None]
    if extra is None:
        return p, t, s
    return p, t, s, np.interp(s, d, extra)


def smooth_line(pts, step=3.0):
    """Round off corners of a surveyed centreline without moving its ends (Chaikin, twice)."""
    for _ in range(2):
        if len(pts) < 3:
            break
        q = pts[:-1] * 0.75 + pts[1:] * 0.25
        r = pts[:-1] * 0.25 + pts[1:] * 0.75
        mid = np.empty((2 * len(q), 2))
        mid[0::2], mid[1::2] = q, r
        pts = np.vstack([pts[:1], mid[1:-1], pts[-1:]])
    return pts


def traffic_graph(roads, ground):
    """Split drivable roads at junctions. Returns node positions and directed-capable edges."""
    use = defaultdict(int)
    for r in roads:
        if r.drivable:
            for k, n in enumerate(r.nodes):
                use[n] += 1 if 0 < k < len(r.nodes) - 1 else 2
    ends = defaultdict(int)
    for r in roads:
        if r.drivable:
            ends[r.nodes[0]] += 1
            ends[r.nodes[-1]] += 1
    nodes, index, edges = [], {}, []

    def node_id(n, p):
        if n not in index:
            index[n] = len(nodes)
            nodes.append(p)
        return index[n]

    for r in roads:
        if not r.drivable:
            continue
        start = 0
        for k in range(1, len(r.nodes)):
            last = k == len(r.nodes) - 1
            if not last and use[r.nodes[k]] < 2:
                continue
            pts = r.pts[start:k + 1]
            length = np.hypot(*np.diff(pts, axis=0).T).sum()
            if length > 0.5:
                if r.deck is None:
                    p, _, _ = resample(smooth_line(pts), 6.0)
                    y = ground(p[:, 0], p[:, 1])
                else:
                    p, _, _, deck = resample(pts, 6.0, r.deck[start:k + 1])
                    y = ground(p[:, 0], p[:, 1]) + deck
                xyz = np.column_stack([p[:, 0], y, p[:, 1]])
                a, b = node_id(r.nodes[start], xyz[0]), node_id(r.nodes[k], xyz[-1])
                edges.append(dict(a=a, b=b, pts=xyz, width=r.width, speed=r.speed, rank=r.rank, oneway=r.oneway,
                                  name=r.name, elevated=r.elevated))
            start = k
    return np.array(nodes), edges


SEEN_LIGHTS = [(-2350.0, -583.0)]          # the junction in the middle of Piliyandala: on the street photos, not yet on the map
JUNCTION = 17.0                            # metres from the middle of a junction within which its crossing lanes lie


def traffic_lights(edges, points):
    """Lights at junctions. `points` are the mapped lights (x, z).

    Returns for every edge (phase forwards, stop line forwards, phase backwards, stop line backwards), where the phase is 0 without a
    light and 1 + turn + 2 * junction otherwise and the stop line is in metres before the end, and one row for every light:
    (x, y, z, direction of travel, width of the road, turn, seconds the junction is ahead).
    """
    middles = []
    for p in [np.array(q) for q in SEEN_LIGHTS] + [np.asarray(q, float) for q in points]:
        near = [m for m in middles if np.hypot(*(np.mean(m, 0) - p)) < 40]
        near[0].append(p) if near else middles.append([p])
    per_edge, rows, count = np.zeros((len(edges), 4), np.float32), [], 0
    for m in middles:
        c = np.mean(m, 0)
        arrive = []
        for k, e in enumerate(edges):
            if e["elevated"] or e["rank"] < 2:
                continue
            for back in (False, True):
                if back and e["oneway"]:
                    continue
                p = e["pts"][::-1] if back else e["pts"]
                far = np.hypot(p[:, 0] - c[0], p[:, 2] - c[1])
                if far[-1] > JUNCTION or far[0] <= JUNCTION:
                    continue
                last = int(np.nonzero(far > JUNCTION)[0][-1])             # the last point outside; the line is where the way enters the junction
                u = (far[last] - JUNCTION) / max(far[last] - far[last + 1], 1e-6)
                at = p[last] + (p[last + 1] - p[last]) * u
                rest = np.vstack([at, p[last + 1:]])
                d = p[last + 1] - p[last]
                arrive.append((k, back, at, np.arctan2(d[2], d[0]), float(np.hypot(*np.diff(rest[:, [0, 2]], axis=0).T).sum()), e["width"]))
        if len(arrive) < 3:                                              # lights for people on foot in the middle of a road
            continue
        main = arrive[int(np.argmax([a[5] for a in arrive]))][3]
        for k, back, at, angle, left, width in arrive:
            turn = 0 if abs(np.cos(angle - main)) > 0.7 else 1
            per_edge[k, 2 * back:2 * back + 2] = 1 + turn + 2 * count, left
            rows.append((*at, angle, width, turn, count * 17.0 % 60.0))
        count += 1
    return per_edge, np.array(rows, np.float32).reshape(-1, 7)
