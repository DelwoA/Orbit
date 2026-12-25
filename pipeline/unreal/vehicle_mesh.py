"""Mesh tools for vehicles.py: finding pieces, cleaning surfaces, smoothing coarse ones, cutting parts out. Runs inside Blender.

Blender axes: x to the right, y to the front, z up. The glTF exporter turns that into x right, y up, nose at -z.
"""
import math
import re

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

SHARP = math.radians(36)


# ---- Reading ---------------------------------------------------------------------------------------------------------------------------------

def coords(o):
    co = np.empty(len(o.data.vertices) * 3)
    o.data.vertices.foreach_get("co", co)
    return co.reshape(-1, 3)


def world_verts(objs):
    out = []
    for o in objs:
        m = np.array(o.matrix_world)
        out.append(coords(o) @ m[:3, :3].T + m[:3, 3])
    return np.vstack(out)


def face_slots(o):
    """The slot name of every face."""
    names = [m.name if m else "" for m in o.data.materials] or [""]
    index = np.empty(len(o.data.polygons), int)
    o.data.polygons.foreach_get("material_index", index)
    return np.array(names, dtype=object)[np.clip(index, 0, len(names) - 1)]


def face_centres(o):
    c = np.empty(len(o.data.polygons) * 3)
    o.data.polygons.foreach_get("center", c)
    return c.reshape(-1, 3)


def parts_of(o):
    """Connected pieces of a mesh as (vertex indices, low corner, high corner). Seams split vertices, so those at one place count as one."""
    n = len(o.data.vertices)
    co = coords(o)
    edges = np.empty(len(o.data.edges) * 2, int)
    o.data.edges.foreach_get("vertices", edges)
    edges = edges.reshape(-1, 2)
    _, same = np.unique(np.round(co / 0.0008).astype(np.int64), axis=0, return_inverse=True)
    first = np.full(same.max() + 1, n)
    np.minimum.at(first, same.ravel(), np.arange(n))
    edges = np.vstack([edges, np.column_stack([np.arange(n), first[same.ravel()]])])
    parent = np.arange(n)
    while True:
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


# ---- Objects ---------------------------------------------------------------------------------------------------------------------------------

def link(o):
    bpy.context.scene.collection.objects.link(o)
    return o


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


def slot(name):
    """A material with one of the shared plain names."""
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.use_nodes = True
    return m


def add_mesh(name, verts, faces, material, smooth=False):
    me = bpy.data.meshes.new(name)
    me.from_pydata([tuple(map(float, v)) for v in verts], [], [tuple(map(int, f)) for f in faces])
    me.materials.append(slot(material))
    if smooth:
        me.shade_smooth()
        me.set_sharp_from_angle(angle=SHARP)
    return link(bpy.data.objects.new(name, me))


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
    """Move faces (a list of numbers or a mask) into a new object."""
    faces = np.asarray(faces)
    pick = set((np.nonzero(faces)[0] if faces.dtype == bool else faces).tolist())
    new = link(bpy.data.objects.new(name, o.data.copy()))
    new.data.name = name
    new.matrix_world = o.matrix_world

    def drop(bm, wanted):
        bm.faces.ensure_lookup_table()
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if (f.index in pick) != wanted], context="FACES")
        bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    edit(new, lambda bm: drop(bm, True))
    if not keep:
        edit(o, lambda bm: drop(bm, False))
    return new


def remove_faces(o, mask):
    if np.asarray(mask).any():
        bpy.data.objects.remove(lift_out(o, mask, "gone"))


# ---- Placing the source ----------------------------------------------------------------------------------------------------------------------

def straighten(o, front):
    """Turn about z so that the nose points along +y, using the tightest box around the footprint."""
    v = coords(o)[:, :2]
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
    f = Vector((*front, 0)).normalized()
    turn = max((-best[1] + k * math.pi / 2 for k in range(4)), key=lambda a: (Matrix.Rotation(a, 3, "Z") @ f).y)
    o.data.transform(Matrix.Rotation(turn, 4, "Z"))


def find_wheels(o, count):
    """Tyres: round pieces that touch the ground. Returns the pieces and [centre, radius, half width] for each wheel."""
    co, parts = parts_of(o)
    floor, height = co[:, 2].min(), np.ptp(co[:, 2])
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


