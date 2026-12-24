shader_type spatial;
render_mode cull_disabled;
#include "common.gdshaderinc"
// A flat picture that turns towards the eye. COLOR.r species, COLOR.g rotation of the tree / full turn

uniform sampler2DArray color_tex : source_color, filter_linear_mipmap, repeat_disable;
uniform sampler2DArray normal_tex : filter_linear_mipmap, repeat_disable;
uniform float from = 150.0;
uniform float to = 1500.0;
uniform float blend = 14.0;

varying flat vec2 tile_a;
varying flat vec2 tile_b;
varying flat float mix_b;
varying flat float layer;
varying flat vec3 tint;
varying flat float near_edge;
varying flat vec3 right;

void vertex() {
	vec3 root = MODEL_MATRIX[3].xyz;
	vec2 to_eye = eye.xz - root.xz;
	float d = length(to_eye);
	near_edge = from <= 0.0 ? 1.0 : clamp((d - from) / blend, 0.0, 1.0);
	layer = floor(COLOR.r * 255.0 + 0.5);
	tint = INSTANCE_CUSTOM.rgb;
	if (near_edge <= 0.0 || d > to) {
		VERTEX = vec3(0.0);
		right = vec3(1.0, 0.0, 0.0);
	} else {
		vec3 look = vec3(to_eye.x, 0.0, to_eye.y) / d;
		right = vec3(look.z, 0.0, -look.x);
		float wide = length(MODEL_MATRIX[0].xyz);
		float tall = length(MODEL_MATRIX[1].xyz);
		vec3 w = root + right * VERTEX.x * wide + vec3(0.0, VERTEX.y * tall, 0.0);
		VERTEX = (inverse(MODEL_MATRIX) * vec4(w, 1.0)).xyz;
		NORMAL = normalize((inverse(MODEL_MATRIX) * vec4(look, 0.0)).xyz);
		float turn = fract(atan(look.x, look.z) / TAU_ - COLOR.g + 1.0) * 8.0;
		float k = floor(turn);
		mix_b = turn - k;
		tile_a = vec2(mod(k, 4.0), floor(mod(k, 8.0) / 4.0));
		k = mod(k + 1.0, 8.0);
		tile_b = vec2(mod(k, 4.0), floor(k / 4.0));
	}
}

void fragment() {
	float d = dither(FRAGCOORD.xy);
	vec2 tile = d < mix_b ? tile_b : tile_a;
	vec2 inset = clamp(UV, vec2(0.004), vec2(0.996));
	vec3 at = vec3((tile + inset) / vec2(4.0, 2.0), layer);
	vec2 size = vec2(textureSize(color_tex, 0).xy) / vec2(4.0, 2.0);
	vec2 dx = dFdx(UV) * size; vec2 dy = dFdy(UV) * size;
	// Beyond this the crown and the gaps around it blur into one grey square.
	float mip = min(max(0.0, 0.5 * log2(max(dot(dx, dx), dot(dy, dy)) + 1e-6)), 3.0);
	vec4 c = textureLod(color_tex, at, mip);
	if (c.a < 0.42 || d > near_edge + 1e-3) { discard; }
	float leaf = smoothstep(-0.01, 0.05, c.g - max(c.r * 0.92, c.b));
	vec3 color = c.rgb * mix(vec3(1.0), tint, leaf);
	ALBEDO = color * 0.86;
	vec3 n = textureLod(normal_tex, at, mip).rgb * 2.0 - 1.0;
	n = normalize(vec3(n.xy, abs(n.z) + 0.25) + vec3(0.0, 0.35, 0.0));
	vec3 look = vec3(-right.z, 0.0, right.x);
	NORMAL = normalize((VIEW_MATRIX * vec4(right * n.x + vec3(0.0, 1.0, 0.0) * n.y + look * n.z, 0.0)).xyz);
	ROUGHNESS = 0.8;
	SPECULAR = 0.15;
	BACKLIGHT = color * leaf * 0.45;
	AO = mix(0.45, 1.0, smoothstep(1.0, 0.25, UV.y));
	AO_LIGHT_AFFECT = 0.3;
}
