#[compute]
#version 450
#include "scene.glslinc"
// Adds the new rays to what earlier frames found at the same place in the world.

layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0) uniform sampler2D light_new;
layout(set = 0, binding = 1) uniform sampler2D mirror_new;
layout(set = 0, binding = 2) uniform sampler2D surface_now;
layout(set = 0, binding = 3) uniform sampler2D light_before;
layout(set = 0, binding = 4) uniform sampler2D mirror_before;
layout(set = 0, binding = 5) uniform sampler2D surface_before;
layout(set = 0, binding = 6) uniform sampler2D age_before;
layout(set = 0, binding = 7, rgba16f) uniform restrict writeonly image2D light_out;
layout(set = 0, binding = 8, rgba16f) uniform restrict writeonly image2D mirror_out;
layout(set = 0, binding = 9, r16f) uniform restrict writeonly image2D age_out;

void main() {
	ivec2 px = ivec2(gl_GlobalInvocationID.xy);
	if (px.x >= f.size.z || px.y >= f.size.w) { return; }
	vec4 light = texelFetch(light_new, px, 0);
	vec4 mirror = texelFetch(mirror_new, px, 0);
	vec4 s = texelFetch(surface_now, px, 0);
	float age = 0.0;
	if (light.a < 0.0) {                 // not traced this time: its four neighbours were
		light = vec4(0.0);
		mirror = vec4(0.0);
		float sum = 1e-4;
		for (int i = 0; i < 4; i++) {
			ivec2 at = px + ivec2[4](ivec2(1, 0), ivec2(-1, 0), ivec2(0, 1), ivec2(0, -1))[i];
			if (any(lessThan(at, ivec2(0))) || any(greaterThanEqual(at, f.size.zw))) { continue; }
			vec4 b = texelFetch(surface_now, at, 0);
			float w = exp(-abs(b.z - s.z) / (0.02 + 0.02 * s.z)) * max(dot(unocta(b.xy), unocta(s.xy)), 0.0);
			light += max(texelFetch(light_new, at, 0), vec4(0.0)) * w;
			mirror += max(texelFetch(mirror_new, at, 0), vec4(0.0)) * w;
			sum += w;
		}
		light /= sum;
		mirror /= sum;
	}
	if (s.z < 50000.0) {
		vec2 size = vec2(f.size.zw);
		vec3 n = unocta(s.xy);
		vec3 q = (f.eye_before * vec4(place_of((vec2(px) + 0.5) / size, s.z), 1.0)).xyz;
		if (q.z < -0.05) {
			vec2 ndc = q.xy / -q.z * f.lens_before.xy - f.lens_before.zw;
			vec2 uv = vec2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5) * size - 0.5;
			ivec2 base = ivec2(floor(uv));
			vec2 k = fract(uv);
			vec4 light_sum = vec4(0.0);
			vec4 mirror_sum = vec4(0.0);
			float age_sum = 0.0;
			float sum = 0.0;
			for (int i = 0; i < 4; i++) {
				ivec2 at = base + ivec2(i & 1, i >> 1);
				if (any(lessThan(at, ivec2(0))) || any(greaterThanEqual(at, f.size.zw))) { continue; }
				vec4 b = texelFetch(surface_before, at, 0);
				if (abs(b.z + q.z) > 0.06 + 0.035 * s.z || dot(unocta(b.xy), n) < 0.7) { continue; }
				float w = ((i & 1) == 1 ? k.x : 1.0 - k.x) * ((i >> 1) == 1 ? k.y : 1.0 - k.y) + 1e-4;
				light_sum += texelFetch(light_before, at, 0) * w;
				mirror_sum += texelFetch(mirror_before, at, 0) * w;
				age_sum += texelFetch(age_before, at, 0).r * w;
				sum += w;
			}
			if (sum > 0.01) {
				age = min(age_sum / sum + 1.0, 28.0);
				light = mix(light_sum / sum, light, 1.0 / (age + 1.0));
				float keep = s.w < 0.12 ? 2.0 : mix(8.0, 28.0, smoothstep(0.12, 0.5, s.w));    // sharp reflections move with the eye
				mirror = mix(mirror_sum / sum, mirror, 1.0 / (min(age, keep) + 1.0));
			}
		}
	}
	if (any(isnan(light)) || any(isinf(light))) { light = vec4(0.0); }
	if (any(isnan(mirror)) || any(isinf(mirror))) { mirror = vec4(0.0); }
	imageStore(light_out, px, light);
	imageStore(mirror_out, px, mirror);
	imageStore(age_out, px, vec4(age));
}
