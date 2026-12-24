"""Blender: turn downloaded vehicles into game ready GLB files.

Each vehicle ends up in metres, nose along +Y (Godot -Z), centred, wheels on the ground, with one object named
`body` and one per wheel (`wheel_fl`, ...). Materials get role names so the game can repaint them.

Usage: blender -b -P vehicles.py -- <raw glb folder> <output folder> <preview folder> [names]
"""
import json
import math
import os
import re
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector

RAW, OUT, SHOTS, *ONLY = sys.argv[sys.argv.index("--") + 1:]

# front: rough direction of the nose in the source file. roles: first matching pattern wins, others keep their look.
# mirror: the source has the steering wheel on the left; Sri Lanka drives on the left, with the wheel on the right.
# door: outline of the driver's door seen from the side, (metres to the front, metres up). steer: middle of the steering wheel.
# rim: radius of a new steering wheel that replaces the one in the source. grip: the handle on the door. seat: where the driver's hips are. tall: stretch upwards (source too flat). kit: (scale, right, front, up) for an interior from the Micra.
# weld: the source is drawn in patches that do not join, see weld().
SPEC = {
    "tuktuk": dict(length=2.70, front=(0, -1), drop="MiniGun", wheels=3, tris=60000,
                   roles={"LIGHT_GLASS": "Lights_Winshield"}),
    "pulsar": dict(length=2.0, front=(0, 1), wheels=2, tris=26000, roles={"GLASS": "^glass"}),
    "lorry": dict(length=5.9, front=(0, 1), mirror=True, steer=(0.66, 2.19, 1.70), rim=0.235, belt=1.4, seat=(0.68, 1.78, 1.3), grip=(1.5, 1.26), door=[(1.3, 1.02), (1.3, 2.36), (2.17, 2.36), (2.3, 2.28), (2.45, 2.05), (2.62, 1.72), (2.7, 1.5), (2.72, 1.02)], wheels=4, tris=46000, roles={}),
    "bus": dict(length=10.4, front=(1, 0), mirror=True, steer=(0.6, 4.43, 1.29), belt=1.27, seat=(0.6, 3.92, 1.05), grip=(3.6, 1.0), door=[(3.46, 0.9), (3.46, 2.2), (4.53, 2.2), (4.53, 0.9)], wheels=4, tris=56000,
                roles={"RUBBER": "rezina", "CHROME": "chrome", "GLASS": "^glass", "LIGHT_F": "^light$", "SEAT": "^seat"}),
    "van": dict(length=3.3, front=(-0.77, -0.64), drop="Zemin", mirror=True, steer=(0.34, 1.09, 1.2), seat=(0.36, 0.84, 0.88), floor=0.7, grip=(0.61, 1.07), door=[(0.5, 0.68), (0.455, 0.75), (0.445, 1.0), (0.45, 1.16), (0.475, 1.21), (0.47, 1.655), (0.95, 1.65), (1.03, 1.61), (1.15, 1.49), (1.3, 1.31), (1.4, 1.17), (1.43, 1.05), (1.45, 0.8), (1.45, 0.68)], wheels=4, tris=50000,
                roles={"PAINT": "S_Boya", "RUBBER": "Tires", "RIM": "^Rims", "GLASS": "Material_326", "CHROME": "Chrome|mirror",
                       "BLACK": "^Black|13_-|Gray"}),
    "corolla_e80": dict(length=4.18, front=(0, -1), tall=1.09, floor=0.27, steer=(0.33, 0.34, 0.87), seat=(0.33, 0.05, 0.49), grip=(-0.09, 0.75), door=[(-0.19, 0.28), (-0.185, 0.5), (-0.2, 0.68), (-0.225, 0.86), (-0.265, 1.0), (-0.325, 1.222), (0.22, 1.222), (0.27, 1.19), (0.5, 0.99), (0.7, 0.81), (0.77, 0.76), (0.8, 0.6), (0.805, 0.46), (0.8, 0.28)], wheels=4, tris=60000,
                        roles={"PAINT": "^body", "RIM": "velg", "CHROME": "chrome|mirror|bohlam", "GLASS": "^glass",
                               "LIGHT_R": "stoplamp", "LIGHT_A": "^sign", "LIGHT_F": "headlights", "BLACK": "black|underbody",
                               "RUBBER": "^material", "TRIM": "^interior"}),
    "corolla_e70": dict(length=4.23, front=(0, 1), mirror=True, steer=(0.39, 0.46, 0.9), seat=(0.37, 0.07, 0.52), grip=(0.02, 0.79), door=[(-0.14, 0.36), (-0.13, 0.62), (-0.145, 0.85), (-0.165, 1.1), (-0.18, 1.313), (0.31, 1.313), (0.52, 1.11), (0.7, 0.97), (0.79, 0.9), (0.83, 0.8), (0.835, 0.6), (0.825, 0.45), (0.8, 0.36)], wheels=4, tris=60000,
                        roles={"RIM": "Aluminium", "GLASS": "Glass_Clear|Material_53", "BLACK": "Plane007|Acrylic|Material_56"}),
    "micra": dict(length=4.0, front=(-1, 0), drop="ground_occlu", mirror=True, steer=(0.32, 0.36, 0.92), seat=(0.36, 0.0, 0.56), grip=(-0.15, 0.865), door=[(-0.34, 0.315), (-0.32, 0.5), (-0.325, 0.75), (-0.34, 0.9), (-0.375, 1.05), (-0.41, 1.3), (-0.42, 1.38), (0.0, 1.365), (0.2, 1.31), (0.45, 1.2), (0.64, 1.105), (0.7, 0.98), (0.74, 0.9), (0.755, 0.7), (0.74, 0.5), (0.7, 0.315)], wheels=4, tris=60000,
                  roles={"PAINT": "^material$", "RIM": "^alloy", "GLASS": "^Glass", "LIGHT_R": "LightGlassRed|light_rear",
                         "LIGHT_F": "^LightGlass|^Lights|light_fog|light_chev", "LIGHT_A": "light_orange", "CHROME": "Chromes",
                         "BLACK": "Plastic|plastics|Secondary|light_black|material_21"}),
    "tucson": dict(length=4.48, front=(0, -1), mirror=True, steer=(0.45, 0.44, 1.06), seat=(0.42, 0.05, 0.66), grip=(-0.08, 0.97), door=[(-0.265, 0.4), (-0.26, 0.8), (-0.275, 1.0), (-0.28, 1.15), (-0.32, 1.53), (-0.05, 1.525), (0.15, 1.48), (0.35, 1.39), (0.55, 1.255), (0.7, 1.15), (0.78, 1.08), (0.79, 0.95), (0.8, 0.8), (0.76, 0.6), (0.75, 0.4)], wheels=4, tris=40000,
                   roles={"PAINT": "varnish", "RUBBER": "wheel_rubber", "GLASS": "^glass", "CHROME": "chrome|mirror",
                          "RIM": "^metal", "LIGHT_R": "brakelights", "LIGHT_F": "front_lamps|rearlights_white",
                          "LIGHT_A": "blinker", "BLACK": "black_plastic|panel|sits"}),
    "sportage": dict(length=4.44, front=(0, -1), floor=0.42, kit=(1.0, 0.02, -0.12, 0.13), steer=(0.34, 0.26, 1.02), seat=(0.36, -0.07, 0.69), grip=(-0.09, 1.0), door=[(-0.275, 0.41), (-0.25, 0.65), (-0.25, 0.9), (-0.265, 1.1), (-0.305, 1.51), (0.0, 1.5), (0.17, 1.46), (0.33, 1.4), (0.5, 1.29), (0.66, 1.19), (0.82, 1.1), (0.84, 1.0), (0.845, 0.75), (0.83, 0.55), (0.81, 0.41)], wheels=4, tris=50000,
                     roles={"PAINT": "ethihad_gold|DoorFrRigh", "RUBBER": "^balck|wheel_rb", "GLASS": "window_glass",
                            "RIM": "^Wheel", "CHROME": "chrome", "LIGHT_R": "Translucent_Glass_Gray$",
                            "LIGHT_F": "Glass_lights|lamp__car", "BLACK": "Plastic_Black|motor|Interior|boot"}),
    "chr": dict(length=4.39, weld=True, front=(0, -1), mirror=True, steer=(0.38, 0.33, 1.1), seat=(0.4, -0.04, 0.68), deep=0.34, grip=(-0.16, 1.0), door=[(-0.36, 0.54), (-0.36, 0.9), (-0.37, 1.15), (-0.42, 1.46), (-0.1, 1.465), (0.1, 1.43), (0.3, 1.36), (0.55, 1.24), (0.75, 1.13), (0.8, 1.08), (0.84, 0.95), (0.8, 0.75), (0.72, 0.6), (0.66, 0.46)], wheels=4, tris=50000,
                roles={"PAINT": "carpaint", "RUBBER": "^tire", "GLASS": "windowglass", "LIGHT_F": "clearglass",
                       "LIGHT_R": "redglass", "LIGHT_A": "orangeglass", "RIM": "^material|brakedisk|mattemetal",
                       "CHROME": "chrome|mirror", "BLACK": "^black|rim_second|interior"}),
    "sedan": dict(length=4.40, weld=True, front=(0, -1), floor=0.3, strip=(0.8, 1.06), kit=(0.98, 0.0, -0.02, -0.08), steer=(0.32, 0.36, 0.79), seat=(0.36, -0.02, 0.47), grip=(-0.04, 0.81), door=[(-0.16, 0.3), (-0.14, 0.37), (-0.17, 0.6), (-0.2, 0.85), (-0.235, 1.0), (-0.3, 1.3), (0.0, 1.265), (0.16, 1.22), (0.4, 1.12), (0.6, 1.02), (0.79, 0.915), (0.825, 0.8), (0.835, 0.6), (0.82, 0.4), (0.8, 0.3)], wheels=4, tris=20000,
                  roles={"PAINT": "Clearcoat", "RUBBER": "Tires", "RIM": "Alloy", "GLASS": "Windows", "LIGHT_R": "Chrome_Red",
                         "CHROME": "Chrome|Mirror", "BLACK": "Black"}),
}


