"""Makes the trees and plants: textures, materials and meshes. Run it with Scripts/python.sh trees.py [materials] [meshes] [words].

Before it: land.py and pipeline/unreal/trees.py. Words pick plants whose name holds one of them.
"""
import json
import sys

import unreal

import orbit_content as oc
from orbit_content import F1, F3, REPO, WORK, Graph

FOLDER = "Trees"
FACTS = json.loads((WORK / "trees" / "trees.json").read_text())
SAMPLER = unreal.MaterialSamplerType
SETTINGS = unreal.TextureCompressionSettings


def material(name, leaf):
    """Its code is in Shaders/Plant.ush. Leaves let light through, everything else does not."""
    g = Graph(FOLDER, name, two_sided=leaf)
    shared = oc.assets.load_asset("/Game/Land/MPC_Weather")
    white, flat = oc.assets.load_asset("/Engine/EngineResources/WhiteSquareTexture"), oc.assets.load_asset("/Engine/EngineMaterials/DefaultNormal")
    number = lambda k, value: g.node("PerInstanceCustomData", data_index=k, const_default_value=value)
    seed, bend, world = number(4, 0.5), g.node("TextureCoordinate", coordinate_index=1), g.node("WorldPosition")
    inputs = dict(Skin=g.vector("Skin", (1, 1, 1, 0)), Map=g.vector("Map", (1, 0.6, 0, 0)), Mean=g.vector("Mean", (1, 1, 1, 0)), Uv=g.node("TextureCoordinate"), Bend=bend,
                  Vertex=(g.node("VertexColor"), ""), Red=number(0, 0.5), Green=number(1, 0.5), Blue=number(2, 0.5), Wear=number(3, 0.2), Seed=seed,
                  N=g.node("VertexNormalWS"), World=world, Wet=g.shared(shared, "Wet"), Back=g.node("TwoSidedSign"),
                  Diffuse=g.texture("Diffuse", white, SAMPLER.SAMPLERTYPE_COLOR), Bumps=g.texture("Bumps", flat, SAMPLER.SAMPLERTYPE_NORMAL),
                  Arm=g.texture("Arm", oc.assets.load_asset("/Game/Land/T_Noise"), SAMPLER.SAMPLERTYPE_LINEAR_COLOR))
    c = g.custom("""
const FOrbitPlantLook L = OrbitPlant(Skin, Map, Mean.rgb, Uv, Bend, Vertex.rgb, float3(Red, Green, Blue), Wear, Seed, normalize(N) * Back, WSDemote(World) * 0.01, Wet, Back,
	Diffuse, DiffuseSampler, Bumps, BumpsSampler, Arm, ArmSampler);
Normal = L.Normal;
Through = L.Through;
Rough = L.Rough;
Occlusion = L.Occlusion;
return L.Color;""", inputs, F3, dict(Normal=F3, Through=F3, Rough=F1, Occlusion=F1), ["/Orbit/Plant.ush"], "OrbitPlant")
    g.material.set_editor_property("tangent_space_normal", False)
    for key in ("used_with_instanced_static_meshes", "used_with_nanite"):
        g.material.set_editor_property(key, True)
    if leaf:
        g.material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
        g.to(c, "Through", "MP_SUBSURFACE_COLOR")
    for pin, prop in (("", "BASE_COLOR"), ("Normal", "NORMAL"), ("Rough", "ROUGHNESS"), ("Occlusion", "AMBIENT_OCCLUSION")):
        g.to(c, pin, "MP_" + prop)
    wind = g.custom("return OrbitWind(WSDemote(World), Bend, Own.z, Seed, Time, Wind);",
                    dict(World=world, Bend=bend, Own=g.node("LocalPosition"), Seed=seed, Time=g.node("Time"), Wind=g.shared(shared, "Wind")), F3, include=["/Orbit/Plant.ush"], name="OrbitWind")
    g.to(wind, "", "MP_WORLD_POSITION_OFFSET")
    return g.finish()


def picture(name, kind):
    key = f"T_{name}_{kind}"
    if oc.assets.does_asset_exist(f"/Game/{FOLDER}/Textures/{key}"):
        return oc.assets.load_asset(f"/Game/{FOLDER}/Textures/{key}")
    how = SETTINGS.TC_NORMALMAP if kind == "nor" else SETTINGS.TC_BC7
    t = oc.import_texture(WORK / "trees" / "textures" / name / f"{kind}.jpg", f"{FOLDER}/Textures", key, kind == "diff", how)
    oc.assets.save_loaded_asset(t)
    return t


def instance(name, s):
    path = f"/Game/{FOLDER}/Materials/MI_{name}"
    m = oc.assets.load_asset(path) if oc.assets.does_asset_exist(path) else \
        oc.tools.create_asset(f"MI_{name}", f"/Game/{FOLDER}/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    oc.mel.set_material_instance_parent(m, oc.assets.load_asset(f"/Game/{FOLDER}/{'M_Leaf' if s['through'] else 'M_Bark'}"))
    vector = lambda key, *v: oc.mel.set_material_instance_vector_parameter_value(m, key, unreal.LinearColor(*v))
    vector("Skin", *s.get("colour", (1, 1, 1)), float(s["tint"]))
    vector("Map", s["metres"], s["roughness"], s["through"], 0)
    vector("Mean", *s["mean"], 0)
    for key, kind in (("Diffuse", "diff"), ("Bumps", "nor"), ("Arm", "arm")):
        oc.mel.set_material_instance_texture_parameter_value(m, key, picture(s["texture"], kind))
    oc.mel.update_material_instance(m)
    oc.assets.save_loaded_asset(m)
    return m


words = [w for w in sys.argv[1:] if w not in ("materials", "meshes")]
everything = not {"materials", "meshes"} & set(sys.argv[1:])
if everything or "materials" in sys.argv:
    unreal.log(f"made {material('M_Leaf', True).get_path_name()} and {material('M_Bark', False).get_path_name()}")
if everything or "meshes" in sys.argv:
    slots = {name: instance(name, s) for name, s in FACTS["slots"].items()}
    todo = [n for n in FACTS["parts"] if not words or any(w.lower() in n.lower() for w in words)]
    for n in todo:
        mesh = unreal.OrbitMake.make_mesh(str(WORK / "trees" / f"{n}.glb"), f"/Game/{FOLDER}/{n}", slots, "", True)
        if not mesh or not oc.assets.save_loaded_asset(mesh):
            raise RuntimeError(f"{n} was not made")
    unreal.log(f"{len(todo)} plants made")
unreal.log("trees.py finished")
