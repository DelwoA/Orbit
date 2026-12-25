"""Helpers for the scripts that make Orbit's content inside the Unreal editor. Every asset can be made again, so none is in git."""
import hashlib
from pathlib import Path

import unreal

REPO = Path(__file__).resolve().parents[3]            # the project that runs is a copy in data/work/unreal/stage

WORK = REPO / "data" / "work" / "unreal"

tools = unreal.AssetToolsHelpers.get_asset_tools()
assets = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary


def import_texture(path, folder, name, srgb, compression=None, group=unreal.TextureGroup.TEXTUREGROUP_WORLD, tile=True):
    """Imports a picture as /Game/<folder>/<name> and returns the texture."""
    task = unreal.AssetImportTask()
    task.filename, task.destination_path, task.destination_name = str(path), f"/Game/{folder}", name
    task.automated, task.replace_existing, task.save = True, True, False
    # Every setting below would compress it again, for up to a minute at 4096 pixels. So it waits until the texture is saved.
    task.factory = unreal.TextureFactory()
    task.factory.set_editor_property("defer_compression", True)
    tools.import_asset_tasks([task])
    texture = assets.load_asset(f"/Game/{folder}/{name}")
    if not texture:
        raise RuntimeError(f"{path} was not imported")
    texture.set_editor_property("defer_compression", True)
    texture.set_editor_property("srgb", srgb)
    if compression is not None:
        texture.set_editor_property("compression_settings", compression)
    if group is not None:
        texture.set_editor_property("lod_group", group)
    if not tile:
        texture.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
        texture.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    return texture


def blank():
    """A white picture and a flat relief, for a material whose instances bring their own. EditorAssetLibrary does not find the second one."""
    return assets.load_asset("/Engine/EngineResources/WhiteSquareTexture"), unreal.load_asset("/Engine/EngineMaterials/DefaultNormal")


def fresh(folder, name, kind, factory):
    """An asset to fill in. An older one with that name is used again: others may point at it, and then the editor refuses to delete it."""
    path = f"/Game/{folder}/{name}"
    if assets.does_asset_exist(path):
        old = assets.load_asset(path)
        if isinstance(old, kind):
            return old
        assets.delete_asset(path)
    made = tools.create_asset(name, f"/Game/{folder}", kind, factory)
    if not made:
        raise RuntimeError(f"{path} was not made")
    return made


def unchanged(path, file):
    """The asset at `path` when it was made from the file as it is now, else nothing. `made_from` puts the mark on it."""
    if not assets.does_asset_exist(path):
        return None
    asset = assets.load_asset(path)
    return asset if asset and assets.get_metadata_tag(asset, "orbit_stamp") == stamp(file) else None


def made_from(asset, file):
    assets.set_metadata_tag(asset, "orbit_stamp", stamp(file))


def stamp(file):
    return hashlib.sha1(Path(file).read_bytes()).hexdigest()


def meshes(folder, source, names, materials, words, panes=()):
    """A mesh in /Game/<folder> for each .glb of `source`: those whose name holds one of the words, or without words all that have changed.

    `panes` are slots one can see through. Nanite cannot draw those, so they go into a mesh of their own, <name>_Panes. `names` then has to be the
    facts of the parts, with their slots.
    """
    todo = [n for n in names if not words or any(w.lower() in n.lower() for w in words)]
    solid, clear = {k: m for k, m in materials.items() if k not in panes}, {k: materials[k] for k in panes}
    failed, same = [], 0
    with unreal.ScopedSlowTask(len(todo), folder) as task:
        for n in todo:
            task.enter_progress_frame(1)
            file = source / f"{n}.glb"
            if not words and unchanged(f"/Game/{folder}/{n}", file):
                same += 1
                continue
            slots = set(names[n]["slots"]) if panes else set()
            jobs = [(n, solid, True)] if not slots or slots - set(panes) else []
            if slots & set(panes):
                jobs.append((f"{n}_Panes" if jobs else n, clear, False))
            for name, own, nanite in jobs:
                mesh = unreal.OrbitMake.make_mesh(str(file), f"/Game/{folder}/{name}", own, "", nanite)
                if mesh:
                    made_from(mesh, file)
                if not mesh or not assets.save_loaded_asset(mesh):
                    failed.append(name)
    unreal.log(f"{folder}: {len(todo) - len(failed) - same} of {len(todo)} parts made, {same} had not changed")
    if failed:
        raise RuntimeError(f"not made: {failed}")