def unflip_badges(o, turn):
    """Badges, letters and number plates: small parts on the middle line, and rows of thin letters elsewhere on the front and the back.
    After mirroring they are turned back so that they can be read. Returns a mask of their vertices."""
    co, parts = parts_of(o)
    end = abs(co[:, 1]).max()
    middle, letters = [], []
    for idx, lo, hi in parts:
        size, far = hi - lo, max(abs(lo[1]), abs(hi[1]))
        if far > end * 0.8 and size[0] < 0.25 and size[2] < 0.09 and size[1] < 0.05 and lo[2] > 0.5:
            letters.append((idx, lo, hi))
        elif far > end * 0.86 and abs(lo[0] + hi[0]) < 0.12 and 0.02 < size[0] < 0.95:
            middle.append((idx, lo, hi))
    words = []
    for idx, lo, hi in sorted(letters, key=lambda q: q[1][0]):          # letters closer than 6 cm belong to the same word
        near = [w for w in words if (lo - w[2]).max() < 0.06 and (w[1] - hi).max() < 0.06]
        words = [w for w in words if not any(w is q for q in near)]
        for w in near:
            idx, lo, hi = np.r_[idx, w[0]], np.minimum(lo, w[1]), np.maximum(hi, w[2])
        words.append((idx, lo, hi))
    words = [w for w in words if (w[2] - w[1])[0] < 0.6 and len(w[0]) > 3]
    badge, turned = np.zeros(len(co), bool), np.zeros(len(co), bool)
    for idx, lo, hi in words:
        badge[idx] = True
    for idx, lo, hi in middle:
        badge[idx] = (hi - lo)[0] < 0.2 and (hi - lo)[2] < 0.2
    if turn:
        for idx, *_ in middle + words:
            x, y = co[idx, 0], co[idx, 1]
            lean = np.polyfit(x, y, 1)[0] if np.ptp(x) > 0.01 else 0.0  # it lies on a slanted or round surface and has to stay on it
            there = x.min() + x.max() - x
            if np.ptp(x) > 0.2 and abs(x.min() + x.max()) > 0.12:       # a long word beside a lamp, which now hides its last letter
                there -= math.copysign(0.13, x.min() + x.max())
                co[idx, 1] += math.copysign(0.015, y.mean())
            co[idx, 1] += lean * (there - x)
            co[idx, 0] = there
            turned[idx] = True
        for p in o.data.polygons:
            if turned[p.vertices[0]]:
                p.flip()
        o.data.vertices.foreach_set("co", co.ravel())
        o.data.update()
    return badge


# ---- Cleaning and smoothing ------------------------------------------------------------------------------------------------------------------

def weld(o, distance=0.0006):
    """Join the patches a body was drawn in and shade it as one surface. Unjoined patches each catch the light on their own."""
    edit(o, lambda bm: bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=distance))
    if o.data.has_custom_normals:
        bpy.context.view_layer.objects.active = o
        bpy.ops.mesh.customdata_custom_splitnormals_clear()
    o.data.shade_smooth()
    o.data.set_sharp_from_angle(angle=SHARP)


def face_outwards(o, only):
    """Turn pieces of these slots so that their outside is the side that can be seen from far away."""
    slots, centres = face_slots(o), face_centres(o)
    normals = np.empty(len(o.data.polygons) * 3)
    o.data.polygons.foreach_get("normal", normals)
    normals = normals.reshape(-1, 3)
    area = np.empty(len(o.data.polygons))
    o.data.polygons.foreach_get("area", area)
    bvh = BVHTree.FromObject(o, bpy.context.evaluated_depsgraph_get())
    first = np.empty(len(o.data.polygons), int)
    for p in o.data.polygons:
        first[p.index] = p.vertices[0]
    turned = 0
    for idx, lo, hi in parts_of(o)[1]:
        inside = np.zeros(len(o.data.vertices), bool)
        inside[idx] = True
        faces = np.nonzero(inside[first])[0]
        faces = faces[[slots[f] in only for f in faces]]
        if not len(faces):
            continue
        try_ = faces[np.argsort(-area[faces])[:60]]
        vote = 0.0
        for f in try_:
            c, n = Vector(centres[f]), Vector(normals[f])
            if n.length < 0.5:
                continue
            out = bvh.ray_cast(c + n * 0.002, n, 8)[0] is None
            back = bvh.ray_cast(c - n * 0.002, -n, 8)[0] is None
            vote += area[f] * (int(out) - int(back))
        if vote < 0:
            for f in faces:
                o.data.polygons[int(f)].flip()
            turned += 1
    o.data.update()
    return turned


