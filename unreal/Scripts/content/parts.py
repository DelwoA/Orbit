"""Makes the modelled parts of Orbit: their textures, materials and meshes. Run it with Scripts/python.sh parts.py [materials] [kit] [street] [words].

Before it: land.py, pipeline/unreal/kit.py and pipeline/unreal/street.py. Words pick parts whose name holds one of them and make those again; without any,
all whose model changed.
"""
import json
import sys

import unreal

import orbit_content as oc
from orbit_content import F1, F3, REPO, WORK, Graph

FOLDER = "Parts"
BC7 = unreal.TextureCompressionSettings.TC_BC7
NORMAL = unreal.TextureCompressionSettings.TC_NORMALMAP
LINEAR = unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR
COLOR = unreal.MaterialSamplerType.SAMPLERTYPE_COLOR
NORMALS = unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL
PLACES = (REPO / "data" / "work" / "unreal" / "textures", REPO / "game" / "assets" / "textures")

# What the kit does not say: the surface below the paint, how rain and soil mark a slot (0 to 1), and how strongly its relief shows.
KIT = {
    "paint": dict(worn="grey_plaster_02", rain=1, soil=1), "trim": dict(worn="grey_plaster_02", rain=1, soil=0.6), "cement": dict(worn="worn_mossy_plasterwall", rain=1, soil=1),
    "block": dict(rain=1, soil=1), "brick": dict(rain=0.8, soil=1), "concrete": dict(worn="concrete_moss", rain=1, soil=0.8), "roof_deck": dict(worn="concrete_moss", rain=1),
    "clay": dict(rain=0.75), "mortar": dict(rain=1), "asbestos": dict(rain=1), "sheet": dict(worn="rusty_metal", rain=0.15), "iron": dict(rain=0.2),
    "steel": dict(worn="rusty_metal", soil=0.6), "steel_grey": dict(worn="rusty_metal"), "timber": dict(rain=0.2, soil=0.5), "planks": dict(rain=0.7, soil=0.8),
    "fascia": dict(rain=0.7), "white": dict(rain=0.7), "panel": dict(soil=0.5), "canvas": dict(rain=0.5), "sign_blank": dict(rain=0.2),
}
KINDS = {"window_glass": 1, "lamp": 2, "glass": 3, "sign_blank": 4}


def surface():
    """The one material. Its code is in Shaders/Surface.ush."""
    g = Graph(FOLDER, "M_Surface")
    load = lambda n: oc.assets.load_asset(f"/Game/Land/{n}")
    shared = load("MPC_Weather")
    white, flat = oc.assets.load_asset("/Engine/EngineResources/WhiteSquareTexture"), unreal.load_asset("/Engine/EngineMaterials/DefaultNormal")
    world, uv = g.node("WorldPosition"), g.node("TextureCoordinate")
    slope = {}
    for name, source in (("World", world), ("Uv", uv)):
        for way in ("DDX", "DDY"):
            n = g.node(way)
            oc.mel.connect_material_expressions(source, "", n, "")
            slope[f"{name}{way}"] = n
    number = lambda k, value: g.node("PerInstanceCustomData", data_index=k, const_default_value=value)
    inputs = dict(
        World=world, Eye=g.node("CameraPositionWS"), WorldDx=slope["WorldDDX"], WorldDy=slope["WorldDDY"], Uv=uv, UvDx=slope["UvDDX"], UvDy=slope["UvDDY"],
        N=g.node("VertexNormalWS"), Own=g.node("LocalPosition"), Vertex=(g.node("VertexColor"), ""),
        Red=number(0, 0.6), Green=number(1, 0.6), Blue=number(2, 0.6), Wear=number(3, 0.4), Seed=number(4, 0.5), Extra=number(5, 0.0),
        Wet=g.shared(shared, "Wet"), Rain=g.shared(shared, "Rain"), Night=g.shared(shared, "Night"), SkyLux=g.shared(shared, "SkyLux"), Clock=g.shared(shared, "Clock"),
        Back=g.node("TwoSidedSign"),
        Map=g.vector("Map", (1, 0, 0, 0)), Shine=g.vector("Shine", (0.6, 0, 1, 0.6)), Colour=g.vector("Colour", (0.5, 0.5, 0.5, 0)),
        Mean=g.vector("Mean", (1, 1, 1, 0)), Worn=g.vector("Worn", (1, 0, 0, 0)), Light=g.vector("Light", (1, 1, 1, 0)),
        Diffuse=g.texture("Diffuse", white, COLOR), Bumps=g.texture("Bumps", flat, NORMALS), Arm=g.texture("Arm", load("T_Noise"), LINEAR),
        WornDiffuse=g.texture("WornDiffuse", white, COLOR), WornArm=g.texture("WornArm", load("T_Noise"), LINEAR),
        Noise=g.texture("Noise", load("T_Noise"), LINEAR), Land=g.texture("Land", load("T_Height"), LINEAR))
    code = """
FOrbitSkin S;
S.Map = Map; S.Shine = Shine; S.Colour = Colour; S.Mean = Mean; S.Worn = Worn; S.Light = Light;
const FOrbitLook L = OrbitSurface(Parameters, S, WSDemote(World) * 0.01, WSDemote(Eye) * 0.01, WorldDx * 0.01, WorldDy * 0.01, normalize(N) * Back, Uv, UvDx, UvDy,
	Vertex.rgb, float3(Red, Green, Blue), Wear, Seed, Extra + Own.x * 1e-20, Wet, Rain, Night, SkyLux, Clock, Back,
	Diffuse, DiffuseSampler, Bumps, BumpsSampler, Arm, ArmSampler, WornDiffuse, WornDiffuseSampler, WornArm, WornArmSampler,
	Noise, NoiseSampler, Land, LandSampler);
Normal = L.Normal;
Emit = L.Emit;
Rough = L.Rough;
Metal = L.Metal;
Occlusion = L.Occlusion;
Mask = L.Mask;
return L.Color;"""
    c = g.custom(code, inputs, F3, dict(Normal=F3, Emit=F3, Rough=F1, Metal=F1, Occlusion=F1, Mask=F1), ["/Orbit/Surface.ush"], "OrbitSurface")
    g.material.set_editor_property("tangent_space_normal", False)
    for name in ("used_with_instanced_static_meshes", "used_with_nanite"):
        g.material.set_editor_property(name, True)
    for pin, prop in (("", "BASE_COLOR"), ("Normal", "NORMAL"), ("Emit", "EMISSIVE_COLOR"), ("Rough", "ROUGHNESS"), ("Metal", "METALLIC"),
                      ("Occlusion", "AMBIENT_OCCLUSION"), ("Mask", "OPACITY_MASK")):
        g.to(c, pin, "MP_" + prop)
    return g.finish()