def world_verts(objs):
    out = []
    for o in objs:
        co = np.empty(len(o.data.vertices) * 3)
        o.data.vertices.foreach_get("co", co)
        m = np.array(o.matrix_world)
        out.append(co.reshape(-1, 3) @ m[:3, :3].T + m[:3, 3])
    return np.vstack(out)


def join(objs, name):
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    if len(objs) > 1:
        bpy.ops.object.join()
    o = bpy.context.view_layer.objects.active
    o.name = o.data.name = name
    return o


def straighten(o, front):
    """Rotate about Z so the nose points along +Y, using the tightest box around the footprint."""
    v = world_verts([o])[:, :2]
    best = None
    for deg in np.arange(0, 90, 0.5):
        a = math.radians(deg)
        r = v @ np.array([[math.cos(a), -math.sin(a)], [math.sin(a), math.cos(a)]])
        area = np.ptp(r[:, 0]) * np.ptp(r[:, 1])
        if best is None or area < best[0]:
            best = (area, a)
    flat = np.ptp(v[:, 0]) * np.ptp(v[:, 1])
    if flat < best[0] * 1.08:                               # already square to the axes, mirrors just skew the box
        best = (flat, 0.0)
    angles = [-best[1] + k * math.pi / 2 for k in range(4)]
    f = Vector((*front, 0)).normalized()
    turn = max(angles, key=lambda a: (Matrix.Rotation(a, 3, "Z") @ f).y)
    o.data.transform(Matrix.Rotation(turn, 4, "Z") @ o.matrix_world)
    o.matrix_world = Matrix()


