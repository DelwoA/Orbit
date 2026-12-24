shader_type spatial;
render_mode cull_back;
#include "common.gdshaderinc"
#include "rays.gdshaderinc"
// A plain material with the settings of the engine's own StandardMaterial3D that vehicles and animals use, plus traced light (see Rays.with_rays).

uniform vec4 albedo : source_color = vec4(1.0);
uniform sampler2D albedo_tex : source_color, hint_default_white, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D normal_tex : hint_normal, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D metallic_tex : hint_default_white, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D roughness_tex : hint_default_white, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D emission_tex : source_color, hint_default_white, filter_linear_mipmap_anisotropic, repeat_enable;
uniform vec4 metallic_from = vec4(1.0, 0.0, 0.0, 0.0);      // which channel of the picture
uniform vec4 roughness_from = vec4(1.0, 0.0, 0.0, 0.0);
uniform float metallic = 0.0;
uniform float roughness = 1.0;
uniform float specular = 0.5;
uniform float bumps = 1.0;
uniform float coat = 0.0;
uniform float coat_roughness = 0.1;
uniform vec3 emission : source_color = vec3(0.0);
uniform float cut = 0.0;                                     // alpha below this is not drawn
uniform float painted = 0.0;                                 // 1: the colours of the corners count too
uniform vec3 repeat = vec3(1.0);
uniform vec3 shift = vec3(0.0);

void vertex() { UV = UV * repeat.xy + shift.xy; }

void fragment() {
	vec4 c = texture(albedo_tex, UV) * albedo * mix(vec4(1.0), COLOR, painted);
	if (c.a < cut) { discard; }
	ALBEDO = c.rgb;
	METALLIC = dot(texture(metallic_tex, UV), metallic_from) * metallic;
	ROUGHNESS = dot(texture(roughness_tex, UV), roughness_from) * roughness;
	SPECULAR = specular;
	NORMAL_MAP = texture(normal_tex, UV).rgb;
	NORMAL_MAP_DEPTH = bumps;
	CLEARCOAT = coat;
	CLEARCOAT_ROUGHNESS = coat_roughness;
	EMISSION = emission * texture(emission_tex, UV).rgb;
	TRACED_LIGHT
}
