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
        against = t.get("oneway") in ("-1", "reverse")                 # one way, against the order of its points
        oneway = against or t.get("oneway") in ("yes", "1", "true") or t.get("junction") == "roundabout"
        if oneway and cls in ("primary", "secondary", "trunk"):
            width = 7.4
        order = slice(None, None, -1 if against else 1)
        line, ids = w["geometry"][order], w["nodes"][order]
        x, z = to_local([p["lon"] for p in line], [p["lat"] for p in line])
        pts = np.column_stack([x, z])
        keep = np.r_[True, np.hypot(*np.diff(pts, axis=0).T) > 0.05]
        nodes = [n for n, k in zip(ids, keep) if k]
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


def smooth_line(pts):
    """Round off corners of a surveyed centreline without moving its ends (Chaikin, twice). More columns than x and z are carried along.

    The new line passes a corner at most 2.5 m away, or a lane that ends there would no longer reach the road.
    """
    for most in (2.5, 0.8):
        if len(pts) < 3:
            break
        d = np.diff(pts[:, :2], axis=0)
        length = np.maximum(np.hypot(*d.T), 1e-6)
        along = d / length[:, None]
        half_turn = np.sqrt(np.clip((1 - (along[:-1] * along[1:]).sum(1)) / 2, 0, 1))        # the sine of half the angle at each corner
        cut = np.r_[0, most / np.maximum(half_turn, 1e-3), 0]
        q = pts[:-1] + (pts[1:] - pts[:-1]) * np.minimum(cut[:-1] / length, 0.25)[:, None]
        r = pts[1:] - (pts[1:] - pts[:-1]) * np.minimum(cut[1:] / length, 0.25)[:, None]
        mid = np.empty((2 * len(q), pts.shape[1]))
        mid[0::2], mid[1::2] = q, r
        pts = np.vstack([pts[:1], mid[1:-1], pts[-1:]])
    return pts


def traffic_graph(roads, ground):
    """Split drivable roads at junctions. Returns node positions and directed-capable edges.

    The ground shows each road as one smooth line, so that line is what gets split. Where a road bends in the middle of a junction, the smooth
    line cuts the corner; the junction moves there too, and the roads that end at it are led to that place.
    """
    use = defaultdict(int)
    for r in roads:
        if r.drivable:
            for k, n in enumerate(r.nodes):
                use[n] += 1 if 0 < k < len(r.nodes) - 1 else 2
    lines, through = [], defaultdict(list)
    for r in roads:
        if not r.drivable:
            continue
        rows = np.column_stack([r.pts, np.arange(len(r.pts)), np.zeros(len(r.pts)) if r.deck is None else r.deck])       # x, z, which node, deck
        if r.deck is None:
            rows = smooth_line(rows)
        cuts = {0: rows[0], len(r.nodes) - 1: rows[-1]}
        for k in range(1, len(r.nodes) - 1):
            if use[r.nodes[k]] > 1:
                cuts[k] = beside_corner(rows, k, r.pts[k]) if r.deck is None else rows[k]
                through[r.nodes[k]].append(cuts[k][:2])
        lines.append((r, rows, cuts))
    middle = {n: np.mean(at, 0) for n, at in through.items()}
    nodes, index, edges = [], {}, []

    def node_id(n, p):
        if n not in index:
            index[n] = len(nodes)
            nodes.append(p)
        return index[n]

    for r, rows, cuts in lines:
        start = 0
        for k in sorted(cuts)[1:]:
            length = np.hypot(*np.diff(r.pts[start:k + 1], axis=0).T).sum()
            if length > 0.5:
                part = np.vstack([cuts[start], rows[(rows[:, 2] > cuts[start][2]) & (rows[:, 2] < cuts[k][2])], cuts[k]])
                p, _, s, deck = resample(part[:, :2], 1.0, part[:, 3])
                p = to_junctions(p, s, middle.get(r.nodes[start]), middle.get(r.nodes[k]))
                p, _, _, deck = resample(p, 6.0, deck)
                xyz = np.column_stack([p[:, 0], ground(p[:, 0], p[:, 1]) + deck, p[:, 1]])
                a, b = node_id(r.nodes[start], xyz[0]), node_id(r.nodes[k], xyz[-1])
                edges.append(dict(a=a, b=b, pts=xyz, width=r.width, speed=r.speed, rank=r.rank, oneway=r.oneway,
                                  name=r.name, elevated=r.elevated))
            start = k
    return np.array(nodes), edges


def beside_corner(rows, k, corner):
    """The row of a smoothed line that lies nearest to its old corner `k`."""
    near = rows[(rows[:, 2] > k - 0.5) & (rows[:, 2] < k + 0.5)]
    a, d = near[:-1], np.diff(near, axis=0)
    u = np.clip(((corner - a[:, :2]) * d[:, :2]).sum(1) / np.maximum((d[:, :2] ** 2).sum(1), 1e-9), 0, 1)
    on = a + d * u[:, None]
    return on[np.argmin(np.hypot(*(on[:, :2] - corner).T))]


def to_junctions(p, s, first, last, reach=10.0):
    """Leads the ends of a line to the middles of its junctions (None where the end stays); from `reach` metres on nothing moves."""
    p, reach = p.copy(), min(reach, s[-1])
    for at, far in ((first, s), (last, s[-1] - s)):
        if at is not None:
            end = p[0] if far is s else p[-1]
            p += (at - end) * np.clip(1 - far / reach, 0, 1)[:, None]
    return p


SEEN_LIGHTS = [(-2350.0, -583.0)]          # the junction in the middle of Piliyandala: on the street photos, not yet on the map
JUNCTION = 17.0                            # metres from the middle of a junction within which its crossing lanes lie


def traffic_lights(edges, points, seen=SEEN_LIGHTS):
    """Lights at junctions. `points` are the mapped lights (x, z), `seen` those from street photos: the Unreal game may not use them.

    Returns for every edge (phase forwards, stop line forwards, phase backwards, stop line backwards), where the phase is 0 without a
    light and 1 + turn + 2 * junction otherwise and the stop line is in metres before the end, and one row for every light:
    (x, y, z, direction of travel, width of the road, turn, seconds the junction is ahead).
    """
    middles = []
    for p in [np.array(q) for q in seen] + [np.asarray(q, float) for q in points]:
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
