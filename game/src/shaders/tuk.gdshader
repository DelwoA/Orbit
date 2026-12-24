shader_type spatial;
#include "common.gdshaderinc"
#include "rays.gdshaderinc"
// The body texture is red. Its red areas take the chosen paint; rust, badges and rubber keep their colour.
uniform sampler2D albedo_tex : source_color, filter_linear_mipmap_anisotropic;
uniform sampler2D normal_tex : hint_normal, filter_linear_mipmap_anisotropic;
uniform vec3 paint : source_color = vec3(0.6, 0.03, 0.03);

void fragment() {
	vec3 c = texture(albedo_tex, UV).rgb;
	float red = smoothstep(0.25, 0.6, (c.r - max(c.g, c.b)) / max(c.r, 0.01));
	ALBEDO = mix(c, paint * clamp(c.r * 2.4, 0.25, 1.25), red);
	NORMAL_MAP = texture(normal_tex, UV).rgb;
	ROUGHNESS = mix(0.6, 0.30, red);
	CLEARCOAT = red * 0.7;
	CLEARCOAT_ROUGHNESS = 0.1;
	METALLIC = 0.0;
	TRACED_LIGHT
}