def refine(o, wanted):
    """Split every triangle of the wanted slots in four and move the new points onto the curved surface the normals describe, so that round
    shapes lose their corners. Old points stay where they are, so parts that fit still fit. Edges with a fold and open edges follow a smooth
    line through their neighbours along that edge."""
    edit(o, lambda bm: bmesh.ops.triangulate(bm, faces=bm.faces))
    me = o.data
    co = coords(o)
    count = len(me.polygons)
    tri = np.empty(count * 3, int)
    me.polygons.foreach_get("vertices", tri)
    tri = tri.reshape(-1, 3)
    index = np.empty(count, int)
    me.polygons.foreach_get("material_index", index)
    normals = np.empty(count * 3)
    me.polygons.foreach_get("normal", normals)
    normals = normals.reshape(-1, 3)
    use = np.isin(face_slots(o).astype(str), list(wanted))
    uvs = []
    for layer in me.uv_layers:
        uv = np.empty(count * 6)
        layer.data.foreach_get("uv", uv)
        uvs.append((layer.name, uv.reshape(-1, 3, 2)))

    pairs = np.sort(np.stack([tri[:, [0, 1]], tri[:, [1, 2]], tri[:, [2, 0]]], 1), axis=2)              # face, edge, two ends
    keys, edge_of, faces_at = np.unique(pairs.reshape(-1, 2), axis=0, return_inverse=True, return_counts=True)
    edge_of = edge_of.reshape(-1, 3)
    a, b = np.full(len(keys), -1), np.full(len(keys), -1)
    flat_edge, flat_face = edge_of.ravel(), np.repeat(np.arange(count), 3)
    order = np.argsort(flat_edge, kind="stable")
    starts = np.r_[0, np.cumsum(faces_at)[:-1]]
    a = flat_face[order[starts]]
    two = faces_at == 2
    b[two] = flat_face[order[starts[two] + 1]]
    fold = ~two
    fold[two] = np.einsum("ij,ij->i", normals[a[two]], normals[b[two]]) < math.cos(SHARP)

    # Normals of the points, one for each smooth fan would be exact; points on a fold use the line rule instead.
    size = np.linalg.norm(np.cross(co[tri[:, 1]] - co[tri[:, 0]], co[tri[:, 2]] - co[tri[:, 0]]), axis=1)
    on_fold = np.zeros(len(co), int)
    np.add.at(on_fold, keys[fold].ravel(), 1)
    point = np.zeros_like(co)
    for k in range(3):
        np.add.at(point, tri[:, k], normals * size[:, None])
    point /= np.maximum(np.linalg.norm(point, axis=1), 1e-12)[:, None]

    p, q = co[keys[:, 0]], co[keys[:, 1]]
    middle = (p + q) / 2
    span = q - p
    length = np.maximum(np.linalg.norm(span, axis=1), 1e-9)
    # At an end that lies on a fold the normal of this edge's own faces is the right one.
    own = normals[a] + np.where(two[:, None], normals[np.maximum(b, 0)], 0)
    own /= np.maximum(np.linalg.norm(own, axis=1), 1e-12)[:, None]
    np_ = np.where((on_fold[keys[:, 0]] > 0)[:, None], own, point[keys[:, 0]])
    nq = np.where((on_fold[keys[:, 1]] > 0)[:, None], own, point[keys[:, 1]])
    bulge = -(np.einsum("ij,ij->i", span, np_)[:, None] * np_ - np.einsum("ij,ij->i", span, nq)[:, None] * nq) / 8
    # Folds: a curve through the neighbours along the same fold, where the line goes on without a corner.
    along = {}
    for i in np.nonzero(fold)[0]:
        for v in keys[i]:
            along.setdefault(int(v), []).append(int(i))
    line = np.zeros_like(bulge)
    for i in np.nonzero(fold)[0]:
        ends = []
        for v, w in (keys[i], keys[i][::-1]):
            here = along[int(v)]
            step = co[v] - co[w]
            if len(here) == 2:
                other = here[0] if here[1] == i else here[1]
                u = keys[other][0] if keys[other][1] == v else keys[other][1]
                on = co[u] - co[v]
                far = np.linalg.norm(on)
                if far > 1e-6 and np.dot(on, step) / far / length[i] > 0.78:
                    ends.append(step / length[i] - on / far)            # how the line bends here, towards the middle of the curve
                    continue
            ends.append(np.zeros(3))
        line[i] = (ends[0] + ends[1]) * length[i] / 16
    bulge = np.where(fold[:, None], line, bulge)
    reach = np.linalg.norm(bulge, axis=1)
    bulge *= np.minimum(1, 0.12 * length / np.maximum(reach, 1e-12))[:, None]
    split = np.zeros(len(keys), bool)
    split[edge_of[use].ravel()] = True
    middle += bulge

    number = np.full(len(keys), -1)
    number[split] = len(co) + np.arange(split.sum())
    verts = np.vstack([co, middle[split]])
    faces, mats, corner = [], [], [[] for _ in uvs]
    for f in range(count):
        t, m = tri[f], number[edge_of[f]]
        cut = m >= 0
        if not cut.any():
            small = [((0,), (1,), (2,))]
        elif cut.all():
            small = [((0,), (0, 1), (2, 0)), ((0, 1), (1,), (1, 2)), ((2, 0), (1, 2), (2,)), ((0, 1), (1, 2), (2, 0))]
        else:                                                           # beside a slot that is not refined: a fan round the edge
            ring = []
            for k in range(3):
                ring.append((k,))
                if cut[k]:
                    ring.append((k, (k + 1) % 3))
            start = next(i for i, r in enumerate(ring) if len(r) == 2)
            ring = ring[start:] + ring[:start]
            small = [(ring[0], ring[i], ring[i + 1]) for i in range(1, len(ring) - 1)]
        for s in small:
            faces.append([t[r[0]] if len(r) == 1 else m[r[0]] for r in s])
            mats.append(index[f])
            for j, (_, uv) in enumerate(uvs):
                corner[j].append([uv[f, r[0]] if len(r) == 1 else (uv[f, r[0]] + uv[f, r[1]]) / 2 for r in s])
    new = bpy.data.meshes.new(me.name)
    new.from_pydata(verts, [], faces)
    for m in me.materials:
        new.materials.append(m)
    new.polygons.foreach_set("material_index", np.array(mats, np.int32))
    for (name, _), values in zip(uvs, corner):
        new.uv_layers.new(name=name).data.foreach_set("uv", np.array(values, np.float32).ravel())
    new.shade_smooth()
    new.set_sharp_from_angle(angle=SHARP)
    old = o.data
    o.data = new
    bpy.data.meshes.remove(old)


