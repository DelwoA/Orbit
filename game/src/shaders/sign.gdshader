shader_type spatial;
render_mode cull_disabled;
#include "common.gdshaderinc"
#include "rays.gdshaderinc"
uniform sampler2DArray pages : source_color, filter_linear_mipmap_anisotropic, repeat_disable;

void fragment() {
	vec3 c = texture(pages, vec3(UV, UV2.x)).rgb;
	ALBEDO = c * 0.86;
	ROUGHNESS = mix(0.42, 0.2, wet);
	EMISSION = c * night * UV2.y;
	TRACED_LIGHT
}
