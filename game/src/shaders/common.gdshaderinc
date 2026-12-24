global uniform vec3 eye;
global uniform float wet;
global uniform float night;
global uniform float wind;
global uniform float tick;              // changes every frame

const float TAU_ = 6.2831853;

float hash1(float n) { return fract(sin(n * 12.9898) * 43758.5453); }
float hash2(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }

// Screen pattern for dissolving between detail levels. It moves every frame so the temporal filter smooths it out.
float dither(vec2 p) { return fract(52.9829189 * fract(dot(p + tick * 5.588238, vec2(0.06711056, 0.00583715)))); }

float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

// Tangent for flat faces: along the wall, or along the eaves of a roof.
vec3 along(vec3 n) { return abs(n.y) > 0.999 ? vec3(1.0, 0.0, 0.0) : normalize(vec3(n.z, 0.0, -n.x)); }

vec3 unpack_normal(vec2 xy, float depth) {
	vec2 n = (xy * 2.0 - 1.0) * depth;
	return vec3(n * 0.5 + 0.5, 1.0);
}