pictures = {}


def picture(name, kind):
    """A texture of a surface, brought in once. Gives the texture and the mean of its roughness (arm only)."""
    key = f"T_{name}_{kind}"
    if key in pictures:
        return pictures[key]
    if oc.assets.does_asset_exist(f"/Game/{FOLDER}/Textures/{key}"):
        t = oc.assets.load_asset(f"/Game/{FOLDER}/Textures/{key}")
    else:
        file = next((p / name / f"{kind}.jpg" for p in PLACES if (p / name / f"{kind}.jpg").exists()), None)
        if file is None:
            raise RuntimeError(f"no picture {kind} for {name}")
        t = oc.import_texture(file, f"{FOLDER}/Textures", key, kind == "diff", NORMAL if kind == "nor" else BC7)
        oc.assets.save_loaded_asset(t)
    pictures[key] = t
    return t


def instance(folder, name, s):
    """One slot: `s` holds texture, metres, mapping, tint, vertex, rough, metal, colour, mean, relief, worn, rain, soil, kind, light, two_sided."""
    path = f"/Game/{folder}/Materials/MI_{name}"
    m = oc.assets.load_asset(path) if oc.assets.does_asset_exist(path) else \
        oc.tools.create_asset(f"MI_{name}", f"/Game/{folder}/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    oc.mel.set_material_instance_parent(m, oc.assets.load_asset(f"/Game/{FOLDER}/M_Surface"))
    vector = lambda key, *v: oc.mel.set_material_instance_vector_parameter_value(m, key, unreal.LinearColor(*v))
    texture, worn = s.get("texture"), s.get("worn")
    rough_mean = MEANS[texture] if texture else 0.5
    vector("Map", s["metres"] or 1, s["mapping"], float(s["tint"]), float(s.get("vertex", False)))
    vector("Shine", s["rough"], s["metal"], s.get("relief", 1.0), rough_mean)
    vector("Colour", *s["colour"], 1.0 if texture else 0.0)
    vector("Mean", *s.get("mean", (1, 1, 1)), s.get("kind", 0))
    vector("Worn", s.get("worn_metres", 1.6), 1.0 if worn else 0.0, s.get("rain", 0), s.get("soil", 0))
    vector("Light", *s.get("light", (0.92, 0.97, 1.0)), float(s.get("always", False)))
    for key, name_, kind in (("Diffuse", texture, "diff"), ("Bumps", texture, "nor"), ("Arm", texture, "arm"), ("WornDiffuse", worn, "diff"), ("WornArm", worn, "arm")):
        if name_:
            oc.mel.set_material_instance_texture_parameter_value(m, key, picture(name_, kind))
    over = m.get_editor_property("base_property_overrides")
    masked = s.get("kind") == 3
    over.set_editor_property("override_blend_mode", masked)
    over.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED if masked else unreal.BlendMode.BLEND_OPAQUE)
    over.set_editor_property("override_two_sided", bool(s.get("two_sided")))
    over.set_editor_property("two_sided", bool(s.get("two_sided")))
    m.set_editor_property("base_property_overrides", over)
    oc.mel.update_material_instance(m)
    oc.assets.save_loaded_asset(m)
    return m


