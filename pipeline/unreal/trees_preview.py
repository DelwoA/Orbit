"""Draws the plants of trees.py in Blender, to judge them by eye. Always through the gate, from the root of the repository:

  unreal/Scripts/gate.sh blender -b -P pipeline/unreal/trees_preview.py -- sheet out.png Name Name ...     beside a figure of 1.7 m
  unreal/Scripts/gate.sh blender -b -P pipeline/unreal/trees_preview.py -- scene scene.json out.png <eye x> <eye z> <look x> <look z>

One picture for each start, with one or two big trees or a handful of small ones: Blender needs about 1 MB for every 1,000 triangles, and this Mac has little to spare.
The scene comes from the tests: ORBIT_TREES_DUMP="<cx>_<cz>" writes it, see unreal/Tests/Core/test_trees_real.cpp. Its ground, houses and walls are
stand-ins. The surfaces of the plants follow trees.json.
"""
import json
import math
import sys
from pathlib import Path

import bpy
import numpy as np
from mathutils import Matrix, Vector

ROOT = Path(__file__).resolve().parents[2]
TREES = ROOT / "data" / "work" / "unreal" / "trees"
TABLE = json.loads((TREES / "trees.json").read_text())
AXES = Matrix(((1, 0, 0), (0, 0, -1), (0, 1, 0)))              # from the axes of the game to those of Blender


def link(tree, a, b):
    tree.links.new(a, b)


def surface(slot):
    s = TABLE["slots"][slot]
    mat = bpy.data.materials.new(f"tree {slot}")
    mat.use_nodes = True
    t = mat.node_tree
    body = next(n for n in t.nodes if n.type == "BSDF_PRINCIPLED")
    out = next(n for n in t.nodes if n.type == "OUTPUT_MATERIAL")
    new = lambda kind, **k: _set(t.nodes.new(kind), k)
    folder = ROOT / s["folder"]

    def image(name, colour):
        im = bpy.data.images.load(str(folder / f"{name}.jpg"), check_existing=True)
        if im.size[0] > 1024 and s["texture"] != "leaves":
            im.scale(1024, 1024)
        im.colorspace_settings.name = "sRGB" if colour else "Non-Color"
        n = new("ShaderNodeTexImage", image=im)
        uv = new("ShaderNodeUVMap", uv_map="UVMap")
        scale = new("ShaderNodeVectorMath", operation="SCALE")
        scale.inputs["Scale"].default_value = 1 / s["metres"]
        link(t, uv.outputs[0], scale.inputs[0])
        link(t, scale.outputs[0], n.inputs[0])
        return n

    def times(a, b):
        n = new("ShaderNodeVectorMath", operation="MULTIPLY")
        for k, v in enumerate((a, b)):
            if isinstance(v, bpy.types.NodeSocket):
                link(t, v, n.inputs[k])
            else:
                n.inputs[k].default_value = v
        return n.outputs[0]

    colour = times(image("diff", True).outputs[0], tuple(c / m for c, m in zip(s.get("colour", (1, 1, 1)), s["mean"])))
    vertex = new("ShaderNodeVertexColor", layer_name="Color").outputs[0]
    colour = times(times(colour, vertex), (2, 2, 2))
    if s["tint"]:
        colour = times(colour, new("ShaderNodeObjectInfo").outputs["Color"])
    link(t, colour, body.inputs["Base Color"])
    arm = new("ShaderNodeSeparateColor")
    link(t, image("arm", False).outputs[0], arm.inputs[0])
    link(t, arm.outputs[1], body.inputs["Roughness"])
    bump = new("ShaderNodeNormalMap", uv_map="UVMap")
    bump.inputs[0].default_value = 0.8
    link(t, image("nor", False).outputs[0], bump.inputs[1])
    link(t, bump.outputs[0], body.inputs["Normal"])
    if s["through"]:
        lit = new("ShaderNodeBsdfTranslucent")
        link(t, times(colour, (1.5, 1.35, 0.6)), lit.inputs[0])
        mix = new("ShaderNodeMixShader")
        mix.inputs[0].default_value = s["through"]
        link(t, body.outputs[0], mix.inputs[1])
        link(t, lit.outputs[0], mix.inputs[2])
        link(t, mix.outputs[0], out.inputs[0])
    return mat


def _set(node, values):
    for k, v in values.items():
        setattr(node, k, v)
    return node


