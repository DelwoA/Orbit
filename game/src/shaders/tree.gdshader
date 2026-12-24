shader_type spatial;
render_mode cull_disabled, depth_prepass_alpha;
#include "common.gdshaderinc"
#include "rays.gdshaderinc"
// UV2.x texture layer, UV2.y 1 on twig cards, which are lit like a round crown from both sides. COLOR r openness to the sky, g sway, b phase.
// INSTANCE_CUSTOM rgb tint, a random number

uniform sampler2DArray color_tex : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2DArray normal_tex : filter_linear_mipmap_anisotropic, repeat_enable;
uniform float from = 0.0;               // this detail level is shown between these distances from the eye
uniform float to = 45.0;
uniform float blend = 6.0;

varying flat float layer;
varying flat float card;
varying flat vec3 tint;
varying float open_;
varying flat float near_edge;
varying flat float far_edge;

void vertex() {
	vec3 root = MODEL_MATRIX[3].xyz;
	float d = distance(root, eye);
	near_edge = from <= 0.0 ? 1.0 : clamp((d - from) / blend, 0.0, 1.0);
	far_edge = clamp((d - to) / blend, 0.0, 1.0);
	layer = UV2.x;
	card = UV2.y;
	tint = INSTANCE_CUSTOM.rgb;
	open_ = COLOR.r;
	if (near_edge <= 0.0 || far_edge >= 1.0) {
		VERTEX = vec3(0.0);
	} else {
		float seed = INSTANCE_CUSTOM.a * TAU_;
		vec3 w = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
		float t = TIME;
		float gust = 0.5 + 0.5 * sin(t * 0.45 + root.x * 0.03 + root.z * 0.05);
		float sway = COLOR.g * wind * (0.35 + gust);
		vec3 push = vec3(sin(t * 1.1 + seed) + 0.5 * sin(t * 2.3 + seed * 1.7), 0.0, cos(t * 0.9 + seed * 1.3)) * 0.16 * sway;
		float flutter = COLOR.g * wind * (0.4 + gust);
		push += NORMAL * sin(t * 6.0 + COLOR.b * TAU_ + dot(w, vec3(2.0, 1.4, 1.7))) * 0.030 * flutter;
		VERTEX = (inverse(MODEL_MATRIX) * vec4(w + push, 1.0)).xyz;
	}
}

void fragment() {
	vec2 size = vec2(textureSize(color_tex, 0).xy);
	vec2 dx = dFdx(UV) * size; vec2 dy = dFdy(UV) * size;
	float mip = max(0.0, 0.5 * log2(max(dot(dx, dx), dot(dy, dy)) + 1e-6));
	vec4 c = texture(color_tex, vec3(UV, layer));
	float a = c.a * (1.0 + mip * 0.28);
	float d = dither(FRAGCOORD.xy);
	if (a < 0.45 || d > near_edge + 1e-3 || d < far_edge) { discard; }
	if (!FRONT_FACING && card > 0.5) { NORMAL = -NORMAL; }
	float leaf = smoothstep(-0.01, 0.05, c.g - max(c.r * 0.92, c.b));
	vec3 color = c.rgb * mix(vec3(1.0), tint, leaf);
	ALBEDO = color * mix(1.0, 0.45, wet * (1.0 - leaf) * 0.7);
	vec3 n = texture(normal_tex, vec3(UV, layer)).rgb;
	NORMAL_MAP = n;
	NORMAL_MAP_DEPTH = mix(0.9, 0.55, leaf);
	ROUGHNESS = mix(0.92, mix(0.56, 0.32, wet), leaf);
	SPECULAR = mix(0.2, 0.35, leaf);
	BACKLIGHT = color * vec3(1.05, 1.15, 0.45) * leaf * 1.0 * (0.35 + 0.65 * open_);
	AO = mix(0.42, 1.0, open_);
	AO_LIGHT_AFFECT = 0.25;
	TRACED_LIGHT
}