def body(file, folder, name, skeleton):
    """Imports an .fbx as the skeletal mesh /Game/<folder>/<name>, without materials. Without a skeleton it brings its own."""
    how = unreal.FbxImportUI()
    for key, value in (("automated_import_should_detect_type", False), ("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH), ("original_import_type", unreal.FBXImportType.FBXIT_SKELETAL_MESH),
                       ("import_as_skeletal", True), ("import_mesh", True), ("import_materials", False), ("import_textures", False), ("import_animations", False), ("create_physics_asset", False)):
        how.set_editor_property(key, value)
    if skeleton:
        how.set_editor_property("skeleton", skeleton)
    d = how.get_editor_property("skeletal_mesh_import_data")
    for key, value in (("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS), ("convert_scene", True), ("force_front_x_axis", False), ("import_morph_targets", False),
                       ("update_skeleton_reference_pose", False), ("preserve_smoothing_groups", False)):
        d.set_editor_property(key, value)
    task = unreal.AssetImportTask()
    for key, value in (("filename", str(file)), ("destination_path", f"/Game/{folder}"), ("destination_name", name), ("automated", True), ("replace_existing", True), ("save", False),
                       ("factory", unreal.FbxFactory()), ("options", how)):
        task.set_editor_property(key, value)
    tools.import_asset_tasks([task])
    mesh = assets.load_asset(f"/Game/{folder}/{name}")
    if not isinstance(mesh, unreal.SkeletalMesh):
        raise RuntimeError(f"{file} was not imported")
    return mesh


def wear(mesh):
    """Gives a body the people's materials, by the names of its slots, and saves it when that changes something. A slot from the list is a copy, so a new list goes back."""
    name, slots, changed = mesh.get_name(), [], False
    for old in mesh.get_editor_property("materials"):
        slot = str(old.get_editor_property("material_slot_name"))
        m = assets.load_asset(f"/Game/People/Materials/MI_{slot}")
        if not m:
            raise RuntimeError(f"{name}: no material {slot}")
        changed |= old.get_editor_property("material_interface") != m
        new = old.copy()
        new.set_editor_property("material_interface", m)
        slots.append(new)
    if changed:
        mesh.set_editor_property("materials", slots)
        if any(not s.get_editor_property("material_interface") for s in mesh.get_editor_property("materials")):
            raise RuntimeError(f"{name}: a material did not stay")
        assets.save_loaded_asset(mesh)
        unreal.log(f"{name} wears {len(slots)} materials")
    return slots


class Graph:
    """Builds a material. Nodes are placed in rows only so that a person who opens it can read it."""

    def __init__(self, folder, name, **settings):
        self.material = fresh(folder, name, unreal.Material, unreal.MaterialFactoryNew())
        mel.delete_all_material_expressions(self.material)
        for key, value in settings.items():
            self.material.set_editor_property(key, value)
        self.row = 0

    def node(self, kind, **settings):
        self.row += 1
        n = mel.create_material_expression(self.material, getattr(unreal, "MaterialExpression" + kind), -1400 + 300 * (self.row % 4), 90 * self.row)
        for key, value in settings.items():
            n.set_editor_property(key, value)
        return n

    def scalar(self, name, value):
        return self.node("ScalarParameter", parameter_name=name, default_value=value)

    def vector(self, name, value):
        return self.node("VectorParameter", parameter_name=name, default_value=unreal.LinearColor(*value))

    def texture(self, name, texture, sampler=None):
        n = self.node("TextureObjectParameter", parameter_name=name, texture=texture)
        if sampler is not None:
            n.set_editor_property("sampler_type", sampler)
        return n

    def shared(self, collection, name):
        return self.node("CollectionParameter", collection=collection, parameter_name=name)

    def custom(self, code, inputs, output, outputs=(), include=(), name="Orbit"):
        """HLSL. `inputs` maps a name to a node or to (node, output name); `outputs` maps more names to their types."""
        c = self.node("Custom", code=code, output_type=output, description=name, include_file_paths=list(include))
        slots = []
        for key in inputs:
            slot = unreal.CustomInput()
            slot.set_editor_property("input_name", key)
            slots.append(slot)
        c.set_editor_property("inputs", slots)
        more = []
        for key, kind in dict(outputs).items():
            slot = unreal.CustomOutput()
            slot.set_editor_property("output_name", key)
            slot.set_editor_property("output_type", kind)
            more.append(slot)
        c.set_editor_property("additional_outputs", more)
        for key, source in inputs.items():
            node, pin = source if isinstance(source, tuple) else (source, "RGBA" if isinstance(source, unreal.MaterialExpressionVectorParameter) else "")
            if not mel.connect_material_expressions(node, pin, c, key):
                raise RuntimeError(f"cannot connect {key}")
        return c

    def into(self, node, other, pin):
        """Connects a node to the first input of another one whose name starts with `pin`."""
        names = [str(n) for n in mel.get_material_expression_input_names(other)]
        name = next((n for n in names if n.lower().startswith(pin.lower())), None)
        if name is None or not mel.connect_material_expressions(node, "", other, name):
            raise RuntimeError(f"cannot connect {pin}, there are {names}")

    def to(self, node, pin, prop):
        if not mel.connect_material_property(node, pin, getattr(unreal.MaterialProperty, prop)):
            raise RuntimeError(f"cannot connect {pin} to {prop}")

    def finish(self):
        mel.recompile_material(self.material)
        assets.save_loaded_asset(self.material)
        return self.material


F1, F2, F3, F4 = (getattr(unreal.CustomMaterialOutputType, f"CMOT_FLOAT{n}") for n in (1, 2, 3, 4))
