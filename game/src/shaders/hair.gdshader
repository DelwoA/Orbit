shader_type spatial;
render_mode cull_disabled;
#include "common.gdshaderinc"
#include "rays.gdshaderinc"
// Strips of hair and lashes, cut out with a pattern that the temporal filter turns into soft ends.

uniform sampler2D color_tex : source_color, filter_linear_mipmap_anisotropic, repeat_disable;

void fragment() {
	vec4 tex = texture(color_tex, UV);
	float edge = tex.a * (1.0 + max(0.0, textureQueryLod(color_tex, UV).x) * 0.25);   // small pictures lose alpha, give it back
	if (edge < 0.12 + 0.72 * dither(FRAGCOORD.xy)) { discard; }
	ALBEDO = tex.rgb;
	ROUGHNESS = 0.52;
	SPECULAR = 0.45;
	ANISOTROPY = 0.6;
	BACKLIGHT = tex.rgb * 0.5;
	if (!FRONT_FACING) { NORMAL = -NORMAL; }
	TRACED_LIGHT
}