def reshade(o, angle):
    """Forget the normals the source came with and shade the shape as it is now."""
    old = o.data.attributes.get("custom_normal")
    if old:
        o.data.attributes.remove(old)
    o.data.shade_smooth()
    o.data.set_sharp_from_angle(angle=angle)


def better_diagonals(o, wanted):
    """Turn the edges between triangles of the wanted slots so that a round surface has no dents: many sources cut their quads the wrong way."""
    def change(bm):
        bmesh.ops.triangulate(bm, faces=bm.faces)
        slots = {i for i, m in enumerate(o.data.materials) if m and m.name in wanted}
        faces = [f for f in bm.faces if f.material_index in slots]
        mine = set(faces)
        edges = [e for e in bm.edges if len(e.link_faces) == 2 and all(f in mine for f in e.link_faces) and e.calc_face_angle(9) < SHARP]
        bmesh.ops.beautify_fill(bm, faces=faces, edges=edges, use_restrict_tag=False, method="ANGLE")
    edit(o, change)


def fair(o, wanted, times):
    """Even out small bumps in the wanted slots. Points on folds, open edges and borders between slots stay where they are."""
    def change(bm):
        slots = {i for i, m in enumerate(o.data.materials) if m and m.name in wanted}
        free = [v for v in bm.verts if v.link_edges and all(len(e.link_faces) == 2 and e.calc_face_angle(9) < SHARP * 0.6 for e in v.link_edges) and all(f.material_index in slots for f in v.link_faces)]
        for k in range(times * 2):                          # a step in and a longer step out keep the volume
            step = 0.5 if k % 2 == 0 else -0.52
            new = []
            for v in free:
                total, away = 0.0, v.co * 0
                for e in v.link_edges:
                    w = 1 / max(e.calc_length(), 1e-6)
                    away += (e.other_vert(v).co - v.co) * w
                    total += w
                new.append(v.co + away * (step / total))
            for v, at in zip(free, new):
                v.co = at
    edit(o, change)


