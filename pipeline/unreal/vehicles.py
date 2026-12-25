"""Blender: the vehicles for Unreal, at full detail. One glb for each, with named nodes, and vehicles.json that says where everything is.

Usage, from the repository (unreal/Scripts/content.sh vehicles runs all of them):
  unreal/Scripts/gate.sh blender -b -P pipeline/unreal/vehicles.py -- <name> [name ...]

Reads data/raw/glb/<name>.glb (credits in pipeline/model_credits.json), writes data/work/unreal/vehicles/. Then vehicle_look.py takes
pictures and vehicle_shapes.py gives the measures to the driving code.

Axes in the glb: metres, x to the right, y up, the nose at -z, the origin on the ground under the middle. The same for all vehicles.
Nodes: body, glass, wheel_fl/fr/rl/rr (fc and rc for a single wheel; they turn about x), hub_* (brake callipers: they steer and move with the
wheel but do not turn), door_fr (the driver's, hinge at the origin, opens about y), door_fl, steering (turns about its own y), dials,
needle_speed and needle_engine (turn about their own z), plate_front, plate_back. Glass that belongs to a door is a node below that door.
"""
import json
import math
import os
import sys
import traceback

import bpy
import numpy as np
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True
import vehicle_parts as made  # noqa: E402
from vehicle_mesh import (add_mesh, better_diagonals, colours_at_faces, coords, edit, edit_image, face_centres, face_outwards, face_slots, fair, find_wheels, give_edges, image_of,  # noqa: E402
                          join, lift_out, link, matches, onto_body, parts_of, pixels, refine, remove_faces, slot, straighten, thicken, unflip_badges, weld, world_verts)
from vehicle_glb import turn_to_normals  # noqa: E402
from vehicle_scan import take_apart  # noqa: E402
from vehicle_spec import GLASS, SPEC  # noqa: E402

ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
RAW = os.path.join(ROOT, "data/raw/glb")
OUT = os.path.join(ROOT, "data/work/unreal/vehicles")


