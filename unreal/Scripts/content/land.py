"""Makes the ground of Orbit: its textures, materials, the land and the level. Run it with Scripts/python.sh land.py [textures] [materials] [level].

Before it: pipeline/build_world.py --unreal, pipeline/unreal/land.py and pipeline/unreal/ground_textures.py.
"""
import json
import sys

import unreal

import orbit_content as oc
from orbit_content import F1, F3, WORK, Graph

FOLDER = "Land"
BC7 = unreal.TextureCompressionSettings.TC_BC7
MASKS = unreal.TextureCompressionSettings.TC_MASKS
LINEAR = unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR
MASK_SAMPLER = unreal.MaterialSamplerType.SAMPLERTYPE_MASKS


def textures():
    facts = json.loads((WORK / "ground" / "ground.json").read_text())
    for kind, srgb in (("color", True), ("surface", False)):
        layers = [oc.import_texture(WORK / "ground" / f"{k:02d}_{f['name']}_{kind}.png", f"{FOLDER}/Scans", f"T_{f['name']}_{kind}", srgb, BC7)
                  for k, f in enumerate(facts)]
        array = oc.fresh(FOLDER, f"TA_Ground_{kind}", unreal.Texture2DArray, unreal.Texture2DArrayFactory())
        array.set_editor_property("source_textures", layers)
        array.set_editor_property("srgb", srgb)
        array.set_editor_property("compression_settings", BC7)
        array.set_editor_property("address_x", unreal.TextureAddress.TA_WRAP)
        array.set_editor_property("address_y", unreal.TextureAddress.TA_WRAP)
        oc.assets.save_loaded_asset(array)
        for t in layers:
            oc.assets.save_loaded_asset(t)
    for name, path, tile in (("T_Wide", WORK / "land" / "wide.png", False), ("T_Wide2", WORK / "land" / "wide2.png", False),
                             ("T_Noise", oc.REPO / "game" / "assets" / "noise.png", True)):
        t = oc.import_texture(path, FOLDER, name, False, BC7, tile=tile)
        oc.assets.save_loaded_asset(t)
    # Heights need more than 8 bits, and no smaller copies: those would mix the hill with its foot.
    t = oc.import_texture(WORK / "land" / "low.png", FOLDER, "T_Height", False, unreal.TextureCompressionSettings.TC_HALF_FLOAT, tile=False)
    t.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    t.set_editor_property("never_stream", True)
    oc.assets.save_loaded_asset(t)


