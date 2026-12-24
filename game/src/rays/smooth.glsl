#[compute]
#version 450
#include "scene.glslinc"
// Averages neighbours that lie on the same surface. Run a few times with a growing step.

layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0) uniform sampler2D light_tex;
layout(set = 0, binding = 1) uniform sampler2D mirror_tex;
layout(set = 0, binding = 2) uniform sampler2D surface_tex;
layout(set = 0, binding = 3, rgba16f) uniform restrict writeonly image2D light_out;
layout(set = 0, binding = 4, rgba16f) uniform restrict writeonly image2D mirror_out;
layout(push_constant) uniform Step { float wide; float pad0; float pad1; float pad2; } step_;

const vec2 AROUND[8] = vec2[8](vec2(1.0, 0.0), vec2(0.7, 0.7), vec2(0.0, 1.0), vec2(-0.7, 0.7), vec2(-1.0, 0.0), vec2(-0.7, -0.7), vec2(0.0, -1.0), vec2(0.7, -0.7));

void main() {
	ivec2 px = ivec2(gl_GlobalInvocationID.xy);
	if (px.x >= f.size.z || px.y >= f.size.w) { return; }
	vec4 s = texelFetch(surface_tex, px, 0);
	vec4 light = texelFetch(light_tex, px, 0);
	vec4 mirror = texelFetch(mirror_tex, px, 0);
	if (s.z < 50000.0) {
		vec2 size = vec2(f.size.zw);
		vec3 n = unocta(s.xy);
		vec3 p = place_of((vec2(px) + 0.5) / size, s.z);
		float sum = 1.0;
		float msum = 1.0;
		float shiny = smoothstep(0.08, 0.45, s.w);
		float turn = fract(52.9829189 * fract(dot(vec2(px) + step_.wide * 13.0, vec2(0.06711056, 0.00583715)))) * 6.2831853;
		mat2 spin = mat2(cos(turn), sin(turn), -sin(turn), cos(turn));
		for (int i = 0; i < 8; i++) {
			ivec2 at = px + ivec2(round(spin * AROUND[i] * step_.wide * ((i & 1) == 1 ? 1.5 : 0.9)));
			if (any(lessThan(at, ivec2(0))) || any(greaterThanEqual(at, f.size.zw))) { continue; }
			vec4 b = texelFetch(surface_tex, at, 0);
			vec3 q = place_of((vec2(at) + 0.5) / size, b.z);
			float off = abs(dot(q - p, n));
			float w = exp(-off / (0.02 + 0.006 * s.z)) * pow(max(dot(unocta(b.xy), n), 0.0), 12.0);
			light += texelFetch(light_tex, at, 0) * w;
			sum += w;
			float mw = w * shiny * exp(-abs(b.w - s.w) * 12.0);
			mirror += texelFetch(mirror_tex, at, 0) * mw;
			msum += mw;
		}
		light /= sum;
		mirror /= msum;
	}
	imageStore(light_out, px, light);
	imageStore(mirror_out, px, mirror);
}
