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
SPEC = {
    "tuktuk": dict(length=2.70, front=(0, -1), drop="MiniGun", wheels=3, tris=60000,
                   roles={"LIGHT_GLASS": "Lights_Winshield"}),
    "pulsar": dict(length=2.0, front=(0, 1), wheels=2, tris=26000, roles={"GLASS": "^glass"}),
    "vespa": dict(length=1.80, front=(0, 1), wheels=0, tris=30000, roles={}),
    "lorry": dict(length=5.9, front=(0, 1), wheels=4, tris=46000, roles={}),
    "bus": dict(length=10.4, front=(1, 0), mirror=True, wheels=4, tris=56000,
                roles={"RUBBER": "rezina", "CHROME": "chrome", "GLASS": "^glass", "LIGHT_F": "^light$", "SEAT": "^seat"}),
    "van": dict(length=3.3, front=(-0.77, -0.64), drop="Zemin", wheels=4, tris=50000,
                roles={"PAINT": "S_Boya", "RUBBER": "Tires", "RIM": "^Rims", "GLASS": "Material_326", "CHROME": "Chrome|mirror",
                       "BLACK": "^Black|13_-|Gray"}),
    "corolla_e80": dict(length=4.18, front=(0, -1), wheels=4, tris=60000,
                        roles={"PAINT": "^body", "RIM": "velg", "CHROME": "chrome|mirror|bohlam", "GLASS": "^glass",
                               "LIGHT_R": "stoplamp", "LIGHT_A": "^sign", "LIGHT_F": "headlights", "BLACK": "black|underbody",
                               "RUBBER": "^material"}),
    "corolla_e70": dict(length=4.23, front=(0, 1), wheels=4, tris=60000,
                        roles={"RIM": "Aluminium", "GLASS": "Glass_Clear|Material_53", "BLACK": "Plane007|Acrylic|Material_56"}),
    "micra": dict(length=4.0, front=(-1, 0), drop="ground_occlu", wheels=4, tris=60000,
                  roles={"PAINT": "^material$", "RIM": "^alloy", "GLASS": "^Glass", "LIGHT_R": "LightGlassRed|light_rear",
                         "LIGHT_F": "^LightGlass|^Lights|light_fog|light_chev", "LIGHT_A": "light_orange", "CHROME": "Chromes",
                         "BLACK": "Plastic|plastics|Secondary|light_black|material_21"}),
    "tucson": dict(length=4.48, front=(0, -1), wheels=4, tris=40000,
                   roles={"PAINT": "varnish", "RUBBER": "wheel_rubber", "GLASS": "^glass", "CHROME": "chrome|mirror",
                          "RIM": "^metal", "LIGHT_R": "brakelights", "LIGHT_F": "front_lamps|rearlights_white",
                          "LIGHT_A": "blinker", "BLACK": "black_plastic|panel|sits"}),
    "sportage": dict(length=4.44, front=(0, -1), wheels=4, tris=50000,
                     roles={"PAINT": "ethihad_gold|DoorFrRigh", "RUBBER": "^balck|wheel_rb", "GLASS": "window_glass",
                            "RIM": "^Wheel", "CHROME": "chrome", "LIGHT_R": "Translucent_Glass_Gray$",
                            "LIGHT_F": "Glass_lights|lamp__car", "BLACK": "Plastic_Black|motor|Interior|boot"}),
    "chr": dict(length=4.39, front=(0, -1), wheels=4, tris=50000,
                roles={"PAINT": "carpaint", "RUBBER": "^tire", "GLASS": "windowglass", "LIGHT_F": "clearglass",
                       "LIGHT_R": "redglass", "LIGHT_A": "orangeglass", "RIM": "^material|brakedisk|mattemetal",
                       "CHROME": "chrome|mirror", "BLACK": "^black|rim_second|interior"}),
    "sedan": dict(length=4.40, front=(0, -1), wheels=4, tris=20000,
                  roles={"PAINT": "Clearcoat", "RUBBER": "Tires", "RIM": "Alloy", "GLASS": "Windows", "LIGHT_R": "Chrome_Red",
                         "CHROME": "Chrome|Mirror", "BLACK": "Black"}),
    "wagon": dict(length=4.02, front=(0, -1), wheels=4, tris=27000, roles={}),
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


def edit_image(material, change):
    """Rewrite the base colour texture of a material with a numpy function (rows run bottom to top)."""
    node = bpy.data.materials[material].node_tree.nodes["Principled BSDF"].inputs["Base Color"].links[0].from_node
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


def flip_text(px):
    return px[:, ::-1].copy()


def straighten_steered(obj, half):
    """Front wheels are sometimes modelled turned; rotate them back to run along Y."""
    v = world_verts([obj]) - np.array(obj.location)
    best = min(np.arange(-40, 40.5, 1), key=lambda d: np.ptp(
        v[:, 0] * math.cos(math.radians(d)) - v[:, 1] * math.sin(math.radians(d))) + abs(d) * 1e-4)
    if abs(best) > 2:
        obj.data.transform(Matrix.Rotation(math.radians(float(best)), 4, "Z"))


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
    if name == "tuktuk":
        edit_image("Tuk_Bdy_02", clear_unit_markings)
    if name == "bus":
        edit_image("1616862037160", flip_text)
        edit_image("material_4", grey_rims)
    done = decimate(o, spec["tris"] - sum(min(len(w.data.polygons), 6000) for w, _, _ in wheels))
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
        x.select_set(x.type == "MESH")
    bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, f"{name}.glb"), use_selection=True, export_yup=True,
                              export_apply=True, export_image_format="AUTO", export_animations=False, export_tangents=False)
    return info


for name, spec in SPEC.items():
    if not ONLY or name in ONLY:
        try:
            process(name, spec)
        except Exception as err:                            # report and go on with the next vehicle
            print("ZZ FAILED", name, repr(err))
