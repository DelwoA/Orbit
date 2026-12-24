shader_type sky;
render_mode use_half_res_pass;
global uniform float sky_time;
global uniform float night;

uniform sampler2D noise_tex : filter_linear_mipmap, repeat_enable;
uniform vec3 sun_dir = vec3(0.3, 0.7, 0.2);
uniform vec3 moon_dir = vec3(-0.3, 0.7, 0.2);
uniform float cover = 0.45;
uniform float storm = 0.0;
uniform vec3 zenith_color = vec3(0.2, 0.3, 0.5);   // colour straight up, worked out once by atmosphere.gd
uniform sampler2D fair_tex : filter_linear, repeat_enable;
uniform sampler2D overcast_tex : filter_linear, repeat_enable;

const float R0 = 6360.0; const float R1 = 6420.0;
const vec3 RAY = vec3(5.8e-3, 13.5e-3, 33.1e-3);
const float MIE = 9.0e-3;
const vec3 OZONE = vec3(0.65e-3, 1.88e-3, 0.085e-3);        // takes out green and red, which keeps the evening sky blue

float ozone(float h) { return max(0.0, 1.0 - abs(h - 25.0) / 15.0); }

float luma_(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

float exit_length(vec3 p, vec3 d, float r) {
	float b = dot(p, d);
	return -b + sqrt(max(0.0, b * b - dot(p, p) + r * r));
}

vec3 air(vec3 dir, vec3 sun, out vec3 through) {
	dir.y = max(dir.y, 0.004);
	dir = normalize(dir);
	vec3 p = vec3(0.0, R0 + 0.02, 0.0);
	float len = exit_length(p, dir, R1);
	const int N = 14;
	vec3 sum_r = vec3(0.0); vec3 sum_m = vec3(0.0); vec3 sum_s = vec3(0.0);
	float dr = 0.0; float dm = 0.0; float dz = 0.0; float last = 0.0;
	for (int i = 0; i < N; i++) {
		float u = (float(i) + 1.0) / float(N);
		float t = len * u * u;
		float seg = t - last;
		vec3 q = p + dir * (last + seg * 0.5);
		last = t;
		float h = length(q) - R0;
		float hr = exp(-h / 8.0) * seg; float hm = exp(-h / 1.2) * seg;
		dr += hr; dm += hm; dz += ozone(h) * seg;
		float l = exit_length(q, sun, R1) / 4.0;
		float lr = 0.0; float lm = 0.0; float lz = 0.0;
		for (int k = 0; k < 4; k++) {
			float hh = max(0.0, length(q + sun * l * (float(k) + 0.5)) - R0);
			lr += exp(-hh / 8.0) * l; lm += exp(-hh / 1.2) * l; lz += ozone(hh) * l;
		}
		float earth = smoothstep(-0.10, 0.04, dot(normalize(q), sun) + sqrt(max(0.0, h) / 3200.0));
		vec3 a = exp(-(RAY * (dr + lr) + MIE * 1.1 * (dm + lm) + OZONE * (dz + lz))) * earth;
		sum_r += a * hr; sum_m += a * hm;
		// Light that has bounced more than once came the short way through the air above, so it stays blue and lasts after sunset.
		sum_s += exp(-(RAY * (dr + lr * 0.12) + MIE * 1.1 * dm + OZONE * (dz + lz))) * hr * smoothstep(-0.17, 0.10, sun.y);
	}
	through = exp(-(RAY * dr + MIE * 1.1 * dm));
	float mu = dot(dir, sun);
	float pr = 0.0597 * (1.0 + mu * mu);
	float g = 0.78;
	float pm = 0.1194 * ((1.0 - g * g) * (1.0 + mu * mu)) / ((2.0 + g * g) * pow(1.0 + g * g - 2.0 * g * mu, 1.5));
	return (sum_r * RAY * pr + sum_m * MIE * pm) * 20.0 + sum_s * RAY * 0.55;
}

// Photographed clouds: r how bright, g how much sky they hide. The pictures are turned so that their sun and ours stand in the same direction.
vec4 clouds(vec3 dir, vec3 sun, vec3 sunlight, vec3 ambient) {
	if (dir.y < 0.0) { return vec4(0.0); }
	float turn = (atan(dir.x, -dir.z) - atan(sun.x, -sun.z)) / 6.2831853;
	float v = 1.0 - asin(clamp(dir.y, 0.0, 1.0)) / 1.5707963;
	vec2 at = vec2(turn + 0.5 + sky_time * 0.00002, v * 0.998);
	vec4 one = textureLod(fair_tex, at, 0.0);
	vec4 two = textureLod(overcast_tex, vec2(turn + 0.5 - sky_time * 0.00005, v * 0.998), 0.0);
	float closed = clamp((cover - 0.42) / 0.53, 0.0, 1.0);         // 0 fair weather, 1 no blue left
	float gaps = texture(noise_tex, dir.xz / (dir.y + 0.25) * 0.10 + sky_time * 0.0002).b;
	float deck = smoothstep(1.02 - closed * 1.25, 1.42 - closed * 1.25, gaps + 0.15 * two.r);
	float bright = one.r * one.r;
	vec3 lit = ambient * mix(0.55, 1.0, bright) + sunlight * (0.06 + 1.15 * bright) * (1.0 + 0.6 * pow(max(dot(dir, sun), 0.0), 8.0));
	float grey = pow(two.r, 1.4);
	vec3 dull = (ambient * 0.9 + sunlight * 0.20) * mix(0.28, 1.05, grey) * mix(1.0, 0.62, storm);
	float a = mix(one.g, 1.0, deck);
	vec3 c = mix(lit, dull, deck);
	return vec4(c, a * smoothstep(0.0, 0.035, dir.y));
}

void sky() {
	vec3 through;
	vec3 sun = normalize(sun_dir);
	vec3 moon = vec3(0.010, 0.014, 0.022) * night;
	if (AT_HALF_RES_PASS) {                                          // the bare sky is smooth, so half size is enough
		vec3 col = air(EYEDIR, sun, through);
		COLOR = mix(vec3(luma_(col)), col, 1.18);
	} else {
		vec3 t2;
		vec3 base = AT_CUBEMAP_PASS ? air(EYEDIR, sun, through) : HALF_RES_COLOR.rgb;
		vec3 low = exp(-(RAY * 8.0 + MIE * 1.3) / max(sun.y + 0.08, 0.06));
		vec3 sunlight = low * 1.9 * smoothstep(-0.09, 0.05, sun.y);
		vec3 ambient = zenith_color * 1.4 + vec3(luma_(base)) * 0.25 + moon * 0.6 + vec3(0.010, 0.008, 0.006) * night;
		vec4 c = clouds(EYEDIR, sun, sunlight + moon * 1.5, ambient);
		vec3 col = mix(base, vec3(luma_(base)) * 0.8, storm * 0.7);
		if (AT_CUBEMAP_PASS) {
			col = mix(col, c.rgb, c.a) + moon * 0.5;
			float ground = smoothstep(0.02, -0.06, EYEDIR.y);
			col = mix(col, (luma_(zenith_color) * 1.2 + sunlight * max(sun.y, 0.0) * 0.32) * vec3(0.12, 0.13, 0.07) + moon * 0.2, ground);
		} else {
			float disc = smoothstep(0.99992, 0.99997, dot(EYEDIR, sun));
			col += low * disc * 60.0 * (1.0 - storm);
			vec3 m_dir = normalize(moon_dir);
			float m = smoothstep(0.99985, 0.99990, dot(EYEDIR, m_dir));
			col += vec3(0.95, 0.93, 0.85) * m * 0.7 * smoothstep(-0.02, 0.05, EYEDIR.y) * (0.6 + 0.4 * texture(noise_tex, EYEDIR.xy * 9.0).b) * mix(0.25, 1.0, night);
			col += vec3(0.006, 0.009, 0.018) * night * (1.0 + 1.6 * exp(-max(EYEDIR.y, 0.0) * 5.0) * vec3(1.6, 1.1, 0.6));
			vec3 cell = floor(EYEDIR * 190.0);
			float s = fract(sin(dot(cell, vec3(12.9898, 78.233, 37.719))) * 43758.5453);
			vec3 f = fract(EYEDIR * 190.0) - 0.5;
			col += vec3(1.0, 0.95, 0.88) * step(0.9965, s) * smoothstep(0.35, 0.0, length(f)) * night * smoothstep(0.0, 0.3, EYEDIR.y) * 0.35;
			col = mix(col, c.rgb, c.a);
		}
		COLOR = col;
	}
}