def load(name, spec):
    """The source as one mesh in metres, the nose along +y, the origin on the ground."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=os.path.join(RAW, f"{spec.get('source', name)}.glb"))
    meshes = []
    for o in list(bpy.context.scene.objects):
        if o.type != "MESH":
            continue
        m = o.matrix_world.copy()
        o.parent = None
        o.data = o.data.copy()
        o.data.transform(m)
        o.matrix_world = Matrix()
        if m.determinant() < 0:
            o.data.flip_normals()
        meshes.append(o)
    for o in [o for o in bpy.context.scene.objects if o.type != "MESH"]:
        bpy.data.objects.remove(o)
    o = join(meshes, "body")
    if spec.get("drop"):
        remove_faces(o, np.array([matches(s, spec["drop"]) for s in face_slots(o)]))
    straighten(o, spec["front"])
    v = coords(o)
    scale = spec["length"] / np.ptp(v[:, 1])
    mid = (v.min(0) + v.max(0)) / 2
    o.data.transform(Matrix.Scale(scale, 4) @ Matrix.Translation((-mid[0], -mid[1], -v[:, 2].min())))
    if spec.get("mirror"):                                  # traffic on the left: doors on the left, the driver on the right
        o.data.transform(Matrix.Scale(-1, 4, (1, 0, 0)))
        o.data.flip_normals()
    badge = unflip_badges(o, spec.get("mirror", False)) if spec["wheels"] == 4 and name != "bus" else np.zeros(len(o.data.vertices), bool)   # what looks like badges on the bus are its tail lamps
    first = np.array([p.vertices[0] for p in o.data.polygons])
    faces = badge[first]
    if spec.get("letters"):                                 # raised letters of a maker's name that would be the wrong way round
        ahead, low, high = spec["letters"]
        gone = np.zeros(len(o.data.vertices), bool)
        for idx, a, b in parts_of(o)[1]:
            gone[idx] = a[1] > ahead and high > a[2] > low and (b - a).max() < 0.25 and b[1] - a[1] < 0.06
        remove_faces(o, gone[first])
        faces = faces[~gone[first]]
    if faces.any():                                         # an object of its own, so that the game can leave the makers' badges out
        badges = lift_out(o, faces, "badges")
        badges.data.materials.clear()
        badges.data.materials.append(slot("chrome"))
        for p in badges.data.polygons:
            p.material_index = 0
    else:
        badges = None
    if name == "van":                                       # its mirrors and towbar skew the footprint
        _, _, axle = find_wheels(o, 4)
        a, b = sorted((w for w, _, _ in axle if w[1] < 0), key=lambda w: w[0])
        turn = Matrix.Rotation(-math.atan2(b[1] - a[1], b[0] - a[0]), 4, "Z")
        for x in [o, badges]:
            if x:
                x.data.transform(turn)
    if spec["wheels"] == 4:                                 # the middle of the wheels is the middle of the vehicle
        _, _, found = find_wheels(o, 4)
        middle = sum(w[0] for w, _, _ in found) / len(found) - spec.get("centre", 0)
        for x in [o, badges]:
            if x:
                x.data.transform(Matrix.Translation((-middle, 0, 0)))
    return o, badges


def name_slots(o, spec, name):
    """Give the materials of the source the shared plain names. What keeps a picture is called <vehicle>_<what>."""
    for m in o.data.materials:
        if not m:
            continue
        for new, pattern in spec["slots"].items():
            if matches(m.name, pattern):
                m["slot"] = new
                break
        else:
            print(f"ZZ   no slot for {m.name}, made plastic_dark")
            m["slot"] = "plastic_dark"
    kept = {}
    for i, m in enumerate(o.data.materials):
        if not m:
            o.data.materials[i] = slot("plastic_dark")
            continue
        new = m["slot"]
        if new.startswith(name + "_"):
            if new not in kept:
                kept[new] = m
                m.name = new
            o.data.materials[i] = kept[new]
        else:
            o.data.materials[i] = slot(new)
    return kept


def own_lamps(o, name):
    """Lamps that the source has only as shapes: give them the right slots, and headlamps a reflector and a bulb."""
    slots, names = face_slots(o), [m.name for m in o.data.materials]
    first = np.array([p.vertices[0] for p in o.data.polygons])
    c = face_centres(o)
    x, y, z = abs(c[:, 0]), c[:, 1], c[:, 2]

    def piece(low, high):
        """The faces of the pieces that lie inside a box; it counts on both sides."""
        mine = np.zeros(len(o.data.vertices), bool)
        for idx, lo, hi in parts_of(o)[1]:
            a, b = (lo, hi) if lo[0] + hi[0] > 0 else (np.array((-hi[0], *lo[1:])), np.array((-lo[0], *hi[1:])))
            mine[idx] = all(a[k] >= low[k] and b[k] <= high[k] for k in range(3))
        return mine[first]

    def give(faces, slot_name):
        if not faces.any():
            raise RuntimeError(f"{name}: no faces for {slot_name}")
        if slot_name not in names:
            o.data.materials.append(slot(slot_name))
            names.append(slot_name)
        for i in np.nonzero(faces)[0]:
            o.data.polygons[int(i)].material_index = names.index(slot_name)
    cups = []
    if name == "bus":
        give((slots == "window_glass") & (y > 4.9) & (z < 0.9), "lamp_glass")
        give((slots == "lamp_turn") & ~((x > 0.7) & (y > 4.8)), "paint_two")
        for k, use in enumerate(("lamp_reverse", "lamp_brake", "lamp_turn")):                                       # three on each side, one above the other
            give(piece((0.63, -5.16, 0.92 + 0.0835 * k), (0.83, -5.08, 1.012 + 0.0835 * k)) & (y < -5.108), use)
        cups = [(q, 5.075, 0.727, 0.060, 0.05) for q in (-0.77, -0.63, 0.63, 0.77)]
    if name == "lorry":
        give(piece((0.69, 2.75, 0.67), (1.29, 2.915, 0.93)) & (y > 2.80), "lamp_glass")
        give(piece((1.25, 2.65, 0.68), (1.42, 2.84, 1.0)), "lamp_turn")
        cups = [(q, 2.852, 0.80, 0.088, 0.05) for q in (-1.10, -0.87, 0.87, 1.10)]
    if name == "pulsar":
        give((slots == "lamp_turn") & (x < 0.09) & (y < -0.75), "lamp_brake")
        cups = [(0, 0.665, 0.875, 0.062, 0.06)]
    extra = []
    for q, ahead, up, radius, depth in cups:
        cup = made.lamp_cup(radius, depth)
        cup.data.transform(Matrix.Translation((q, ahead, up)))
        extra.append(cup)
    if name == "lorry":                                     # lenses on the dark boxes at the back
        for side in (-1, 1):
            for at, use in ((1.186, "lamp_turn"), (0.994, "lamp_brake"), (0.801, "lamp_brake"), (0.609, "lamp_reverse")):
                extra.append(made.box((side * at - 0.072, -2.790, 0.764), (0.144, 0.014, 0.148), 0.005, use))
    return join([o, *extra], o.name) if extra else o


def split_wheels(o, spec):
    """Take the wheels out and give each a new tyre and brake. Returns [(object, hub, radius, width, name)]."""
    count = spec["wheels"]
    co, parts, wheels = find_wheels(o, count)
    if len(wheels) != count:
        raise RuntimeError(f"found {len(wheels)} wheels, wanted {count}")
    tag = np.full(len(co), -1)
    for idx, lo, hi in parts:
        c = (lo + hi) / 2
        for k, (w, r, half) in enumerate(wheels):
            reach = max(abs(lo[1] - w[1]), abs(hi[1] - w[1]))
            tall = max(abs(lo[2] - w[2]), abs(hi[2] - w[2]))
            near = abs(c[0] - w[0]) < half + 0.07 if count > 2 else abs(c[0] - w[0]) < 0.12
            if reach < r * 1.05 and tall < r * 1.05 and near and (hi[0] - lo[0]) < 4 * half + 0.05:
                tag[idx] = k
    first = np.array([p.vertices[0] for p in o.data.polygons])
    taken = tag[first]
    out = []
    for k, (w, r, half) in enumerate(wheels):
        obj = lift_out(o, taken == k, "wheel", keep=True)
        single = count == 3 and abs(w[0]) < 0.2 or count == 2
        side = 0 if single else 1 if w[0] > 0 else -1
        obj.data.transform(Matrix.Translation(-Vector(w)))
        obj.name = obj.data.name = f"wheel_{'f' if w[1] > 0 else 'r'}{'c' if single else 'r' if side > 0 else 'l'}"
        out.append([obj, Vector(w), float(r), float(half), side])
    remove_faces(o, taken >= 0)
    # Left and right stand alike, whatever the source did.
    for end in "fr":
        pair = [q for q in out if q[0].name[6] == end and q[4]]
        if len(pair) == 2:
            x = sum(abs(q[1].x) for q in pair) / 2
            y = sum(q[1].y for q in pair) / 2
            r = sum(q[2] for q in pair) / 2
            for q in pair:
                q[1], q[2] = Vector((q[4] * x, y, r)), r
        for q in out:
            if q[0].name[6] == end and not q[4]:
                q[1] = Vector((0, q[1].y, q[2]))
    return out


def dress_wheel(q, spec, kind):
    """Rubber off, a modelled tyre with tread on, a brake behind the spokes."""
    obj, hub, r, half, side = q
    straighten_wheel(obj)
    v = coords(obj)
    slots = face_slots(obj)
    far = np.hypot(v[:, 1], v[:, 2])
    tri_far = np.array([min(far[i] for i in p.vertices) for p in obj.data.polygons])
    rubber = slots == "rubber"
    given = spec.get("rim_share")
    if given:
        rim = r * given
        rubber = rubber | (tri_far > rim * 0.995)
    elif rubber.any():
        rest = np.unique([i for p in obj.data.polygons if not rubber[p.index] and slots[p.index] in ("alloy", "alloy_dark", "chrome", "metal_dark", "plastic_dark") for i in p.vertices])
        rim = float(np.percentile(far[rest], 99.5)) if len(rest) else r * 0.66
        rim = min(max(rim, r * 0.5), r * 0.80)
    else:
        raise RuntimeError(f"{obj.name}: no rubber and no rim_share")
    remove_faces(obj, rubber)
    width = spec["tyre_width"][0 if obj.name[6] == "f" else 1]
    v = coords(obj)
    # The rim sits in the middle of the new tyre.
    lip = v[np.hypot(v[:, 1], v[:, 2]) > rim * 0.9]
    centre = 0.0
    if side and len(lip):
        outer = np.percentile(lip[:, 0] * side, 98)
        centre = side * (outer - width * 0.42)
    twin = spec.get("twin") and obj.name[6] == "r"
    tyres = [made.tyre(r, rim * 1.0, width, kind, seed=3)]
    tyres[0].data.transform(Matrix.Translation((centre, 0, 0)))
    if twin:
        second = made.tyre(r, rim * 1.0, width, kind, seed=4)
        second.data.transform(Matrix.Translation((centre - side * width * 1.16, 0, 0)))
        tyres.append(second)
        tyres.append(made.lathe([(centre - side * width * 0.4, rim), (centre - side * width * 0.4, rim * 0.4), (centre - side * width * 1.5, rim * 0.4), (centre - side * width * 1.5, rim)], "metal_dark", 40))
    if spec.get("rims"):
        obj.data.materials.clear()
        obj.data.materials.append(slot(spec["rims"]))
        obj.data.polygons.foreach_set("material_index", np.zeros(len(obj.data.polygons), np.int32))
    parts = [obj, *tyres]
    brake = None
    if spec.get("discs") and side:
        size = rim * (0.80 if obj.name[6] == "f" else 0.74)
        old = np.isin(face_slots(obj), ["brake_metal", "caliper"])
        remove_faces(obj, old)
        place = Matrix.Translation((centre + side * (width * 0.05 - 0.085), 0, 0))
        if obj.name[6] == "f" or spec["discs"] == "all":
            disc = made.brake_disc(size, side)
            brake = made.caliper(size, side, -1 if obj.name[6] == "f" else 1)
            brake.data.transform(place)
            brake.name = brake.data.name = "hub_" + obj.name[6:]
        else:
            disc = made.drum(size * 0.92, side)
        disc.data.transform(place)
        parts.append(disc)
    elif side:
        d = made.drum(rim * 0.72, side)
        d.data.transform(Matrix.Translation((centre - side * width * 0.05, 0, 0)))
        parts.append(d)
    name = obj.name
    if side:                                                # the barrel of the rim, so that one does not look through under the tyre
        barrel = made.lathe([(centre + side * width * 0.40, rim * 0.985), (centre + side * width * 0.10, rim * 0.93), (centre - side * width * 0.42, rim * 0.95)], "alloy" if "alloy" in face_slots(obj) else "metal_dark", 72)
        parts.append(barrel)
    wheel = join(parts, name)
    for x in (wheel, brake):
        if x:
            x.data.transform(Matrix.Translation((-centre, 0, 0)))
            x.location = hub + Vector((centre, 0, 0))
    q[0], q[1] = wheel, hub + Vector((centre, 0, 0))
    q[3] = (width * 2.16 if twin else width) / 2
    q.append(brake)
    return q


def straighten_wheel(obj):
    """Front wheels are sometimes modelled turned."""
    v = coords(obj)
    best = min(np.arange(-40, 40.5, 1), key=lambda d: np.ptp(v[:, 0] * math.cos(math.radians(d)) - v[:, 1] * math.sin(math.radians(d))) + abs(d) * 1e-4)
    if abs(best) > 2:
        obj.data.transform(Matrix.Rotation(math.radians(float(best)), 4, "Z"))


# ---- Doors -----------------------------------------------------------------------------------------------------------------------------------

def inside(poly, y, z):
    hit = np.zeros(len(y), bool)
    for (y0, z0), (y1, z1) in zip(poly, poly[1:] + poly[:1]):
        if z0 == z1:
            continue
        crosses = (z0 > z) != (z1 > z)
        hit ^= crosses & (y < (y1 - y0) * (z - z0) / (z1 - z0) + y0)
    return hit


def cut_door(o, spec, side, name):
    """Cut a front door out along its outline and give both the door and the opening some thickness. The left one uses the mirrored outline."""
    if side < 0:
        flip(o)
    poly, seat, grip = spec["door"], spec["seat"], spec["grip"]
    deep = spec.get("deep", 0.17)
    ys, zs = [p[0] for p in poly], [p[1] for p in poly]
    belt = spec.get("belt") or zs[0] + (max(zs) - zs[0]) * 0.55
    bpy.context.view_layer.update()
    cy, cz = (min(ys) + max(ys)) / 2, (min(zs) + max(zs)) / 2

    def skin(y, z):
        """How far out the surface is, just outside the outline."""
        for grow in (1.02, 1.05, 0.97, 0.93):
            hit, at, _, _ = o.ray_cast(Vector((3, cy + (y - cy) * grow, cz + (z - cz) * grow)), Vector((-1, 0, 0)))
            if hit and at.x > seat[0] + 0.12:
                return at.x
        return None
    # Points close together along the outline, so that the edge follows the curve of the side.
    fine = []
    for (y0, z0), (y1, z1) in zip(poly, poly[1:] + poly[:1]):
        n = max(1, round(math.hypot(y1 - y0, z1 - z0) / 0.05))
        fine += [(y0 + (y1 - y0) * k / n, z0 + (z1 - z0) * k / n) for k in range(n)]
    xs = [skin(*p) for p in fine]
    known = [x for x in xs if x is not None]
    xs = [x if x is not None else sum(known) / len(known) for x in xs]
    xs = [sorted((xs[i - 1], xs[i], xs[(i + 1) % len(xs)]))[1] for i in range(len(xs))]
    wide = max(xs)

    def limit(z):                                           # only what is further out than this belongs to the door
        return wide - deep - np.maximum(0.0, z - belt) * 0.62

    def cut(bm):
        import bmesh
        for (y0, z0), (y1, z1) in zip(poly, poly[1:] + poly[:1]):
            near = []
            low = limit(max(z0, z1)) - 0.05
            for f in bm.faces:
                v = [q.co for q in f.verts]
                if max(q.x for q in v) < low:
                    continue
                if max(q.y for q in v) > min(y0, y1) - 0.01 and min(q.y for q in v) < max(y0, y1) + 0.01 and max(q.z for q in v) > min(z0, z1) - 0.01 and min(q.z for q in v) < max(z0, z1) + 0.01:
                    near.append(f)
            geom = near + list({e for f in near for e in f.edges}) + list({v for f in near for v in f.verts})
            bmesh.ops.bisect_plane(bm, geom=geom, dist=0.0004, plane_co=(0, y0, z0), plane_no=(0, z1 - z0, y0 - y1))
    edit(o, cut)
    co, parts = parts_of(o)
    whole, never = np.zeros(len(co), bool), np.zeros(len(co), bool)     # small parts on the door go along in one piece: handle, mirror, trim
    for idx, lo, hi in parts:
        c, d = (lo + hi) / 2, hi - lo
        near = lo[1] > min(ys) - 0.03 and hi[1] < max(ys) + 0.06 and lo[2] > min(zs) - 0.03 and hi[2] < max(zs) + 0.03
        if near and c[0] > limit(c[2]) - 0.03 and d[0] < 0.42:
            whole[idx] = True
        elif near and lo[0] < limit(c[2]) - 0.12:           # seat, console, steering wheel
            never[idx] = True
    first = np.array([p.vertices[0] for p in o.data.polygons])
    c = face_centres(o)
    door = lift_out(o, whole[first] | (~never[first] & (c[:, 0] > limit(c[:, 2])) & inside(poly, c[:, 1], c[:, 2])), name)
    if deep > 0.2:                                          # an inner wall that hung across the opening
        c = face_centres(door)
        remove_faces(door, c[:, 0] < limit(c[:, 2]) + deep - 0.2)
    body_name = o.name
    n = len(fine)
    paint = spec.get("frame", "car_paint")
    for target, thick, material, shrink in ((door, 0.055, "plastic_dark", 0.997), (o, 0.10, paint, 1.003)):
        ring = [(x - d, cy + (y - cy) * shrink, cz + (z - cz) * shrink) for d in (0.003, 0.02, thick) for x, (y, z) in zip(xs, fine)]
        faces = [(k * n + i, k * n + (i + 1) % n, (k + 1) * n + (i + 1) % n, (k + 1) * n + i) for k in range(2) for i in range(n)]
        strip = add_mesh("strip", ring, faces, material, True)
        # A flap on the inner edge closes the gap one could look through.
        if target is door:
            seal = add_mesh("seal", [(x - thick, cy + (y - cy) * s, cz + (z - cz) * s) for s in (1.0, 0.955) for x, (y, z) in zip(xs, fine)],
                            [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)], "rubber_seal")
            strip = join([strip, seal], "strip")
        target = join([target, strip], target.name)
    if not has_card(door, poly, belt, seat):
        rows, columns = 13, 17
        verts = []
        for r in range(rows):
            z = zs[0] + 0.015 + (belt - zs[0] - 0.015) * r / (rows - 1)
            cross = sorted(y0 + (y1 - y0) * (z - z0) / (z1 - z0) for (y0, z0), (y1, z1) in zip(poly, poly[1:] + poly[:1]) if (z0 > z) != (z1 > z))
            for k in range(columns):
                y = cross[0] + 0.01 + (cross[-1] - cross[0] - 0.02) * k / (columns - 1)
                hit, at, _, _ = door.ray_cast(Vector((3, y, z)), Vector((-1, 0, 0)))
                up = r / (rows - 1)
                verts.append((min(at.x if hit else wide, wide) - 0.05 - 0.018 * (0.30 < up < 0.72) - 0.012 * (up > 0.85), y, z))
        quads = [(r * columns + k, (r + 1) * columns + k, (r + 1) * columns + k + 1, r * columns + k + 1) for r in range(rows - 1) for k in range(columns - 1)]
        card = add_mesh("card", verts, quads, "trim", True)
        x = verts[6 * columns + 5][0]
        arm = made.box((x - 0.06, poly[0][0] + 0.18, belt - 0.20), (0.07, 0.42, 0.045), 0.012, "plastic_dark")
        pull = made.tube([(x - 0.004, poly[0][0] + 0.52, belt - 0.07), (x - 0.03, poly[0][0] + 0.55, belt - 0.07), (x - 0.03, poly[0][0] + 0.64, belt - 0.07)], 0.007, "chrome")
        door = join([door, card, arm, pull], name)
    front = max(range(len(fine)), key=lambda i: fine[i][0] - abs(fine[i][1] - zs[0]) * 0.2)
    hinge = Vector((xs[front] - 0.03, fine[front][0], (zs[0] + belt) / 2))
    hit, at, _, _ = door.ray_cast(Vector((3, *grip)), Vector((-1, 0, 0)))
    handle = Vector(((at.x if hit else wide) + 0.02, *grip))
    o = bpy.data.objects[body_name]
    if side < 0:
        flip(o), flip(door)
        hinge.x, handle.x = -hinge.x, -handle.x
    door.data.transform(Matrix.Translation(-hinge))
    door.location = hinge
    return o, door, handle


def flip(o):
    o.data.transform(Matrix.Scale(-1, 4, (1, 0, 0)))
    o.data.flip_normals()
    bpy.context.view_layer.update()


def has_card(door, poly, belt, seat):
    """True when the source has its own panel on the inside of the door."""
    found = 0
    for r in range(4):
        for c in range(6):
            z = poly[0][1] + 0.12 + (belt - poly[0][1] - 0.2) * r / 3
            y = poly[0][0] + 0.15 + c * 0.1
            a, out, _, _ = door.ray_cast(Vector((3, y, z)), Vector((-1, 0, 0)))
            b, inner, _, _ = door.ray_cast(Vector((seat[0], y, z)), Vector((1, 0, 0)))
            found += a and b and out.x - inner.x > 0.03
    return found > 17


# ---- The driver's place ----------------------------------------------------------------------------------------------------------------------

def driver_place(o, spec):
    """Takes the source's steering wheel out, puts a new one there that turns, and dials in front of the driver."""
    at = np.array(spec["steer"])
    _, parts = parts_of(o)
    pick = np.zeros(len(o.data.vertices), bool)
    for idx, lo, hi in parts:
        c, d = (lo + hi) / 2, hi - lo
        if np.linalg.norm(c - at) < 0.13 and max(d) < (0.72 if spec.get("rim") else 0.56) and len(idx) > 20:
            pick[idx] = True
    faces = pick[np.array([p.vertices[0] for p in o.data.polygons])]
    axis = Vector(spec.get("column", (0, -0.90, 0.44))).normalized()
    if spec.get("fused_wheel"):
        from_middle = coords(o) - at
        along = from_middle @ np.array(axis)
        disc = (np.abs(along) < 0.055) & (np.linalg.norm(from_middle - np.outer(along, axis), axis=1) < 0.215)
        faces |= np.array([all(disc[i] for i in p.vertices) for p in o.data.polygons]) & (face_slots(o) != "trim")
    remove_faces(o, faces)
    wheel = made.steering_wheel(spec.get("rim", 0.185), spec.get("old_wheel", False))
    turn = Vector((0, 0, 1)).rotation_difference(axis).to_matrix().to_4x4()
    wheel.matrix_world = Matrix.Translation(Vector(at)) @ turn
    out = [wheel]
    if spec.get("dials"):
        away, up, width = spec["dials"]
        face, needles = made.dials(width)
        place = Matrix.Translation(Vector(at) - axis * away + Vector((0, 0, up))) @ turn
        face.matrix_world = place
        for n in needles:
            n.matrix_world = place @ Matrix.Translation(n.location)
        out += [face, *needles]
    return out


