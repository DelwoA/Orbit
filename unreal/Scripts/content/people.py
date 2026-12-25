"""Makes the people: textures, materials, meshes on one skeleton, movements and what they carry. Run it with Scripts/python.sh people.py [steps] [words].

Steps: textures materials meshes clips things; without one all of them. Words pick people whose name holds one of them.
Before it, from pipeline/: people_skin.py, people_dress.py, people_build.py (in Blender) and people_things.py. The step "clips" runs people_clips.py itself,
because that needs the bones as Unreal has them, which the step "meshes" writes down.
"""
import json
import os
import shutil
import subprocess
import sys
import traceback

import unreal

import orbit_content as oc
from orbit_content import F1, F3, REPO, WORK, Graph

FOLDER = "People"
SOURCE = WORK / "people"
SKELETON = f"/Game/{FOLDER}/SK_People"
FIRST = "m_shirt_a"                                     # the skeleton is made from this one
SAMPLER = unreal.MaterialSamplerType
SETTINGS = unreal.TextureCompressionSettings
FACE = ("REye", "LEye", "MJaw")                         # these and all below them; the clips do not move them
STEPS = ("textures", "materials", "meshes", "clips", "things")
# The numbers each body gives to its materials, see AOrbitPeople::Dress in OrbitPersonLook.cpp.
VECTORS = {"Skin": (0, (1, 1, 1, 0)), "Upper": (4, (0.5, 0.5, 0.5, 0)), "Lower": (8, (0.2, 0.03, 0.05, 0)), "Second": (12, (0.6, 0.5, 0.2, 0)), "Face": (16, (0, 0, 0, 0))}


def say(text):
    """To a file of its own as well: Saved/Logs/content.log belongs to whoever runs next."""
    unreal.log(text)
    with open(SOURCE / "content.txt", "a") as f:
        f.write(text + "\n")


def own(g, name):
    k, first = VECTORS[name]
    return g.node("VectorParameter", parameter_name=name, default_value=unreal.LinearColor(*first), use_custom_primitive_data=True, primitive_data_index=k)


def profile():
    p = oc.fresh(FOLDER, "SSP_Skin", unreal.SubsurfaceProfile, unreal.SubsurfaceProfileFactory())
    s = p.get_editor_property("settings")
    for key, value in (("surface_albedo", unreal.LinearColor(0.42, 0.20, 0.12, 1)), ("mean_free_path_color", unreal.LinearColor(1.0, 0.27, 0.11, 1)), ("mean_free_path_distance", 1.3),
                       ("world_unit_scale", 0.1), ("enable_burley", True), ("enable_mean_free_path", True), ("roughness0", 0.75), ("roughness1", 1.30), ("lobe_mix", 0.85)):
        s.set_editor_property(key, value)
    p.set_editor_property("settings", s)
    oc.assets.save_loaded_asset(p)
    return p


