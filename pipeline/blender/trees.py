"""Blender: turn very dense tree scans into light game trees.

Broadleaf crowns become a few hundred cards that carry pictures of real twigs from the same tree.
Every tree also gets a sheet of 8 side views (colour and normals) for the far distance.

Usage: blender -b -P trees.py -- <polyhaven folder> <glb folder> <output folder> [names]
"""
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

PH, GLB, OUT, *ONLY = sys.argv[sys.argv.index("--") + 1:]
SPEC = {
    "broad_a": dict(src=f"{PH}/island_tree_01/island_tree_01.gltf", leaf="leaves", clusters=(430, 130), bark=(2600, 500)),
    "broad_b": dict(src=f"{PH}/island_tree_02/island_tree_02.gltf", leaf="leaves", clusters=(420, 120), bark=(2400, 450)),
    "broad_c": dict(src=f"{PH}/jacaranda_tree/jacaranda_tree.gltf", leaf="leaves", clusters=(620, 170), bark=(3400, 700)),
    "banyan": dict(src=f"{GLB}/banyan.glb", leaf="Leaves", clusters=(560, 160), bark=(5200, 900)),
    "coconut": dict(src=f"{GLB}/coconut_small.glb", side=1, simple=(7000, 1500)),
    "coconut_b": dict(src=f"{GLB}/coconut_small.glb", side=-1, simple=(7000, 1500)),
    "banana": dict(src=f"{GLB}/banana.glb", simple=(4700, 1000)),
    "shrub_a": dict(src=f"{PH}/island_tree_03/island_tree_03.gltf", leaf="leaves", clusters=(210, 70), bark=(700, 200)),
    "shrub_b": dict(src=f"{PH}/shrub_02/shrub_02.gltf", pick="shrub_02_a", simple=(2600, 700)),
}
rng = np.random.default_rng(5)