def dashboard(spec):
    """A plain dashboard with vents, a radio and a glove box, for a source that has none."""
    x, y, z = spec["steer"]
    half, front, top, low = spec["dash"]
    face = y + 0.17
    outline = [(front, top + 0.015), (face + 0.12, top + 0.03), (face + 0.02, top + 0.01), (face, top - 0.03), (face + 0.03, top - 0.14), (face + 0.03, top - 0.20), (face + 0.12, low)]
    steps = np.linspace(-half, half, 25)
    v = [(q, a, b - 0.05 * abs(q / half) ** 4) for q in steps for a, b in outline]
    n = len(outline)
    f = [(i * n + j, i * n + j + 1, (i + 1) * n + j + 1, (i + 1) * n + j) for i in range(len(steps) - 1) for j in range(n - 1)]
    parts = [add_mesh("dash", v, f, "trim", True)]
    for q in (-half * 0.86, -0.14, 0.14, half * 0.86):       # vents
        parts.append(made.box((q - 0.055, face + 0.000, top - 0.105), (0.11, 0.02, 0.06), 0.006, "plastic_dark"))
        for k in range(4):
            parts.append(made.box((q - 0.048, face - 0.004, top - 0.096 + k * 0.013), (0.096, 0.012, 0.004), 0.0, "metal_dark"))
    parts.append(made.box((-0.10, face + 0.005, top - 0.19), (0.20, 0.03, 0.06), 0.006, "plastic_dark"))
    for q in (-0.082, 0.082):
        knob = made.lathe([(-0.02, 0.0), (-0.02, 0.010), (0.004, 0.011)], "chrome", 20, "y")
        knob.data.transform(Matrix.Translation((q, face + 0.004, top - 0.16)))
        parts.append(knob)
    parts.append(made.box((-half * 0.82, face + 0.012, top - 0.225), (half * 0.55, 0.02, 0.10), 0.008, "trim"))
    parts.append(made.box((-0.10, face - 0.02, low - 0.02), (0.20, 0.30, top - low - 0.16), 0.02, "plastic_dark"))      # down to the gear lever
    stick = made.tube([(0, face - 0.12, low - 0.02), (0, face - 0.16, low + 0.17)], 0.006, "metal_dark")
    ball = made.lathe([(-0.02, 0.0), (-0.015, 0.016), (0.0, 0.021), (0.015, 0.016), (0.022, 0.0)], "plastic_dark", 20, "z")
    ball.data.transform(Matrix.Translation((0, face - 0.16, low + 0.18)))
    return join([*parts, stick, ball], "dashboard")