def parts_of(o):
    """Connected pieces of a mesh as (vertex indices, low corner, high corner)."""
    me = o.data
    n = len(me.vertices)
    parent = np.arange(n)
    edges = np.empty(len(me.edges) * 2, int)
    me.edges.foreach_get("vertices", edges)
    edges = edges.reshape(-1, 2)
    co = world_verts([o])
    # Seams split vertices, so tie together the ones that share a position.
    _, same = np.unique(np.round(co / 0.0008).astype(np.int64), axis=0, return_inverse=True)
    first = np.full(same.max() + 1, n)
    np.minimum.at(first, same.ravel(), np.arange(n))
    edges = np.vstack([edges, np.column_stack([np.arange(n), first[same.ravel()]])])
    while True:                                             # label propagation over the edges
        low = np.minimum(parent[edges[:, 0]], parent[edges[:, 1]])
        new = parent.copy()
        np.minimum.at(new, edges[:, 0], low)
        np.minimum.at(new, edges[:, 1], low)
        new = new[new]
        if (new == parent).all():
            break
        parent = new
    order = np.argsort(parent, kind="stable")
    cut = np.r_[0, np.nonzero(np.diff(parent[order]))[0] + 1, n]
    return co, [(order[a:b], co[order[a:b]].min(0), co[order[a:b]].max(0)) for a, b in zip(cut, cut[1:])]


def find_wheels(o, count):
    """Locate tyres: round pieces that touch the ground. Returns [(centre, radius, half width)]."""
    co, parts = parts_of(o)
    floor = co[:, 2].min()
    height = np.ptp(co[:, 2])
    found = []
    for _, lo, hi in parts:
        d = hi - lo
        if d[1] < 0.12 * height or d[2] < 0.12 * height or not 0.85 < d[1] / max(d[2], 1e-6) < 1.18:
            continue
        if lo[2] - floor > 0.06 * height or d[0] > 0.92 * d[1]:
            continue
        c = (lo + hi) / 2
        for f in found:
            if np.hypot(f[0][1] - c[1], f[0][2] - c[2]) < 0.3 * d[1] and abs(f[0][0] - c[0]) < 0.6 * d[1]:
                if d[2] / 2 > f[1]:
                    f[0], f[1] = c, d[2] / 2
                f[2] = max(f[2], d[0] / 2)
                break
        else:
            found.append([c, d[2] / 2, d[0] / 2])
    found.sort(key=lambda f: -f[1])
    return co, parts, found[:count]


def split_wheels(o, count):
    co, parts, wheels = find_wheels(o, count)
    if len(wheels) != count:
        print(f"ZZ   found {len(wheels)} wheels, wanted {count}")
    tag = np.full(len(co), -1)
    for idx, lo, hi in parts:
        c = (lo + hi) / 2
        for k, (w, r, half) in enumerate(wheels):
            reach = np.hypot(np.maximum(abs(lo[1] - w[1]), abs(hi[1] - w[1])), 0)
            tall = np.maximum(abs(lo[2] - w[2]), abs(hi[2] - w[2]))
            near = abs(c[0] - w[0]) < half + 0.07 * 1.0 if count > 2 else abs(c[0] - w[0]) < 0.12
            if reach < r * 1.05 and tall < r * 1.05 and near and (hi[0] - lo[0]) < 4 * half + 0.05:
                tag[idx] = k
    layer = o.data.attributes.new("wheel", "INT", "POINT")
    layer.data.foreach_set("value", tag.astype(np.int32))
    out = []
    for k, (w, r, half) in enumerate(wheels):
        bm = bmesh.new()
        bm.from_mesh(o.data)
        lay = bm.verts.layers.int["wheel"]
        bmesh.ops.delete(bm, geom=[v for v in bm.verts if v[lay] != k], context="VERTS")
        me = bpy.data.meshes.new("wheel")
        bm.to_mesh(me)
        bm.free()
        for m in o.data.materials:
            me.materials.append(m)
        me.transform(Matrix.Translation(-Vector(w)))
        x_side = "c" if count == 3 and abs(w[0]) < 0.2 or count == 2 else "r" if w[0] > 0 else "l"
        obj = bpy.data.objects.new(f"wheel_{'f' if w[1] > 0 else 'r'}{x_side}", me)
        obj.location = Vector(w)
        bpy.context.scene.collection.objects.link(obj)
        bpy.context.view_layer.update()
        if count == 4 and w[1] > 0:
            straighten_steered(obj, half)
        out.append((obj, float(r), float(half)))
    bm = bmesh.new()
    bm.from_mesh(o.data)
    lay = bm.verts.layers.int["wheel"]
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if v[lay] >= 0], context="VERTS")
    bm.to_mesh(o.data)
    bm.free()
    return out


def decimate(o, target):
    tris = sum(len(p.vertices) - 2 for p in o.data.polygons)
    if tris > target * 1.05:
        mod = o.modifiers.new("d", "DECIMATE")
        mod.ratio = target / tris
        bpy.context.view_layer.objects.active = o
        bpy.ops.object.modifier_apply(modifier="d")
    return sum(len(p.vertices) - 2 for p in o.data.polygons)


def strip_army_parts(o):
    """Remove the gun mount above the roof bars and the painted unit markings."""
    decal = {i for i, m in enumerate(o.data.materials) if m and "number" in m.name}
    bm = bmesh.new()
    bm.from_mesh(o.data)
    bm.normal_update()
    gone = [f for f in bm.faces if f.calc_center_median().z > 1.665
            or (f.material_index in decal and abs(f.normal.x) > 0.75)]
    bmesh.ops.delete(bm, geom=gone, context="FACES")
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    bm.to_mesh(o.data)
    bm.free()