def weather():
    """Numbers that every material reads. OrbitSky sets them each frame. SkyLux: the light of the open sky without the sun. Clock: seconds. Hour: 0 to 24."""
    c = oc.fresh(FOLDER, "MPC_Weather", unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    names, numbers = ("Wet", "Rain", "Night", "Wind", "SkyLux", "Clock", "Hour"), []
    if tuple(str(p.get_editor_property("parameter_name")) for p in c.get_editor_property("scalar_parameters")) == names:
        return c                                        # the materials know the numbers by hidden marks, which new ones would not have
    for name in names:
        p = unreal.CollectionScalarParameter()
        p.set_editor_property("parameter_name", name)
        p.set_editor_property("default_value", 0.0)
        numbers.append(p)
    c.set_editor_property("scalar_parameters", numbers)
    oc.assets.save_loaded_asset(c)
    return c


def ground(shared):
    load = lambda n: oc.assets.load_asset(f"/Game/{FOLDER}/{n}")
    g = Graph(FOLDER, "M_Ground")
    inputs = dict(
        World=g.node("WorldPosition"), Eye=g.node("CameraPositionWS"), Square=g.vector("Square", (0, 0, 0, 0)),
        Wet=g.shared(shared, "Wet"), Rain=g.shared(shared, "Rain"), Time=g.node("Time"),
        Control=g.texture("Control", load("T_Wide"), LINEAR), Soil=g.texture("Soil", load("T_Wide2"), LINEAR),
        Wide=g.texture("Wide", load("T_Wide"), LINEAR), Wide2=g.texture("Wide2", load("T_Wide2"), LINEAR),
        Noise=g.texture("Noise", load("T_Noise"), LINEAR),
        ColorTex=g.texture("Colors", load("TA_Ground_color"), unreal.MaterialSamplerType.SAMPLERTYPE_COLOR),
        SurfaceTex=g.texture("Surfaces", load("TA_Ground_surface"), LINEAR))
    code = """
const float2 At = LWCToFloat(World).xy * 0.01;
const float Away = distance(LWCToFloat(World), LWCToFloat(Eye)) * 0.01;
const FOrbitGround G = OrbitGround(At, LWCToFloat(Eye) * 0.01, ddx(At), ddy(At), Away, Square.xyz, Wet, Rain, Time,
	Control, ControlSampler, Soil, SoilSampler, Wide, WideSampler, Wide2, Wide2Sampler, Noise, NoiseSampler,
	ColorTex, ColorTexSampler, SurfaceTex, SurfaceTexSampler);
Normal = G.Normal;
Rough = G.Rough;
Specular = G.Specular;
Occlusion = G.Occlusion;
return G.Color;"""
    c = g.custom(code, inputs, F3, dict(Normal=F3, Rough=F1, Specular=F1, Occlusion=F1), ["/Orbit/Ground.ush"], "OrbitGround")
    g.to(c, "", "MP_BASE_COLOR")
    g.to(c, "Normal", "MP_NORMAL")
    g.to(c, "Rough", "MP_ROUGHNESS")
    g.to(c, "Specular", "MP_SPECULAR")
    g.to(c, "Occlusion", "MP_AMBIENT_OCCLUSION")
    return g.finish()


def road_paint(shared):
    """White and yellow lines, worn by tyres. A decal on a thin mesh; pulled towards the eye so that it never sinks into far land."""
    g = Graph(FOLDER, "M_RoadPaint", material_domain=unreal.MaterialDomain.MD_DEFERRED_DECAL, blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True)
    noise = g.texture("Noise", oc.assets.load_asset(f"/Game/{FOLDER}/T_Noise"), LINEAR)
    inputs = dict(World=g.node("WorldPosition"), Uv=g.node("TextureCoordinate"), Vertex=(g.node("VertexColor"), ""), Noise=noise)
    c = g.custom("""
// The colour of the mesh: how worn, and what it is (0 a line, 0.5 a zebra crossing, 1 a stop line).
const float2 At = LWCToFloat(World).xy * 0.01;
const float4 Fine = Noise.Sample(NoiseSampler, At / 1.9), Mid = Noise.Sample(NoiseSampler, At / 23.0), Grain = Noise.Sample(NoiseSampler, At / 0.31);
const float Edge = min(Uv.x, 1 - Uv.x);
const float Gone = Fine.r * 0.55 + Grain.g * 0.30 + Mid.g * 0.35 + smoothstep(0.12, 0.0, Edge) * 0.10;
Opacity = (1 - smoothstep(-0.05, 0.09, Gone - lerp(0.92, 0.50, Vertex.r))) * 0.95;
return float3(0.60, 0.59, 0.55) * lerp(1.0, 0.68, saturate(Fine.b * 0.7 + Vertex.r * 0.5));""", inputs, F3, dict(Opacity=F1), name="Paint")
    g.to(c, "", "MP_BASE_COLOR")
    g.to(c, "Opacity", "MP_OPACITY")
    g.to(g.node("Constant", r=0.55), "", "MP_ROUGHNESS")
    lift = g.custom("""
const float3 To = LWCToFloat(Eye) - LWCToFloat(World);
return normalize(To) * min(length(To) * 0.004, 60);""", dict(World=g.node("WorldPosition"), Eye=g.node("CameraPositionWS")), F3, name="Lift")
    g.to(lift, "", "MP_WORLD_POSITION_OFFSET")
    return g.finish()


def water(shared):
    """Slow brown and green water of the Weras Ganga, the lakes and the canals."""
    # Water lies level and the game writes no tangents for it, so the normal is given in the axes of the world.
    g = Graph(FOLDER, "M_Water", shading_model=unreal.MaterialShadingModel.MSM_SINGLE_LAYER_WATER, two_sided=False, tangent_space_normal=False)
    noise = g.texture("Noise", oc.assets.load_asset(f"/Game/{FOLDER}/T_Noise"), LINEAR)
    inputs = dict(World=g.node("WorldPosition"), Eye=g.node("CameraPositionWS"), Noise=noise, Time=g.node("Time"), Wind=g.shared(shared, "Wind"),
                  Rain=g.shared(shared, "Rain"))
    c = g.custom("""
const float2 At = LWCToFloat(World).xy * 0.01;
const float Away = distance(LWCToFloat(World), LWCToFloat(Eye)) * 0.01;
float2 Slope = 0;
float Size = 9.0, Tall = 0.055;
for (int N = 0; N < 4; ++N)
{
	const float2 Way = float2(cos(N * 2.1 + 0.4), sin(N * 2.1 + 0.4)) * Time * (0.25 + 0.12 * N);
	const float2 P = (At + Way) / Size;
	const float E = 1.0 / 64.0;
	const float Lod = log2(max(Away * 0.0012 * 256.0 / Size, 1.0));
	const float H = Noise.SampleLevel(NoiseSampler, P, Lod).a;
	Slope += float2(H - Noise.SampleLevel(NoiseSampler, P + float2(E, 0), Lod).a, H - Noise.SampleLevel(NoiseSampler, P + float2(0, E), Lod).a) * Tall * 64.0 / Size;
	Size *= 0.47;
	Tall *= 0.47;
}
Slope *= (0.35 + 0.65 * Wind) * (1 + Rain * 1.5);
Rough = lerp(0.03, 0.10, saturate(Away / 400.0));
return normalize(float3(Slope, 1));""", inputs, F3, dict(Rough=F1), name="Waves")
    g.to(c, "", "MP_NORMAL")
    g.to(c, "Rough", "MP_ROUGHNESS")
    g.to(g.node("Constant3Vector", constant=unreal.LinearColor(0, 0, 0)), "", "MP_BASE_COLOR")
    g.to(g.node("Constant", r=0.25), "", "MP_SPECULAR")
    out = g.node("SingleLayerWaterMaterialOutput")
    for pin, value in (("Scattering", (0.0085, 0.0088, 0.0040)), ("Absorption", (0.022, 0.016, 0.030))):
        g.into(g.node("Constant3Vector", constant=unreal.LinearColor(*value)), out, pin)
    g.into(g.node("Constant", r=0.2), out, "Phase")
    return g.finish()


def beyond(shared):
    """The land round the map as it is seen from kilometres away: tree tops, some fields, roofs, and the sea in the west."""
    g = Graph(FOLDER, "M_Beyond", tangent_space_normal=False)
    noise = g.texture("Noise", oc.assets.load_asset(f"/Game/{FOLDER}/T_Noise"), LINEAR)
    inputs = dict(World=g.node("WorldPosition"), Eye=g.node("CameraPositionWS"), Noise=noise, Wet=g.shared(shared, "Wet"))
    c = g.custom("""
const float2 At = LWCToFloat(World).xy * 0.01;
const float Away = distance(LWCToFloat(World), LWCToFloat(Eye)) * 0.01;
const float4 Wide = Noise.Sample(NoiseSampler, At / 1370.0), Mid = Noise.Sample(NoiseSampler, At / 310.0), Crown = Noise.Sample(NoiseSampler, At / 47.0);
// The same line as IsSea in OrbitBeyond.cpp.
const float Coast = At.x - (-8070 + 0.33 * At.y) + (Mid.r - 0.5) * 60;
const float Sea = smoothstep(4, -4, Coast), Beach = smoothstep(45, 25, Coast) * (1 - Sea);
const float Field = smoothstep(0.60, 0.68, Wide.g * 0.7 + Mid.b * 0.3);
float3 Color = lerp(float3(0.018, 0.036, 0.011), float3(0.050, 0.078, 0.022), saturate(Crown.r * 0.7 + Mid.r * 0.5 - 0.1));
Color = lerp(Color, float3(0.075, 0.105, 0.030), Field);
// Roofs between the trees, one in each cell of 17 m at most. Where a cell is smaller than a dot only their mean is left.
const float2 Cell = floor(At / 17.0), In = frac(At / 17.0);
const float Luck = frac(sin(dot(Cell, float2(12.9898, 78.233))) * 43758.5453), Kind = frac(Luck * 57.0);
const float3 Roof = Kind < 0.55 ? float3(0.17, 0.075, 0.045) : Kind < 0.85 ? float3(0.24, 0.23, 0.21) : float3(0.08, 0.13, 0.20);
const float Built = saturate(Mid.g * 1.6 - 0.45) * (1 - Field);
const float One = Luck < Built * 0.7 && all(abs(In - 0.5) < float2(0.27, 0.21)) ? 1 : 0;
const float Seen = saturate(fwidth(At.x / 17.0) + fwidth(At.y / 17.0));
Color = lerp(Color, lerp(Roof, float3(0.18, 0.12, 0.09), Seen), lerp(One, Built * 0.7 * 0.23, Seen));
Color = lerp(lerp(Color, float3(0.36, 0.29, 0.19), Beach), float3(0.006, 0.022, 0.030), Sea);
Color *= 1 - 0.25 * Wet * (1 - Sea);
Rough = lerp(0.95, 0.22, Sea);
const float2 Slope = (Crown.ba - 0.5) * lerp(1.6, 0.12, Sea) * saturate(1 - Away / 9000.0);
Normal = normalize(float3(Slope, 1));
return Color;""", inputs, F3, dict(Normal=F3, Rough=F1), name="Far")
    g.to(c, "", "MP_BASE_COLOR")
    g.to(c, "Normal", "MP_NORMAL")
    g.to(c, "Rough", "MP_ROUGHNESS")
    g.to(g.node("Constant", r=0.25), "", "MP_SPECULAR")
    return g.finish()


def rain(shared):
    """Streaks and splashes round the camera. OrbitRain.cpp makes the mesh, Shaders/Rain.ush moves it."""
    g = Graph(FOLDER, "M_Rain", blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True,
              translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_PER_VERTEX_NON_DIRECTIONAL)
    uv = [g.node("TextureCoordinate", coordinate_index=k) for k in range(4)]
    time = g.node("Time")
    at = g.custom("""
const float3 View = LWCToFloat(Eye);
const FOrbitDrop D = OrbitDrop(Corner, Place, Luck, Kind.x, View, Time, Rain, Wind, Roofs);
// A card that is not seen shrinks to nothing.
return D.Shows > 0.01 ? D.At + View - LWCToFloat(World) : View - LWCToFloat(World);""",
                  dict(Corner=uv[0], Place=uv[1], Luck=uv[2], Kind=uv[3], Eye=g.node("CameraPositionWS"),
                       World=g.node("WorldPosition", world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS), Time=time,
                       Rain=g.shared(shared, "Rain"), Wind=g.shared(shared, "Wind"), Roofs=g.texture("Roofs", oc.assets.load_asset(f"/Game/{FOLDER}/T_Noise"), LINEAR)),
                  F3, include=["/Orbit/Rain.ush"], name="Fall")
    g.to(at, "", "MP_WORLD_POSITION_OFFSET")
    look = g.custom("return OrbitDropLook(Corner, Kind.x, Luck.y, Time);", dict(Corner=uv[0], Kind=uv[3], Luck=uv[2], Time=time), F1, include=["/Orbit/Rain.ush"], name="Look")
    g.to(look, "", "MP_OPACITY")
    g.to(g.node("Constant3Vector", constant=unreal.LinearColor(0.85, 0.88, 0.92)), "", "MP_BASE_COLOR")
    g.to(g.node("Constant", r=0.3), "", "MP_ROUGHNESS")
    return g.finish()


def level():
    facts = json.loads((WORK / "land" / "land.json").read_text())
    subsystem = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    path = "/Game/Maps/Orbit"
    if oc.assets.does_asset_exist(path):
        subsystem.load_level(path)
    elif not subsystem.new_level(path, False):
        raise RuntimeError("the level was not made")
    material = oc.assets.load_asset(f"/Game/{FOLDER}/M_Ground")
    across, down = (facts["width"] - 1) // 126, (facts["depth"] - 1) // 126
    if not unreal.OrbitMake.make_land(str(WORK / "land" / "height.r16"), across, down, unreal.Vector2D(-across * 128, -down * 128), material):
        raise RuntimeError("the land was not made")
    if not subsystem.save_current_level():
        raise RuntimeError("the level was not saved")


wanted = sys.argv[1:] or ["textures", "materials", "level"]
if "textures" in wanted:
    textures()
if "materials" in wanted:
    mpc = weather()
    for make in (ground, road_paint, water, beyond, rain):
        unreal.log(f"made {make(mpc).get_path_name()}")
if "level" in wanted:
    level()
unreal.log("land.py finished")