def take_interior(o, kit):
    """Seats, dashboard and door trim of the small hatchback, for models that are empty inside."""
    scale, right, front, up = kit
    before = set(bpy.data.objects)
    spec = SPEC["micra"]
    bpy.ops.import_scene.gltf(filepath=os.path.join(RAW, "micra.glb"))
    new = [x for x in bpy.data.objects if x not in before]
    meshes = []
    for x in [x for x in new if x.type == "MESH"]:
        m = x.matrix_world.copy()
        x.parent = None
        x.data = x.data.copy()
        x.data.transform(m)
        x.matrix_world = Matrix()
        meshes.append(x)
    for x in [x for x in new if x.type != "MESH"]:
        bpy.data.objects.remove(x)
    cabin = join(meshes, "cabin")
    remove_faces(cabin, np.array([matches(s, spec["drop"]) for s in face_slots(cabin)]))
    straighten(cabin, spec["front"])
    v = coords(cabin)
    size = spec["length"] / np.ptp(v[:, 1])
    mid = (v.min(0) + v.max(0)) / 2
    cabin.data.transform(Matrix.Scale(-1, 4, (1, 0, 0)) @ Matrix.Scale(size, 4) @ Matrix.Translation((-mid[0], -mid[1], -v[:, 2].min())))
    cabin.data.flip_normals()
    keep = np.zeros(len(cabin.data.vertices), bool)
    for idx, lo, hi in parts_of(cabin)[1]:
        keep[idx] = max(abs(lo[0]), abs(hi[0])) < 0.70 and not (lo[2] > 1.12 and lo[1] > 0.2)      # not the trim of the doors, nor the mirror
    slots = face_slots(cabin)
    first = np.array([p.vertices[0] for p in cabin.data.polygons])
    inner = lift_out(cabin, keep[first] & (slots == "Interior"), "inner")
    bpy.data.objects.remove(cabin)
    weld(inner)
    refine(inner, ["Interior"])
    inner.data.materials.clear()
    for s in ("seat", "trim"):
        inner.data.materials.append(slot(s))
    kinds = seat_faces(inner)
    for p in inner.data.polygons:
        p.material_index = 0 if kinds[p.index] else 1
    inner.data.transform(Matrix.Translation((right, front, up)) @ Matrix.Scale(scale, 4))
    return join([o, inner], o.name)


