#[compute]
#version 450
#include "scene.glslinc"
// Brings the results up to the size of the picture, without letting light leak over edges.

layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0) uniform sampler2D depth_tex;
layout(set = 0, binding = 1) uniform sampler2D normal_tex;
layout(set = 0, binding = 2) uniform sampler2D light_tex;
layout(set = 0, binding = 3) uniform sampler2D mirror_tex;
layout(set = 0, binding = 4) uniform sampler2D surface_tex;
layout(set = 0, binding = 5, rgba16f) uniform restrict writeonly image2D light_out;
layout(set = 0, binding = 6, rgba16f) uniform restrict writeonly image2D mirror_out;

void main() {
	ivec2 px = ivec2(gl_GlobalInvocationID.xy);
	if (px.x >= f.size.x || px.y >= f.size.y) { return; }
	float depth = texelFetch(depth_tex, px, 0).r;
	if (depth <= 0.0) {
		imageStore(light_out, px, vec4(0.0));
		imageStore(mirror_out, px, vec4(0.0));
		return;
	}
	float dist = distance_of(depth);
	vec4 nr = texelFetch(normal_tex, px, 0);
	vec3 n = normalize(mat3(f.eye) * (nr.xyz * 2.0 - 1.0));
	vec2 uv = (vec2(px) + 0.5) * 0.5 - 0.5;
	ivec2 base = ivec2(floor(uv));
	vec2 k = fract(uv);
	vec4 light = vec4(0.0);
	vec4 mirror = vec4(0.0);
	float sum = 0.0;
	for (int i = 0; i < 4; i++) {
		ivec2 at = clamp(base + ivec2(i & 1, i >> 1), ivec2(0), f.size.zw - 1);
		vec4 s = texelFetch(surface_tex, at, 0);
		float w = ((i & 1) == 1 ? k.x : 1.0 - k.x) * ((i >> 1) == 1 ? k.y : 1.0 - k.y) + 0.02;
		w *= exp(-abs(s.z - dist) / (0.04 + 0.02 * dist)) * pow(max(dot(unocta(s.xy), n), 0.0), 6.0) + 1e-5;
		light += texelFetch(light_tex, at, 0) * w;
		mirror += texelFetch(mirror_tex, at, 0) * w;
		sum += w;
	}
	imageStore(light_out, px, light / sum);
	imageStore(mirror_out, px, mirror / sum);
}