def tuk_hood(o):
    """Black canvas roof of a Bajaj RE: arched top, short sides and a rear panel with a window."""
    v = world_verts([o])
    half = 0.60
    y_front, y_back = v[:, 1].max() - 0.62, v[:, 1].min() + 0.06
    stations = [(y_front + 0.10, 1.60, 0.50), (y_front, 1.67, 0.56), (0.35, 1.72, half), (-0.35, 1.72, half + 0.01),
                (y_back + 0.42, 1.69, half + 0.01), (y_back + 0.12, 1.58, half), (y_back + 0.02, 1.36, half - 0.01),
                (y_back - 0.02, 0.98, half - 0.02)]
    bm = bmesh.new()
    rows = []
    for k, (y, z, w) in enumerate(stations):
        side = 0.16 if k < 4 else 0.34 if k == 4 else 0.0
        row = [(-w, z - 0.10 - side), (-w, z - 0.10), (-w * 0.93, z - 0.035), (-w * 0.6, z), (0, z + 0.015),
               (w * 0.6, z), (w * 0.93, z - 0.035), (w, z - 0.10), (w, z - 0.10 - side)]
        rows.append([bm.verts.new((x, y, zz)) for x, zz in row])
    for a, b in zip(rows, rows[1:]):
        for i in range(len(a) - 1):
            bm.faces.new((a[i], a[i + 1], b[i + 1], b[i]))
    me = bpy.data.meshes.new("hood")
    bm.to_mesh(me)
    bm.free()
    mat = bpy.data.materials.new("CANVAS")
    mat.use_nodes = True
    b = mat.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (0.012, 0.012, 0.013, 1)
    b.inputs["Roughness"].default_value = 0.62
    me.materials.append(mat)
    hood = bpy.data.objects.new("hood", me)
    bpy.context.scene.collection.objects.link(hood)
    bpy.context.view_layer.objects.active = hood
    for kind, args in (("SUBSURF", dict(levels=2)), ("SOLIDIFY", dict(thickness=0.012))):
        mod = hood.modifiers.new(kind, kind)
        for key, val in args.items():
            setattr(mod, key, val)
        bpy.ops.object.modifier_apply(modifier=mod.name)
    me.shade_smooth()
    return hood


def edit_image(material, change, slot="Base Color"):
    """Rewrite one texture of a material with a numpy function (rows run bottom to top)."""
    node = bpy.data.materials[material].node_tree.nodes["Principled BSDF"].inputs[slot].links[0].from_node
    while node.type != "TEX_IMAGE":
        node = next(i for i in node.inputs if i.is_linked).links[0].from_node
    img = node.image
    px = np.empty(len(img.pixels), np.float32)
    img.pixels.foreach_get(px)
    img.pixels.foreach_set(change(px.reshape(img.size[1], img.size[0], 4)).ravel())
    img.pack()


def clear_unit_markings(px):
    h, w = px.shape[:2]
    for x0, y0, x1, y1 in ((0.225, 0.035, 0.33, 0.135), (0.245, 0.30, 0.32, 0.39)):
        px[int((1 - y1) * h):int((1 - y0) * h), int(x0 * w):int(x1 * w), :3] = px[int(0.8 * h), int(0.2 * w), :3]
    return px


def grey_rims(px):
    blue = px[..., 2] > px[..., 0] * 1.6
    px[blue, :3] = (px[blue, :3].mean(1) * 0.85)[:, None]
    return px


def clean_lorry(px, color=True):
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
    for place in ((768, 868, 798, 926), (852, 846, 882, 910)) if color else ():
        px[part(*place)][..., :3] = (0.72, 0.70, 0.62)
    return px


def glass_by_alpha(o):
    """Faces that the texture makes see-through become window glass; everything else becomes solid."""
    node = o.data.materials[0].node_tree.nodes["Principled BSDF"].inputs["Base Color"].links[0].from_node
    while node.type != "TEX_IMAGE":
        node = next(i for i in node.inputs if i.is_linked).links[0].from_node
    n = node.image.size[0]
    px = np.empty(len(node.image.pixels), np.float32)
    node.image.pixels.foreach_get(px)
    alpha = px.reshape(n, n, 4)[..., 3]
    uv = np.empty(len(o.data.loops) * 2)
    o.data.uv_layers[0].data.foreach_get("uv", uv)
    uv = uv.reshape(-1, 2)
    o.data.materials.append(part_material("GLASS", (0.02, 0.03, 0.03)))
    for p in o.data.polygons:
        u, v = uv[p.loop_start:p.loop_start + p.loop_total].mean(0) % 1
        if alpha[int(v * (n - 1)), int(u * (n - 1))] < 0.85:
            p.material_index = len(o.data.materials) - 1


def flip_text(px):
    return px[:, ::-1].copy()


def straighten_steered(obj, half):
    """Front wheels are sometimes modelled turned; rotate them back to run along Y."""
    v = world_verts([obj]) - np.array(obj.location)
    best = min(np.arange(-40, 40.5, 1), key=lambda d: np.ptp(
        v[:, 0] * math.cos(math.radians(d)) - v[:, 1] * math.sin(math.radians(d))) + abs(d) * 1e-4)
    if abs(best) > 2:
        obj.data.transform(Matrix.Rotation(math.radians(float(best)), 4, "Z"))


def edit(o, change):
    """Run a function on the mesh of an object as a bmesh."""
    bm = bmesh.new()
    bm.from_mesh(o.data)
    out = change(bm)
    bm.to_mesh(o.data)
    bm.free()
    o.data.update()
    return out


def lift_out(o, faces, name, keep=False):
    """Move faces (given by index) into a new object. Returns it."""
    pick = set(faces)
    me = o.data.copy()
    new = bpy.data.objects.new(name, me)
    me.name = name
    bpy.context.scene.collection.objects.link(new)

    def drop(bm, wanted):
        bm.faces.ensure_lookup_table()
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if (f.index in pick) != wanted], context="FACES")
        bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    edit(new, lambda bm: drop(bm, True))
    if not keep:
        edit(o, lambda bm: drop(bm, False))
    return new


