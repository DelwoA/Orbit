"""The scooter: a scan of a parked one, so everything is one skin with one picture. This takes it apart for vehicles.py. Runs inside Blender.

In the scan the bars are turned to the left. The front is cut off at the steering column, turned straight and becomes a part of its own; the
wheels, the stand and the mudflap go; stickers and the foreign number plate are painted over.
All places are in metres in the axes of Blender (right, front, up), measured on the scan at the length given in vehicle_spec.py.
"""
import math

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector

import vehicle_parts as made
from vehicle_mesh import edit, face_centres, fair, image_of, join, lift_out, pixels, remove_faces, reshade, slot, weld

COLUMN, AXIS, TURNED = Vector((0, 0.34, 1.0)), Vector((0, -0.42, 0.906)).normalized(), math.radians(44)
FRONT, BACK, RADIUS, RIM = Vector((0, 0.736, 0.216)), Vector((0, -0.565, 0.216)), 0.216, 0.130


def lit(name):
    """The scan comes as an unlit material: give its picture to an ordinary one."""
    t = bpy.data.materials[name].node_tree
    image = next(n.image for n in t.nodes if n.type == "TEX_IMAGE")
    t.nodes.clear()
    shader, picture, out = (t.nodes.new(k) for k in ("ShaderNodeBsdfPrincipled", "ShaderNodeTexImage", "ShaderNodeOutputMaterial"))
    shader.name, picture.image = "Principled BSDF", image
    t.links.new(picture.outputs["Color"], shader.inputs["Base Color"])
    t.links.new(shader.outputs["BSDF"], out.inputs["Surface"])


def seen_by(o, faces, size):
    """The texels that the chosen faces use, as a mask of size by size, rows from the bottom."""
    uv = np.empty(len(o.data.loops) * 2)
    o.data.uv_layers[0].data.foreach_get("uv", uv)
    uv = uv.reshape(-1, 3, 2)[faces]
    a, b = (q.ravel() for q in np.meshgrid(np.linspace(0, 1, 14), np.linspace(0, 1, 14)))
    keep = a + b <= 1
    a, b = a[keep][None, :, None], b[keep][None, :, None]
    at = uv[:, None, 0] * (1 - a - b) + uv[:, None, 1] * a + uv[:, None, 2] * b
    at = np.clip((at.reshape(-1, 2) % 1) * size, 0, size - 1).astype(int)
    mask = np.zeros((size, size), bool)
    mask[at[:, 1], at[:, 0]] = True
    return mask


def grown(mask, steps):
    for _ in range(steps):
        mask = mask | np.roll(mask, 1, 0) | np.roll(mask, -1, 0) | np.roll(mask, 1, 1) | np.roll(mask, -1, 1)
    return mask


def repaint(o, name):
    """No stickers, no badges, no foreign plate."""
    image = image_of(name)
    px = pixels(image)
    c = face_centres(o)
    x, y, z = abs(c[:, 0]), c[:, 1], c[:, 2]

    def area(faces):
        return grown(seen_by(o, faces, px.shape[0]), 1)
    r, g, b = px[..., 0], px[..., 1], px[..., 2]
    pale = (g > 0.27) & (r - g < 0.40)                      # not red and not dark
    blue = b > r + 0.02
    red = np.array((0.74, 0.035, 0.06))
    cowl = area((x > 0.12) & (y > -0.66) & (y < -0.17) & (z > 0.375) & (z < 0.64))
    strip = area((x > 0.10) & (y > -0.80) & (y < -0.62) & (z > 0.468) & (z < 0.60))
    guard = area((y > 0.5) & (z > 0.40) & (z < 0.64))
    shield = area((y > 0.33) & (y < 0.52) & (z > 0.62) & (z < 0.97))
    plate = area((x < 0.105) & (y < -0.70) & (z > 0.365) & (z < 0.535))
    for where, what, reach in ((cowl, pale, 7), (strip, pale, 5), (guard, pale | (r < 0.35), 3), (shield, blue & pale, 7)):
        px[where & grown(where & what, reach), :3] = red
    px[plate, :3] = red
    seat = area((y > -0.47) & (y < -0.37) & (z > 0.70) & (z < 0.80) & (x > 0.08)) | area((x < 0.06) & (y < -0.55) & (z > 0.69) & (z < 0.78))
    px[seat, :3] = (0.12, 0.12, 0.125)
    image.pixels.foreach_set(px.ravel())
    image.pack()