def seat_faces(o):
    """Which faces of a cabin belong to seats: pieces of a seat's size that stand behind the dashboard."""
    first = np.array([p.vertices[0] for p in o.data.polygons])
    seats = np.zeros(len(o.data.vertices), bool)
    for idx, lo, hi in parts_of(o)[1]:
        d, c = hi - lo, (lo + hi) / 2
        seats[idx] = c[1] < 0.32 and d[2] > 0.10 and 0.18 < d[0] < 1.45 and d[1] < 1.1 and 0.35 < c[2] < 1.25 and lo[2] > 0.18
    return seats[first]


# ---- Special cases ---------------------------------------------------------------------------------------------------------------------------

def tuk_strip(o):
    """Remove the gun mount above the roof bars and the painted unit marks and number plates."""
    import bmesh

    def clean(bm):
        bm.normal_update()
        decal = {i for i, m in enumerate(o.data.materials) if m and "number" in m.name}
        gone = [f for f in bm.faces if f.calc_center_median().z > 1.665 or (f.material_index in decal and abs(f.normal.x) > 0.75)]
        bmesh.ops.delete(bm, geom=gone, context="FACES")
        bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    edit(o, clean)


def tuk_hood(o):
    """The black canvas roof: arched, with short sides, seams, bows below it and a rear panel with a clear window."""
    v = coords(o)
    half = 0.60
    y_front, y_back = v[:, 1].max() - 0.62, v[:, 1].min() + 0.06
    stations = [(y_front + 0.12, 1.59, 0.50), (y_front + 0.02, 1.665, 0.555), (0.55, 1.705, 0.59), (0.35, 1.72, half), (0.0, 1.715, half + 0.005), (-0.35, 1.72, half + 0.01),
                (y_back + 0.42, 1.69, half + 0.01), (y_back + 0.16, 1.60, half), (y_back + 0.03, 1.40, half - 0.01), (y_back - 0.01, 1.18, half - 0.015), (y_back - 0.02, 0.98, half - 0.02)]
    rows = []
    for k, (y, z, w) in enumerate(stations):
        drop = 0.17 if k < 5 else 0.22 if k == 5 else 0.36 if k == 6 else 0.0
        sag = -0.012 if k in (2, 4) else 0.0                # canvas hangs a little between the bows
        rows.append([(-w, y, z - 0.10 - drop), (-w - 0.004, y, z - 0.10 - drop * 0.5), (-w, y, z - 0.10), (-w * 0.93, y, z - 0.035 + sag), (-w * 0.6, y, z + sag), (0, y, z + 0.015 + sag),
                     (w * 0.6, y, z + sag), (w * 0.93, y, z - 0.035 + sag), (w, y, z - 0.10), (w + 0.004, y, z - 0.10 - drop * 0.5), (w, y, z - 0.10 - drop)])
    n = len(rows[0])
    faces = [(i * n + j, i * n + j + 1, (i + 1) * n + j + 1, (i + 1) * n + j) for i in range(len(rows) - 1) for j in range(n - 1)]
    window = {(len(rows) - 3) * (n - 1) + j for j in (4, 5)}
    hood = add_mesh("hood", [p for r in rows for p in r], faces, "canvas")
    hood.data.materials.append(slot("window_glass"))
    for i in window:
        hood.data.polygons[i].material_index = 1
    for kind, args in (("SUBSURF", dict(levels=3, boundary_smooth="PRESERVE_CORNERS")), ("SOLIDIFY", dict(thickness=0.006, offset=-1))):
        mod = hood.modifiers.new(kind, kind)
        for key, val in args.items():
            setattr(mod, key, val)
        bpy.context.view_layer.objects.active = hood
        bpy.ops.object.modifier_apply(modifier=mod.name)
    hood.data.shade_smooth()
    parts = [hood]
    for y, z, w in (stations[3], stations[5], stations[7]):  # the bows and the seams over them
        parts.append(made.tube([(-w * 0.97, y, z - 0.22), (-w * 0.95, y, z - 0.09), (-w * 0.6, y, z - 0.028), (0, y, z - 0.012), (w * 0.6, y, z - 0.028), (w * 0.95, y, z - 0.09), (w * 0.97, y, z - 0.22)], 0.011, "metal_dark"))
    return join(parts, "hood")