# Patterns of cloth, in metres. Second.a holds 10 * the one of the shirt + the one of the skirt.
PATTERNS = """
struct FP
{
	static float Line(float X, float Every, float Wide) { const float D = abs(frac(X / Every) - 0.5) * Every; const float W = max(fwidth(X), 1e-5); return saturate((Wide * 0.5 - D) / W + 0.5) * saturate(Every / (W * 3) - 0.3); }
	static float3 Cloth(float3 A, float3 B, float2 P, int Kind)
	{
		if (Kind == 1)                                       // checks of a sarong
		{
			A = lerp(A, B, 0.55 * Line(P.x, 0.085, 0.030)); A = lerp(A, B, 0.55 * Line(P.y, 0.085, 0.030));
			A = lerp(A, 0.75, 0.6 * Line(P.x + 0.020, 0.085, 0.004)); return lerp(A, 0.75, 0.6 * Line(P.y + 0.020, 0.085, 0.004));
		}
		if (Kind == 2)                                       // batik: flowers in rows
		{
			const float2 Q = P / 0.16 + float2(0.5 * fmod(abs(floor(P.y / 0.16)), 2), 0), C = frac(Q) - 0.5;
			const float R = length(C), T = atan2(C.y, C.x), W = max(fwidth(Q.x) + fwidth(Q.y), 0.004);
			const float Petal = saturate((0.30 * (0.62 + 0.38 * cos(T * 6)) - R) / W + 0.5), Heart = saturate((0.07 - R) / W + 0.5), Ring = saturate((0.018 - abs(R - 0.40)) / W + 0.5);
			return lerp(lerp(lerp(A, B, Petal * 0.85), B * 0.35, Heart), B, Ring * 0.55);
		}
		if (Kind == 3)                                       // a border at both edges, as on a saree
		{
			const float E = saturate((0.055 - P.y) / 0.002) + saturate((P.y - 0.81) / 0.002);
			const float2 C = abs(frac(P / 0.030) - 0.5);
			const float Dots = saturate((0.16 - C.x - C.y) / max(fwidth(P.x + P.y) / 0.03, 0.02) + 0.5);
			const float2 S = abs(frac(P / 0.11 + float2(0.5 * fmod(abs(floor(P.y / 0.11)), 2), 0)) - 0.5);
			A = lerp(A, B, 0.7 * saturate((0.05 - S.x - S.y) / 0.01));
			return lerp(A, lerp(B, A, Dots * 0.8), saturate(E));
		}
		if (Kind == 4) { return lerp(A, B, 0.8 * Line(P.x, 0.016, 0.0035)); }                    // thin stripes
		if (Kind == 5) { return lerp(lerp(A, B, 0.45 * Line(P.x, 0.030, 0.011)), B, 0.45 * Line(P.y, 0.030, 0.011)); }          // small checks of a shirt
		if (Kind == 6) { return lerp(A, B, 0.9 * Line(P.y, 0.060, 0.022)); }                    // broad stripes round the body
		return A;
	}
};
FP F;
"""

PERSON = PATTERNS + """
const float4 C = Color.Sample(ColorSampler, Uv);
const float3 M = Mask.Sample(MaskSampler, Uv).rgb;
const float4 Fine = Noise.Sample(NoiseSampler, Rest.xz * 0.13 + Rest.y * 0.07);
const float Light = dot(C.rgb, float3(0.2126, 0.7152, 0.0722));
float3 Look = C.rgb;
float Shine = M.r;
Skinned = C.a * (1 - max(M.g, M.b));
if (Has.z < 0.5)
{
	// The body: green is the shirt, blue the trousers. Dyeing keeps the folds that the picture has.
	const float2 P = float2(Rest.x, -Rest.z) * 0.01;
	const float3 Up = F.Cloth(Upper.rgb, Second.rgb, P + float2(0.004, 0), int(Second.a * 0.1 + 0.01)) * min(Light / Has.x, 1.9);
	const float3 Low = Lower.rgb * min(Light / Has.y, 1.9);
	Look = lerp(Look, Up, M.g * Upper.a);
	Look = lerp(Look, Low, M.b * Lower.a);
	// A reflective vest over the shirt: yellow, with two silver bands round it and one over each shoulder.
	const float Vest = Face.b * step(0.5, M.g) * step(abs(Rest.x), 21) * step(103, Rest.z) * step(Rest.z, 149) * step(3.2, abs(Rest.x) + step(0, Rest.y) * 100 * step(1, Face.b));
	const float Band = saturate(step(abs(Rest.z - 109), 2.4) + step(abs(Rest.z - 122), 2.4) + step(abs(abs(Rest.x) - 11.5), 2.2) * step(122, Rest.z));
	Look = lerp(Look, lerp(float3(0.50, 0.72, 0.03), 0.62, Band) * lerp(0.75, 1.1, saturate(Light / Has.x * 0.6)), Vest);
	Shine = lerp(Shine, lerp(0.7, 0.28, Band), Vest);
}
else
{
	// The head: green is hair, blue a cap or scarf that keeps its colour.
	const float Strand = Noise.Sample(NoiseSampler, Uv * float2(23, 3)).g;
	Look = lerp(Look, lerp(0.16, 0.55, Strand) * (0.5 + Light * 14), M.g * saturate(Skin.a * (0.45 + Strand * 1.1)));
	const float2 Q = Uv - float2(0.5, 0.372);                // between nose and lip; v goes down
	const float Bow = Q.y + Q.x * Q.x * -4.5;
	const float Hair = saturate((0.0165 - abs(Bow)) / 0.007) * saturate((0.062 - abs(Q.x)) / 0.014) * (0.55 + 0.6 * Noise.Sample(NoiseSampler, Uv * float2(9, 31)).g);
	const float Chin = smoothstep(0.330, 0.40, Uv.y) * smoothstep(0.60, 0.50, Uv.y) * smoothstep(0.235, 0.17, abs(Q.x));
	const float3 Dark = lerp(0.012, 0.30, Skin.a * 0.8);
	Look = lerp(Look, Dark, C.a * saturate(max(Hair * Face.r, Chin * Face.g * (0.35 + 0.5 * Fine.g))));
}
// Skin: the picture is of one shade, each person multiplies it. Cheeks and hands are never of one even colour.
Look = lerp(Look, Look * Skin.rgb * lerp(0.92, 1.08, Fine.r), Skinned);
const float Damp = Wet * (1 - Skinned) * 0.8;
Look *= lerp(1, 0.62, Damp);
Rough = clamp(lerp(Shine, Shine - 0.10 + Fine.b * 0.08, Skinned) - Damp * 0.25, 0.05, 1);
Spec = lerp(0.28, 0.42, Skinned);
if (Shine < 0.15) { Skinned = 0; Spec = 0.5; Rough = 0.06; }                              // the eyes
// Pores, and the weave of cloth, only seen from near.
const float2 Weave = (Fine2.Sample(Fine2Sampler, Uv * lerp(34, 60, Skinned)).rg - 0.5) * 0.22 * saturate(1 - Depth / 500);
Normal = normalize(float3(N.xy + Weave * step(0.15, Shine), N.z));
return saturate(Look);"""