def kit_slots(facts):
    out = {}
    for name, s in facts["slots"].items():
        out[name] = dict(texture=s.get("texture"), metres=s["metres"], mapping=1 if s["uv"] == "world" else 0, tint=s["tint"], vertex=s["vertex"], rough=s["roughness"], metal=s["metalness"],
                         colour=s.get("colour", (1, 1, 1)), mean=s.get("mean", (1, 1, 1)), kind=KINDS.get(name, 0), **KIT.get(name, {}))
    return out


# As KIT, for the street. The worn surface comes from street.json.
STREET = {name: dict(rain=1, soil=1) for name in ("plaster", "plaster_mossy", "block", "concrete", "concrete_mossy", "brick", "whitewash")} | {
    name: dict(rain=0.7, soil=0.4) for name in ("tower_orange", "tower_cream", "wood", "corrugated", "pavers", "road_white", "road_black")} | {
    name: dict(rain=0.1, soil=0.6) for name in ("gate_paint", "paint", "rust", "zinc", "grey_paint")}


def street_slots(facts):
    out = {}
    for name, s in facts["slots"].items():
        kind = 5 if s.get("lamp") == "signal" else 2 if s.get("light") else 3 if s.get("opacity") else 0
        out[name] = dict(texture=s["texture"], metres=s["metres"], mapping=("uv", "world", "own").index(s["mapping"]), tint=s["tint"], rough=s["roughness"], metal=s["metalness"],
                         colour=s["colour"], worn=s.get("worn"), kind=kind, light=s.get("light", (1, 1, 1)), always=kind == 2, two_sided=s.get("two_sided"),
                         **STREET.get(name, {}))
    return out


def meshes(folder, source, names, materials, words):
    todo = [n for n in names if not words or any(w.lower() in n.lower() for w in words)]
    failed, same = [], 0
    with unreal.ScopedSlowTask(len(todo), folder) as task:
        for n in todo:
            task.enter_progress_frame(1)
            file = source / f"{n}.glb"
            if not words and oc.unchanged(f"/Game/{folder}/{n}", file):
                same += 1
                continue
            mesh = unreal.OrbitMake.make_mesh(str(file), f"/Game/{folder}/{n}", materials, "", True)
            if mesh:
                oc.made_from(mesh, file)
            if not mesh or not oc.assets.save_loaded_asset(mesh):
                failed.append(n)
    unreal.log(f"{folder}: {len(todo) - len(failed) - same} of {len(todo)} parts made, {same} had not changed")
    if failed:
        raise RuntimeError(f"not made: {failed}")


MEANS = json.loads((WORK / "means.json").read_text())           # mean roughness of each surface, from pipeline/unreal/means.py
words = [w for w in sys.argv[1:] if w not in ("materials", "kit", "street")]
everything = not {"materials", "kit", "street"} & set(sys.argv[1:])
if everything or "materials" in sys.argv:
    unreal.log(f"made {surface().get_path_name()}")
if everything or "kit" in sys.argv:
    facts = json.loads((WORK / "kit" / "kit.json").read_text())
    slots = kit_slots(facts)
    made = {name: instance("Kit", name, s) for name, s in slots.items()}
    meshes("Kit", WORK / "kit", facts["parts"], made, words)
if everything or "street" in sys.argv:
    wire = instance("Street", "wire", dict(metres=1, mapping=0, tint=True, rough=0.55, metal=0, colour=(1, 1, 1)))
    if not oc.assets.save_loaded_asset(unreal.OrbitMake.make_mesh(str(WORK / "basics" / "Line.glb"), "/Game/Street/Line", {"wire": wire}, "", True)):
        raise RuntimeError("Line was not made")
    facts = json.loads((WORK / "street" / "street.json").read_text())
    made = {name: instance("Street", name, s) for name, s in street_slots(facts).items()}
    meshes("Street", WORK / "street", facts["parts"], made, words)
unreal.log("parts.py finished")
