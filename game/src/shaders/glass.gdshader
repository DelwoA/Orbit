shader_type spatial;
render_mode cull_back;
#include "common.gdshaderinc"
#include "rays.gdshaderinc"
// UV metres from the lower left corner, UV2 size of the pane in metres
// COLOR r random number, g kind (0 house window, 0.5 shop open to the street, 1 glass shop front), b height of the floor below the pane / 4

uniform sampler2D noise_tex : filter_linear_mipmap, repeat_enable;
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

// Faded packet colours: mostly cream, brown and red, with some green and blue.
vec3 packet(float h) {
	vec3 c = mix(vec3(0.50, 0.42, 0.30), vec3(0.42, 0.10, 0.07), step(0.30, h));
	c = mix(c, vec3(0.62, 0.60, 0.55), step(0.48, h));
	c = mix(c, vec3(0.10, 0.22, 0.12), step(0.66, h));
	c = mix(c, vec3(0.08, 0.16, 0.30), step(0.77, h));
	return mix(c, vec3(0.62, 0.42, 0.06), step(0.90, h));
}

// The back wall of a shop: packed shelves, clothes on rails, or a painted wall with posters.
vec3 goods(vec2 p, float seed) {
	float kind = hash1(seed * 13.0);
	if (kind < 0.26) {
		float row = floor(p.y / 1.15); float y = fract(p.y / 1.15);
		float x = p.x * 11.0 + sin(p.y * 3.0) * 0.4; float id = floor(x);
		float h = hash2(vec2(id, row + seed * 31.0));
		vec3 c = packet(h) * mix(0.55, 1.0, fract(x)) * mix(0.7, 1.1, y);
		return mix(vec3(0.05), c, step(0.12 + 0.2 * h, y) * step(y, 0.93));
	}
	if (kind < 0.42) {
		vec2 cell = floor(p / vec2(0.75, 0.95)); vec2 q = fract(p / vec2(0.75, 0.95));
		float h = hash2(cell + seed * 7.0);
		float on = step(0.12, q.x) * step(q.x, 0.86) * step(0.14, q.y) * step(q.y, 0.88) * step(0.45, h);
		return mix(vec3(0.42, 0.44, 0.42), mix(packet(fract(h * 7.0)), vec3(0.7), step(0.55, q.y) * 0.5), on);
	}
	float tall_ = mix(0.27, 0.40, hash1(seed * 5.0));
	float shelf = floor(p.y / tall_);
	float y = fract(p.y / tall_);
	float w = mix(0.045, 0.13, hash1(shelf * 3.1 + seed * 17.0));
	float item = floor(p.x / w);
	float x = fract(p.x / w);
	float group = floor(item / mix(2.0, 6.0, hash1(shelf + seed)));
	float h = hash2(vec2(group, shelf * 7.0 + seed * 91.0));
	float tall = mix(0.42, 0.86, hash2(vec2(group, shelf + 5.0))) - 0.05 * hash1(item);
	float body = step(y, tall) * step(0.08, x) * step(x, 0.93) * step(0.06, hash1(item + shelf * 9.0));
	vec3 c = packet(h) * mix(0.65, 1.05, sin(x * 3.1));
	c = mix(c, vec3(0.62, 0.60, 0.54), step(0.35, y / tall) * step(y / tall, 0.6) * step(fract(h * 9.0), 0.55) * 0.8);
	float shade = mix(1.0, 0.35, smoothstep(0.4, 1.0, y));
	vec3 out_ = mix(vec3(0.05, 0.045, 0.04), c, body) * shade;
	return mix(out_, vec3(0.26, 0.20, 0.14), step(0.94, y));
}

void fragment() {
	float seed = COLOR.r;
	bool shop = COLOR.g > 0.25;
	bool pane = COLOR.g < 0.25 || COLOR.g > 0.75;
	vec3 ray = normalize(into);
	ray.z = max(ray.z, 0.02);
	vec3 size = vec3(UV2, shop ? 4.2 + seed * 2.5 : 3.0);
	float below = shop ? 0.0 : COLOR.b * 4.0;          // the room goes on under the sill
	vec3 lo = vec3(shop ? 0.0 : -0.9, -below, 0.0);
	vec3 hi = vec3(size.x + (shop ? 0.0 : 0.9), size.y + (shop ? 0.05 : 0.5), size.z);
	vec3 p = vec3(UV, 0.0);
	vec3 t3 = (mix(lo, hi, step(vec3(0.0), ray)) - p) / (ray + vec3(1e-5) * sign(ray + 1e-6));
	float t = min(t3.x, min(t3.y, t3.z));
	vec3 hit = p + ray * t;
	vec3 wall = 0.45 + 0.35 * cos(TAU_ * (seed * 3.7 + vec3(0.02, 0.10, 0.20)));
	wall = mix(vec3(luma(wall)), wall, 0.45);
	vec3 color;
	if (t == t3.z) { color = shop && hit.y > 0.15 && hit.y < 2.35 ? goods(hit.xy, seed) : wall; }
	else if (t == t3.y) { color = ray.y > 0.0 ? vec3(0.62) : vec3(0.20, 0.13, 0.10); }
	else { color = shop && hit.y < 2.2 ? goods(hit.zy + 3.0, seed + 0.37) : wall * 0.8; }
	// Lamp on the ceiling, daylight falling off from the opening.
	bool tube = shop && t == t3.y && ray.y > 0.0 && abs(fract(hit.x / 2.4) - 0.5) < 0.03 && abs(fract(hit.z / 1.8) - 0.5) < 0.33;
	float on = shop ? 1.0 : step(0.55, hash1(seed * 57.0));
	float lamp = on * mix(shop ? 0.38 : 0.0, shop ? 1.0 : 0.8, night);
	float day = (1.0 - night) * (shop ? 0.55 : 0.22) / (1.0 + hit.z * hit.z * 0.35);
	vec3 warm = mix(vec3(1.0, 0.70, 0.40), vec3(0.86, 0.95, 1.0), step(0.4, hash1(seed * 31.0)));
	vec3 inside = color * (vec3(day) + warm * lamp * (0.55 + 0.45 * smoothstep(0.0, 2.4, hit.y)));
	inside += tube ? warm * mix(1.2, 2.4, night) : vec3(0.0);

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