def lorry_glass(o, name):
    """Faces the picture makes see-through become window glass."""
    alpha = colours_at_faces(o, image_of(f"{name}_body"))[:, 3]
    o.data.materials.append(slot("window_glass"))
    last = len(o.data.materials) - 1
    for i in np.nonzero(alpha < 0.85)[0]:
        o.data.polygons[int(i)].material_index = last


def clean_lorry(px, colour=True):
    """A plain box: no graffiti, no lettering, no foreign number plates. Places are in 1400ths of the picture, from the top left."""
    n = px.shape[0]

    def part(x0, y0, x1, y1):
        a = [round(q * n / 1400) for q in (x0, y0, x1, y1)]
        return slice(n - a[3], n - a[1]), slice(a[0], a[2])
    for place, source in (((688, 12, 888, 338), (424, 14, 668, 336)), ((164, 356, 370, 684), (424, 14, 668, 336)), ((570, 362, 612, 456), (520, 362, 562, 456)),
                          ((566, 500, 612, 594), (516, 500, 562, 594)), ((14, 280, 38, 320), (14, 326, 38, 366))):
        to, clean = px[part(*place)], px[part(*source)].copy()
        rows = np.linspace(0, clean.shape[0] - 1, to.shape[0]).astype(int)
        columns = np.linspace(0, clean.shape[1] - 1, to.shape[1]).astype(int)
        px[part(*place)] = clean[rows][:, columns]
    for place in ((768, 868, 798, 926), (852, 846, 882, 910)) if colour else ():
        px[part(*place)][..., :3] = (0.72, 0.70, 0.62)
    return px


def tuk_clean(px):
    """The body picture without unit marks."""
    h, w = px.shape[:2]
    for x0, y0, x1, y1 in ((0.225, 0.035, 0.33, 0.135), (0.245, 0.30, 0.32, 0.39)):
        px[int((1 - y1) * h):int((1 - y0) * h), int(x0 * w):int(x1 * w), :3] = px[int(0.8 * h), int(0.2 * w), :3]
    return px


def tuk_plate_off(px):
    """The number plate in the picture of the lamps becomes plain dark metal: the game hangs its own plates."""
    h = px.shape[0]
    yellow = (px[..., 0] > 0.55) & (px[..., 2] < 0.35) & (px[..., 1] > 0.35)
    low = np.zeros_like(yellow)
    low[:int(0.32 * h)] = True
    px[low & (yellow | (px[..., :3].max(-1) < 0.3))] = (0.03, 0.03, 0.03, 1)
    return px


def tintable(px, hue):
    """Paint in a picture becomes grey shades that the game multiplies with the colour of the vehicle; alpha says where the paint is."""
    line = np.clip(px[..., :3], 0, 1) ** 2.2
    main = line[..., hue]
    others = np.delete(line, hue, -1).max(-1)
    paint = np.clip(((main - others) / np.maximum(main, 0.01) - 0.25) / 0.35, 0, 1)
    paint = paint * paint * (3 - 2 * paint) * np.clip((main - 0.02) / 0.06, 0, 1)
    typical = np.median(main[paint > 0.9]) if (paint > 0.9).any() else 1.0
    grey = np.clip(main / typical, 0.2, 1.25) / 1.25
    out = np.empty_like(px)
    out[..., :3] = (line * (1 - paint[..., None]) + grey[..., None] * paint[..., None]) ** (1 / 2.2)
    out[..., 3] = np.maximum(paint, 4 / 255)                # some programs throw the colour away where alpha is nothing
    return out


# ---- Measures --------------------------------------------------------------------------------------------------------------------------------

def yup(v):
    """Blender to the axes of the glb."""
    return [round(float(v[0]), 4), round(float(v[2]), 4), round(float(-v[1]), 4)]


def lamps_of(objects, spec):
    """Middles of the lamps: clusters of the lamp slots at the front and the back, left and right."""
    out = []
    acts = {"lamp_front": "front", "lamp_brake": "brake", "lamp_turn": "turn", "lamp_reverse": "reverse"}
    points = {}
    for o in objects:
        slots = face_slots(o)
        c = face_centres(o) + np.array(o.matrix_world.translation)
        area = np.array([p.area for p in o.data.polygons])
        for s, use in acts.items():
            mask = np.array([q == s or q.endswith("_" + s) for q in slots])
            if mask.any():
                points.setdefault(use, []).append(np.column_stack([c[mask], area[mask]]))
    lo = min(coords(o)[:, 1].min() + o.location.y for o in objects)
    hi = max(coords(o)[:, 1].max() + o.location.y for o in objects)
    for use, lists in points.items():
        p = np.vstack(lists)
        for ways in (-1, 1):                                # towards -z is forwards in the glb
            if ways == -1 and use in ("brake", "reverse") or ways == 1 and use == "front":
                continue
            at_end = p[p[:, 1] > hi - 0.26 * (hi - lo)] if ways == -1 else p[p[:, 1] < lo + 0.22 * (hi - lo)]
            for side in (-1, 1):
                q = at_end[at_end[:, 0] * side > (0.12 if spec["wheels"] > 2 else -9)]
                if len(q) and q[:, 3].sum() > 2e-4:
                    m = np.average(q[:, :3], axis=0, weights=q[:, 3])
                    m[1] = q[:, 1].max() if ways == -1 else q[:, 1].min()
                    if spec["wheels"] == 2 and use != "turn":
                        m[0] = 0
                        if side == 1:
                            continue
                    out.append(dict(use=use, at=yup(m), ways=ways))
    have = {(q["use"], q["ways"]) for q in out}
    for use, x, y, z, ways in spec.get("lamps", []):        # those the source has no part for
        if (use, ways) not in have:
            for side in ((-1, 1) if x else (1,)):
                out.append(dict(use=use, at=yup((side * x, y, z)), ways=ways, worked_out=False))
    return out


def save_pictures(name, kept):
    """The pictures of the slots that keep one, as files of their own. Returns {slot: {what: file}}."""
    out = {}
    os.makedirs(os.path.join(OUT, "textures"), exist_ok=True)
    for s in kept:
        files = {}
        for what, socket in (("color", "Base Color"), ("normal", "Normal"), ("surface", "Roughness")):
            image = image_of(s, socket)
            if image is None:
                continue
            file = f"{s}_{what}.png"
            image.filepath_raw = os.path.join(OUT, "textures", file)
            image.file_format = "PNG"
            image.save()
            files[what] = "textures/" + file
        if s == "scooter_body":                             # the scan has no picture of its own for this: paint shines, the rest does not
            px = pixels(image_of(s))
            shine = bpy.data.images.new("shine", px.shape[1], px.shape[0], alpha=False, is_data=True)
            look = np.zeros_like(px)
            look[..., 1], look[..., 3] = 0.62 - 0.30 * px[..., 3], 1
            shine.pixels.foreach_set(look.ravel())
            shine.filepath_raw, shine.file_format = os.path.join(OUT, "textures", f"{s}_surface.png"), "PNG"
            shine.save()
            files["surface"] = f"textures/{s}_surface.png"
        out[s] = files
    return out


