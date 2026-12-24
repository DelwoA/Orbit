shader_type spatial;
render_mode cull_back;
#include "common.gdshaderinc"
#include "rays.gdshaderinc"
// UV metres on the face. UV2.x texture layer, plus 32 for every 10 cm of height of the edge that rain runs down from (0: none).
// UV2.y how fully the tint replaces the texture colour (+2: draw far windows). COLOR rgb tint, a dirt.

uniform sampler2D noise_tex : filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2DArray color_tex : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2DArray nra_tex : filter_linear_mipmap_anisotropic, repeat_enable;
uniform vec4 layer_info[16];            // rgb average colour of the texture (linear), a metres per repeat

varying vec3 world;
varying flat vec4 info;
varying flat float layer;
varying flat float own;
varying flat float top;                 // height of the edge above, where the black streaks start
varying flat float seed;
varying flat float windows;

const float MOSS = 2.0;                 // the photograph of a stained wall

void vertex() {
	world = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	layer = mod(UV2.x + 0.25, 32.0) - 0.25;
	top = floor((UV2.x + 0.25) / 32.0) * 0.1;
	windows = step(1.5, UV2.y);
	own = UV2.y - 2.0 * windows;
	info = layer_info[int(layer + 0.5)];
	seed = fract(COLOR.r * 7.31 + COLOR.g * 3.17 + COLOR.b * 5.77);
	TANGENT = along(NORMAL);
	BINORMAL = cross(NORMAL, TANGENT);
	COLOR.rgb = pow(COLOR.rgb, vec3(2.2));
}

void fragment() {
	vec3 uv = vec3(UV.x / info.a, -UV.y / info.a, layer);
	vec3 tex = texture(color_tex, uv).rgb;
	vec4 nra = texture(nra_tex, uv);
	vec3 plain = COLOR.rgb * mix(1.0, luma(tex) / luma(info.rgb), 0.38);
	vec3 color = mix(tex * COLOR.rgb, plain, clamp(own, 0.0, 1.0));
	float rough = nra.b;
	vec4 mid = texture(noise_tex, UV * vec2(0.19, 0.17) + seed);
	vec4 fine = texture(noise_tex, UV * 1.3 + seed);
	color *= mix(0.93, 1.05, mid.b) * mix(0.97, 1.03, fine.g);        // paint fades unevenly

	// The monsoon: black algae running down from every edge, red splash at the foot, moss where water sits, paint coming off.
	vec3 up = (INV_VIEW_MATRIX * vec4(NORMAL, 0.0)).xyz;
	float dirt = COLOR.a;
	float wall = 1.0 - smoothstep(0.3, 0.7, abs(up.y));
	vec3 moss = texture(color_tex, vec3(UV.x / 2.9 + seed, -UV.y / 3.7 + seed, MOSS)).rgb;
	float stain = smoothstep(0.95, 0.30, luma(moss) / luma(layer_info[2].rgb));
	float plaster = step(layer, 5.5);                                 // tiles and metal sheets do not lose their paint like this
	float under = top - UV.y;
	float drips = texture(noise_tex, vec2(UV.x * 0.71 + seed, UV.y * 0.012)).r;
	float reach = (0.10 + 2.3 * dirt * dirt) * (0.25 + 1.4 * texture(noise_tex, vec2(UV.x * 0.061 + seed, 0.37)).g) * (0.55 + 0.9 * drips);
	float run = step(0.05, top) * step(-0.02, under) * (1.0 - smoothstep(0.0, reach, under));
	float black = wall * mix(0.35, 1.0, plaster) * clamp(run * run * (0.55 + stain) + dirt * stain * smoothstep(0.40, 0.75, mid.g) * 0.40, 0.0, 1.0);
	float old = step(0.62, fract(seed * 37.0));                       // neither does every wall
	float peel = wall * plaster * old * step(0.4, own) * smoothstep(0.86, 0.88, mid.g * 0.55 + fine.g * 0.24 + dirt * 0.30);
	color = mix(color, vec3(0.27, 0.25, 0.22) * (0.75 + 0.5 * fine.g), peel * 0.85);
	color = mix(color, vec3(0.020, 0.022, 0.018), black * (0.55 + 0.35 * dirt));
	float foot = dirt * wall * smoothstep(0.70, 0.0, UV.y + (mid.g - 0.5) * 0.7 + (fine.g - 0.5) * 0.2);
	color = mix(color, color * vec3(0.60, 0.43, 0.31), foot * 0.75);
	float algae = dirt * smoothstep(0.55, 0.95, up.y) * smoothstep(0.35, 0.75, texture(noise_tex, world.xz * 0.13).g);
	color = mix(color, vec3(0.030, 0.034, 0.026), algae * 0.6);
	rough = mix(rough, 0.95, max(black, max(foot, peel)));

	if (windows > 0.5) {
		vec2 cell = vec2(3.1, 3.2);
		vec2 q = fract(UV / cell); vec2 id = floor(UV / cell);
		float inside = step(0.27, q.x) * step(q.x, 0.73) * step(0.30, q.y) * step(q.y, 0.74) * step(0.0, UV.y);
		float cross_ = max(step(abs(q.x - 0.5), 0.012), step(abs(q.y - 0.52), 0.010));
		color = mix(color, mix(vec3(0.030, 0.036, 0.040), vec3(0.24, 0.20, 0.15), cross_), inside);
		rough = mix(rough, 0.18, inside * (1.0 - cross_));
		float lit = step(0.62, hash2(id + seed * 91.0));
		EMISSION = vec3(1.0, 0.74, 0.42) * inside * lit * night * 0.9;
	}
	float damp = wet * clamp(up.y * 1.4 + 0.15, 0.0, 1.0);
	color *= mix(1.0, 0.62, damp);
	rough = mix(rough, 0.28, damp * 0.8);

	ALBEDO = color;
	ROUGHNESS = rough;
	METALLIC = 0.0;
	SPECULAR = 0.4;
	AO = nra.a;
	NORMAL_MAP = unpack_normal(nra.xy, 1.0);
	TRACED_LIGHT
}