CLOTH = PATTERNS + """
const float4 Fine = Noise.Sample(NoiseSampler, Uv * float2(0.9, 0.35)), Weave = Noise.Sample(NoiseSampler, Uv * 9);
float3 Look = Which < 0.5 ? Upper.rgb : Which < 1.5 ? F.Cloth(Lower.rgb, Second.rgb, Uv, int(fmod(Second.a, 10) + 0.01)) : Upper.rgb;
Look *= lerp(0.80, 1.14, Fine.r) * lerp(0.94, 1.05, Weave.g);
Look *= lerp(1, 0.62, Wet * 0.8);
Rough = lerp(0.86, 0.55, Wet);
Normal = normalize(float3((Fine2.Sample(Fine2Sampler, Uv * 22).rg - 0.5) * 0.30 * saturate(1 - Depth / 500) + (Noise.Sample(NoiseSampler, Uv * float2(2.3, 0.5)).rg - 0.5) * 0.35, 1));
return saturate(Look);"""

HAIR = """
const float4 C = Color.Sample(ColorSampler, Uv);
const float Strand = Noise.Sample(NoiseSampler, Uv * float2(31, 2)).g;
const float Light = dot(C.rgb, float3(0.2126, 0.7152, 0.0722));
// Strands get thinner in the small copies of the picture, so further away more of it is kept.
Mask = C.a * (1 + saturate(Depth / 900) * 0.9);
Rough = lerp(0.42, 0.60, Strand);
return saturate(lerp(C.rgb, lerp(0.16, 0.55, Strand) * (0.5 + Light * 14), saturate(Skin.a * (0.45 + Strand * 1.1))));"""


def noises(g):
    land = lambda n: oc.assets.load_asset(f"/Game/Land/{n}")
    return dict(Noise=g.texture("Noise", land("T_Noise"), SAMPLER.SAMPLERTYPE_LINEAR_COLOR), Fine2=g.texture("Fine2", land("T_Noise"), SAMPLER.SAMPLERTYPE_LINEAR_COLOR),
                Depth=g.node("PixelDepth"), Wet=g.shared(land("MPC_Weather"), "Wet"))


