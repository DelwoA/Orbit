shader_type spatial;
render_mode cull_back;
#include "common.gdshaderinc"
#include "rays.gdshaderinc"
// Skin and clothes of a person. color_tex alpha: how much is skin. surface_tex: normal x, y and roughness.

uniform sampler2D color_tex : source_color, filter_linear_mipmap_anisotropic, repeat_disable;
uniform sampler2D surface_tex : filter_linear_mipmap_anisotropic, repeat_disable;
uniform sampler2D noise_tex : filter_linear_mipmap, repeat_enable;
uniform float dressed = 0.0;            // 1 body, 0 head
uniform float woman = 0.0;
uniform vec2 usual = vec2(0.2, 0.05);   // brightness of the shirt and of the trousers in the picture
instance uniform vec4 shirt : source_color = vec4(1.0, 1.0, 1.0, 0.0);       // colour to dye it, alpha how much
instance uniform vec4 lower : source_color = vec4(1.0, 1.0, 1.0, 0.0);

void fragment() {
	vec4 tex = texture(color_tex, UV);
	vec3 s = texture(surface_tex, UV).rgb;
	float skin = tex.a;
	vec3 color = tex.rgb;
	if (dressed > 0.5) {                 // the same areas as in pipeline/people_textures.py
		float side = step(0.18, abs(UV.x - 0.5));
		float leg = side * mix(step(UV.y, 0.42), step(0.56, UV.y), woman);
		vec4 dye = mix(shirt, lower, leg);
		float cloth = (1.0 - skin) * mix(1.0, leg, step(0.82, UV.y) * (1.0 - woman) * side) * dye.a;
		color = mix(color, dye.rgb * min(luma(color) / mix(usual.x, usual.y, leg), 1.7), cloth);
	}
	float near = 1.0 - smoothstep(2.0, 7.0, length(VERTEX));
	vec3 fine = texture(noise_tex, UV * mix(34.0, 19.0, skin)).rgb - 0.5;    // pores, or the weave of cloth
	vec2 n = s.rg + fine.rg * near * mix(0.045, 0.05, skin);
	ALBEDO = color * (1.0 + fine.b * 0.05 * near) * mix(1.0, 0.75, wet * (1.0 - skin));
	ROUGHNESS = clamp(s.b + fine.b * 0.12 * near - wet * 0.25, 0.2, 1.0);
	SPECULAR = mix(0.28, 0.42, skin);
	NORMAL_MAP = unpack_normal(n, mix(1.0, 0.8, skin));
	// Light that goes through skin comes out red; thin cloth lets a little through too.
	BACKLIGHT = mix(color * 0.10, vec3(0.16, 0.045, 0.025), skin);
	RIM = mix(0.18, 0.0, skin);
	RIM_TINT = 0.8;
	TRACED_LIGHT
}
