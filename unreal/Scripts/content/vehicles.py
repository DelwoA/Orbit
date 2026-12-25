"""Makes the vehicles: textures, materials and a mesh for each moving part. Run it with Scripts/python.sh vehicles.py [materials] [meshes] [words].

Before it: land.py and pipeline/unreal/vehicles.py. Words pick vehicles whose name holds one of them. It also writes unreal/Content/World/vehicles.json, which
tells the game where the parts of each vehicle sit.
"""
import json
import struct
import sys

import unreal

import orbit_content as oc
from orbit_content import F1, F3, REPO, WORK, Graph

FOLDER = "Vehicles"
SOURCE = WORK / "vehicles"
SAMPLER = unreal.MaterialSamplerType
SETTINGS = unreal.TextureCompressionSettings
FACTS = json.loads((SOURCE / "vehicles.json").read_text())
LAMPS = {"lamp_front": 1, "lamp_brake": 2, "lamp_turn": 3, "dial": 4}
# The numbers a vehicle gives to its parts, see the namespace Data in OrbitVehicle.cpp. The shift is where the part sits on the vehicle.
DATA = ("PaintRed", "PaintGreen", "PaintBlue", "Dirt", "Front", "Brake", "Left", "Right", "Reverse", "Plate", "ShiftX", "ShiftY", "ShiftZ")
LEFT_OUT = ("badges",)                                  # the makers' own badges: no trademarks


def common(g):
    own = lambda name, k, value: g.node("ScalarParameter", parameter_name=name, default_value=value, use_custom_primitive_data=True, primitive_data_index=k)
    first = (0.5, 0.5, 0.5, 0.3) + (0,) * 9
    return {name: own(name, k, first[k]) for k, name in enumerate(DATA)}


def body():
    """Everything but glass. Its code is in Shaders/Vehicle.ush."""
    g = Graph(FOLDER, "M_Vehicle")
    shared = oc.assets.load_asset("/Game/Land/MPC_Weather")
    noise = oc.assets.load_asset("/Game/Land/T_Noise")
    white, flat = oc.blank()
    uv = g.node("TextureCoordinate")
    bumps = g.node("TextureSampleParameter2D", parameter_name="Bumps", texture=flat, sampler_type=SAMPLER.SAMPLERTYPE_NORMAL)
    data = common(g)
    plate = data.pop("Plate")
    inputs = dict(Uv=uv, N=bumps, VertexN=g.node("VertexNormalWS"), World=g.node("WorldPosition"), Own=g.node("LocalPosition"), Number=plate, **data,
                  Skin=g.vector("Skin", (0.5, 0.5, 0.5, 0)), Shine=g.vector("Shine", (0.5, 0, 0, 0)), Glow=g.vector("Glow", (0, 0, 0, 0)), Has=g.vector("Has", (0, 0, 0, 0)),
                  Wet=g.shared(shared, "Wet"), Night=g.shared(shared, "Night"),
                  Picture=g.texture("Picture", white, SAMPLER.SAMPLERTYPE_COLOR), Surface=g.texture("Surface", noise, SAMPLER.SAMPLERTYPE_LINEAR_COLOR),
                  Noise=g.texture("Noise", noise, SAMPLER.SAMPLERTYPE_LINEAR_COLOR))
    c = g.custom("""
FOrbitCar V;
V.Colour = float3(PaintRed, PaintGreen, PaintBlue); V.Dirt = Dirt; V.Front = Front; V.Brake = Brake; V.Left = Left; V.Right = Right; V.Reverse = Reverse;
float2 At = Uv;
if (Has.z > 0.5) { At = (float2(fmod(Number, 4), floor(Number / 4)) + saturate(Uv)) / float2(4, 8); }     // number plates: 4 across, 8 down
const FOrbitCarLook L = OrbitCar(V, Skin, Shine, Glow, Has.xy, (Own + float3(ShiftX, ShiftY, ShiftZ)) * 0.01, LWCToFloat(World) * 0.01, N, At, VertexN, Wet, Night,
	Picture, PictureSampler, Surface, SurfaceSampler, Noise, NoiseSampler);
Normal = L.Normal;
Emit = L.Emit;
Rough = L.Rough;
Metal = L.Metal;
Coat = L.Coat;
CoatRough = L.CoatRough;
return L.Color;""", inputs, F3, dict(Normal=F3, Emit=F3, Rough=F1, Metal=F1, Coat=F1, CoatRough=F1), ["/Orbit/Vehicle.ush"], "OrbitCar")
    for name in ("used_with_nanite", "used_with_instanced_static_meshes"):
        g.material.set_editor_property(name, True)
    g.material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_CLEAR_COAT)
    for pin, prop in (("", "BASE_COLOR"), ("Normal", "NORMAL"), ("Emit", "EMISSIVE_COLOR"), ("Rough", "ROUGHNESS"), ("Metal", "METALLIC"), ("Coat", "CUSTOM_DATA0"), ("CoatRough", "CUSTOM_DATA1")):
        g.to(c, pin, "MP_" + prop)
    return g.finish()