def inside(poly, y, z):
    hit = False
    for (y0, z0), (y1, z1) in zip(poly, poly[1:] + poly[:1]):
        if (z0 > z) != (z1 > z) and y < (y1 - y0) * (z - z0) / (z1 - z0) + y0:
            hit = not hit
    return hit


def part_material(name, color):
    m = bpy.data.materials.get(f"ROLE_{name}") or bpy.data.materials.new(f"ROLE_{name}")
    m.use_nodes = True
    m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (*color, 1)
    return m


def add_mesh(name, verts, faces, material):
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    me.materials.append(material)
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    return o


def cut_door(o, poly, seat, grip, deep=0.17, belt=None):
    """Cut the driver's door out along its outline and give both the door and the opening some thickness."""
    ys, zs = [p[0] for p in poly], [p[1] for p in poly]
    belt = belt or zs[0] + (max(zs) - zs[0]) * 0.55
    bpy.context.view_layer.update()

    def skin(y, z):
        """How far to the right the outer surface is, just outside the outline."""
        for grow in (1.02, 1.05, 0.97, 0.93):
            cy, cz = (min(ys) + max(ys)) / 2, (min(zs) + max(zs)) / 2
            hit, at, normal, _ = o.ray_cast(Vector((3, cy + (y - cy) * grow, cz + (z - cz) * grow)), Vector((-1, 0, 0)))
            if hit and at.x > seat[0] + 0.12:
                return at.x
        return None
    xs = [skin(*p) for p in poly]
    known = [x for x in xs if x is not None]
    xs = [x if x is not None else sum(known) / len(known) for x in xs]
    wide = max(xs)

    def limit(z):                                           # only what is further out than this belongs to the door
        return wide - deep - max(0.0, z - belt) * 0.62

    def cut(bm):
        for (y0, z0), (y1, z1) in zip(poly, poly[1:] + poly[:1]):
            near = []
            for f in bm.faces:
                v = [q.co for q in f.verts]
                if max(q.x for q in v) < limit(max(z0, z1)) - 0.05:
                    continue
                if max(q.y for q in v) > min(y0, y1) - 0.01 and min(q.y for q in v) < max(y0, y1) + 0.01 \
                        and max(q.z for q in v) > min(z0, z1) - 0.01 and min(q.z for q in v) < max(z0, z1) + 0.01:
                    near.append(f)
            geom = near + list({e for f in near for e in f.edges}) + list({v for f in near for v in f.verts})
            bmesh.ops.bisect_plane(bm, geom=geom, dist=0.0004, plane_co=(0, y0, z0), plane_no=(0, z1 - z0, y0 - y1))
    edit(o, cut)
    co, parts = parts_of(o)
    whole = np.zeros(len(co), bool)                         # small parts that sit on the door go along in one piece: handle, mirror, trim
    never = np.zeros(len(co), bool)
    for idx, lo, hi in parts:
        c, d = (lo + hi) / 2, hi - lo
        near = lo[1] > min(ys) - 0.03 and hi[1] < max(ys) + 0.06 and lo[2] > min(zs) - 0.03 and hi[2] < max(zs) + 0.03
        if near and c[0] > limit(c[2]) - 0.03 and d[0] < 0.42:
            whole[idx] = True
        elif near and lo[0] < limit(c[2]) - 0.12:           # seat, console, steering wheel
            never[idx] = True
    faces = []
    for p in o.data.polygons:
        c = p.center
        if whole[p.vertices[0]] or (not never[p.vertices[0]] and c.x > limit(c.z) and inside(poly, c.y, c.z)):
            faces.append(p.index)
    door = lift_out(o, faces, "door")
    if deep > 0.2:                                          # an inner wall that hung across the opening: gone
        gone = [p.index for p in door.data.polygons if p.center.x < limit(p.center.z) + deep - 0.2]
        bpy.data.objects.remove(lift_out(door, gone, "gone"))
    # Edges: a strip along the outline, on the door and around the opening.
    n = len(poly)
    for target, thick, material, shrink in ((door, 0.055, part_material("BLACK", (0.03, 0.03, 0.03)), 0.997), (o, 0.10, part_material("PAINT", (0.8, 0.8, 0.8)), 1.003)):
        cy, cz = (min(ys) + max(ys)) / 2, (min(zs) + max(zs)) / 2
        ring = [(x - d, cy + (y - cy) * shrink, cz + (z - cz) * shrink) for d in (0.004, thick) for x, (y, z) in zip(xs, poly)]
        strip = add_mesh("strip", ring, [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)], material)
        join([target, strip], target.name)
    if not has_trim(door, poly, belt, seat):
        rows, columns = 9, 11
        verts = []
        for r in range(rows):
            z = zs[0] + 0.015 + (belt - zs[0] - 0.015) * r / (rows - 1)
            cross = sorted(y0 + (y1 - y0) * (z - z0) / (z1 - z0) for (y0, z0), (y1, z1) in zip(poly, poly[1:] + poly[:1]) if (z0 > z) != (z1 > z))
            for c in range(columns):
                y = cross[0] + 0.01 + (cross[-1] - cross[0] - 0.02) * c / (columns - 1)
                hit, at, _, _ = door.ray_cast(Vector((3, y, z)), Vector((-1, 0, 0)))
                verts.append((min(at.x if hit else wide, wide) - 0.05, y, z))
        quads = [(r * columns + c, (r + 1) * columns + c, (r + 1) * columns + c + 1, r * columns + c + 1) for r in range(rows - 1) for c in range(columns - 1)]
        card = add_mesh("card", verts, quads, part_material("TRIM", (0.1, 0.09, 0.08)))
        card.data.shade_smooth()
        pull = add_mesh("pull", *box((verts[4 * columns + 3][0] - 0.05, poly[0][0] + 0.18, belt - 0.13), (0.05, 0.42, 0.035)), part_material("BLACK", (0.03, 0.03, 0.03)))
        join([door, card, pull], "door")
    front = max(range(n), key=lambda i: ys[i] - abs(zs[i] - zs[0]) * 0.2)
    hinge = Vector((xs[front] - 0.03, ys[front], (zs[0] + belt) / 2))
    door.data.transform(Matrix.Translation(-hinge))
    door.location = hinge
    hit, at, _, _ = door.ray_cast(Vector((3, *grip)) - hinge, Vector((-1, 0, 0)))
    mark("mark_handle", ((at.x + hinge.x if hit else wide) + 0.02, *grip))
    return door


