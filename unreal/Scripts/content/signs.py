"""Makes the boards of the shops and roads: a texture set, a material and a mesh for each page of pictures. Run it with Scripts/python.sh signs.py [materials] [pages].

Before it: land.py, pipeline/unreal/basics.py and pipeline/unreal/sign_pages.py. Pages that did not change since the last time are left alone.
"""
import json
import sys

import unreal

import orbit_content as oc
from orbit_content import F1, F3, WORK, Graph

FOLDER = "Signs"
SOURCE = WORK / "signs"
SETTINGS = unreal.TextureCompressionSettings
SAMPLER = unreal.MaterialSamplerType


def material():
    """Its code is in Shaders/Sign.ush."""
    g = Graph(FOLDER, "M_Sign")
    shared = oc.assets.load_asset("/Game/Land/MPC_Weather")
    white, flat = oc.assets.load_asset("/Engine/EngineResources/WhiteSquareTexture"), oc.assets.load_asset("/Engine/EngineMaterials/DefaultNormal")
    uv = g.node("TextureCoordinate")
    dx, dy = g.node("DDX"), g.node("DDY")
    for n in (dx, dy):
        oc.mel.connect_material_expressions(uv, "", n, "")
    number = lambda k, value: g.node("PerInstanceCustomData", data_index=k, const_default_value=value)
    inputs = dict(World=g.node("WorldPosition"), N=g.node("VertexNormalWS"), Own=g.node("LocalPosition"), Uv=uv, UvDx=dx, UvDy=dy,
                  Left=number(0, 0.0), Top=number(1, 0.0), Right=number(2, 1.0), Bottom=number(3, 1.0), Code=number(4, 0.0), Seed=number(5, 0.5),
                  Wet=g.shared(shared, "Wet"), Night=g.shared(shared, "Night"), Hour=g.shared(shared, "Hour"), Back=g.node("TwoSidedSign"),
                  Page=g.texture("Page", white, SAMPLER.SAMPLERTYPE_COLOR), Surface=g.texture("Surface", oc.assets.load_asset("/Game/Land/T_Noise"), SAMPLER.SAMPLERTYPE_LINEAR_COLOR),
                  Bumps=g.texture("Bumps", flat, SAMPLER.SAMPLERTYPE_NORMAL))
    code = """
const FOrbitLook L = OrbitSign(Parameters, WSDemote(World) * 0.01, normalize(N) * Back, Uv, UvDx, UvDy, float4(Left, Top, Right, Bottom), Code, Seed + Own.x * 1e-20,
	Wet, Night, Hour, Back, Page, PageSampler, Surface, SurfaceSampler, Bumps, BumpsSampler);
Normal = L.Normal;
Emit = L.Emit;
Rough = L.Rough;
Mask = L.Mask;
return L.Color;"""
    c = g.custom(code, inputs, F3, dict(Normal=F3, Emit=F3, Rough=F1, Mask=F1), ["/Orbit/Sign.ush"], "OrbitSign")
    g.material.set_editor_property("tangent_space_normal", False)
    for name in ("used_with_instanced_static_meshes", "used_with_nanite"):
        g.material.set_editor_property(name, True)
    for pin, prop in (("", "BASE_COLOR"), ("Normal", "NORMAL"), ("Emit", "EMISSIVE_COLOR"), ("Rough", "ROUGHNESS"), ("Mask", "OPACITY_MASK")):
        g.to(c, pin, "MP_" + prop)
    return g.finish()


def picture(page, kind):
    """One texture of a page. The colours keep their full size; relief and roughness are fine at half of it."""
    path = f"/Game/{FOLDER}/Pages/T_{page['name']}_{kind}"
    file = SOURCE / "pages" / page["files"][kind]
    stamp = f"{file.stat().st_size}"
    if oc.assets.does_asset_exist(path):
        t = oc.assets.load_asset(path)
        if oc.assets.get_metadata_tag(t, "orbit_stamp") == stamp:
            return t
    how = SETTINGS.TC_NORMALMAP if kind == "normal" else SETTINGS.TC_BC7 if kind == "surface" or page["cut_out"] or page["group"] == "tower" else SETTINGS.TC_DEFAULT
    t = oc.import_texture(file, f"{FOLDER}/Pages", f"T_{page['name']}_{kind}", kind == "color", how, tile=False)
    if kind != "color":
        t.set_editor_property("max_texture_size", 2048 if page["group"] == "tower" else 1024)
    oc.assets.set_metadata_tag(t, "orbit_stamp", stamp)
    oc.assets.save_loaded_asset(t)
    return t


def pages():
    parent = oc.assets.load_asset(f"/Game/{FOLDER}/M_Sign")
    todo = json.loads((SOURCE / "signs.json").read_text())["pages"]
    for k, page in enumerate(todo):
        path = f"/Game/{FOLDER}/Pages/MI_{page['name']}"
        m = oc.assets.load_asset(path) if oc.assets.does_asset_exist(path) else \
            oc.tools.create_asset(f"MI_{page['name']}", f"/Game/{FOLDER}/Pages", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        oc.mel.set_material_instance_parent(m, parent)
        for key, kind in (("Page", "color"), ("Surface", "surface"), ("Bumps", "normal")):
            oc.mel.set_material_instance_texture_parameter_value(m, key, picture(page, kind))
        over = m.get_editor_property("base_property_overrides")
        over.set_editor_property("override_blend_mode", page["cut_out"])
        over.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED if page["cut_out"] else unreal.BlendMode.BLEND_OPAQUE)
        m.set_editor_property("base_property_overrides", over)
        oc.mel.update_material_instance(m)
        oc.assets.save_loaded_asset(m)
        mesh = unreal.OrbitMake.make_mesh(str(WORK / "basics" / "Board.glb"), f"/Game/{FOLDER}/Page{k:03d}", {"sign": m}, "", True)
        if not mesh or not oc.assets.save_loaded_asset(mesh):
            raise RuntimeError(f"page {k} was not made")
    unreal.log(f"{len(todo)} pages of boards made")


everything = not sys.argv[1:]
if everything or "materials" in sys.argv:
    unreal.log(f"made {material().get_path_name()}")
if everything or "pages" in sys.argv:
    pages()
unreal.log("signs.py finished")