def onto_body(badges, o):
    """Letters that float in front of the body move back until they touch it."""
    bpy.context.view_layer.update()
    v = coords(badges)
    for idx, lo, hi in parts_of(badges)[1]:
        ahead = 1 if lo[1] + hi[1] > 0 else -1
        gaps = []
        for i in idx[:: max(1, len(idx) // 12)]:
            hit, at, _, _ = o.ray_cast(Vector(v[i].tolist()), Vector((0, -ahead, 0)))
            if hit and abs(at.y - v[i][1]) < 0.15:
                gaps.append(abs(at.y - v[i][1]))
        if gaps and min(gaps) > 0.004:
            v[idx, 1] -= ahead * (min(gaps) - 0.001)
    badges.data.vertices.foreach_set("co", v.ravel())
    badges.data.update()


def give_edges(o, wanted, depth=0.010):
    """Fold the open edges of thin sheets inwards, so that panels have a visible thickness at wheel arches, sills and gaps."""
    names = [m.name if m else "" for m in o.data.materials]
    want = {i for i, n in enumerate(names) if n in wanted}

    def fold(bm):
        bm.normal_update()
        edges = [e for e in bm.edges if len(e.link_faces) == 1 and e.link_faces[0].material_index in want and e.calc_length() > 0.0008]
        made = {}
        for e in edges:
            for v in e.verts:
                if v not in made:
                    made[v] = bm.verts.new(v.co - v.normal * depth)
        for e in edges:
            face = e.link_faces[0]
            loop = next(q for q in face.loops if q.edge == e)
            one, two = loop.vert, loop.link_loop_next.vert
            if made[one] is made[two]:
                continue
            f = bm.faces.new((two, one, made[one], made[two]))
            f.material_index = face.material_index
            f.smooth = True
            e.smooth = False
            for layer in bm.loops.layers.uv.values():
                for q, source in zip(f.loops, (loop.link_loop_next, loop, loop, loop.link_loop_next)):
                    q[layer].uv = source[layer].uv
        return len(edges)
    return edit(o, fold)


def thicken(o, depth):
    """Gives a sheet of glass a back and edges."""
    mod = o.modifiers.new("t", "SOLIDIFY")
    mod.thickness, mod.offset = depth, -1
    bpy.context.view_layer.objects.active = o
    bpy.ops.object.modifier_apply(modifier="t")


# ---- Pictures --------------------------------------------------------------------------------------------------------------------------------

def image_node(material, socket="Base Color"):
    inputs = bpy.data.materials[material].node_tree.nodes["Principled BSDF"].inputs[socket]
    if not inputs.links:
        return None
    node = inputs.links[0].from_node
    while node.type != "TEX_IMAGE":
        node = next(i for i in node.inputs if i.is_linked).links[0].from_node
    return node


def image_of(material, socket="Base Color"):
    node = image_node(material, socket)
    return node.image if node else None


def pixels(image):
    px = np.empty(len(image.pixels), np.float32)
    image.pixels.foreach_get(px)
    return px.reshape(image.size[1], image.size[0], 4)


def edit_image(material, change, socket="Base Color"):
    """Rewrite one texture of a material with a function on its pixels; rows run from the bottom to the top."""
    node = image_node(material, socket)
    image, new = node.image, change(pixels(node.image)).astype(np.float32)
    if image.depth < 32 and new[..., 3].min() < 1:          # packing would drop the alpha of a picture that came without one
        image = bpy.data.images.new(image.name + "_alpha", *image.size, alpha=True)
        image.alpha_mode = "CHANNEL_PACKED"
        node.image = image
    image.pixels.foreach_set(new.ravel())
    image.pack()


def colours_at_faces(o, image):
    """The colour of the texture in the middle of every face."""
    px = pixels(image)
    h, w = px.shape[:2]
    out = np.empty((len(o.data.polygons), 4), np.float32)
    uv = np.empty(len(o.data.loops) * 2)
    o.data.uv_layers[0].data.foreach_get("uv", uv)
    uv = uv.reshape(-1, 2)
    for p in o.data.polygons:
        u, v = uv[p.loop_start:p.loop_start + p.loop_total].mean(0) % 1
        out[p.index] = px[int(v * (h - 1)), int(u * (w - 1))]
    return out


def matches(name, pattern):
    return re.search(pattern, name) is not None
