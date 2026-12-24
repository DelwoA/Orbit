shader_type sky;
render_mode use_half_res_pass;
global uniform float sky_time;
global uniform float night;

uniform sampler2D noise_tex : filter_linear_mipmap, repeat_enable;
uniform vec3 sun_dir = vec3(0.3, 0.7, 0.2);
uniform vec3 moon_dir = vec3(-0.3, 0.7, 0.2);
uniform float cover = 0.45;
uniform float storm = 0.0;
uniform float refresh = 0.0;            // changed now and then so the reflections catch up
uniform float energy = 1.0;

const float R0 = 6360.0; const float R1 = 6420.0;
const vec3 RAY = vec3(5.8e-3, 13.5e-3, 33.1e-3);
const float MIE = 9.0e-3;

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
	vec3 sum_r = vec3(0.0); vec3 sum_m = vec3(0.0);
	float dr = 0.0; float dm = 0.0; float last = 0.0;
	for (int i = 0; i < N; i++) {
		float u = (float(i) + 1.0) / float(N);
		float t = len * u * u;
		float seg = t - last;
		vec3 q = p + dir * (last + seg * 0.5);
		last = t;
		float h = length(q) - R0;
		float hr = exp(-h / 8.0) * seg; float hm = exp(-h / 1.2) * seg;
		dr += hr; dm += hm;
		float l = exit_length(q, sun, R1) / 4.0;
		float lr = 0.0; float lm = 0.0;
		for (int k = 0; k < 4; k++) {
			float hh = max(0.0, length(q + sun * l * (float(k) + 0.5)) - R0);
			lr += exp(-hh / 8.0) * l; lm += exp(-hh / 1.2) * l;
		}
		float earth = smoothstep(-0.10, 0.04, dot(normalize(q), sun) + sqrt(max(0.0, h) / 3200.0));
		vec3 a = exp(-(RAY * (dr + lr) + MIE * 1.1 * (dm + lm))) * earth;
		sum_r += a * hr; sum_m += a * hm;
	}
	through = exp(-(RAY * dr + MIE * 1.1 * dm));
	float mu = dot(dir, sun);
	float pr = 0.0597 * (1.0 + mu * mu);
	float g = 0.78;
	float pm = 0.1194 * ((1.0 - g * g) * (1.0 + mu * mu)) / ((2.0 + g * g) * pow(1.0 + g * g - 2.0 * g * mu, 1.5));
	// The extra term stands in for light that has bounced more than once.
	return (sum_r * RAY * pr + sum_m * MIE * pm) * 20.0 + sum_r * RAY * 0.55;
}

float cloud_shape(vec2 p) {
	vec2 q = p * 0.055 + vec2(sky_time * 0.00065, sky_time * 0.0003);
	float big = texture(noise_tex, q * 0.6).b;
	float mid = texture(noise_tex, q * 2.3 + 0.3).b;
	float small = texture(noise_tex, q * 8.0 - sky_time * 0.0004).g;
	float v = big * 0.62 + mid * 0.27 + small * 0.11;
	return smoothstep(1.0 - cover, 1.0 - cover + mix(0.26, 0.5, storm), v);
}

vec4 clouds(vec3 dir, vec3 sun, vec3 sunlight, vec3 ambient) {
	if (dir.y < 0.015) { return vec4(0.0); }
	vec2 p = dir.xz / (dir.y + 0.10) * 1.7;
	float d = cloud_shape(p);
	if (d <= 0.002) { return vec4(0.0); }
	vec2 step_ = sun.xz / (abs(sun.y) + 0.35) * 0.16;
	float block = cloud_shape(p + step_) * 0.6 + cloud_shape(p + step_ * 2.2) * 0.5 + d * 0.35;
	float light = exp(-block * mix(1.7, 3.0, storm));
	float edge = pow(max(0.0, dot(dir, sun)), 10.0) * (1.0 - d) * 1.6;
	vec3 c = sunlight * (light * 0.95 + edge * 0.6) + ambient * mix(1.05, 0.62, d * 0.8);
	c *= mix(1.0, 0.34, storm * smoothstep(0.1, 0.9, d));
	float a = (1.0 - exp(-d * 5.0)) * smoothstep(0.015, 0.16, dir.y);
	return vec4(c, a);
}

void sky() {
	vec3 through;
	vec3 sun = normalize(sun_dir);
	if (AT_HALF_RES_PASS || AT_CUBEMAP_PASS) {
		vec3 base = air(EYEDIR, sun, through);
		vec3 t2;
		vec3 zenith = air(vec3(0.0, 1.0, 0.0), sun, t2);
		vec3 low = exp(-(RAY * 8.0 + MIE * 1.3) / max(sun.y + 0.08, 0.06));
		vec3 sunlight = low * 1.9 * smoothstep(-0.09, 0.05, sun.y);
		vec3 moon = vec3(0.010, 0.014, 0.022) * night;
		vec3 ambient = zenith * 1.4 + vec3(luma_(base)) * 0.25 + moon * 0.6 + vec3(0.010, 0.008, 0.006) * night;
		vec4 c = clouds(EYEDIR, sun, sunlight + moon * 1.5, ambient);
		if (AT_CUBEMAP_PASS) {
			vec3 overcast = vec3(luma_(zenith) * 1.1 + 0.02 * (1.0 - night));
			vec3 col = mix(mix(base, overcast, storm * 0.7), c.rgb, c.a) + moon * 0.5;
			float ground = smoothstep(0.02, -0.06, EYEDIR.y);
			col = mix(col, (luma_(zenith) * 1.2 + sunlight * max(sun.y, 0.0) * 0.32) * vec3(0.12, 0.13, 0.07) + moon * 0.2, ground);
			COLOR = col * energy;
		} else {
			COLOR = c.rgb * energy;
			ALPHA = c.a;
		}
	} else {
		vec3 col = air(EYEDIR, sun, through);
		col = mix(col, vec3(luma_(col)) * 0.8, storm * 0.7);
		float disc = smoothstep(0.99992, 0.99997, dot(EYEDIR, sun));
		col += through * disc * 60.0 * (1.0 - storm);
		vec3 moon = normalize(moon_dir);
		float m = smoothstep(0.99985, 0.99990, dot(EYEDIR, moon));
		col += vec3(0.95, 0.93, 0.85) * m * 0.7 * smoothstep(-0.02, 0.05, EYEDIR.y) * (0.6 + 0.4 * texture(noise_tex, EYEDIR.xy * 9.0).b) * mix(0.25, 1.0, night);
		col += vec3(0.006, 0.009, 0.018) * night * (1.0 + 1.6 * exp(-max(EYEDIR.y, 0.0) * 5.0) * vec3(1.6, 1.1, 0.6));
		vec3 cell = floor(EYEDIR * 190.0);
		float s = fract(sin(dot(cell, vec3(12.9898, 78.233, 37.719))) * 43758.5453);
		vec3 f = fract(EYEDIR * 190.0) - 0.5;
		col += vec3(1.0, 0.95, 0.88) * step(0.9965, s) * smoothstep(0.35, 0.0, length(f)) * night * smoothstep(0.0, 0.3, EYEDIR.y) * 0.35;
		COLOR = mix(col * energy, HALF_RES_COLOR.rgb, HALF_RES_COLOR.a);
	}
}
