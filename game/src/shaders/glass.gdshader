shader_type spatial;
render_mode cull_back;
#include "common.gdshaderinc"
#include "rays.gdshaderinc"
// UV metres from the lower left corner, UV2 size of the pane in metres
// COLOR r random number, g kind (0 house window, 0.5 shop open to the street, 1 glass shop front),
// b for a window the height of the floor below the pane / 4, for a shop the number of its room / 16

uniform sampler2D noise_tex : filter_linear_mipmap, repeat_enable;
uniform sampler2DArray rooms : source_color, filter_linear_mipmap, repeat_disable;     // pictures of furnished shops, alpha is the depth
const vec3 ROOM = vec3(4.4, 2.75, 4.0);                                                // the size of the furnished rooms in metres
const float STAND = 3.2;                                                               // they were taken from this far in front of the opening
const float EYE = 1.5;                                                                 // and from this height
const float LEAN = 0.5;                                                                // 1 shows the room from exactly where the eye is, 0 the picture as it was taken; what the picture does not show smears near 1
varying vec3 world;
varying vec3 into;                      // view ray in wall space: x along, y up, z into the room

void vertex() {
	world = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	TANGENT = along(NORMAL);
	BINORMAL = cross(NORMAL, TANGENT);
	vec3 n = normalize((MODEL_MATRIX * vec4(NORMAL, 0.0)).xyz);
	vec3 t = along(n);
	vec3 ray = world - CAMERA_POSITION_WORLD;
	into = vec3(dot(ray, t), ray.y, -dot(ray, n));
}

// Where a point of the room lies in its picture.
vec2 picture(vec3 p) {
	float s = STAND / (STAND + p.z);
	return vec2((p.x / ROOM.x - 0.5) * s + 0.5, 1.0 - ((p.y - EYE) * s + EYE) / ROOM.y);
}

// Follow the view ray into the room until it meets something. Returns the colour and how far behind the opening it is.
vec4 look_in(vec3 from, vec3 ray, float room, float detail) {
	vec3 edge = mix(vec3(0.0), ROOM, step(vec3(0.0), ray));
	vec3 most = (edge - from) / (ray + vec3(1e-5) * sign(ray + 1e-6));
	float reach = min(most.x, min(most.y, most.z));
	float clear_ = 0.0;
	float hit = reach;
	for (int i = 1; i <= 14; i++) {
		float t = reach * float(i) / 14.0;
		vec3 p = from + ray * t;
		if (p.z >= textureLod(rooms, vec3(picture(p), room), detail).a * ROOM.z) { hit = t; break; }
		clear_ = t;
	}
	for (int i = 0; i < 4; i++) {
		float t = (clear_ + hit) * 0.5;
		vec3 p = from + ray * t;
		if (p.z >= textureLod(rooms, vec3(picture(p), room), detail).a * ROOM.z) { hit = t; } else { clear_ = t; }
	}
	vec3 p = from + ray * hit;
	return vec4(textureLod(rooms, vec3(picture(p), room), detail).rgb, p.z);
}

void fragment() {
	float seed = COLOR.r;
	bool shop = COLOR.g > 0.25;
	bool pane = COLOR.g < 0.25 || COLOR.g > 0.75;
	vec3 ray = normalize(into);
	ray.z = max(ray.z, 0.02);
	vec3 warm = mix(vec3(1.0, 0.70, 0.40), vec3(0.86, 0.95, 1.0), step(0.4, hash1(seed * 31.0)));
	vec3 inside;
	float lamp = 0.0;
	if (shop) {
		// A narrow front shows the middle of the room; a wide one stretches it.
		vec2 fit = min(vec2(1.0), ROOM.xy / UV2);
		vec3 from = vec3(UV * fit + vec2(max(0.0, ROOM.x - UV2.x) * 0.5, 0.0), 0.0);
		vec2 step_ = max(abs(dFdx(UV)), abs(dFdy(UV)));
		float detail = log2(max(1.0, max(step_.x, step_.y) * 349.0));             // 349 dots of the picture to the metre
		vec3 taken = vec3(from.xy - vec2(ROOM.x * 0.5, EYE), STAND);
		vec3 way = mix(taken / STAND, ray * vec3(fit, 1.0) / ray.z, LEAN);
		vec4 seen = look_in(from, normalize(way), floor(COLOR.b * 16.0), max(0.0, detail - 0.6));
		// By day a shop is much darker than the street, and only the first metre gets light from outside.
		inside = seen.rgb * mix(0.34 + 0.55 / (1.0 + seen.a * seen.a * 1.6), 0.45, night);
	} else {
		vec3 lo = vec3(-0.9, -COLOR.b * 4.0, 0.0);                                // the room goes on under the sill
		vec3 hi = vec3(UV2 + vec2(0.9, 0.5), 3.0);
		vec3 p = vec3(UV, 0.0);
		vec3 t3 = (mix(lo, hi, step(vec3(0.0), ray)) - p) / (ray + vec3(1e-5) * sign(ray + 1e-6));
		float t = min(t3.x, min(t3.y, t3.z));
		vec3 hit = p + ray * t;
		vec3 wall = 0.45 + 0.35 * cos(TAU_ * (seed * 3.7 + vec3(0.02, 0.10, 0.20)));
		wall = mix(vec3(luma(wall)), wall, 0.45);
		vec3 color = t == t3.z ? wall : (t == t3.y ? (ray.y > 0.0 ? vec3(0.62) : vec3(0.20, 0.13, 0.10)) : wall * 0.8);
		lamp = step(0.55, hash1(seed * 57.0)) * 0.8 * night;
		float day = (1.0 - night) * 0.22 / (1.0 + hit.z * hit.z * 0.35);
		inside = color * (vec3(day) + warm * lamp * (0.55 + 0.45 * smoothstep(0.0, 2.4, hit.y)));
	}

	float curtain = 0.0;
	if (!shop) {
		float half_ = abs(UV.x / UV2.x - 0.5) * 2.0;
		float open_ = mix(0.15, 1.05, hash1(seed * 23.0));
		curtain = step(open_, half_);
		float fold = 0.72 + 0.28 * sin(UV.x * 46.0 + sin(UV.y * 2.0));
		vec3 cloth = 0.55 + 0.35 * cos(TAU_ * (hash1(seed * 71.0) + vec3(0.0, 0.12, 0.25)));
		inside = mix(inside, cloth * fold * ((1.0 - night) * 0.30 + warm * lamp * 0.55), curtain * 0.96);
	}
	ALBEDO = vec3(0.015);
	EMISSION = inside;
	ROUGHNESS = pane ? 0.06 : 0.9;
	SPECULAR = pane ? 0.6 : 0.0;
	if (pane) {
		vec2 wave = texture(noise_tex, UV * 0.21 + seed).rg - 0.5;
		NORMAL_MAP = vec3(0.5 + wave * 0.018, 1.0);
	}
	TRACED_LIGHT
}