def rest(g):
    """Where a point is before the bones move it. Only the vertices know that, so it is handed on to the pixels."""
    n = g.node("VertexInterpolator")
    if not oc.mel.connect_material_expressions(g.node("PreSkinnedPosition"), "", n, ""):
        raise RuntimeError(f"no place at rest: {oc.mel.get_material_expression_input_names(n)}")
    return n


def used(g):
    for name in ("used_with_skeletal_mesh", "used_with_static_lighting"):
        g.material.set_editor_property(name, name == "used_with_skeletal_mesh")


BEAST = """
const float4 C = Color.Sample(ColorSampler, Uv);
const float3 P = Rest * 0.01 / Has.x;                        // 1 is the height of its back
const float4 Slow = Noise.Sample(NoiseSampler, P.yz * 0.16 + P.x * 0.11 + Paint.a), Fine = Noise.Sample(NoiseSampler, Uv * 11);
float3 Coat = lerp(Paint.rgb, Second.rgb, smoothstep(0, 0.10, Second.a - 1 + Slow.r));
// White socks, belly and chest, with an uneven edge.
Coat = lerp(Coat, float3(0.60, 0.57, 0.50), Face.r * smoothstep(0.50, 0.36, P.z + (Fine.r - 0.5) * 0.12));
Coat = lerp(Coat, float3(0.60, 0.57, 0.50), Face.g * smoothstep(0.42, 0.60, P.y) * smoothstep(0.95, 0.80, P.z + (Fine.g - 0.5) * 0.10));
Coat = lerp(Coat, Coat * 0.45, Face.b * smoothstep(0.92, 1.05, P.y));                    // a dark muzzle
Rough = lerp(0.35, 0.86, C.a);
return saturate(lerp(C.rgb, Coat * C.rgb * 2 * lerp(0.82, 1.10, Slow.g), C.a) * lerp(1, 0.65, Wet * C.a));"""


def beast():
    g = Graph(FOLDER, "M_PersonBeast")
    white, _ = oc.blank()
    n = noises(g)
    c = g.custom(BEAST, dict(Uv=g.node("TextureCoordinate"), Rest=rest(g), Color=g.texture("Color", white, SAMPLER.SAMPLERTYPE_COLOR), Has=g.vector("Has", (1, 0, 0, 0)), Paint=own(g, "Skin"),
                             Second=own(g, "Upper"), Face=own(g, "Lower"), Noise=n["Noise"], Wet=n["Wet"]), F3, dict(Rough=F1), name="Beast")
    used(g)
    outputs(g, c, (("", "BASE_COLOR"), ("Rough", "ROUGHNESS")))
    g.to(g.node("Constant", r=0.2), "", "MP_SPECULAR")
    return g.finish()


def outputs(g, c, pins):
    for pin, prop in pins:
        g.to(c, pin, "MP_" + prop)


def person():
    g = Graph(FOLDER, "M_Person", shading_model=unreal.MaterialShadingModel.MSM_SUBSURFACE_PROFILE)
    white, flat = oc.blank()
    c = g.custom(PERSON, dict(Uv=g.node("TextureCoordinate"), Rest=rest(g), N=g.node("TextureSampleParameter2D", parameter_name="Relief", texture=flat, sampler_type=SAMPLER.SAMPLERTYPE_NORMAL),
                              Color=g.texture("Color", white, SAMPLER.SAMPLERTYPE_COLOR), Mask=g.texture("Mask", white, SAMPLER.SAMPLERTYPE_COLOR), Has=g.vector("Has", (0.3, 0.3, 0, 0)),
                              **{n: own(g, n) for n in VECTORS}, **noises(g)), F3, dict(Normal=F3, Rough=F1, Spec=F1, Skinned=F1), name="Person")
    used(g)
    outputs(g, c, (("", "BASE_COLOR"), ("Normal", "NORMAL"), ("Rough", "ROUGHNESS"), ("Spec", "SPECULAR"), ("Skinned", "OPACITY")))
    g.material.set_editor_property("subsurface_profile", profile())
    return g.finish()