def plain(name, colour, rough=0.85):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    b.inputs["Base Color"].default_value = (*colour, 1)
    b.inputs["Roughness"].default_value = rough
    return m


MESHES, SURFACES = {}, {}


def mesh_of(name):
    if name not in MESHES:
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=str(TREES / f"{name}.glb"))
        new = [o for o in bpy.data.objects if o not in before]
        mesh = next(o.data for o in new if o.type == "MESH")
        mesh.use_fake_user = True
        for k, m in enumerate(mesh.materials):
            slot = m.name.split(".")[0]
            if slot not in SURFACES:
                SURFACES[slot] = surface(slot)
            mesh.materials[k] = SURFACES[slot]
        for o in new:
            bpy.data.objects.remove(o)
        MESHES[name] = mesh
    return MESHES[name]


def stand(mesh, at, yaw=0.0, pitch=0.0, size=(1, 1, 1), colour=(1, 1, 1)):
    o = bpy.data.objects.new(mesh.name, mesh)
    cp, sp, cy, sy = math.cos(pitch), math.sin(pitch), math.cos(yaw), math.sin(yaw)
    tilt = Matrix(((1, 0, 0), (0, cp, -sp), (0, sp, cp)))
    spin = Matrix(((cy, 0, -sy), (0, 1, 0), (sy, 0, cy)))
    m = AXES @ spin @ tilt @ Matrix.Diagonal(Vector(size)) @ AXES.transposed()
    o.matrix_world = Matrix.Translation(AXES @ Vector(at)) @ m.to_4x4()
    o.color = (*colour, 1)
    bpy.context.collection.objects.link(o)
    return o


def studio(width, height, samples, sun=(48, 215), strength=4.0):
    s = bpy.context.scene
    s.render.engine = "CYCLES"
    prefs = bpy.context.preferences.addons["cycles"].preferences
    prefs.compute_device_type = "METAL"
    prefs.get_devices()
    for d in prefs.devices:
        d.use = d.type == "METAL"
    s.cycles.device = "GPU"
    s.cycles.samples, s.cycles.use_denoising = samples, True
    s.cycles.max_bounces, s.cycles.transparent_max_bounces = 6, 4
    s.render.resolution_x, s.render.resolution_y = width, height
    s.view_settings.view_transform, s.view_settings.look = "AgX", "AgX - Medium High Contrast"
    world = bpy.data.worlds.new("sky")
    s.world = world
    world.use_nodes = True
    t = world.node_tree
    t.nodes.clear()
    sky = t.nodes.new("ShaderNodeTexSky")
    sky.sky_type = next(k for k in ("MULTIPLE_SCATTERING", "NISHITA", "HOSEK_WILKIE") if k in {i.identifier for i in sky.bl_rna.properties["sky_type"].enum_items})
    if hasattr(sky, "sun_disc"):
        sky.sun_disc = False
    if hasattr(sky, "sun_elevation"):
        sky.sun_elevation, sky.sun_rotation = math.radians(sun[0]), math.radians(sun[1])
    back = t.nodes.new("ShaderNodeBackground")
    back.inputs[1].default_value = 0.12
    end = t.nodes.new("ShaderNodeOutputWorld")
    t.links.new(sky.outputs[0], back.inputs[0])
    t.links.new(back.outputs[0], end.inputs[0])
    lamp = bpy.data.lights.new("sun", "SUN")
    lamp.energy, lamp.angle, lamp.color = strength, 0.009, (1, 0.94, 0.84)
    o = bpy.data.objects.new("sun", lamp)
    o.rotation_euler = (math.radians(90 - sun[0]), 0, math.radians(180 - sun[1]))
    s.collection.objects.link(o)
    s.view_settings.exposure = 0.2


def camera(eye, look, lens=35):
    s = bpy.context.scene
    c = bpy.data.objects.new("eye", bpy.data.cameras.new("eye"))
    c.data.lens, c.data.clip_end = lens, 3000
    s.collection.objects.link(c)
    a, b = AXES @ Vector(eye), AXES @ Vector(look)
    c.location = a
    c.rotation_euler = (b - a).to_track_quat("-Z", "Y").to_euler()
    s.camera = c