def cut(o, at, normal, near):
    """Split the faces near a plane along it, so that the parts end in a clean line."""
    def change(bm):
        faces = [f for f in bm.faces if near(f.calc_center_median())]
        geom = faces + list({e for f in faces for e in f.edges}) + list({v for f in faces for v in f.verts})
        bmesh.ops.bisect_plane(bm, geom=geom, dist=0.0002, plane_co=at, plane_no=normal)
        bmesh.ops.triangulate(bm, faces=bm.faces)
    edit(o, change)


def wheel(width):
    """A pressed steel wheel with five nuts and a drum: the rest, tyre included, comes from dress_wheel."""
    parts = [made.lathe([(-width * 0.40, RIM * 0.99), (-width * 0.36, RIM * 0.90), (-width * 0.10, RIM * 0.86), (0.004, RIM * 0.80), (0.012, RIM * 0.62), (0.004, RIM * 0.46), (0.004, 0.0)], "alloy", 64),
             made.lathe([(0.0, RIM * 0.80), (width * 0.12, RIM * 0.86), (width * 0.36, RIM * 0.90), (width * 0.40, RIM * 0.99)], "alloy", 64),
             made.lathe([(-0.050, 0.0), (-0.050, RIM * 0.70), (-0.004, RIM * 0.74)], "metal_dark", 48), made.lathe([(0.0, 0.026), (0.030, 0.024), (0.036, 0.0)], "chrome", 32)]
    for k in range(5):
        nut = made.lathe([(0.0, 0.0085), (0.014, 0.0085), (0.017, 0.0)], "chrome", 6)
        a = 2 * math.pi * k / 5
        nut.data.transform(Matrix.Translation((0.008, math.cos(a) * RIM * 0.52, math.sin(a) * RIM * 0.52)))
        parts.append(nut)
    return join(parts, "wheel")