def image_of(mat, socket):
    b = next((n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED"), None)
    if b is None or not b.inputs[socket].is_linked:
        return None
    link = b.inputs[socket].links[0]
    node = link.from_node
    while node.type != "TEX_IMAGE":
        up = [i for i in node.inputs if i.is_linked]
        if not up:
            return None
        link = up[0].links[0]
        node = link.from_node
    return node, link.from_socket.name


def flat_materials(mode):
    """Swap every material for unlit colour or camera space normals, keeping cut-out alpha. Returns an undo list."""
    undo = []
    for mat in bpy.data.materials:
        if not mat.use_nodes:
            continue
        t = mat.node_tree
        out = next(n for n in t.nodes if n.type == "OUTPUT_MATERIAL" and n.is_active_output)
        undo.append((t, out, out.inputs[0].links[0].from_socket))
        emit, clear, mix = (t.nodes.new(k) for k in ("ShaderNodeEmission", "ShaderNodeBsdfTransparent", "ShaderNodeMixShader"))
        if mode == "color":
            found = image_of(mat, "Base Color")
            if found:
                t.links.new(found[0].outputs["Color"], emit.inputs[0])
            else:
                b = next(n for n in t.nodes if n.type == "BSDF_PRINCIPLED")
                emit.inputs[0].default_value = b.inputs["Base Color"].default_value
        else:
            geo, turn, flip, scale, add = (t.nodes.new(k) for k in (
                "ShaderNodeNewGeometry", "ShaderNodeVectorTransform", "ShaderNodeVectorMath", "ShaderNodeVectorMath", "ShaderNodeVectorMath"))
            turn.vector_type, turn.convert_from, turn.convert_to = "NORMAL", "WORLD", "CAMERA"
            t.links.new(geo.outputs["Normal"], turn.inputs[0])
            flip.operation, scale.operation, add.operation = "MULTIPLY", "SCALE", "ADD"
            t.links.new(turn.outputs[0], flip.inputs[0])
            flip.inputs[1].default_value = (1, 1, -1)
            t.links.new(flip.outputs[0], scale.inputs[0])
            scale.inputs["Scale"].default_value = 0.5
            t.links.new(scale.outputs[0], add.inputs[0])
            add.inputs[1].default_value = (0.5, 0.5, 0.5)
            t.links.new(add.outputs[0], emit.inputs[0])
        alpha = image_of(mat, "Alpha")
        if alpha:
            cut = t.nodes.new("ShaderNodeMath")
            cut.operation = "GREATER_THAN"
            cut.inputs[1].default_value = 0.4
            t.links.new(alpha[0].outputs[alpha[1]], cut.inputs[0])
            t.links.new(cut.outputs[0], mix.inputs[0])
        else:
            mix.inputs[0].default_value = 1
        t.links.new(clear.outputs[0], mix.inputs[1])
        t.links.new(emit.outputs[0], mix.inputs[2])
        t.links.new(mix.outputs[0], out.inputs[0])
        mat.surface_render_method = "DITHERED"
        mat.use_backface_culling = False
    return undo


def undo_materials(undo):
    for t, out, socket in undo:
        t.links.new(socket, out.inputs[0])


def snap(center, direction, width, height, res, mode, up=None):
    """Render an orthographic picture and return it as an RGBA array, top row first."""
    s = bpy.context.scene
    s.render.engine = "BLENDER_EEVEE"
    s.eevee.taa_render_samples = 24
    s.render.film_transparent = True
    s.render.resolution_x, s.render.resolution_y = res
    s.view_settings.view_transform = "Standard" if mode == "color" else "Raw"
    s.render.image_settings.file_format, s.render.image_settings.color_mode = "PNG", "RGBA"
    cam = bpy.data.objects.get("snap") or bpy.data.objects.new("snap", bpy.data.cameras.new("snap"))
    if cam.name not in s.collection.objects:
        s.collection.objects.link(cam)
    cam.data.type, s.camera = "ORTHO", cam
    cam.data.ortho_scale = max(width, height)
    cam.data.clip_end = 400
    d = Vector(direction).normalized()
    cam.location = Vector(center) + d * 100
    cam.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()
    path = os.path.join(OUT, f"_{os.getpid()}.png")
    s.render.filepath = path
    bpy.ops.render.render(write_still=True)
    img = bpy.data.images.load(path)
    img.colorspace_settings.name = "Non-Color"
    px = np.empty(len(img.pixels), np.float32)
    img.pixels.foreach_get(px)
    px = px.reshape(res[1], res[0], 4)[::-1].copy()
    bpy.data.images.remove(img)
    os.remove(path)
    return px


def bleed(px, rounds=24):
    """Grow colours into transparent pixels, so mip levels do not pick up a dark fringe."""
    rgb, have = px[..., :3] * (px[..., 3:] > 0.5), (px[..., 3] > 0.5).astype(np.float32)
    for _ in range(rounds):
        total, count = np.zeros_like(rgb), np.zeros_like(have)
        for axis, shift in ((0, 1), (0, -1), (1, 1), (1, -1)):
            total += np.roll(rgb, shift, axis) * np.roll(have, shift, axis)[..., None]
            count += np.roll(have, shift, axis)
        fill = (have == 0) & (count > 0)
        rgb[fill] = total[fill] / count[fill][:, None]
        have[fill] = 1
    if have.min() == 0:
        rgb[have == 0] = rgb[have > 0].mean(0)
    return np.dstack([rgb, px[..., 3]])


def save(px, name):
    h, w = px.shape[:2]
    img = bpy.data.images.new(name, w, h, alpha=True)
    img.colorspace_settings.name = "Non-Color"
    img.pixels.foreach_set(px[::-1].astype(np.float32).ravel())
    img.filepath_raw, img.file_format = os.path.join(OUT, f"{name}.png"), "PNG"
    img.save()
    bpy.data.images.remove(img)


def impostor(name, height, radius):
    """8 views around the tree in a 4 x 2 sheet."""
    size = max(height, 2 * radius) * 1.04
    for mode in ("color", "normal"):
        undo = flat_materials(mode)
        sheet = np.zeros((512, 1024, 4), np.float32)
        for k in range(8):
            a = 2 * math.pi * k / 8
            view = snap((0, 0, size / 2), (math.sin(a), -math.cos(a), 0), size, size, (256, 256), mode)
            sheet[(k // 4) * 256:(k // 4 + 1) * 256, (k % 4) * 256:(k % 4 + 1) * 256] = view
        undo_materials(undo)
        if mode == "color":
            mask = sheet[..., 3]
        sheet[..., 3] = mask
        save(bleed(sheet, 12), f"{name}_far_{mode}")
    return size


def read_mesh(o):
    me = o.data
    me.calc_loop_triangles()
    n = len(me.loop_triangles)
    tri, mat = np.empty(n * 3, np.int32), np.empty(n, np.int32)
    me.loop_triangles.foreach_get("vertices", tri)
    me.loop_triangles.foreach_get("material_index", mat)
    co = np.empty(len(me.vertices) * 3, np.float32)
    me.vertices.foreach_get("co", co)
    return co.reshape(-1, 3), tri.reshape(-1, 3), mat


def subset(o, keep_faces, name):
    """Copy of a mesh object holding only the chosen polygons."""
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(o.data)
    bm.faces.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[f for f, k in zip(bm.faces, keep_faces) if not k], context="FACES")
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for m in o.data.materials:
        me.materials.append(m)
    n = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(n)
    return n


def largest_pieces(o, count):
    """Which polygons belong to the biggest connected pieces: tiny twigs cost triangles nobody sees."""
    co, tri, _ = read_mesh(o)
    _, same = np.unique(np.round(co, 5), axis=0, return_inverse=True)
    tri = same.reshape(-1)[tri]
    label = np.arange(same.max() + 1)
    while True:
        low = label[tri].min(1)
        new = label.copy()
        for k in range(3):
            np.minimum.at(new, tri[:, k], low)
        new = new[new]
        if (new == label).all():
            break
        label = new
    a, b, c = (co[tri0] for tri0 in read_mesh(o)[1].T)
    area = np.bincount(label[tri[:, 0]], np.linalg.norm(np.cross(b - a, c - a), axis=1), len(label))
    keep = np.isin(label, np.argsort(-area)[:count])
    first = np.array([p.vertices[0] for p in o.data.polygons])
    return keep[same.reshape(-1)[first]]


def triangles(o):
    return sum(len(p.vertices) - 2 for p in o.data.polygons)


def shrink(o, target):
    import bmesh
    n = triangles(o)
    if n > target:
        mod = o.modifiers.new("d", "DECIMATE")
        mod.ratio = target / n
        bpy.context.view_layer.objects.active = o
        bpy.ops.object.modifier_apply(modifier="d")
    step = max(o.dimensions) / 1500
    while triangles(o) > 1.5 * target:                      # bark that is not a clean surface cannot be simplified: merge close points
        bm = bmesh.new()
        bm.from_mesh(o.data)
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=step)
        bm.to_mesh(o.data)
        bm.free()
        step *= 1.4


def group(points, k, rounds=9):
    """Plain k-means on leaf positions."""
    p = points[rng.choice(len(points), min(len(points), 26000), replace=False)]
    c = p[rng.choice(len(p), k, replace=False)]
    for _ in range(rounds):
        near = np.concatenate([((q[:, None] - c[None]) ** 2).sum(-1).argmin(1) for q in np.array_split(p, 12)])
        count = np.bincount(near, minlength=k)
        for a in range(3):
            c[:, a] = np.where(count > 0, np.bincount(near, p[:, a], k) / np.maximum(count, 1), c[:, a])
    spread = np.sqrt(np.bincount(near, ((p - c[near]) ** 2).sum(-1), k) / np.maximum(count, 1))
    return c[count > 3], np.maximum(spread[count > 3], np.median(spread) * 0.6), count[count > 3]


def shade(points, center, extent, height):
    """Vertex colour: r = how open to the sky, g = how much it sways, b = random phase."""
    q = np.linalg.norm((points - center) / extent, axis=1)
    open_sky = np.clip(0.30 + 0.75 * np.clip(q, 0, 1) ** 1.6 + 0.12 * (points[:, 2] - center[2]) / extent[2], 0.25, 1)
    return np.column_stack([open_sky, np.clip(points[:, 2] / height, 0, 1) ** 1.5, np.zeros(len(points)), np.ones(len(points))])


def cards(centers, spread, per, center, extent, height, grow, mat, name):
    """Crossed quads for each leaf cluster, lit as if the crown were a soft ball."""
    vs, uvs, ns, cols, faces = [], [], [], [], []
    for c, r in zip(centers, spread):
        out = (c - center) / extent
        out = out / max(np.linalg.norm(out), 1e-5)
        phase, tile = rng.random(), rng.integers(4)
        for k in range(per):
            n = out + rng.normal(0, 0.45, 3) if k == 0 else np.cross(out, rng.normal(0, 1, 3)) + rng.normal(0, 0.25, 3)
            n = n / np.linalg.norm(n)
            a = np.cross(n, (0, 0, 1) if abs(n[2]) < 0.95 else (1, 0, 0))
            a = a / np.linalg.norm(a)
            b = np.cross(n, a)
            t = rng.uniform(0, 2 * math.pi)
            a, b = a * math.cos(t) + b * math.sin(t), b * math.cos(t) - a * math.sin(t)
            half = r * grow * rng.uniform(0.9, 1.2)
            quad = [c + a * x * half + b * y * half for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
            u0, v0 = (tile % 2) * 0.5, (tile // 2) * 0.5
            at = len(vs)
            vs += quad
            uvs += [(u0 + u * 0.5, v0 + v * 0.5) for u, v in ((0, 0), (1, 0), (1, 1), (0, 1))]
            ball = (np.array(quad) - center) / extent
            ball = ball / np.maximum(np.linalg.norm(ball, axis=1), 1e-5)[:, None] + (0, 0, 0.35)
            ns += list(ball / np.linalg.norm(ball, axis=1)[:, None])
            col = shade(np.array(quad), center, extent, height)
            col[:, 2] = phase
            cols += list(col)
            faces.append((at, at + 1, at + 2, at + 3))
    me = bpy.data.meshes.new(name)
    me.from_pydata([tuple(v) for v in vs], [], faces)
    uv = me.uv_layers.new(name="UVMap")
    uv.data.foreach_set("uv", np.array(uvs, np.float32).ravel())
    layer = me.color_attributes.new("Color", "FLOAT_COLOR", "POINT")
    layer.data.foreach_set("color", np.array(cols, np.float32).ravel())
    me.materials.append(mat)
    me.normals_split_custom_set_from_vertices([tuple(n) for n in ns])
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    return o


def paint_plain(o, height, sway=1.0):
    co, _, _ = read_mesh(o)
    lo, hi = co.min(0), co.max(0)
    mid = np.array([0, 0, hi[2] * 0.75])
    ext = np.maximum((hi - lo) / 2, 0.05) * np.array([1, 1, 0.55])
    col = shade(co, mid, ext, height)
    col[:, 1] *= sway
    if "Color" in o.data.color_attributes:
        o.data.color_attributes.remove(o.data.color_attributes["Color"])
    layer = o.data.color_attributes.new("Color", "FLOAT_COLOR", "POINT")
    layer.data.foreach_set("color", col.astype(np.float32).ravel())
    o.data.color_attributes.active_color = layer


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


def leaf_material(px, name):
    save(px, f"{name}_leaf")
    img = bpy.data.images.load(os.path.join(OUT, f"{name}_leaf.png"))
    mat = bpy.data.materials.new("LEAF")
    mat.use_nodes = True
    t = mat.node_tree
    b, tex = t.nodes["Principled BSDF"], t.nodes.new("ShaderNodeTexImage")
    tex.image = img
    t.links.new(tex.outputs["Color"], b.inputs["Base Color"])
    t.links.new(tex.outputs["Alpha"], b.inputs["Alpha"])
    return mat


def process(name, spec):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=spec["src"])
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH" and (not spec.get("pick") or o.name.startswith(spec["pick"]))]
    for o in meshes:
        m = o.matrix_world.copy()
        o.parent = None
        o.data = o.data.copy()
        o.data.transform(m)
        o.matrix_world = Matrix()
    for o in list(bpy.context.scene.objects):
        if o not in meshes:
            bpy.data.objects.remove(o)
    tree = join(meshes, name)
    if spec.get("side"):                                    # this file holds a tall palm and a leaning one, joined at the root
        tree = one_palm(tree, spec["side"])
    co, tri, mat = read_mesh(tree)
    base = co[co[:, 2] < co[:, 2].min() + 0.04 * np.ptp(co[:, 2])]
    tree.data.transform(Matrix.Translation((-float(base[:, 0].mean()), -float(base[:, 1].mean()), -float(co[:, 2].min()))))
    co, tri, mat = read_mesh(tree)
    height, radius = float(co[:, 2].max()), float(np.percentile(np.hypot(co[:, 0], co[:, 1]), 99.7))
    far = impostor(name, height, radius)
    if "simple" in spec:
        near, mid = tree, tree.copy()
        mid.data = tree.data.copy()
        bpy.context.scene.collection.objects.link(mid)
        for o, target, label in ((near, spec["simple"][0], "lod0"), (mid, spec["simple"][1], "lod1")):
            shrink(o, target)
            paint_plain(o, height)
            o.name = o.data.name = label
    else:
        near, mid = rebuild_crown(name, spec, tree, co, tri, mat, height)
    tris = [triangles(o) for o in (near, mid)]
    for o in list(bpy.context.scene.objects):
        o.select_set(o in (near, mid))
    for img in bpy.data.images:
        if max(img.size) > 1024:
            img.scale(*(max(1, side * 1024 // max(img.size)) for side in tuple(img.size)))
    bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, f"{name}.glb"), export_image_format="WEBP", export_image_quality=88, use_selection=True, export_yup=True,
                              export_animations=False, export_vertex_color="ACTIVE", export_all_vertex_colors=False)
    print("ZZ", name, dict(height=round(height, 3), radius=round(radius, 3), far=round(far, 3), tris=tris), flush=True)


def one_palm(o, side):
    """Split the two palms by which trunk each connected frond or trunk piece is nearest to."""
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.separate(type="LOOSE")
    bpy.ops.object.mode_set(mode="OBJECT")
    parts = [x for x in bpy.context.scene.objects if x.type == "MESH"]
    tops, keep = {}, []
    boxes = {p: read_mesh(p)[0] for p in parts}
    high = max(c[:, 2].max() for c in boxes.values())
    trunks = sorted((p for p in parts if np.ptp(boxes[p][:, 2]) > 0.35 * high and np.ptp(boxes[p][:, :2], axis=0).max() < 0.55 * np.ptp(boxes[p][:, 2]) + 0.8),
                    key=lambda p: -boxes[p][:, 2].max())[:6]
    heads = []
    for p in trunks:
        c = boxes[p]
        h = c[c[:, 2] > c[:, 2].max() - 0.15].mean(0)
        if all(np.linalg.norm(h - q) > 0.8 for q in heads):
            heads.append(h)
    heads = sorted(heads, key=lambda h: -h[2])[:2]
    if len(heads) < 2:
        return join(parts, "palm")
    want = 0 if side > 0 else 1
    for p in parts:
        c = boxes[p]
        if p in trunks:
            tip = c[c[:, 2] > c[:, 2].max() - 0.15].mean(0)
        else:                                               # the end of a frond closest to a crown decides
            tip = min(c, key=lambda v: min(np.linalg.norm(v - h) for h in heads))
        if int(np.argmin([np.linalg.norm(tip - h) for h in heads])) == want:
            keep.append(p)
    for p in parts:
        if p not in keep:
            bpy.data.objects.remove(p)
    return join(keep, "palm")


def rebuild_crown(name, spec, tree, co, tri, mat, height):
    leafy = np.array([spec["leaf"].lower() in m.name.lower() for m in tree.data.materials])
    is_leaf = leafy[mat]
    mids = co[tri].mean(1)
    leaves = mids[is_leaf]
    lo, hi = np.percentile(leaves, 1, axis=0), np.percentile(leaves, 99, axis=0)
    center, extent = (lo + hi) / 2, (hi - lo) / 2 * 1.08
    c0, r0, n0 = group(leaves, spec["clusters"][0])
    c1, r1, _ = group(leaves, spec["clusters"][1])
    # Photograph four well filled outer twigs.
    outer = np.linalg.norm((c0 - center) / extent, axis=1)
    order = np.argsort(-(n0 * (outer > 0.72) * (c0[:, 2] > center[2])))
    pick = order[[0, 3, 6, 9]]
    poly_mid = np.empty(len(tree.data.polygons) * 3, np.float32)
    tree.data.polygons.foreach_get("center", poly_mid)
    poly_mid = poly_mid.reshape(-1, 3)
    color, normal = (np.zeros((1024, 1024, 4), np.float32) for _ in range(2))
    tree.hide_render = True
    zoom = 2.0
    for k, i in enumerate(pick):
        inside = np.linalg.norm(poly_mid - c0[i], axis=1) < r0[i] * zoom * 0.93
        twig = subset(tree, inside, "twig")
        d = (c0[i] - center) / extent
        for sheet, mode in ((color, "color"), (normal, "normal")):
            undo = flat_materials(mode)
            view = snap(c0[i], d, 2 * r0[i] * zoom, 2 * r0[i] * zoom, (512, 512), mode)
            undo_materials(undo)
            y, x = (1 - k // 2) * 512, (k % 2) * 512
            sheet[y:y + 512, x:x + 512] = view
        bpy.data.objects.remove(twig)
    normal[..., 3] = color[..., 3]
    save(bleed(normal), f"{name}_leaf_normal")
    leaf = leaf_material(bleed(color), name)
    lods = []
    poly_mat = np.empty(len(tree.data.polygons), np.int32)
    tree.data.polygons.foreach_get("material_index", poly_mat)
    wood = subset(tree, ~leafy[poly_mat], "wood")
    for label, (c, r), per, bark, grow in (("lod0", (c0, r0), 3, spec["bark"][0], zoom), ("lod1", (c1, r1), 2, spec["bark"][1], zoom * 1.05)):
        w = subset(wood, largest_pieces(wood, max(6, bark // 14)), "bark")
        shrink(w, bark)
        paint_plain(w, height, 0.6)
        lods.append(join([cards(c, r, per, center, extent, height, grow, leaf, label), w], label))
    bpy.data.objects.remove(wood)
    bpy.data.objects.remove(tree)
    return lods


for key, value in SPEC.items():
    if not ONLY or key in ONLY:
        try:
            process(key, value)
        except Exception as err:                            # report and go on with the next tree
            import traceback
            traceback.print_exc()
            print("ZZ FAILED", key, repr(err), flush=True)