def figure(at):
    """A grey person of 1.7 m, to judge sizes by."""
    m = plain("figure", (0.35, 0.33, 0.32))
    for (x, y, z), (a, b, c) in (((-0.09, 0.42, 0), (0.075, 0.42, 0.085)), ((0.09, 0.42, 0), (0.075, 0.42, 0.085)), ((0, 1.13, 0), (0.20, 0.32, 0.12)), ((0, 1.58, 0), (0.09, 0.12, 0.10)),
                                 ((-0.25, 1.08, 0), (0.05, 0.34, 0.06)), ((0.25, 1.08, 0), (0.05, 0.34, 0.06))):
        bpy.ops.mesh.primitive_uv_sphere_add(segments=16, ring_count=10, radius=1)
        o = bpy.context.object
        o.scale = (a, c, b)
        o.location = AXES @ Vector((at[0] + x, at[1] + y, at[2] + z))
        o.data.materials.append(m)


def shoot(path):
    s = bpy.context.scene
    s.render.filepath = str(Path(path).resolve())
    s.render.image_settings.file_format = "PNG"
    bpy.ops.render.render(write_still=True)
    print("wrote", path, flush=True)


def clear():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)


def sheet(out, names, width=1300, samples=40):
    """Plants in a row on open ground, each with its light version behind the label of its name when asked for by name."""
    x, places, tall = 0.0, [], 0.0
    for n in names:
        p = TABLE["parts"][n]
        a, b, high = p["lo"][0], p["hi"][0], p["hi"][1]
        x -= a
        places.append((n, x))
        x += b + max(0.12, 0.06 * high)
        tall = max(tall, high)
    small = tall < 1.4
    wide = max(x + (0.6 if not small else 0.1), 1.2)
    studio(width, int(np.clip(width * (tall * 1.12 + 0.1) / wide, 400, 1100)), samples)
    for n, at in places:
        stand(mesh_of(n), (at, 0, 0), size=(1, 1, 1))
    if not small:
        figure((-0.55, 0, 1.0))
    bpy.ops.mesh.primitive_plane_add(size=600)
    bpy.context.object.data.materials.append(plain("ground", (0.17, 0.15, 0.09)))
    ratio = bpy.context.scene.render.resolution_x / bpy.context.scene.render.resolution_y
    lens = 50 if not small else 60
    far = max((wide + 1.0) / 2 / (18 / lens), (tall * 1.1) / 2 / (18 / lens / ratio)) + 1.0
    eye = 1.65 if not small else tall * 1.6 + 0.3
    camera((wide / 2 - 0.5, eye, far), (wide / 2 - 0.5, tall * 0.5, 0), lens)
    shoot(out)