def take_apart(o, name):
    """Returns the body, the front that steers and the wheels in the form of split_wheels()."""
    edit(o, lambda bm: bmesh.ops.triangulate(bm, faces=bm.faces))
    lit(name)
    repaint(o, name)
    weld(o)
    fair(o, {name}, 5)                                      # the scan is a little lumpy
    reshade(o, math.radians(50))
    neck = COLUMN - AXIS * 0.07
    cut(o, neck, AXIS, lambda c: c.y > 0.1 and c.z > 0.8)
    cut(o, Vector((0, 0.495, 0)), Vector((0, 1, 0)), lambda c: c.y > 0.4 and c.z < 0.62)
    cut(o, Vector((0, 0, 0.60)), Vector((0, 0, 1)), lambda c: c.y > 0.45 and 0.55 < c.z < 0.65)
    c = face_centres(o)
    above = (c - np.array(neck)) @ np.array(AXIS) > 0
    front = lift_out(o, (above & (c[:, 1] > 0) & (c[:, 2] > 0.86)) | ((c[:, 1] > 0.495) & (c[:, 2] < 0.60)), "steering")
    front.data.transform(Matrix.Translation(COLUMN) @ Matrix.Rotation(-TURNED, 4, AXIS) @ Matrix.Translation(-COLUMN))

    c = face_centres(front)
    far = np.hypot(c[:, 1] - FRONT.y, c[:, 2] - FRONT.z)
    scraps = (c[:, 2] < 0.7) & (((c[:, 1] < 0.63) & (c[:, 2] > 0.58)) | ((c[:, 1] < 0.49) & (c[:, 2] > 0.47)))     # ends of the rack that came along
    tread = (far > RADIUS * 0.66) & (far < RADIUS * 1.12) & (abs(c[:, 0]) < 0.092) & (c[:, 2] < 0.40)
    remove_faces(front, scraps | tread | ((far < RADIUS * 1.06) & (abs(c[:, 0]) < 0.060)))
    c = face_centres(front)
    out = np.array([p.normal.y for p in front.data.polygons])
    lens = (np.hypot(c[:, 0], c[:, 2] - 1.072) < 0.078) & (out > 0.0) & (c[:, 1] > 0.40)
    give(front, lens, "lamp_front")

    c = face_centres(o)
    x, y, z = c[:, 0], c[:, 1], c[:, 2]
    far = np.hypot(y - BACK.y, z - BACK.z)
    stand = (y > -0.02) & (y < 0.26) & (z < 0.252)
    flap = (y < -0.775) & (z < 0.345)
    rest = ((y < -0.655) & (z > 0.69)) | ((y < -0.35) & (z > 0.864)) | ((y < -0.58) & (z > 0.79) & (abs(x) > 0.125))                                                 # the rack and the pad for the back
    hidden = (far < RADIUS * 1.05) & (x < 0.062) & (z < 0.33)                                                       # the wheel, and a wall the scan made up beside it
    remove_faces(o, stand | flap | rest | hidden)
    c = face_centres(o)
    x, y, z = abs(c[:, 0]), c[:, 1], c[:, 2]
    give(o, (x < 0.10) & (y < -0.70) & (z > 0.545) & (z < 0.685), "lamp_brake")
    give(o, (x > 0.10) & (y < -0.685) & (z > 0.372) & (z < 0.462), "lamp_turn")
    give(o, (x > 0.125) & (y > 0.40) & (y < 0.53) & (z > 0.60) & (z < 0.71) & (np.array([p.normal.y for p in o.data.polygons]) > 0.1), "lamp_turn")
    # What the cuts leave open: the column between the bars and the shield, the arch over the back wheel, the end of the seat.
    column = made.tube([tuple(COLUMN - AXIS * 0.50), tuple(COLUMN + AXIS * 0.02)], 0.040, "metal_dark", 24)
    arch = made.wheel_liner(BACK + Vector((0.0, 0, 0.02)), RADIUS * 0.93, 0.10, 1)
    beam = made.box((0.035, BACK.y - 0.06, BACK.z - 0.05), (0.06, 0.30, 0.11), 0.02, "metal_dark")
    pad = made.box((-0.118, -0.672, 0.700), (0.236, 0.075, 0.138), 0.030, "seat")                                    # the torn end of the seat
    o = join([o, column, arch, beam, pad], "body")
    fork = made.tube([tuple(FRONT + Vector((0.075, 0, 0))), tuple(FRONT + Vector((0.075, -0.10, 0.22)))], 0.018, "metal_dark", 16)
    axle = made.tube([tuple(FRONT), tuple(FRONT + Vector((0.080, 0, 0)))], 0.014, "metal_dark", 16)
    front = join([front, fork, axle], "steering")
    turn = Matrix.Translation(COLUMN) @ Vector((0, 0, 1)).rotation_difference(AXIS).to_matrix().to_4x4()
    front.data.transform(turn.inverted())
    front.matrix_world = turn
    wheels = []
    for end, hub in (("f", FRONT), ("r", BACK)):
        w = wheel(0.09)
        w.data.transform(Matrix.Rotation(math.pi, 4, "Z"))  # the nuts to the left: fork and engine are on the right
        w.name = w.data.name = f"wheel_{end}c"
        wheels.append([w, Vector(hub), RADIUS, 0.045, 0])
    return o, front, wheels


def give(o, faces, name):
    """Another slot for some faces."""
    o.data.materials.append(slot(name))
    last = len(o.data.materials) - 1
    for i in np.nonzero(faces)[0]:
        o.data.polygons[int(i)].material_index = last
