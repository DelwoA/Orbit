#[compute]
#version 450
#include "scene.glslinc"
// One ray for the light that arrives from all around, and one for what a shiny surface mirrors. The results have half the width and height
// of the picture, and every frame does half of their pixels, like the white and the black squares of a chessboard.
// The alpha of both results is how much of the view was blocked; there the sky is replaced by the colour that was found.

layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0) uniform sampler2D depth_tex;
layout(set = 0, binding = 1) uniform sampler2D normal_tex;
layout(set = 0, binding = 2, rgba16f) uniform restrict writeonly image2D light_out;
layout(set = 0, binding = 3, rgba16f) uniform restrict writeonly image2D mirror_out;
layout(set = 0, binding = 4, rgba16f) uniform restrict writeonly image2D surface_out;

float weave(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }

vec3 lit(vec3 p, Hit h, float luck) {
	vec3 light = f.sky_light.rgb * (0.42 + 0.58 * max(h.n.y, 0.0));                    // about half of the sky is hidden down here
	float slant = dot(h.n, f.sun.xyz);
	if (slant > 0.0 && f.sun_light.r > 0.001) {
		Hit unused;
		if (!follow(p + h.n * 0.06, f.sun.xyz, 160.0, luck, true, false, unused)) { light += f.sun_light.rgb * slant; }
	}
	return h.color * light + vec3(1.0, 0.74, 0.42) * h.glow;
}

vec4 look(vec3 o, vec3 d, float far, float luck) {
	Hit h;
	if (!follow(o, d, far, luck, false, true, h)) { return vec4(0.0); }
	float seen = 1.0 - smoothstep(far * 0.6, far, h.t);
	return vec4(min(lit(o + d * h.t, h, fract(luck * 91.7)), vec3(8.0)), 1.0) * seen;
}

void main() {
	ivec2 px = ivec2(gl_GlobalInvocationID.xy);
	if (px.x >= f.size.z || px.y >= f.size.w) { return; }
	int beat = int(f.range.z);
	ivec2 full = min(px * 2 + ivec2(beat & 1, (beat >> 1) & 1), f.size.xy - 1);         // another one of the four pixels every frame
	float depth = texelFetch(depth_tex, full, 0).r;
	if (depth <= 0.0) {
		imageStore(light_out, px, vec4(0.0));
		imageStore(mirror_out, px, vec4(0.0));
		imageStore(surface_out, px, vec4(0.0, 0.0, 60000.0, 1.0));
		return;
	}
	float dist = distance_of(depth);
	vec3 p = place_of((vec2(full) + 0.5) / vec2(f.size.xy), dist);
	vec4 nr = texelFetch(normal_tex, full, 0);
	float rough = nr.w > 0.5 ? 1.0 - nr.w : nr.w;
	rough /= 127.0 / 255.0;
	vec3 n = normalize(mat3(f.eye) * (nr.xyz * 2.0 - 1.0));
	vec3 look_dir = normalize(p - f.eye[3].xyz);
	imageStore(surface_out, px, vec4(octa(n), min(dist, 60000.0), rough));
	if (dist > 420.0) {                                                                 // too far away to tell the difference
		imageStore(light_out, px, vec4(0.0));
		imageStore(mirror_out, px, vec4(0.0));
		return;
	}
	if (((px.x + px.y + (beat >> 2)) & 1) == 1) {                                       // the other half of the board has its turn next time
		imageStore(light_out, px, vec4(-1.0));
		imageStore(mirror_out, px, vec4(-1.0));
		return;
	}
	float turn = f.range.z * 0.61803399;
	float r1 = fract(weave(vec2(px)) + turn);
	float r2 = fract(weave(vec2(px) + vec2(47.0, 17.0)) + f.range.z * 0.75487767);
	float r3 = fract(weave(vec2(px) + vec2(113.0, 71.0)) + f.range.z * 0.56984029);
	vec3 side = normalize(abs(n.y) < 0.9 ? cross(n, vec3(0.0, 1.0, 0.0)) : cross(n, vec3(1.0, 0.0, 0.0)));
	vec3 up = cross(n, side);
	vec3 o = p + n * (0.04 + dist * 0.0015);
	float angle = r1 * 6.2831853;
	float wide = sqrt(r2);
	vec3 d = normalize(side * cos(angle) * wide + up * sin(angle) * wide + n * sqrt(max(0.0, 1.0 - r2)));
	vec4 light = look(o, d, 80.0, r3);

	vec4 mirror = light;                                                                // a rough surface mirrors everything at once
	if (rough < 0.55) {
		float spread = rough * rough;
		float ring = sqrt(r2 / (1.0 + (spread * spread - 1.0) * r2) * spread * spread);     // normals of small facets
		vec3 facet = normalize(side * cos(angle) * ring + up * sin(angle) * ring + n * sqrt(max(0.0, 1.0 - ring * ring)));
		vec3 m = reflect(look_dir, rough < 0.09 ? n : facet);
		if (dot(m, n) > 0.0) { mirror = look(o, m, 200.0, r3); }
	}
	imageStore(light_out, px, light);
	imageStore(mirror_out, px, mirror);
}