def unflip_badges(o):
    """After mirroring, turn badges, letters and number plates back, so that they can be read: small parts on the middle line,
    and rows of thin letters elsewhere on the front and the back."""
    co, parts = parts_of(o)
    end = abs(co[:, 1]).max()
    middle, letters = [], []
    for idx, lo, hi in parts:
        size, far = hi - lo, max(abs(lo[1]), abs(hi[1]))
        if far > end * 0.8 and size[0] < 0.25 and size[2] < 0.09 and size[1] < 0.05 and lo[2] > 0.5:
            letters.append((idx, lo, hi))                               # also those on the middle line: they may belong to a word
        elif far > end * 0.86 and abs(lo[0] + hi[0]) < 0.12 and 0.02 < size[0] < 0.95:
            middle.append(idx)
    words = []
    for idx, lo, hi in sorted(letters, key=lambda q: q[1][0]):          # letters closer than 6 cm belong to the same word
        near = [w for w in words if (lo - w[2]).max() < 0.06 and (w[1] - hi).max() < 0.06]
        words = [w for w in words if not any(w is q for q in near)]
        for w in near:
            idx, lo, hi = np.r_[idx, w[0]], np.minimum(lo, w[1]), np.maximum(hi, w[2])
        words.append((idx, lo, hi))
    turned = np.zeros(len(co), bool)
    for idx in middle + [w[0] for w in words if (w[2] - w[1])[0] < 0.6 and len(w[0]) > 3]:
        x, y = co[idx, 0], co[idx, 1]
        lean = np.polyfit(x, y, 1)[0] if np.ptp(x) > 0.01 else 0.0      # it lies on a slanted or round surface and has to stay on it
        there = x.min() + x.max() - x
        if np.ptp(x) > 0.2 and abs(x.min() + x.max()) > 0.12:           # a long word beside a lamp, which now hides its last letter
            there -= math.copysign(0.13, x.min() + x.max())
            co[idx, 1] += math.copysign(0.015, y.mean())                # the front bulges in the middle
        co[idx, 1] += lean * (there - x)
        co[idx, 0] = there
        turned[idx] = True
    for p in o.data.polygons:
        if turned[p.vertices[0]]:
            p.flip()
    print("ZZ turned", len(middle), "parts in the middle and", [np.round((w[1] + w[2]) / 2, 2).tolist() for w in words])
    o.data.vertices.foreach_set("co", co.ravel())
    o.data.update()


def weld(o, pattern):
    """Join the patches a painted body was drawn in, and shade it as one smooth surface. Unjoined patches each catch the light on their own."""
    want = {i for i, m in enumerate(o.data.materials) if m and re.search(pattern, m.name)}
    bm = bmesh.new()
    bm.from_mesh(o.data)
    before = len(bm.faces)
    for i in want:
        bmesh.ops.remove_doubles(bm, verts=list({v for f in bm.faces if f.material_index == i for v in f.verts}), dist=0.0008)
    print("ZZ welded", before - len(bm.faces), "faces of", before, "lost")
    bm.to_mesh(o.data)
    bm.free()
    bpy.context.view_layer.objects.active = o
    bpy.ops.mesh.customdata_custom_splitnormals_clear()
    o.data.shade_smooth()
    o.data.set_sharp_from_angle(angle=math.radians(34))


def box(at, size):
    """Corners and faces of a box with its low corner at `at`."""
    v = [(at[0] + x * size[0], at[1] + y * size[1], at[2] + z * size[2]) for z in (0, 1) for x, y in ((0, 0), (1, 0), (1, 1), (0, 1))]
    return v, [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]


def has_trim(door, poly, belt, seat):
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


def mark(name, at):
    """An empty that tells the game where something is."""
    e = bpy.data.objects.new(name, None)
    e.location = at
    e.empty_display_size = 0.05
    bpy.context.scene.collection.objects.link(e)
    return e