def glass():
    """Windows one can look through. Thin, a little green, dusty at the edges."""
    g = Graph(FOLDER, "M_VehicleGlass", blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True,
              translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    noise = g.texture("Noise", oc.assets.load_asset("/Game/Land/T_Noise"), SAMPLER.SAMPLERTYPE_LINEAR_COLOR)
    data = common(g)
    c = g.custom("""
const float3 P = Own * 0.01;
const float4 Slow = Noise.Sample(NoiseSampler, P.xy * 0.4 + P.z * 0.3), Fine = Noise.Sample(NoiseSampler, (P.xy + P.z * float2(0.6, 0.8)) * 2.7);
const float3 To = LWCToFloat(Eye) - LWCToFloat(World);
// Nobody looks at the pane from the driver's seat, but through it. Tint and dust that are near would glow in the light of lamps at night.
const float Out = smoothstep(160, 350, length(To));
const float Dust = saturate(Dirt * (0.10 + 0.30 * Slow.r * Fine.g)) * Out;
const float Edge = pow(1 - saturate(dot(normalize(N), normalize(To))), 3) * Out;
Opacity = saturate(lerp(Tint.a * lerp(0.2, 1, Out), 0.9, Dust * 0.6) + Edge * 0.35);
Rough = lerp(0.03, 0.5, Dust);
return lerp(Tint.rgb * lerp(0.1, 1, Out), float3(0.19, 0.13, 0.09), Dust);""",
                 dict(Own=g.node("LocalPosition"), World=g.node("WorldPosition"), Eye=g.node("CameraPositionWS"), N=g.node("VertexNormalWS"), Noise=noise, Dirt=data["Dirt"],
                      Tint=g.vector("Tint", (0.03, 0.04, 0.038, 0.38))), F3, dict(Opacity=F1, Rough=F1), name="Glass")
    for pin, prop in (("", "BASE_COLOR"), ("Opacity", "OPACITY"), ("Rough", "ROUGHNESS")):
        g.to(c, pin, "MP_" + prop)
    g.to(g.node("Constant", r=0.7), "", "MP_SPECULAR")
    return g.finish()


pictures = {}


def picture(file, kind):
    name = "T_" + file.split("/")[-1].removesuffix(".png")
    if name not in pictures:
        how = SETTINGS.TC_NORMALMAP if kind == "normal" else SETTINGS.TC_BC7
        t = oc.unchanged(f"/Game/{FOLDER}/Textures/{name}", SOURCE / file)
        if not t:
            t = oc.import_texture(SOURCE / file, f"{FOLDER}/Textures", name, kind == "color", how)
            oc.made_from(t, SOURCE / file)
            oc.assets.save_loaded_asset(t)
        pictures[name] = t
    return pictures[name]


def instance(name, s):
    path = f"/Game/{FOLDER}/Materials/MI_{name}"
    m = oc.assets.load_asset(path) if oc.assets.does_asset_exist(path) else \
        oc.tools.create_asset(f"MI_{name}", f"/Game/{FOLDER}/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    clear = "opacity" in s
    oc.mel.set_material_instance_parent(m, oc.assets.load_asset(f"/Game/{FOLDER}/{'M_VehicleGlass' if clear else 'M_Vehicle'}"))
    vector = lambda key, *v: oc.mel.set_material_instance_vector_parameter_value(m, key, unreal.LinearColor(*v))
    if clear:
        vector("Tint", *s["colour"], s["opacity"])
    else:
        files = dict(s.get("pictures", {}))
        if "picture" in s:
            files["color"] = s["picture"]
        kind = LAMPS.get(s.get("like", name), 0)
        vector("Skin", *s["colour"], float(bool(s.get("paint"))))
        vector("Shine", s["roughness"], s["metallic"], s.get("coat", 0), float("surface" in files))
        vector("Glow", *s.get("glows", (0, 0, 0)), kind)
        vector("Has", float("color" in files), float("normal" in files), float(name == "plate"), 0)
        for key, which in (("Picture", "color"), ("Bumps", "normal"), ("Surface", "surface")):
            if which in files:
                oc.mel.set_material_instance_texture_parameter_value(m, key, picture(files[which], which))
        over = m.get_editor_property("base_property_overrides")
        over.set_editor_property("override_shading_model", not s.get("coat"))
        over.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_CLEAR_COAT if s.get("coat") else unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
        m.set_editor_property("base_property_overrides", over)
    oc.mel.update_material_instance(m)
    oc.assets.save_loaded_asset(m)
    return m


def nodes(name):
    """The parts of a file with their places, from its own table: the name, the number of the part it hangs on, where it is and how it is turned."""
    data = (SOURCE / f"{name}.glb").read_bytes()
    head = json.loads(data[20:20 + struct.unpack_from("<I", data, 12)[0]])
    parent = {c: k for k, n in enumerate(head["nodes"]) for c in n.get("children", ())}
    keep = [k for k, n in enumerate(head["nodes"]) if "mesh" in n and n["name"] not in LEFT_OUT]
    out = []
    for k in keep:
        n = head["nodes"][k]
        out.append(dict(name=n["name"], on=keep.index(parent[k]) if parent.get(k) in keep else -1, at=n.get("translation", [0, 0, 0]), turn=n.get("rotation", [0, 0, 0, 1])))
    return out


words = [w for w in sys.argv[1:] if w not in ("materials", "meshes")]
everything = not {"materials", "meshes"} & set(sys.argv[1:])
if everything or "materials" in sys.argv:
    unreal.log(f"made {body().get_path_name()} and {glass().get_path_name()}")
if everything or "meshes" in sys.argv:
    slots = {name: instance(name, s) for name, s in FACTS["slots"].items()}
    places = {name: nodes(name) for name in FACTS["vehicles"]}
    (REPO / "unreal" / "Content" / "World" / "vehicles.json").write_text(json.dumps(places, separators=(",", ":")))
    for name, parts in places.items():
        if words and not any(w in name for w in words):
            continue
        file, same = SOURCE / f"{name}.glb", 0
        for p in parts:
            if not words and oc.unchanged(f"/Game/{FOLDER}/{name}/{p['name']}", file):
                same += 1
                continue
            used = FACTS["vehicles"][name]["parts"][p["name"]]["slots"]
            solid = not any("opacity" in FACTS["slots"][s] for s in used)
            mesh = unreal.OrbitMake.make_mesh(str(file), f"/Game/{FOLDER}/{name}/{p['name']}", slots, p["name"], solid, True)
            if mesh:
                oc.made_from(mesh, file)
            if not mesh or not oc.assets.save_loaded_asset(mesh):
                raise RuntimeError(f"{name} {p['name']} was not made")
        unreal.log(f"{name}: {len(parts) - same} of {len(parts)} parts made, {same} had not changed")
unreal.log("vehicles.py finished")