def cloth():
    g = Graph(FOLDER, "M_PersonCloth", two_sided=True)
    c = g.custom(CLOTH, dict(Uv=g.node("TextureCoordinate"), Which=g.scalar("Which", 0), **{n: own(g, n) for n in ("Upper", "Lower", "Second")}, **noises(g)), F3, dict(Normal=F3, Rough=F1), name="Cloth")
    used(g)
    outputs(g, c, (("", "BASE_COLOR"), ("Normal", "NORMAL"), ("Rough", "ROUGHNESS")))
    g.to(g.node("Constant", r=0.25), "", "MP_SPECULAR")
    return g.finish()


def hair():
    g = Graph(FOLDER, "M_PersonHair", two_sided=True, blend_mode=unreal.BlendMode.BLEND_MASKED, dithered_lod_transition=False)
    white, _ = oc.blank()
    n = noises(g)
    c = g.custom(HAIR, dict(Uv=g.node("TextureCoordinate"), Color=g.texture("Color", white, SAMPLER.SAMPLERTYPE_COLOR), Skin=own(g, "Skin"), Noise=n["Noise"], Depth=n["Depth"]), F3, dict(Mask=F1, Rough=F1), name="Hair")
    used(g)
    outputs(g, c, (("", "BASE_COLOR"), ("Rough", "ROUGHNESS")))
    soft = g.node("MaterialFunctionCall", material_function=unreal.load_asset("/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA"))
    if not oc.mel.connect_material_expressions(c, "Mask", soft, "Alpha Threshold"):
        raise RuntimeError(f"no dither: {oc.mel.get_material_expression_input_names(soft)}")
    g.to(soft, "", "MP_OPACITY_MASK")
    g.to(g.node("Constant", r=0.35), "", "MP_SPECULAR")
    return g.finish()


def textures():
    files = sorted((SOURCE / "textures").glob("*.png"))
    made = 0
    for f in files:
        path = f"/Game/{FOLDER}/Textures/T_{f.stem}"
        if oc.unchanged(path, f):
            continue
        kind = f.stem.rsplit("_", 1)[-1]
        t = oc.import_texture(f, f"{FOLDER}/Textures", f"T_{f.stem}", kind in ("color", "hair") or f.stem.startswith("beast_"), SETTINGS.TC_NORMALMAP if kind == "normal" else SETTINGS.TC_BC7, unreal.TextureGroup.TEXTUREGROUP_CHARACTER)
        if kind == "mask":
            t.set_editor_property("srgb", False)
        oc.made_from(t, f)
        oc.assets.save_loaded_asset(t)
        made += 1
    say(f"people: {made} of {len(files)} textures made")