def free_steering(o, at, mirrored, rim=None):
    """The steering wheel becomes an object of its own that turns about its axis. A new one is made if the source has none."""
    at = Vector(at)
    _, parts = parts_of(o)
    pick = np.zeros(len(o.data.vertices), bool)
    for idx, lo, hi in parts:
        c, d = (lo + hi) / 2, hi - lo
        if np.linalg.norm(c - np.array(at)) < 0.13 and max(d) < (0.72 if rim else 0.56) and len(idx) > 20:
            pick[idx] = True
    faces = [p.index for p in o.data.polygons if pick[p.vertices[0]]]
    ring = None
    if rim:
        bpy.data.objects.remove(lift_out(o, faces, "old"))
    elif len(faces) > 60:
        wheel = lift_out(o, faces, "steering")
        v = world_verts([wheel])
        ring = v[np.argsort(-np.linalg.norm(v - v.mean(0), axis=1))[:len(v) // 2]]
        mid = (ring.min(0) + ring.max(0)) / 2
        axis = np.linalg.svd(ring - ring.mean(0), full_matrices=False)[2][2]
        axis = axis if axis[1] < 0 else -axis               # towards the driver
        far = float(np.percentile(np.linalg.norm(ring - mid, axis=1), 80))
    clean = ring is not None and 0.13 < far < 0.27 and abs(axis[0]) < 0.35
    if not clean or len(faces) < 700:                       # none, mixed up with other parts, or an octagon
        if clean:
            bpy.data.objects.remove(wheel)
        else:
            if ring is not None:
                join([o, wheel], o.name)
                o = bpy.context.view_layer.objects.active
            mid, axis = np.array(at), np.array((0, -0.88, 0.47) if not rim else (0, -0.55, 0.83))
        far = rim or 0.18
        bpy.ops.mesh.primitive_torus_add(major_radius=0.18, minor_radius=0.013, major_segments=40, minor_segments=10)
        wheel = bpy.context.view_layer.objects.active
        wheel.data.materials.append(part_material("BLACK", (0.03, 0.03, 0.03)))
        spokes = add_mesh("spokes", [(x * 0.175, y * 0.022, z) for z in (-0.012, 0.004) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
                          + [(x * 0.02, -0.175 if y < 0 else 0, z) for z in (-0.012, 0.004) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))],
                          [(0, 3, 2, 1), (4, 5, 6, 7), (8, 11, 10, 9), (12, 13, 14, 15), (0, 1, 5, 4), (2, 3, 7, 6)], part_material("BLACK", (0.03, 0.03, 0.03)))
        bpy.ops.mesh.primitive_cylinder_add(radius=0.055, depth=0.05, vertices=20, location=(0, 0, -0.012))
        hub = bpy.context.view_layer.objects.active
        hub.data.transform(hub.matrix_world)
        hub.matrix_world = Matrix()
        hub.data.materials.append(part_material("BLACK", (0.03, 0.03, 0.03)))
        wheel = join([wheel, spokes, hub], "steering")
        wheel.data.transform(Matrix.Scale(far / 0.18, 4))
        wheel.data.shade_smooth()
        new = True
    else:
        new = False
    turn = Vector((0, 0, 1)).rotation_difference(Vector(axis)).to_matrix().to_4x4()
    if not new:
        wheel.data.transform((Matrix.Translation(Vector(mid)) @ turn).inverted())
        if mirrored:                                        # the badge in the middle
            wheel.data.transform(Matrix.Scale(-1, 4, (1, 0, 0)))
            wheel.data.flip_normals()
    wheel.name = wheel.data.name = "steering"
    wheel.matrix_world = Matrix.Translation(Vector(mid)) @ turn
    mark("mark_rim", (far, 0, 0)).parent = wheel
    print("ZZ   steering", [round(float(q), 2) for q in mid], "radius", round(far, 3), "made" if new else "from the source")
    return wheel


def take_interior(o, kit):
    """Seats, dashboard and door trim of the Micra, for models that are empty inside."""
    scale, right, front, up = kit
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=os.path.join(OUT, "micra.glb"))
    new = [x for x in bpy.data.objects if x not in before]
    body = next(x for x in new if x.type == "MESH" and x.name.startswith("body"))
    wanted = {i for i, m in enumerate(body.data.materials) if m and m.name.startswith("Interior")}
    body.data.transform(body.matrix_world)
    body.matrix_world = Matrix()
    _, parts = parts_of(body)
    keep = np.zeros(len(body.data.vertices), bool)
    for idx, lo, hi in parts:
        if max(abs(lo[0]), abs(hi[0])) < 0.70 and not (lo[2] > 1.12 and lo[1] > 0.2):   # not the trim of the other doors, nor the mirror
            keep[idx] = True
    faces = [p.index for p in body.data.polygons if p.material_index in wanted and keep[p.vertices[0]]]
    inner = lift_out(body, faces, "inner")
    for x in new:
        bpy.data.objects.remove(x)
    for m in inner.data.materials:
        if m and m.name.startswith("Interior"):
            m.name = "KIT_INTERIOR"
    inner.data.transform(Matrix.Translation((right, front, up)) @ Matrix.Scale(scale, 4))
    join([o, inner], o.name)


def render(name):
    s = bpy.context.scene
    s.render.engine = "BLENDER_EEVEE"
    s.render.resolution_x, s.render.resolution_y = 520, 340
    s.view_settings.view_transform = "Standard"
    w = bpy.data.worlds.new("w")
    s.world = w
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.5, 0.56, 0.65, 1)
    sun = bpy.data.objects.new("s", bpy.data.lights.new("s", "SUN"))
    sun.data.energy, sun.rotation_euler = 2.2, (0.7, 0.2, 0.6)
    s.collection.objects.link(sun)
    cam = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
    s.collection.objects.link(cam)
    s.camera, cam.data.lens = cam, 50
    v = world_verts([o for o in s.objects if o.type == "MESH"])
    size = np.ptp(v, axis=0).max()
    mid = Vector(((v.min(0) + v.max(0)) / 2).tolist())
    for k, d in enumerate(((0.75, 1, 0.45), (-1, -0.8, 0.5), (1, 0, 0.08))):
        d = Vector(d).normalized()
        cam.location = mid + d * size * 1.75
        cam.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()
        s.render.filepath = os.path.join(SHOTS, f"{name}_{k}.png")
        bpy.ops.render.render(write_still=True)


