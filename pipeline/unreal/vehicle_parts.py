"""Parts that vehicles.py models itself: tyres, brakes, the underside, steering wheels, dials, lamps, number plates. Runs inside Blender.

Same axes as vehicle_mesh.py. Everything here is drawn from measures, no source model.
"""
import math

import bpy
import numpy as np
from mathutils import Matrix, Vector

from vehicle_mesh import add_mesh, edit, join, link, slot


def smooth(t):
    t = np.clip(t, 0, 1)
    return t * t * (3 - 2 * t)


def box(low, size, bevel=0.0, material="plastic_dark", name="box"):
    """A box from its low corner, with rounded edges."""
    x, y, z = low
    a, b, c = size
    v = [(x + i * a, y + j * b, z + k * c) for k in (0, 1) for i, j in ((0, 0), (1, 0), (1, 1), (0, 1))]
    o = add_mesh(name, v, [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], material)
    if bevel:
        mod = o.modifiers.new("b", "BEVEL")
        mod.width, mod.segments = bevel, 3
        bpy.context.view_layer.objects.active = o
        bpy.ops.object.modifier_apply(modifier="b")
        o.data.shade_smooth()
        o.data.set_sharp_from_angle(angle=math.radians(50))
    return o


def lathe(profile, material, steps=64, axis="x", name="lathe", closed=False):
    """Turn a line of (along the axis, radius) round the axis."""
    p = np.asarray(profile, float)
    n = len(p)
    a = np.linspace(0, 2 * math.pi, steps, endpoint=False)
    along = np.repeat(p[:, 0][None], steps, 0)
    c, s = np.cos(a)[:, None] * p[:, 1], np.sin(a)[:, None] * p[:, 1]
    v = {"x": np.stack([along, c, s], -1), "y": np.stack([s, along, c], -1), "z": np.stack([c, s, along], -1)}[axis].reshape(-1, 3)
    last = n if closed else n - 1
    faces = [(i * n + j, i * n + (j + 1) % n, (i + 1) % steps * n + (j + 1) % n, (i + 1) % steps * n + j) for i in range(steps) for j in range(last)]
    o = add_mesh(name, v, faces, material, True)
    edit(o, lambda bm: __import__("bmesh").ops.recalc_face_normals(bm, faces=bm.faces))
    return o


