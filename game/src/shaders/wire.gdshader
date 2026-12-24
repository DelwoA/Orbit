shader_type spatial;
render_mode cull_disabled, shadows_disabled;
#include "common.gdshaderinc"
#include "rays.gdshaderinc"
// NORMAL holds the direction of the wire, UV.x which edge, UV.y the real radius.
varying float cover;

void vertex() {
	vec4 a = MODELVIEW_MATRIX * vec4(VERTEX, 1.0);
	vec3 along_ = normalize((MODELVIEW_MATRIX * vec4(NORMAL, 0.0)).xyz);
	vec3 side = normalize(cross(along_, normalize(a.xyz)));
	float pixel = -a.z / (PROJECTION_MATRIX[1][1] * VIEWPORT_SIZE.y * 0.5);
	float r = max(UV.y, abs(pixel) * 0.75);
	cover = clamp(UV.y / r, 0.0, 1.0);
	a.xyz += side * UV.x * r;
	VERTEX = (inverse(MODELVIEW_MATRIX) * a).xyz;
	NORMAL = vec3(0.0, 1.0, 0.0);
}

void fragment() {
	if (dither(FRAGCOORD.xy) > cover * 1.6) { discard; }
	ALBEDO = vec3(0.018);
	ROUGHNESS = 0.6;
	TRACED_LIGHT
}