def process(name, spec):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=os.path.join(RAW, f"{name}.glb"))
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.make_single_user(object=True, obdata=True)
    for o in list(bpy.context.scene.objects):
        if o.type == "MESH":
            m = o.matrix_world.copy()
            o.parent = None
            o.data.transform(m)
            o.matrix_world = Matrix()
            if m.determinant() < 0:
                o.data.flip_normals()
    for o in [o for o in bpy.context.scene.objects if o.type != "MESH"]:
        bpy.data.objects.remove(o)
    o = join([x for x in bpy.context.scene.objects if x.type == "MESH"], "body")
    if spec.get("drop"):
        bad = {i for i, m in enumerate(o.data.materials) if m and re.search(spec["drop"], m.name)}
        bm = bmesh.new()
        bm.from_mesh(o.data)
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.material_index in bad], context="FACES")
        bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
        bm.to_mesh(o.data)
        bm.free()
    straighten(o, spec["front"])
    v = world_verts([o])
    scale = spec["length"] / np.ptp(v[:, 1])
    mid = (v.min(0) + v.max(0)) / 2
    o.data.transform(Matrix.Scale(scale, 4) @ Matrix.Translation((-mid[0], -mid[1], -v[:, 2].min())))
    if spec.get("mirror"):                                  # left-hand traffic: doors on the left, driver on the right
        o.data.transform(Matrix.Scale(-1, 4, (1, 0, 0)))
        o.data.flip_normals()
        unflip_badges(o)
    if name == "tuktuk":
        strip_army_parts(o)
    if name == "van":                                       # its mirrors and towbar skew the footprint box
        _, _, axle = find_wheels(o, 4)
        a, b = sorted((w for w, _, _ in axle if w[1] < 0), key=lambda w: w[0])
        o.data.transform(Matrix.Rotation(-math.atan2(b[1] - a[1], b[0] - a[0]), 4, "Z"))
        v = world_verts([o])
        o.data.transform(Matrix.Translation((-(v[:, 0].min() + v[:, 0].max()) / 2, 0, 0)))
    wheels = split_wheels(o, spec["wheels"]) if spec["wheels"] else []
    for role, pattern in spec["roles"].items():
        for m in o.data.materials:
            if m and "|" not in m.name and not m.name.startswith("ROLE_") and re.search(pattern, m.name):
                m.name = f"ROLE_{role}"
    if spec.get("weld"):
        weld(o, "^ROLE_(PAINT|GLASS)")
    if name == "tuktuk":
        edit_image("Tuk_Bdy_02", clear_unit_markings)
    if name == "bus":
        edit_image("1616862037160", flip_text)
        edit_image("material_4", grey_rims)
    if spec.get("strip"):                                   # a flat sheet that hides the empty cabin
        low, high = spec["strip"]
        flat = [p.index for p in o.data.polygons if abs(p.normal.z) > 0.85 and low < p.center.z < high and abs(p.center.x) < 0.72 and -1.3 < p.center.y < 0.85]
        bpy.data.objects.remove(lift_out(o, flat, "sheet"))
    if name == "lorry":
        glass_by_alpha(o)
        edit_image("DefaultMaterial", clean_lorry)
        edit_image("DefaultMaterial", lambda px: clean_lorry(px, False), "Normal")
        bpy.data.materials["DefaultMaterial"].node_tree.nodes["Principled BSDF"].inputs["Alpha"].default_value = 1.0
        for link in list(bpy.data.materials["DefaultMaterial"].node_tree.nodes["Principled BSDF"].inputs["Alpha"].links):
            bpy.data.materials["DefaultMaterial"].node_tree.links.remove(link)
        letters = np.zeros(len(o.data.vertices), bool)      # the maker's name in raised letters, now the wrong way round
        for idx, lo, hi in parts_of(o)[1]:
            letters[idx] = lo[1] > 2.6 and 1.1 < lo[2] < 1.5 and (hi - lo).max() < 0.25 and hi[1] - lo[1] < 0.06
        bpy.data.objects.remove(lift_out(o, [p.index for p in o.data.polygons if letters[p.vertices[0]]], "letters"))
        # Its stored shading does not survive cutting.
        bpy.context.view_layer.objects.active = o
        bpy.ops.mesh.customdata_custom_splitnormals_clear()
        o.data.set_sharp_from_angle(angle=math.radians(38))
    if spec.get("kit"):
        take_interior(o, spec["kit"])
    if spec.get("floor"):                                   # the source is open below
        wide = max(p[0] for p in ((abs(v.co.x), 0) for v in o.data.vertices)) * 0.78
        ys = [p[0] for p in spec["door"]]
        join([o, add_mesh("floor", *box((-wide, min(ys) - 0.9, spec["floor"]), (2 * wide, max(ys) - min(ys) + 0.95, 0.02)), part_material("BLACK", (0.03, 0.03, 0.03)))], "body")
    extra = []
    if spec.get("steer"):
        extra.append(free_steering(o, spec["steer"], spec.get("mirror"), spec.get("rim")))
        mark("mark_seat", spec["seat"])
    if spec.get("door"):
        extra.append(cut_door(o, spec["door"], spec["seat"], spec["grip"], spec.get("deep", 0.17), spec.get("belt")))
    done = decimate(o, spec["tris"] - sum(min(len(w.data.polygons), 6000) for w, _, _ in wheels))
    if spec.get("tall"):
        for x in bpy.context.scene.objects:
            if x.parent or x.name.startswith("wheel_"):
                continue
            x.location.z *= spec["tall"]
            if x.type == "MESH" and x.name != "steering":
                x.data.transform(Matrix.Scale(spec["tall"], 4, (0, 0, 1)))
    for w, _, _ in wheels:
        done += decimate(w, 6000)
    if name == "tuktuk":
        tuk_hood(o)
    size = np.ptp(world_verts([x for x in bpy.context.scene.objects if x.type == "MESH"]), axis=0)
    info = dict(size=[round(float(q), 3) for q in size], tris=done,
                wheels={w.name: dict(at=[round(float(q), 3) for q in w.location], r=round(r, 3), half=round(h, 3))
                        for w, r, h in wheels})
    print("ZZ", name, json.dumps(info))
    render(name)
    bpy.ops.object.select_all(action="DESELECT")
    for x in bpy.context.scene.objects:
        x.select_set(x.type in ("MESH", "EMPTY"))
    bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, f"{name}.glb"), use_selection=True, export_yup=True,
                              export_apply=True, export_image_format="AUTO", export_animations=False, export_tangents=False)
    return info


for name, spec in SPEC.items():
    if not ONLY or name in ONLY:
        try:
            process(name, spec)
        except Exception as err:                            # report and go on with the next vehicle
            print("ZZ FAILED", name, repr(err))