def tube(points, radius, material, steps=12, name="tube"):
    """A pipe along a line of points, with round corners."""
    curve = bpy.data.curves.new(name, "CURVE")
    curve.dimensions = "3D"
    curve.bevel_depth, curve.bevel_resolution, curve.use_fill_caps = radius, max(1, steps // 4), True
    line = curve.splines.new("BEZIER")
    line.bezier_points.add(len(points) - 1)
    for b, p in zip(line.bezier_points, points):
        b.co = p
        b.handle_left_type = b.handle_right_type = "AUTO"
    line.resolution_u = 8
    o = link(bpy.data.objects.new(name, curve))
    bpy.ops.object.select_all(action="DESELECT")
    o.select_set(True)
    bpy.context.view_layer.objects.active = o
    bpy.ops.object.convert(target="MESH")
    o = bpy.context.view_layer.objects.active
    o.data.materials.clear()
    o.data.materials.append(slot(material))
    o.data.shade_smooth()
    return o


# ---- Tyres -----------------------------------------------------------------------------------------------------------------------------------

# Ribs of the tread from the left edge to the right one, as shares of its width: (from, to, how many cross grooves in each pitch, their depth).
TREADS = {
    "car": dict(pitch=0.034, depth=0.0072, groove=0.045, ribs=[(-1.0, -0.62, 1, 0.8), (-0.55, -0.20, 1, 0.35), (-0.13, 0.13, 0, 0), (0.20, 0.55, 1, 0.35), (0.62, 1.0, 1, 0.8)], skew=0.55, crown=0.045),
    "old": dict(pitch=0.026, depth=0.0065, groove=0.035, ribs=[(-1.0, -0.66, 1, 0.9), (-0.60, -0.24, 1, 0.5), (-0.18, 0.18, 1, 0.5), (0.24, 0.60, 1, 0.5), (0.66, 1.0, 1, 0.9)], skew=0.25, crown=0.06),
    "truck": dict(pitch=0.062, depth=0.013, groove=0.05, ribs=[(-1.0, -0.60, 1, 0.55), (-0.50, -0.20, 0, 0), (-0.10, 0.10, 0, 0), (0.20, 0.50, 0, 0), (0.60, 1.0, 1, 0.55)], skew=0.1, crown=0.03),
    "small": dict(pitch=0.030, depth=0.006, groove=0.05, ribs=[(-1.0, -0.55, 1, 0.8), (-0.45, -0.06, 1, 0.5), (0.06, 0.45, 1, 0.5), (0.55, 1.0, 1, 0.8)], skew=0.2, crown=0.10),
    "bike": dict(pitch=0.046, depth=0.005, groove=0.05, ribs=[(-1.0, -0.50, 1, 0.9), (-0.42, -0.05, 1, 0.7), (0.05, 0.42, 1, 0.7), (0.50, 1.0, 1, 0.9)], skew=0.9, crown=0.42),
}


def tyre(radius, rim, width, kind, seed=1):
    """A tyre about the x axis: `rim` is where it meets the wheel, `width` its widest part. Tread and side rings are real geometry."""
    t = TREADS[kind]
    half, wall = width / 2, radius - rim
    tread = half * (0.80 if kind != "bike" else 0.93)
    crown = t["crown"] * width
    # The outline from the left bead over the tread to the right bead: across, radius, what it is.
    xs, rs, depth_of, cross = [], [], [], []

    def add(x, r, deep=0.0, blocks=0.0):
        xs.append(x), rs.append(r), depth_of.append(deep), cross.append(blocks)

    def top(u):
        return radius - crown * abs(u) ** (2.2 if kind != "bike" else 2.0)
    side = []
    edge = top(1.0) - (0.006 if kind != "bike" else 0.002)
    for f in np.linspace(0, 1, 15):                                      # the side wall, from the bead to the shoulder
        r = rim * 0.985 + (edge - 0.004 - rim * 0.985) * f
        bulge = math.sin(math.pi * min(1, 0.12 + f * 0.80)) ** 0.6
        side.append((half * (0.74 + 0.26 * bulge) if f < 0.62 else half * (0.74 + 0.26 * bulge) * (1 - smooth((f - 0.62) / 0.38)) + (tread + 0.004) * smooth((f - 0.62) / 0.38), r))
    rings = {2: 0.0018, 3: 0.0018, 9: 0.0012, 12: 0.0014}               # raised rings on the side
    text = {5, 6, 7}                                                     # and a band with raised marks, as lettering looks from a few steps away
    for k, (x, r) in enumerate(side):
        add(-x - rings.get(k, 0), r, -1 if k in text else 0)
    gap = t["groove"]
    for i, (a, b, blocks, share) in enumerate(t["ribs"]):
        inner = [a + (b - a) * q for q in (0, 0.06, 0.35, 0.65, 0.94, 1)]
        for q, u in enumerate(inner):
            add(u * tread, top(u) - (0.0012 if q in (0, 5) else 0), 0, share if blocks else 0)
        if i + 1 < len(t["ribs"]):
            nxt = t["ribs"][i + 1][0]
            for u in (b + (nxt - b) * 0.15, nxt - (nxt - b) * 0.15):
                add(u * tread, top(u) - t["depth"])
    for k, (x, r) in reversed(list(enumerate(side))):
        add(x + rings.get(k, 0), r, -1 if k in text else 0)
    xs, rs, depth_of, cross = map(np.array, (xs, rs, depth_of, cross))

    pitches = max(24, round(2 * math.pi * radius / t["pitch"]))
    share = np.array([0.0, 0.40, 0.76, 0.82, 0.94])                      # block, block, its end, the groove, its end
    share = np.append(share, 0.995)
    ang = ((np.arange(pitches)[:, None] + share) / pitches).ravel() * 2 * math.pi
    low = np.tile(np.array([0, 0, 0, 1, 1, 0], bool), pitches)
    rng = np.random.default_rng(seed)
    marks = np.repeat(rng.random(pitches) < 0.62, len(share)) & (np.sin(ang * 2) > -0.25)
    n = len(xs)
    r = np.repeat(rs[None], len(ang), 0)
    r = r - np.outer(low, cross * t["depth"])
    x = np.repeat(xs[None], len(ang), 0)
    x = x + np.outer(marks, (depth_of < 0) * 0.0011 * np.sign(xs))
    u = np.clip(xs / tread, -1, 1)
    turn = ang[:, None] + (t["skew"] * t["pitch"] / radius) * (np.abs(u) ** 1.3 * 2.2 if kind in ("car", "bike") else u * 1.2) * (cross > 0)
    v = np.stack([x, np.cos(turn) * r, np.sin(turn) * r], -1).reshape(-1, 3)
    m = len(ang)
    faces = [(i * n + j, (i + 1) % m * n + j, (i + 1) % m * n + j + 1, i * n + j + 1) for i in range(m) for j in range(n - 1)]
    o = add_mesh("tyre", v, faces, "rubber", True)
    o.data.set_sharp_from_angle(angle=math.radians(30))
    if o.data.polygons[(n // 2)].center.dot(o.data.polygons[(n // 2)].normal) < 0:
        o.data.flip_normals()
    return o


def brake_disc(radius, side):
    """Disc with a hat, behind the spokes. `side` is 1 on the right."""
    s = side
    disc = lathe([(s * 0.030, 0.030), (s * 0.030, radius * 0.50), (s * -0.012, radius * 0.52), (s * -0.012, radius), (s * -0.034, radius), (s * -0.034, radius * 0.56), (s * -0.034, 0.03)],
                 "brake_metal", 72, name="disc")
    return disc


def caliper(radius, side, forward):
    """Does not turn with the wheel. It sits on the front or the back edge of the disc."""
    parts = []
    steps, wide = 9, 0.62
    for x0, x1 in ((0.004, 0.030), (-0.074, -0.040)):
        v, f = [], []
        for i in range(steps):
            a = (i / (steps - 1) - 0.5) * wide
            for x in (x0, x1):
                for r in (radius * 0.64, radius * 1.07):
                    v.append((side * x, forward * math.cos(a) * r, math.sin(a) * r))
        for i in range(steps - 1):
            k, q = i * 4, i * 4 + 4
            f += [(k, k + 1, q + 1, q), (k + 2, q + 2, q + 3, k + 3), (k, q, q + 2, k + 2), (k + 1, k + 3, q + 3, q + 1)]
        f += [(0, 2, 3, 1), (steps * 4 - 4, steps * 4 - 3, steps * 4 - 1, steps * 4 - 2)]
        parts.append(add_mesh("c", v, f, "metal_dark"))
    v, f = [], []
    for i in range(steps):
        a = (i / (steps - 1) - 0.5) * wide * 0.8
        for x in (0.03, -0.074):
            for r in (radius * 1.03, radius * 1.13):
                v.append((side * x, forward * math.cos(a) * r, math.sin(a) * r))
    for i in range(steps - 1):
        k, q = i * 4, i * 4 + 4
        f += [(k, k + 1, q + 1, q), (k + 2, q + 2, q + 3, k + 3), (k, q, q + 2, k + 2), (k + 1, k + 3, q + 3, q + 1)]
    f += [(0, 2, 3, 1), (steps * 4 - 4, steps * 4 - 3, steps * 4 - 1, steps * 4 - 2)]
    parts.append(add_mesh("c", v, f, "metal_dark"))
    o = join(parts, "caliper")
    import bmesh
    edit(o, lambda bm: bmesh.ops.recalc_face_normals(bm, faces=bm.faces))
    return o


def drum(radius, side):
    s = side
    return lathe([(s * 0.02, 0.02), (s * 0.02, radius * 0.86), (s * 0.008, radius), (s * -0.07, radius), (s * -0.075, radius * 0.94), (s * -0.075, 0.02)], "metal_dark", 64, name="drum")


# ---- Below the floor -------------------------------------------------------------------------------------------------------------------------

def wheel_liner(hub, radius, width, side):
    """The inside of a wheel arch: a dark half barrel with a back, so that one does not look through into the cabin."""
    r = radius * 1.20
    angles = np.linspace(math.radians(8), math.radians(172), 25)
    outer, inner = hub.x + side * width * 0.10, hub.x - side * width * 1.0
    v = [(x, hub.y + math.cos(a) * r, hub.z + math.sin(a) * r) for a in angles for x in (outer, inner)] + [(inner, hub.y, hub.z)]
    n = len(angles)
    f = [(2 * i, 2 * i + 1, 2 * i + 3, 2 * i + 2) for i in range(n - 1)] + [(2 * i + 1, 2 * n, 2 * i + 3) for i in range(n - 1)]
    return add_mesh("liner", v, f, "underside", True)


def underside(wheels, clearance, length, half, tail, exhaust_side=-1, live_axle=False, heavy=False):
    """Floor sheet with ribs and a tunnel, exhaust, tank, cross members and axles. Returns (object, end of the exhaust)."""
    front = max(w[0].y for w in wheels)
    rear = min(w[0].y for w in wheels)
    r = wheels[0][1]
    z = clearance
    parts = []
    y0, y1 = rear + r * 1.35, front - r * 1.35
    inner = half * 0.92
    if heavy:                                                            # a ladder frame
        for x in (-0.42, 0.42):
            parts.append(box((x - 0.04, -length * 0.47, z + 0.16), (0.08, length * 0.92, 0.20), 0.008, "underside"))
        for y in np.linspace(-length * 0.44, length * 0.40, 7):
            parts.append(box((-0.40, y, z + 0.20), (0.80, 0.07, 0.12), 0.006, "underside"))
        parts.append(tube([(0, front - 0.2, z + 0.28), (0, rear, z + 0.10)], 0.05, "metal_dark"))
        parts.append(box((exhaust_side * 0.5 - 0.0 if exhaust_side > 0 else -1.0, rear + r * 1.7, z + 0.05), (0.5, 0.95, 0.42), 0.04, "metal_dark"))
    else:
        columns = np.array([-1, -0.62, -0.60, -0.2, -0.12, 0.12, 0.2, 0.60, 0.62, 1]) * inner
        rise = np.array([0.03, 0.03, 0.0, 0.0, 0.11, 0.11, 0.0, 0.0, 0.03, 0.03])
        rows = np.linspace(y0, y1, 23)
        v = [(x, y, z + h + (0.006 if i % 2 else 0)) for i, y in enumerate(rows) for x, h in zip(columns, rise)]
        n = len(columns)
        f = [(i * n + j, (i + 1) * n + j, (i + 1) * n + j + 1, i * n + j + 1) for i in range(len(rows) - 1) for j in range(n - 1)]
        parts.append(add_mesh("pan", v, f, "underside"))
        narrow = min(abs(w[0].x) for w in wheels) - wheels[0][2] * 1.4
        for a, b, h in ((y1, front + r * 1.25, 0.05), (max(-length / 2 + 0.12, rear - r * 1.7), y0, 0.09)):          # between the wheels, front and back
            parts.append(box((-narrow, a, z + h), (2 * narrow, b - a, 0.035), 0.01, "underside"))
        parts.append(box((-inner * 0.55, rear + r * 1.05, z - 0.01), (inner * 1.1, 0.42, 0.13), 0.04, "plastic_dark"))     # the tank
        parts.append(box((-narrow, front - 0.09, z + 0.0), (2 * narrow, 0.16, 0.05), 0.012, "metal_dark"))
    for end, solid in ((front, heavy), (rear, live_axle or heavy)):
        pair = [w for w in wheels if abs(w[0].y - end) < 0.1]
        if len(pair) < 2:
            continue
        w = abs(pair[0][0].x) - pair[0][2]
        h = pair[0][0].z
        parts.append(tube([(-w, end, h), (0, end, h), (w, end, h)], 0.065 if heavy else 0.036 if solid else 0.022, "metal_dark", 16))
        if solid and end == rear:
            ball = lathe([(-0.10 if not heavy else -0.17, 0.0), (-0.08, 0.10 * (1.7 if heavy else 1)), (0.0, 0.135 * (1.7 if heavy else 1)), (0.08, 0.10 * (1.7 if heavy else 1)), (0.10 if not heavy else 0.17, 0.0)], "metal_dark", 28)
            ball.data.transform(Matrix.Translation((0, end, h)))
            parts.append(ball)
        for q in pair:                                                   # springs and dampers
            s = math.copysign(1, q[0].x)
            top = q[0].z + (0.36 if not heavy else 0.42)
            parts.append(tube([(s * (w - 0.05), end - 0.02, h + 0.02), (s * (w - 0.09), end - 0.02, top)], 0.026, "metal_dark"))
    x = exhaust_side * inner * 0.52
    back = tail + 0.13
    pipe = 0.022 if not heavy else 0.045
    parts.append(tube([(0.02 * exhaust_side, y1, z + 0.045), (0.05 * exhaust_side, (y0 + y1) / 2, z + 0.03), (x * 0.6, y0 - 0.02, z + 0.05), (x, rear + 0.10, z + 0.16), (x, rear - r * 0.9, z + 0.13), (x, back, z + 0.09)], pipe, "metal_dark"))
    can = lathe([(-0.24, 0.02), (-0.235, 0.075), (-0.21, 0.09), (0.21, 0.09), (0.235, 0.075), (0.24, 0.02)], "metal_dark", 32, "y")
    can.data.transform(Matrix.Translation((x, min(rear - r * 1.05, tail + 0.42) if not heavy else rear + r * 2.2, z + 0.12)))
    parts.append(can)
    tip = lathe([(-0.07, pipe * 0.92), (-0.07, pipe * 1.25), (0.06, pipe * 1.25), (0.06, pipe * 0.92)], "chrome" if not heavy else "metal_dark", 28, "y", closed=True)
    tip.data.transform(Matrix.Translation((x, back + 0.02, z + 0.09)))
    parts.append(tip)
    return join(parts, "underside"), Vector((x, back - 0.05, z + 0.09))


# ---- Where the driver sits -------------------------------------------------------------------------------------------------------------------

def steering_wheel(radius, old=False):
    """About the z axis with the driver on +z, its middle at the origin."""
    bpy.ops.mesh.primitive_torus_add(major_radius=radius, minor_radius=0.0135 if not old else 0.0105, major_segments=72, minor_segments=14)
    rim = bpy.context.view_layer.objects.active
    rim.data.materials.append(slot("plastic_dark"))
    rim.data.shade_smooth()
    parts = [rim]
    for a in ((0, math.pi, -math.pi / 2) if not old else (math.radians(-20), math.radians(200))):
        reach = radius - 0.004
        v = []
        for t in np.linspace(0, 1, 8):
            r, w = 0.03 + (reach - 0.03) * t, 0.034 * (1 - t) + 0.016 * t + 0.010 * t ** 4
            for s, z in ((-w, -0.030 + 0.030 * t), (w, -0.030 + 0.030 * t), (w, -0.018 + 0.024 * t), (-w, -0.018 + 0.024 * t)):
                v.append((r * math.cos(a) - s * math.sin(a), r * math.sin(a) + s * math.cos(a), z))
        f = [(i * 4 + k, i * 4 + (k + 1) % 4, i * 4 + 4 + (k + 1) % 4, i * 4 + 4 + k) for i in range(7) for k in range(4)]
        parts.append(add_mesh("spoke", v, f, "plastic_dark" if not old else "metal_dark", True))
    pad = lathe([(-0.060, 0.030), (-0.040, radius * 0.40), (-0.018, radius * 0.40), (-0.006, radius * 0.34), (0.0, radius * 0.18), (0.001, 0.0)], "plastic_dark", 40, "z")
    if not old:
        pad.data.transform(Matrix.Scale(0.86, 4, (0, 1, 0)))
    parts.append(pad)
    parts.append(lathe([(-0.24, 0.020), (-0.05, 0.028), (-0.04, 0.0)], "plastic_dark", 20, "z"))
    return join(parts, "steering")


def dials(width=0.30, needle="lamp_turn"):
    """Two round dials in a hood, facing +z with y up, and their needles as objects of their own that turn about z. Slot `dial` shows dials.png:
    the left half is the speed, the right half the engine."""
    r = width * 0.22
    parts, needles = [], []
    for k, x in enumerate((-width * 0.25, width * 0.25)):
        a = np.linspace(0, 2 * math.pi, 48, endpoint=False)
        face = add_mesh("dial", [(x, 0, 0), *((x + math.cos(q) * r, math.sin(q) * r, 0) for q in a)], [(0, 1 + i, 1 + (i + 1) % 48) for i in range(48)], "dial")
        layer = face.data.uv_layers.new(name="UVMap")
        for loop in face.data.loops:
            v = face.data.vertices[loop.vertex_index].co
            layer.data[loop.index].uv = (0.25 + 0.5 * k + (v.x - x) / r * 0.245, 0.5 + v.y / r * 0.49)
        parts.append(face)
        ring = lathe([(-0.004, r), (0.012, r * 1.06), (0.016, r * 1.10), (0.0, r * 1.14)], "chrome", 48, "z")
        ring.data.transform(Matrix.Translation((x, 0, 0)))
        parts.append(ring)
        n = add_mesh(("needle_speed", "needle_engine")[k], [(-0.0022, -r * 0.18, 0), (0.0022, -r * 0.18, 0), (0.0009, r * 0.86, 0), (-0.0009, r * 0.86, 0), (0, 0, 0.0035)],
                     [(0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4)], needle)
        n.location = (x, 0, 0.004)
        needles.append(n)
    h = width * 0.30
    parts.append(box((-width * 0.54, -h, -0.012), (width * 1.08, 2 * h, 0.010), 0.004, "plastic_dark"))
    v, f = [], []                                                        # the hood over it
    a = np.linspace(math.radians(-8), math.radians(188), 28)
    for q in a:
        for grow, z in ((1.0, -0.02), (1.02, 0.075), (1.10, 0.075), (1.10, -0.02)):
            v.append((math.copysign(abs(math.cos(q)) ** 0.5, math.cos(q)) * width * 0.56 * grow, math.copysign(abs(math.sin(q)) ** 0.7, math.sin(q)) * h * 1.05 * grow, z))
    for i in range(len(a) - 1):
        f += [(i * 4 + k, i * 4 + 4 + k, i * 4 + 5 + k, i * 4 + 1 + k) for k in range(3)]
    parts.append(add_mesh("hood", v, f, "plastic_dark", True))
    return join(parts, "dials"), needles


def plate(width):
    """A number plate that faces -y, with the origin in its middle. The slot `plate` covers the whole picture."""
    w, h = width / 2, width * 0.11
    frame = box((-w - 0.006, 0.0, -h - 0.006), (2 * w + 0.012, 0.006, 2 * h + 0.012), 0.002, "plastic_dark")
    face = add_mesh("plate", [(-w, -0.0015, -h), (w, -0.0015, -h), (w, -0.0015, h), (-w, -0.0015, h)], [(0, 1, 2, 3)], "plate")
    layer = face.data.uv_layers.new(name="UVMap")
    for i, uv in enumerate(((0, 0), (1, 0), (1, 1), (0, 1))):
        layer.data[i].uv = uv
    for x in (-w * 0.55, w * 0.55):
        bolt = lathe([(-0.004, 0.0), (-0.004, 0.004), (-0.001, 0.005)], "chrome", 12, "y")
        bolt.data.transform(Matrix.Translation((x, 0, h * 0.75)))
        frame = join([frame, bolt], "frame")
    return join([face, frame], "plate")


def lamp_cup(radius, depth, bulb="lamp_front"):
    """A reflector with a bulb, facing +y with the rim at the origin: lamps get depth behind their glass."""
    q = np.linspace(0, 1, 9)
    cup = lathe([(-depth * (1 - t * t), max(0.004, radius * t)) for t in q], "chrome", 40, "y", "cup")
    lamp = lathe([(-depth * 0.95, 0.008), (-depth * 0.45, 0.009), (-depth * 0.38, 0.006), (-depth * 0.36, 0.0)], bulb, 16, "y")
    return join([cup, lamp], "cup")