# ---- All of it -------------------------------------------------------------------------------------------------------------------------------

def process(name, spec):
    o, badges = load(name, spec)
    if name == "tuktuk":
        tuk_strip(o)
    kept = name_slots(o, spec, name)
    front = None
    if name == "scooter":
        o, front, wheels = take_apart(o, "scooter_body")
    if name == "van":                                       # the lid of the tank stands open in the source
        lid = np.zeros(len(o.data.vertices), bool)
        for idx, lo, hi in parts_of(o)[1]:
            lid[idx] = lo[0] < -0.75 and hi[1] < 0             # nothing else reaches out this far behind the mirrors
        remove_faces(o, lid[np.array([p.vertices[0] for p in o.data.polygons])])
    if name == "bus":                                       # one picture for tyres and rims: sort the faces by it
        by = colours_at_faces(o, image_of("bus_wheels"))
        mine = face_slots(o) == "bus_wheels"
        o.data.materials.append(slot("rubber"))
        o.data.materials.append(slot("alloy"))
        last = len(o.data.materials) - 1
        for i in np.nonzero(mine)[0]:
            o.data.polygons[int(i)].material_index = last if by[i, 2] > 0.35 else last - 1
        kept.pop("bus_wheels")
    if name == "lorry":
        lorry_glass(o, name)
    if spec.get("red_behind"):                              # one clear lens for the lamps in front and behind
        o.data.materials.append(slot("lamp_brake"))
        for i in np.nonzero((face_slots(o) == "lamp_glass") & (face_centres(o)[:, 1] < 0))[0]:
            o.data.polygons[int(i)].material_index = len(o.data.materials) - 1
    if name == "tuktuk":
        by = colours_at_faces(o, image_of("tuktuk_shield"))  # red lenses share the picture of the windscreen
        o.data.materials.append(slot("lamp_brake"))
        for i in np.nonzero((face_slots(o) == "tuktuk_shield") & (by[:, 0] > by[:, 1] * 1.8) & (by[:, 0] > 0.3))[0]:
            o.data.polygons[int(i)].material_index = len(o.data.materials) - 1
        edit_image("tuktuk_body", tuk_clean)
        edit_image("tuktuk_lamps", tuk_plate_off)
    if name == "lorry":
        edit_image("lorry_body", clean_lorry)
        edit_image("lorry_body", lambda px: clean_lorry(px, False), "Normal")
    for s, hue in (("tuktuk_body", 0), ("corolla_e70_body", 0), ("lorry_body", 2), ("scooter_body", 0)):
        if s in kept:
            edit_image(s, lambda px, hue=hue: tintable(px, hue))
    if spec.get("cabin_split"):                             # the cabin is one material in the source: seats get their own
        o.data.materials.append(slot("seat"))
        mask = (face_slots(o) == spec["cabin_split"]) & seat_faces(o)
        for i in np.nonzero(mask)[0]:
            o.data.polygons[int(i)].material_index = len(o.data.materials) - 1
    if not front:
        wheels = split_wheels(o, spec)
    if name in ("bus", "lorry", "pulsar"):
        o = own_lamps(o, name)
    if badges:
        onto_body(badges, o)
    if spec.get("strip"):                                   # a flat sheet that hides the empty cabin
        low, high = spec["strip"]
        c = face_centres(o)
        flat = np.array([abs(p.normal.z) > 0.85 for p in o.data.polygons])
        remove_faces(o, flat & (c[:, 2] > low) & (c[:, 2] < high) & (abs(c[:, 0]) < 0.72) & (c[:, 1] > -1.3) & (c[:, 1] < 0.85))
    keep_shading = spec.get("keep_shading")
    if not keep_shading:
        weld(o)
        if spec.get("fair"):
            better_diagonals(o, {"car_paint"})
        for _ in range(spec.get("refine", 0)):
            refine(o, spec.get("refine_slots", ["car_paint", "paint_two", "paint_three", "window_glass", "chrome", "plastic_dark", "lamp_front", "lamp_brake", "lamp_glass", "trim_gloss", "metal_dark", "trim", "seat", "alloy", "alloy_dark"]))
        if spec.get("fair"):
            fair(o, {"car_paint"}, spec["fair"])
        turned = face_outwards(o, {"car_paint", "paint_two", "paint_three", "trim_gloss"})
        print("ZZ  ", turned, "pieces turned outside out")
    if spec.get("kit"):
        o = take_interior(o, spec["kit"])
    done = [dress_wheel(q, spec, spec["tread"]) for q in wheels]
    objects = {}
    extras = []
    if spec.get("dash"):
        extras.append(dashboard(spec))
    if spec["wheels"] == 4:
        rim = [(q[1], q[2], q[3]) for q in done]
        half = abs(done[0][1].x) + done[0][3] * 0.6
        v = coords(o)
        below, exhaust = made.underside(rim, spec["clearance"], spec["length"], half, v[:, 1].min() + 0.02, spec.get("exhaust", 1), spec.get("live_axle", False), spec.get("heavy", False))
        extras.append(below)
        if not spec.get("heavy"):
            for q in done:
                extras.append(made.wheel_liner(q[1], q[2], q[3] * 2, q[4]))
    else:
        exhaust = Vector(spec["exhaust_at"])
    if spec.get("floor"):                                   # the source is open below
        ys = [p[0] for p in spec["door"]]
        v = coords(o)
        sill = np.abs(v[(abs(v[:, 2] - spec["floor"]) < 0.12) & (v[:, 1] > min(ys)) & (v[:, 1] < max(ys)), 0])
        wide = np.percentile(sill, 75) - 0.06                # inside the sills, whatever sticks out further
        print("ZZ   floor", round(float(wide), 3), "of", round(float(sill.max()), 3))
        extras.append(made.box((-wide, min(ys) - 0.9, spec["floor"]), (2 * wide, max(ys) - min(ys) + 0.95, 0.02), 0, "trim"))
    if not keep_shading:
        give_edges(o, {"car_paint", "paint_two", "trim_gloss"})
        glass = lift_out(o, np.isin(face_slots(o), ["window_glass"]), "panes")
        if len(glass.data.polygons):
            thicken(glass, 0.004)
            o = join([o, glass], "body")
        else:
            bpy.data.objects.remove(glass)
    marks = {}
    if spec.get("steer"):
        for x in driver_place(o, spec):
            objects[x.name.split(".")[0]] = x
    if spec.get("door"):
        for side, node in ((1, "door_fr"), (-1, "door_fl")):
            if side < 0 and spec.get("one_door"):
                continue
            o, door, handle = cut_door(o, spec, side, node)
            objects[node] = door
            marks[node] = handle
    if name == "tuktuk":
        extras.append(tuk_hood(o))
    if spec.get("fork"):                                    # bars, fork, lamp and front mudguard turn together
        first = np.array([p.vertices[0] for p in o.data.polygons])
        mask = np.zeros(len(o.data.vertices), bool)
        low, high = spec["fork"]["box"]
        for idx, lo, hi in parts_of(o)[1]:
            mask[idx] = all(lo[k] >= low[k] and hi[k] <= high[k] for k in range(3))
        fork = lift_out(o, mask[first], "steering")
        at, axis = Vector(spec["fork"]["at"]), Vector(spec["fork"]["axis"]).normalized()
        frame = Matrix.Translation(at) @ Vector((0, 0, 1)).rotation_difference(axis).to_matrix().to_4x4()
        fork.data.transform(frame.inverted())
        fork.matrix_world = frame
        objects["steering"] = fork
    if front:
        objects["steering"] = front
    o = join([o, *extras], "body")
    objects = {"body": o, **objects}
    if badges:
        weld(badges)
        objects["badges"] = badges
    for q in done:
        objects[q[0].name] = q[0]
        if q[5]:
            objects[q[5].name] = q[5]

    # Stretch: some sources are too flat, or too wide and too tall for their length. Wheels only change size.
    sx, sz = spec.get("stretch", (1, 1))
    if (sx, sz) != (1, 1):
        for node, x in objects.items():
            m = x.matrix_world.copy()
            m.translation = Vector((m.translation.x * sx, m.translation.y, m.translation.z * sz))
            if node.startswith(("wheel_", "hub_")):
                x.data.transform(Matrix.Scale(sz if sz < 1 else 1, 4))
            elif node == "steering" or node.startswith(("needle", "dials")):
                pass
            else:
                x.data.transform(Matrix.Diagonal((sx, 1, sz, 1)))
            x.matrix_world = m
        for h in marks.values():
            h.x, h.z = h.x * sx, h.z * sz
        exhaust = Vector((exhaust.x * sx, exhaust.y, exhaust.z * sz))
        for q in done:
            q[1] = Vector((q[1].x * sx, q[1].y, q[1].z * sz))
            if sz < 1:
                q[2], q[3] = q[2] * sz, q[3] * sz
        down = min(q[1].z - q[2] for q in done)              # a body that got taller must not lift the wheels off the ground
        if abs(down) > 1e-4:
            for q in done:
                q[1].z -= down
                q[0].location.z -= down
                if q[5]:
                    q[5].location.z -= down
    bpy.context.view_layer.update()

    plates = {}
    for end, (up, along, lean) in spec["plates"].items():
        p = made.plate(spec.get("plate_width", 0.52))
        if end == "front":
            p.data.transform(Matrix.Rotation(math.pi, 4, "Z"))
        # Set it on the surface that is really there.
        y = along
        ahead = 1 if end == "front" else -1
        hits = []
        for x in (-0.12, 0.0, 0.12):
            for z in (-0.02, 0.02):
                hit, at, _, _ = o.ray_cast(Vector((x, along + ahead * 0.5, up * sz + z)), Vector((0, -ahead, 0)))
                if hit and abs(at.y - along) < 0.12:
                    hits.append(at.y)
        if hits:
            y = max(hits) if ahead > 0 else min(hits)
        p.rotation_euler = (-lean if end == "back" else lean, 0, 0)
        p.location = (0, y + ahead * 0.010, up * sz)
        p.name = p.data.name = "plate_" + end
        objects[p.name] = p
        plates[end] = dict(at=yup(p.location), lean=lean, width=spec.get("plate_width", 0.52))

    # Glass cannot be Nanite, so it gets objects of its own.
    for node in [k for k in objects if k == "body" or k.startswith("door") or k in ("steering", "hood")]:
        x = objects[node]
        mask = np.isin(face_slots(x), GLASS)
        if mask.any() and not mask.all():
            g = lift_out(x, mask, "glass" if node == "body" else node + "_glass")
            if node != "body":
                g.parent = x
                g.matrix_parent_inverse = Matrix()
                g.matrix_basis = Matrix()
            objects[g.name] = g

    for x in objects.values():                               # only the slots that are used, in one order
        used = sorted(set(face_slots(x)))
        slots = face_slots(x)
        number = {s: i for i, s in enumerate(used)}
        mats = [bpy.data.materials[s] for s in used]
        x.data.materials.clear()
        for m in mats:
            x.data.materials.append(m)
        x.data.polygons.foreach_set("material_index", np.array([number[s] for s in slots], np.int32))
        x.data.validate()
    pictures = save_pictures(name, kept)

    bpy.context.view_layer.update()
    solid = [x for k, x in objects.items() if not k.startswith(("needle", "badges"))]
    every = world_verts([x for k, x in objects.items() if k == "body"])
    seat = spec["seat"]
    parts = {}
    for k, x in objects.items():
        tris = sum(len(p.vertices) - 2 for p in x.data.polygons)
        parts[k] = dict(pivot=yup(x.matrix_world.translation), slots=[m.name for m in x.data.materials], tris=tris)
        if x.parent:
            parts[k]["parent"] = x.parent.name
        if k in marks:
            parts[k]["handle"] = yup(marks[k])
    if "steering" in objects:
        axis = objects["steering"].matrix_world.to_3x3() @ Vector((0, 0, 1))
        parts["steering"]["axis"] = yup(axis)
        if spec["wheels"] == 2:
            parts["steering"]["carries"] = "wheel_fc"
    info = dict(
        file=f"{name}.glb", source=f"data/raw/glb/{spec.get('source', name)}.glb", tris=sum(p["tris"] for p in parts.values()),
        size=[round(float(q), 3) for q in (2 * np.percentile(np.abs(every[:, 0]), 98), every[:, 2].max(), np.ptp(every[:, 1]))],
        wheels=[dict(name=q[0].name, at=yup(q[1]), radius=round(q[2], 4), width=round(q[3] * 2, 3)) for q in done],
        driver=yup((seat[0] * sx, seat[1], seat[2] * sz)), passengers=[yup((p[0] * sx, p[1], p[2] * sz)) for p in spec["passengers"]],
        exhaust=yup(exhaust), lamps=lamps_of(solid, spec), plates=plates, parts=parts, pictures=pictures)
    if spec.get("bars"):
        info["bars"], info["pegs"] = yup(spec["bars"]), yup(spec["pegs"])

    bpy.ops.object.select_all(action="DESELECT")
    for x in objects.values():
        x.select_set(True)
    os.makedirs(OUT, exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, f"{name}.glb"), use_selection=True, export_yup=True, export_apply=True,
                              export_image_format="NONE", export_animations=False, export_tangents=False,
                              export_vertex_color="NONE")
    turned = turn_to_normals(os.path.join(OUT, f"{name}.glb"))
    with open(os.path.join(OUT, f"{name}.json"), "w") as f:
        json.dump(info, f, indent=1)
    print("ZZ", name, info["tris"], "triangles", info["size"], [w["at"] + [w["radius"]] for w in info["wheels"]], len(info["lamps"]), "lamps,", turned, "triangles turned")


bad = 0
for vehicle in sys.argv[sys.argv.index("--") + 1:]:
    try:
        process(vehicle, SPEC[vehicle])
    except Exception:                                        # say so and go on with the next one
        bad = 1
        print("ZZ FAILED", vehicle)
        traceback.print_exc()
sys.exit(bad)
