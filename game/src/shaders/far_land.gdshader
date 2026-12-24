shader_type spatial;
render_mode cull_back;
#include "common.gdshaderinc"
uniform sampler2D loaded_tex : filter_nearest, repeat_disable;
uniform sampler2D canopy_tex : filter_linear, repeat_disable;
uniform vec2 world_origin;
uniform vec2 world_size;
varying vec2 at;
varying float canopy;

void vertex() {
	at = (VERTEX.xz - world_origin) / world_size;
	canopy = texture(canopy_tex, at).r;
	VERTEX.y += min(canopy, 14.0) * 0.8 - 0.8;
}

void fragment() {
	bool on_map = at == clamp(at, vec2(0.0), vec2(1.0));
	if (on_map && texture(loaded_tex, at).r > 0.5) { discard; }
	float trees = on_map ? canopy : texture(canopy_tex, 1.0 - abs(1.0 - mod(at, 2.0))).r;   // past the edge the map is mirrored
	vec3 forest = vec3(0.050, 0.082, 0.026);
	vec3 bare = on_map ? vec3(0.15, 0.135, 0.095) : vec3(0.080, 0.098, 0.036);              // towns, and grass past the edge
	ALBEDO = mix(bare, forest, smoothstep(0.3, 3.0, trees));
	ROUGHNESS = 0.95;
	SPECULAR = 0.1;
}
