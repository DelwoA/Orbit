shader_type spatial;
render_mode cull_back, depth_draw_opaque;
#include "common.gdshaderinc"
#include "rays.gdshaderinc"
uniform sampler2D noise_tex : filter_linear_mipmap_anisotropic, repeat_enable;
varying vec3 world;

void vertex() {
	world = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	// Slide towards the eye along the line of sight: it looks the same but always wins against the road underneath.
	VERTEX += (inverse(MODEL_MATRIX) * vec4(CAMERA_POSITION_WORLD, 1.0)).xyz * 0.006 - VERTEX * 0.006;
	NORMAL = vec3(0.0, 1.0, 0.0);
}

void fragment() {
	float worn = texture(noise_tex, world.xz / 1.9).r * 0.55 + texture(noise_tex, world.xz / 17.0).g * 0.6;
	if (worn > 0.86) { discard; }
	ALBEDO = vec3(0.60, 0.59, 0.55) * mix(1.0, 0.55, smoothstep(0.45, 0.86, worn)) * mix(1.0, 0.7, wet);
	ROUGHNESS = mix(0.7, 0.25, wet);
	TRACED_LIGHT
}
