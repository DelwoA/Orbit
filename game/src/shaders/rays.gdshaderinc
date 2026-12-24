// Light and reflections found by the ray tracer (src/rays), in place of the open sky wherever something was in the way.
// rgb holds the light times the part of the view that was blocked, alpha is that part.
global uniform sampler2D ray_light;
global uniform sampler2D ray_mirror;
global uniform float rays;              // 0 when the ray tracer is off

#define TRACED_LIGHT if (rays > 0.0) { \
	vec4 traced_ = texelFetch(ray_light, ivec2(FRAGCOORD.xy), 0); \
	IRRADIANCE = vec4(traced_.rgb / max(traced_.a, 0.001), traced_.a * rays); \
	traced_ = texelFetch(ray_mirror, ivec2(FRAGCOORD.xy), 0); \
	RADIANCE = vec4(traced_.rgb / max(traced_.a, 0.001), traced_.a * rays); \
}
