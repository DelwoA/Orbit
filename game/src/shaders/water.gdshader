shader_type spatial;
render_mode cull_disabled, depth_draw_always;
#include "common.gdshaderinc"
uniform sampler2D noise_tex : filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D depth_tex : hint_depth_texture, filter_linear, repeat_disable;
uniform sampler2D screen_tex : hint_screen_texture, filter_linear_mipmap, repeat_disable;
varying vec3 world;

void vertex() { world = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz; }

vec2 slope(vec2 p, float t) {
	vec2 a = texture(noise_tex, p / 9.0 + vec2(t * 0.011, t * 0.007)).gb;
	vec2 b = texture(noise_tex, p.yx / 5.3 - vec2(t * 0.013, t * 0.009)).bg;
	vec2 c = texture(noise_tex, p / 2.1 + vec2(-t * 0.03, t * 0.021)).gr;
	return (a + b - 1.0) * 0.55 + (c - 0.5) * 0.35;
}

void fragment() {
	float far = length(world - eye);
	vec2 s = slope(world.xz, TIME) * mix(0.16, 0.30, wind) * mix(1.0, 0.35, smoothstep(40.0, 500.0, far));
	vec2 rain = (texture(noise_tex, world.xz * 0.9 + TIME * vec2(0.7, 0.4)).rg - 0.5) * wet * 0.25 * smoothstep(60.0, 10.0, far);
	vec3 n = normalize(vec3(s.x + rain.x, 1.0, s.y + rain.y));
	NORMAL = normalize((VIEW_MATRIX * vec4(n, 0.0)).xyz);
	float raw = texture(depth_tex, SCREEN_UV).r;
	vec4 below = INV_PROJECTION_MATRIX * vec4(SCREEN_UV * 2.0 - 1.0, raw, 1.0);
	float depth = max(0.0, (below.z / below.w - VERTEX.z) * -1.0);
	float clear_ = exp(-depth * 1.9);
	vec3 bed = textureLod(screen_tex, SCREEN_UV + s * 0.05 * clamp(depth, 0.0, 1.0), 1.0).rgb;
	// Lakes here are green brown and carry patches of salvinia and lotus close to the banks.
	vec3 body = vec3(0.022, 0.034, 0.020);
	float weed = smoothstep(0.69, 0.76, texture(noise_tex, world.xz / 77.0).b * 0.7 + texture(noise_tex, world.xz / 7.0).g * 0.3) * smoothstep(0.1, 0.5, depth);
	vec3 plant = mix(vec3(0.04, 0.085, 0.022), vec3(0.085, 0.13, 0.038), texture(noise_tex, world.xz / 1.7).r);
	ALBEDO = mix(body, plant, weed);
	EMISSION = bed * clear_ * 0.7 * (1.0 - weed);
	ROUGHNESS = mix(0.045, 0.7, weed);
	SPECULAR = mix(0.5, 0.2, weed);
	METALLIC = 0.0;
}