def instance(name):
    path = f"/Game/{FOLDER}/Materials/MI_{name}"
    m = oc.assets.load_asset(path) if oc.assets.does_asset_exist(path) else \
        oc.tools.create_asset(f"MI_{name}", f"/Game/{FOLDER}/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    parent = "M_PersonCloth" if name.startswith("cloth_") else "M_PersonHair" if name.endswith("_hair") else "M_PersonBeast" if name.startswith("beast_") else "M_Person"
    oc.mel.set_material_instance_parent(m, oc.assets.load_asset(f"/Game/{FOLDER}/{parent}"))
    picture = lambda key, file: oc.mel.set_material_instance_texture_parameter_value(m, key, oc.assets.load_asset(f"/Game/{FOLDER}/Textures/T_{file}"))
    if parent == "M_PersonCloth":
        oc.mel.set_material_instance_scalar_parameter_value(m, "Which", ("cloth_upper", "cloth_lower", "cloth_robe").index(name))
    elif parent == "M_PersonHair":
        picture("Color", name)
    elif parent == "M_PersonBeast":
        picture("Color", name)
        oc.mel.set_material_instance_vector_parameter_value(m, "Has", unreal.LinearColor({"beast_dog": 0.45, "beast_cow": 1.30}[name], 0, 0, 0))
    else:
        model, part = name.rsplit("_", 1)
        shade = json.loads((SOURCE / "textures" / "cloth.json").read_text()).get(model, {})
        for key, which in (("Color", "color"), ("Mask", "mask"), ("Relief", "normal")):
            picture(key, f"{name}_{which}")
        oc.mel.set_material_instance_vector_parameter_value(m, "Has", unreal.LinearColor(max(shade.get("upper", 0.3), 0.01), max(shade.get("lower", 0.3), 0.01), float(part == "head"), 0))
    oc.mel.update_material_instance(m)
    oc.assets.save_loaded_asset(m)
    return m


def materials():
    for m in (person(), cloth(), hair(), beast()):
        say(f"made {m.get_path_name()}")
    names = {f.stem.rsplit("_", 1)[0] for f in (SOURCE / "textures").glob("*_color.png")} | {f.stem for f in (SOURCE / "textures").glob("*_hair.png")} | {"cloth_upper", "cloth_lower", "cloth_robe"} | \
        {f.stem for f in (SOURCE / "textures").glob("beast_*.png")}
    for n in sorted(names):
        instance(n)


def levels():
    """Four levels: whole; without the face; without fingers and with a third of the triangles; and a body for far away."""
    s = oc.fresh(FOLDER, "LOD_People", unreal.SkeletalMeshLODSettings, unreal.DataAssetFactory())
    rows = []
    fingers = [f"{side}_Finger{n}" for side in "LR" for n in range(5)]
    for size, share, gone in ((1.0, 1.0, ()), (0.42, 0.55, FACE), (0.17, 0.26, (*FACE, *fingers)), (0.07, 0.10, (*FACE, *fingers, "L_Toe0", "R_Toe0"))):
        row = unreal.SkeletalMeshLODGroupSettings()
        row.set_editor_property("screen_size", unreal.PerPlatformFloat(size))
        row.set_editor_property("lod_hysteresis", 0.02)
        bones = []
        for b in face_roots() + [g for g in gone if g not in FACE] if gone else []:
            f = unreal.BoneFilter()
            f.set_editor_property("bone_name", b)
            bones.append(f)
        row.set_editor_property("bone_list", bones)
        how = row.get_editor_property("reduction_settings")
        how.set_editor_property("num_of_triangles_percentage", share)
        how.set_editor_property("max_bones_per_vertex", 4 if share > 0.5 else 2)
        row.set_editor_property("reduction_settings", how)
        rows.append(row)
    s.set_editor_property("lod_groups", rows)
    oc.assets.save_loaded_asset(s)
    return s


def bones_of(name):
    return json.loads((SOURCE / "read" / f"{name}.json").read_text())


def face_roots():
    """The bones that hang on the head."""
    d = bones_of("Male_Adult_08")
    return [b for b, up in zip(d["bones"], d["parents"]) if up == "Head" or (isinstance(up, int) and up >= 0 and d["bones"][up] == "Head")]


def bring_in(file, name, skeleton):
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
    for key, value in (("filename", str(file)), ("destination_path", f"/Game/{FOLDER}/Bodies"), ("destination_name", name), ("automated", True), ("replace_existing", True), ("save", False),
                       ("factory", unreal.FbxFactory()), ("options", how)):
        task.set_editor_property(key, value)
    oc.tools.import_asset_tasks([task])
    mesh = oc.assets.load_asset(f"/Game/{FOLDER}/Bodies/{name}")
    if not isinstance(mesh, unreal.SkeletalMesh):
        raise RuntimeError(f"{file} was not imported")
    return mesh


def meshes(words):
    names = sorted((p.stem for p in (SOURCE / "meshes").glob("*.fbx")), key=lambda n: (n != FIRST, n))
    lods, made = levels(), 0
    physics = oc.assets.load_asset(f"/Game/{FOLDER}/PA_People") if oc.assets.does_asset_exist(f"/Game/{FOLDER}/PA_People") else None
    skeleton = oc.assets.load_asset(SKELETON) if oc.assets.does_asset_exist(SKELETON) else None
    for n in names:
        file, path = SOURCE / "meshes" / f"{n}.fbx", f"/Game/{FOLDER}/Bodies/{n}"
        if (skeleton and words and not any(w in n for w in words)) or (skeleton and not words and oc.unchanged(path, file)):
            continue
        beast_ = n.startswith("x_")
        mesh = bring_in(file, n, None if beast_ else skeleton)
        if not skeleton:
            old = mesh.get_editor_property("skeleton").get_path_name()
            oc.assets.save_loaded_asset(mesh)
            if not oc.assets.rename_asset(old, SKELETON):
                raise RuntimeError(f"{old} was not renamed")
            skeleton = oc.assets.load_asset(SKELETON)
            oc.assets.save_loaded_asset(skeleton)
        slots = mesh.get_editor_property("materials")
        for s in slots:
            m = oc.assets.load_asset(f"/Game/{FOLDER}/Materials/MI_{s.get_editor_property('material_slot_name')}")
            if not m:
                raise RuntimeError(f"{n}: no material {s.get_editor_property('material_slot_name')}")
            s.set_editor_property("material_interface", m)
        mesh.set_editor_property("materials", slots)
        if not beast_:
            mesh.set_editor_property("lod_settings", lods)
        if not unreal.EditorSkeletalMeshLibrary.regenerate_lod(mesh, 4, True, False):
            raise RuntimeError(f"{n}: no levels of detail")
        if beast_:
            oc.assets.save_loaded_asset(mesh.get_editor_property("skeleton"))
            oc.made_from(mesh, file)
            oc.assets.save_loaded_asset(mesh)
            made += 1
            continue
        if not physics:
            made_one = unreal.EditorSkeletalMeshLibrary.create_physics_asset(mesh)
            oc.assets.rename_asset(made_one.get_path_name(), f"/Game/{FOLDER}/PA_People")
            physics = oc.assets.load_asset(f"/Game/{FOLDER}/PA_People")
            oc.assets.save_loaded_asset(physics)
        mesh.set_editor_property("physics_asset", physics)
        oc.made_from(mesh, file)
        oc.assets.save_loaded_asset(mesh)
        made += 1
        count = [unreal.EditorSkeletalMeshLibrary.get_num_verts(mesh, k) for k in range(unreal.EditorSkeletalMeshLibrary.get_lod_count(mesh))]
        box = mesh.get_bounds().box_extent
        say(f"{n}: {count} points, {box.x * 2:.0f} x {box.y * 2:.0f} x {box.z * 2:.0f} cm, {len(slots)} materials")
    pose_of = unreal.AnimPoseExtensions
    rest = pose_of.get_reference_pose(skeleton)
    bones = [str(b) for b in pose_of.get_bone_names(rest)]
    local, world = [], []
    for b in bones:
        for space, into in ((unreal.AnimPoseSpaces.LOCAL, local), (unreal.AnimPoseSpaces.WORLD, world)):
            t = pose_of.get_ref_bone_pose(rest, b, space)
            p, q = t.translation, t.rotation
            into.append([p.x, p.y, p.z, q.x, q.y, q.z, q.w])
    d = bones_of("Male_Adult_08")
    up = {b: (d["bones"][u] if isinstance(u, int) and u >= 0 else u if isinstance(u, str) and u else "root") for b, u in zip(d["bones"], d["parents"])}
    parents = [bones.index(up[b]) if b in up and up[b] in bones else -1 if b != "Pelvis" else bones.index("root") for b in bones]
    (SOURCE / "bones.json").write_text(json.dumps({"bones": bones, "parents": parents, "local": local, "world": world}))
    say(f"people: {made} of {len(names)} bodies made, {len(bones)} bones")


def clips():
    env = {k: v for k, v in os.environ.items() if not k.startswith(("PYTHON", "UE_", "DYLD"))}
    done = subprocess.run([shutil.which("uv") or os.path.expanduser("~/.local/bin/uv"), "run", "python", "unreal/people_clips.py"], cwd=REPO / "pipeline", env=env, capture_output=True, text=True)
    if done.returncode:
        raise RuntimeError(f"people_clips.py: {done.stderr[-1500:]}")
    facts = json.loads((SOURCE / "clips.json").read_text())
    skeleton, made = oc.assets.load_asset(SKELETON), 0
    for name in facts["clips"]:
        file, path = SOURCE / "clips" / f"{name}.f32", f"/Game/{FOLDER}/Clips/{name}"
        if oc.unchanged(path, file):
            continue
        clip = unreal.OrbitClip.make_clip(str(file), path, skeleton, facts["bones"], facts["fps"])
        if not clip:
            raise RuntimeError(f"{name} was not made")
        oc.made_from(clip, file)
        oc.assets.save_loaded_asset(clip)
        made += 1
    (REPO / "unreal" / "Content" / "World" / "people.json").write_text(json.dumps({"clips": facts["clips"]}, separators=(",", ":")))
    say(f"people: {made} of {len(facts['clips'])} movements made")


def things():
    """What they carry, and the birds: still meshes."""
    facts, beasts = json.loads((SOURCE / "things.json").read_text()), json.loads((SOURCE / "beasts.json").read_text())
    facts["slots"] = beasts["slots"]
    slots = {}
    for name, s in facts["slots"].items():
        path = f"/Game/{FOLDER}/Materials/MI_thing_{name}"
        m = oc.assets.load_asset(path) if oc.assets.does_asset_exist(path) else \
            oc.tools.create_asset(f"MI_thing_{name}", f"/Game/{FOLDER}/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        oc.mel.set_material_instance_parent(m, oc.assets.load_asset(f"/Game/{FOLDER}/M_PersonThing"))
        oc.mel.set_material_instance_vector_parameter_value(m, "Paint", unreal.LinearColor(*s["colour"], s.get("own", 0)))
        oc.mel.set_material_instance_vector_parameter_value(m, "Shine", unreal.LinearColor(s["roughness"], s.get("metallic", 0), s.get("weave", 0), 0))
        oc.mel.update_material_instance(m)
        oc.assets.save_loaded_asset(m)
        slots[name] = m
    oc.meshes(f"{FOLDER}/Things", SOURCE / "things", facts["things"], slots, [])
    oc.meshes(f"{FOLDER}/Things", SOURCE / "beasts", beasts["things"], slots, [])


def thing():
    g = Graph(FOLDER, "M_PersonThing", two_sided=True)
    tint = [g.node("ScalarParameter", parameter_name=n, default_value=0.5, use_custom_primitive_data=True, primitive_data_index=k) for k, n in enumerate(("Red", "Green", "Blue"))]
    c = g.custom("""
const float4 A = Noise.Sample(NoiseSampler, Uv * 1.7), B = Noise.Sample(NoiseSampler, Uv * 23);
float3 Look = lerp(Paint.rgb, float3(Red, Green, Blue), Paint.a) * lerp(0.82, 1.12, A.r) * lerp(1, lerp(0.75, 1.15, B.g), Shine.b);
Rough = saturate(Shine.r + (A.g - 0.5) * 0.15);
Metal = Shine.g;
return saturate(Look);""", dict(Uv=g.node("TextureCoordinate"), Red=tint[0], Green=tint[1], Blue=tint[2], Paint=g.vector("Paint", (0.5, 0.5, 0.5, 0)), Shine=g.vector("Shine", (0.6, 0, 0, 0)),
                                Noise=g.texture("Noise", oc.assets.load_asset("/Game/Land/T_Noise"), SAMPLER.SAMPLERTYPE_LINEAR_COLOR)), F3, dict(Rough=F1, Metal=F1), name="Thing")
    for name in ("used_with_nanite", "used_with_instanced_static_meshes"):
        g.material.set_editor_property(name, True)
    outputs(g, c, (("", "BASE_COLOR"), ("Rough", "ROUGHNESS"), ("Metal", "METALLIC")))
    return g.finish()


words = [w for w in sys.argv[1:] if w not in STEPS]
steps = [s for s in STEPS if s in sys.argv[1:]] or STEPS
(SOURCE / "content.txt").unlink(missing_ok=True)
try:
    for step in steps:
        if step == "textures":
            textures()
        elif step == "materials":
            materials()
            thing()
        elif step == "meshes":
            meshes(words)
        elif step == "clips":
            clips()
        elif step == "things" and (SOURCE / "things.json").exists():
            things()
except Exception:
    say(traceback.format_exc())
    raise
say("people.py finished")
