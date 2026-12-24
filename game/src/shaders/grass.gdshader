shader_type spatial;
render_mode cull_disabled;
#include "common.gdshaderinc"
#include "rays.gdshaderinc"
// One patch of tufts is reused everywhere: each tuft looks up the ground below it and hides on roads, yards and floors.

uniform sampler2D height_tex : filter_nearest, repeat_disable;
uniform sampler2D ctrl_tex : filter_linear, repeat_disable;
uniform sampler2D soil_tex : filter_linear, repeat_disable;
uniform sampler2D noise_tex : filter_linear_mipmap, repeat_enable;
uniform vec2 chunk_origin;
uniform float reach = 42.0;

varying float up_;
varying flat vec3 shade_;

void vertex() {
	vec3 root = MODEL_MATRIX[3].xyz;
	vec2 at = (root.xz - chunk_origin) / 256.0;
	vec4 ctrl = textureLod(ctrl_tex, at, 0.0);
	vec3 soil = textureLod(soil_tex, at, 0.0).rgb;
	float road = (ctrl.r * 255.0 - 128.0) * 4.0 / 127.0;
	float yard = (ctrl.b * 255.0 - 128.0) * 4.0 / 127.0;
	vec4 mid = textureLod(noise_tex, root.xz / 41.0, 0.0);
	vec4 wide = textureLod(noise_tex, root.xz / 310.0 + 0.31, 0.0);
	float seed = INSTANCE_CUSTOM.r;
	float dirt = max(smoothstep(-1.9, -0.2, road + (mid.r - 0.5) * 2.4) * 0.9, soil.b * 0.9) + (mid.g - 0.62) * 0.9;
	float grow = smoothstep(0.62, 0.35, dirt) * smoothstep(-0.10, -0.35, max(road, yard));
	grow *= mix(1.0, 0.45, smoothstep(0.4, 0.95, soil.r) * (1.0 - soil.g));
	float d = distance(root, eye);
	grow *= smoothstep(reach, reach * 0.62, d + seed * 9.0);
	float tall = mix(0.55, 1.45, wide.g) * mix(0.75, 1.25, INSTANCE_CUSTOM.g);
	tall = mix(tall, 1.5, soil.g);
	if (grow < 0.12 + INSTANCE_CUSTOM.b * 0.5) {
		VERTEX = vec3(0.0);
	} else {
		vec2 g = at * 64.0;
		ivec2 i = clamp(ivec2(floor(g)), ivec2(0), ivec2(63));
		vec2 f = g - vec2(i);
		float a = texelFetch(height_tex, i, 0).r; float b = texelFetch(height_tex, i + ivec2(1, 0), 0).r;
		float c = texelFetch(height_tex, i + ivec2(0, 1), 0).r; float e = texelFetch(height_tex, i + ivec2(1, 1), 0).r;
		float h = f.x + f.y < 1.0 ? a + (b - a) * f.x + (c - a) * f.y : e + (c - e) * (1.0 - f.x) + (b - e) * (1.0 - f.y);
		vec3 w = (mat3(MODEL_MATRIX) * (VERTEX * vec3(1.0, tall * grow, 1.0))) + vec3(root.x, h - 0.02, root.z);
		float bend = UV.y * UV.y * wind;
		w.xz += vec2(sin(TIME * 1.7 + root.x * 0.7 + seed * 5.0), cos(TIME * 1.3 + root.z * 0.6)) * 0.07 * bend;
		VERTEX = (inverse(MODEL_MATRIX) * vec4(w, 1.0)).xyz;
	}
	NORMAL = normalize(vec3(NORMAL.x * 0.35, 1.0, NORMAL.z * 0.35));
	up_ = UV.y;
	vec3 green = mix(vec3(0.090, 0.140, 0.030), vec3(0.055, 0.105, 0.022), wide.r) * mix(0.8, 1.25, INSTANCE_CUSTOM.g);
	green = mix(green, vec3(0.235, 0.205, 0.090), step(0.86, seed) * 0.8);
	shade_ = mix(green, vec3(0.085, 0.215, 0.022), soil.g);
}

void fragment() {
	if (!FRONT_FACING) { NORMAL = -NORMAL; }
	ALBEDO = shade_ * mix(0.42, 1.15, up_);
	ROUGHNESS = mix(0.62, 0.35, wet);
	SPECULAR = 0.25;
	BACKLIGHT = shade_ * 0.9 * up_;
	AO = mix(0.35, 1.0, up_);
	AO_LIGHT_AFFECT = 0.4;
	TRACED_LIGHT
}
