shader_type spatial;
render_mode unshaded, blend_add, depth_draw_never, cull_disabled, shadows_disabled, fog_disabled;
#include "common.gdshaderinc"
// The soft glow round a street lamp at night. It always faces the eye.

void vertex() {
	vec3 at = (MODEL_MATRIX * vec4(0.0, 0.0, 0.0, 1.0)).xyz;
	vec3 to = normalize(eye - at);
	vec3 side = normalize(cross(vec3(0.0, 1.0, 0.0), to));
	float size = 0.55 + distance(at, eye) * 0.012;
	vec3 p = at + to * 0.25 + (side * VERTEX.x + cross(to, side) * VERTEX.y) * size * step(0.02, night);
	VERTEX = (inverse(MODEL_MATRIX) * vec4(p, 1.0)).xyz;
	COLOR = INSTANCE_CUSTOM;
}

void fragment() {
	float r = length(UV - 0.5) * 2.0;
	float core = smoothstep(0.30, 0.10, r) * 6.0;
	float halo = pow(max(0.0, 1.0 - r), 3.0) * 0.55;
	ALBEDO = COLOR.rgb * (core + halo) * night;
}