def scene(source, out, ex, ez, lx, lz, full=42.0, samples=32):
    """A piece of a real square: the plants of the rules, with plain ground, houses and walls. ex, ez: the eye. lx, lz: where it looks."""
    s = json.loads(Path(source).read_text())
    height = np.array(s["height"]).reshape(65, 65)
    ctrl, soil = np.array(s["ctrl"]).reshape(512, 512, 3), np.array(s["soil"]).reshape(64, 64, 3)

    def level(x, z):
        x, z = np.clip(x, 0, 255.9) / 4, np.clip(z, 0, 255.9) / 4
        i, j = np.floor(x).astype(int), np.floor(z).astype(int)
        u, v = x - i, z - j
        return (height[j, i] * (1 - u) + height[j, i + 1] * u) * (1 - v) + (height[j + 1, i] * (1 - u) + height[j + 1, i + 1] * u) * v

    ahead = np.array([lx - ex, lz - ez]) / math.hypot(lx - ex, lz - ez)
    seen = lambda x, z, far: (away := math.hypot(x - ex, z - ez)) < far and (away < 9 or ((x - ex) * ahead[0] + (z - ez) * ahead[1]) > 0.62 * away)
    studio(1400, 800, samples, sun=(52, 205))
    x, z = np.meshgrid(np.arange(0, 256.01, 0.5), np.arange(0, 256.01, 0.5))
    mesh = bpy.data.meshes.new("ground")
    n = x.shape[0]
    k = (np.arange(n - 1)[:, None] * n + np.arange(n - 1)).ravel()
    mesh.from_pydata(np.stack([x, -z, level(x, z)], -1).reshape(-1, 3), [], np.stack([k, k + n, k + n + 1, k + 1], 1))
    pick = lambda a, f: a[np.clip((z * f).astype(int), 0, a.shape[0] - 1), np.clip((x * f).astype(int), 0, a.shape[1] - 1)]
    c, g = pick(ctrl, 2), pick(soil, 0.25) / 255
    earth = np.array([0.16, 0.10, 0.055]) * (1 - g[..., :1] * 0.3) * (1 - g[..., 1:2] * 0.45)
    colour = np.where(c[..., :1] > 128, [0.075, 0.073, 0.07], np.where(c[..., 2:] > 128, [0.24, 0.21, 0.17], earth))
    layer = mesh.color_attributes.new("Color", "FLOAT_COLOR", "POINT")
    layer.data.foreach_set("color", np.dstack([colour, np.ones(x.shape)]).ravel())
    for face in mesh.polygons:
        face.use_smooth = True
    m = plain("land", (0, 0, 0), 0.95)
    paint = m.node_tree.nodes.new("ShaderNodeVertexColor")
    paint.layer_name = "Color"
    link(m.node_tree, paint.outputs[0], next(q for q in m.node_tree.nodes if q.type == "BSDF_PRINCIPLED").inputs["Base Color"])
    mesh.materials.append(m)
    bpy.context.collection.objects.link(bpy.data.objects.new("ground", mesh))

    wet = np.array(s["water"])
    if (wet > -900).any():
        bpy.ops.mesh.primitive_plane_add(size=1)
        o = bpy.context.object
        o.scale, o.location = (256, 256, 1), (128, -128, wet[wet > -900].max())
        o.data.materials.append(plain("water", (0.035, 0.045, 0.03), 0.08))

    def box(name, material, at, half, yaw):
        bpy.ops.mesh.primitive_cube_add(size=2)
        o = bpy.context.object
        o.scale, o.location, o.rotation_euler = (half[0], half[2], half[1]), AXES @ Vector(at), (0, 0, -yaw)
        o.data.materials.append(material)
        return o
    lime, tiles, cement = plain("lime", (0.62, 0.55, 0.42)), plain("tiles", (0.30, 0.10, 0.05)), plain("cement", (0.36, 0.34, 0.30))
    for hx, hy, hz, a, b, yaw in s["houses"]:
        if seen(hx, hz, 90):
            box("house", lime, (hx, hy + 1.6, hz), (a, 1.9, b), yaw)
            roof = box("roof", tiles, (hx, hy + 4.4, hz), (a + 0.7, 0.9, b + 0.7), yaw)
            for v in roof.data.vertices:
                if v.co.z > 0:
                    v.co.x *= 0.5 if a > b else 0.04
                    v.co.y *= 0.04 if a > b else 0.5
    for w in np.array(s["walls"]).reshape(-1, 9):
        a, b = w[[0, 2]] - s["corner"], w[[3, 5]] - s["corner"]
        if w[6] > 0 and w[6] != 4 and seen(*(a + b) / 2, 70):
            box("wall", cement, ((a[0] + b[0]) / 2, (w[1] + w[4]) / 2 + w[7] / 2, (a[1] + b[1]) / 2), (np.hypot(*(b - a)) / 2, w[7] / 2 + 0.1, 0.06), math.atan2(b[1] - a[1], b[0] - a[0]))

    for name, _, px, py, pz, yaw, pitch, sx, sy, sz, r, g, b in s["parts"]:
        light = name.endswith("Far")
        big = light or f"{name}Far" in TABLE["parts"]
        away = math.hypot(px - ex, pz - ez)
        if (light and away > full or big and not light and away <= full or not big and away < 45) and seen(px, pz, 140):
            stand(mesh_of(name), (px, py, pz), yaw, pitch, (sx, sy, sz), (r, g, b))
    for kind, px, py, pz, yaw, size, r, g, b in s["grass"]:
        if seen(px, pz, 26):
            stand(mesh_of(s["names"][int(kind)]), (px, py, pz), yaw, 0, (size,) * 3, (r, g, b))
    eye = float(level(np.array(ex), np.array(ez))) + 1.65
    camera((ex, eye, ez), (lx, float(level(np.array(lx), np.array(lz))) + 2.2, lz), 26)
    shoot(out)


if __name__ == "__main__":
    kind, *rest = sys.argv[sys.argv.index("--") + 1:]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.preferences.addon_enable(module="cycles")
    if kind == "sheet":
        sheet(rest[0], rest[1:])
    else:
        scene(rest[0], rest[1], *map(float, rest[2:]))
