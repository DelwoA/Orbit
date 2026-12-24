shader_type spatial;
render_mode cull_back;
#include "common.gdshaderinc"
// UV metres on the face, UV2.x texture layer, UV2.y how fully the tint replaces the texture colour (+2: draw far windows)
// COLOR rgb tint, a dirt

uniform sampler2D noise_tex : filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2DArray color_tex : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2DArray nra_tex : filter_linear_mipmap_anisotropic, repeat_enable;
uniform vec4 layer_info[16];            // rgb average colour of the texture (linear), a metres per repeat

varying vec3 world;
varying flat vec4 info;
varying flat vec2 code;

void vertex() {
	world = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	code = UV2;
	info = layer_info[int(UV2.x + 0.5)];
	TANGENT = along(NORMAL);
	BINORMAL = cross(NORMAL, TANGENT);
	COLOR.rgb = pow(COLOR.rgb, vec3(2.2));
}

void fragment() {
	vec3 uv = vec3(UV.x / info.a, -UV.y / info.a, code.x);
	vec3 tex = texture(color_tex, uv).rgb;
	vec4 nra = texture(nra_tex, uv);
	bool windows = code.y > 1.5;
	float own = fract(code.y * 0.5) * 2.0;
	vec3 plain = COLOR.rgb * mix(1.0, luma(tex) / luma(info.rgb), 0.55);
	vec3 color = mix(tex * COLOR.rgb, plain, clamp(own, 0.0, 1.0));
	float rough = nra.b;
	vec4 broad = texture(noise_tex, vec2(UV.x * 0.11, UV.y * 0.13) + code.x * 0.17);
	color *= mix(0.88, 1.08, broad.b);

	// Monsoon dirt: dark streaks running down, red splash at the foot, black algae where water sits.
	vec3 up = (INV_VIEW_MATRIX * vec4(NORMAL, 0.0)).xyz;
	float dirt = COLOR.a;
	float runs = texture(noise_tex, vec2(UV.x * 0.42 + code.x * 0.3, UV.y * 0.016)).r;
	float fine_ = texture(noise_tex, vec2(UV.x * 1.9, UV.y * 0.05 + 0.4)).g;
	float where_ = texture(noise_tex, vec2(UV.x * 0.05, UV.y * 0.02) + 0.7).b;
	float wall = 1.0 - smoothstep(0.3, 0.7, abs(up.y));
	float grime = dirt * wall * smoothstep(0.45, 1.0, runs * 0.55 + fine_ * 0.25 + where_ * 0.45) * mix(0.55, 1.0, broad.r);
	color = mix(color, color * vec3(0.36, 0.35, 0.31), grime * 0.8);
	float foot = dirt * wall * smoothstep(0.75, 0.0, UV.y + (broad.g - 0.5) * 0.7);
	color = mix(color, color * vec3(0.62, 0.44, 0.31), foot * 0.75);
	float algae = dirt * smoothstep(0.55, 0.95, up.y) * smoothstep(0.35, 0.75, texture(noise_tex, world.xz * 0.13).g);
	color = mix(color, vec3(0.030, 0.034, 0.026), algae * 0.6);
	rough = mix(rough, 0.95, max(grime, foot));

	if (windows) {
		vec2 cell = vec2(3.1, 3.2);
		vec2 q = fract(UV / cell); vec2 id = floor(UV / cell);
		float inside = step(0.27, q.x) * step(q.x, 0.73) * step(0.30, q.y) * step(q.y, 0.74) * step(0.0, UV.y);
		float cross_ = max(step(abs(q.x - 0.5), 0.012), step(abs(q.y - 0.52), 0.010));
		color = mix(color, mix(vec3(0.030, 0.036, 0.040), vec3(0.24, 0.20, 0.15), cross_), inside);
		rough = mix(rough, 0.18, inside * (1.0 - cross_));
		float lit = step(0.62, hash2(id + floor(world.xz / 40.0)));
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
}
