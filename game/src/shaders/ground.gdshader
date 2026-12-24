shader_type spatial;
render_mode cull_back, depth_draw_opaque;
#include "common.gdshaderinc"
#include "rays.gdshaderinc"

uniform sampler2D height_tex : filter_nearest, repeat_disable;
uniform sampler2D ctrl_tex : filter_linear_mipmap, repeat_disable;
uniform sampler2D soil_tex : filter_linear, repeat_disable;
uniform sampler2D broad_height : filter_linear, repeat_disable;
uniform sampler2D noise_tex : filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2DArray color_tex : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2DArray nra_tex : filter_linear_mipmap_anisotropic, repeat_enable;
uniform vec2 world_origin;              // north west corner of the whole map
uniform vec2 world_size;

const int ASPHALT = 0; const int ASPHALT_OLD = 1; const int CONCRETE = 2; const int LATERITE = 3; const int GRASS = 4;
const int LEAFY = 5; const int MUD_LEAVES = 6; const int MUD = 7; const int DIRTY = 8; const int PAVERS = 9; const int LITTER = 10;

varying vec3 world;
varying vec2 at;

float ground_height(ivec2 p) { return texelFetch(height_tex, clamp(p, ivec2(0), ivec2(64)), 0).r; }

void vertex() {
	at = VERTEX.xz / 256.0;
	ivec2 p = ivec2(VERTEX.xz / 4.0 + 0.5);
	VERTEX.y = ground_height(p);
	world = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	vec3 fine = vec3(ground_height(p - ivec2(1, 0)) - ground_height(p + ivec2(1, 0)), 8.0, ground_height(p - ivec2(0, 1)) - ground_height(p + ivec2(0, 1)));
	// Next to the border the neighbour chunk is unknown, so slide to a normal every chunk agrees on.
	vec2 uv = (world.xz - world_origin) / world_size;
	vec2 px = 16.0 / world_size;
	vec3 broad = vec3(texture(broad_height, uv - vec2(px.x, 0)).r - texture(broad_height, uv + vec2(px.x, 0)).r, 32.0,
			texture(broad_height, uv - vec2(0, px.y)).r - texture(broad_height, uv + vec2(0, px.y)).r);
	vec2 edge = min(at, 1.0 - at) * 64.0;
	NORMAL = normalize(mix(normalize(broad), normalize(fine), clamp(min(edge.x, edge.y) - 0.5, 0.0, 1.0)));
}

// Two copies at different scales and offsets hide the repeat. tint.a: how much of the texture's own hue is dropped first.
void add(inout vec3 sum_color, inout vec4 sum_nra, inout float sum_w, int layer, float size, float w, float swap, vec4 tint) {
	if (w < 0.02) { return; }
	vec2 a = world.xz / size;
	if (distance(world, eye) > 70.0) {                       // the repeat cannot be seen from here
		vec3 one = texture(color_tex, vec3(a, float(layer))).rgb;
		sum_color += mix(one, vec3(luma(one)), tint.a) * tint.rgb * w;
		sum_nra += vec4(0.5, 0.5, 0.8, 0.9) * w;
		sum_w += w;
		return;
	}
	vec2 b = mat2(vec2(0.8, 0.6), vec2(-0.6, 0.8)) * world.xz / (size * 1.37) + 0.37;
	vec3 ca = texture(color_tex, vec3(a, float(layer))).rgb;
	vec3 cb = texture(color_tex, vec3(b, float(layer))).rgb;
	vec4 na = texture(nra_tex, vec3(a, float(layer)));
	vec4 nb = texture(nra_tex, vec3(b, float(layer)));
	nb.xy = (transpose(mat2(vec2(0.8, 0.6), vec2(-0.6, 0.8))) * (nb.xy - 0.5)) + 0.5;
	float k = smoothstep(0.38, 0.62, swap + (luma(cb) - luma(ca)) * 0.5);
	vec3 c = mix(ca, cb, k);
	sum_color += mix(c, vec3(luma(c)), tint.a) * tint.rgb * w;
	sum_nra += mix(na, nb, k) * w;
	sum_w += w;
}

void fragment() {
	vec4 ctrl = texture(ctrl_tex, at);
	float surface = texelFetch(ctrl_tex, clamp(ivec2(at * vec2(textureSize(ctrl_tex, 0))), ivec2(0), textureSize(ctrl_tex, 0) - 1), 0).g * 255.0;
	vec3 soil = texture(soil_tex, at).rgb;
	vec4 fine = texture(noise_tex, world.xz / 6.3);
	vec4 mid = texture(noise_tex, world.xz / 41.0);
	vec4 wide = texture(noise_tex, world.xz / 310.0 + 0.31);
	float far = length(world - eye);

	float road = (ctrl.r * 255.0 - 128.0) * 4.0 / 127.0;
	float yard = (ctrl.b * 255.0 - 128.0) * 4.0 / 127.0;
	float ragged = (fine.g - 0.5) * 0.42 + (mid.r - 0.5) * 0.30;
	float gravel = step(150.0, surface);
	float concrete = step(50.0, surface) * (1.0 - gravel);
	float on_road = smoothstep(-0.10, 0.10, road + ragged * mix(0.55, 1.7, gravel) - 0.05);
	float on_yard = smoothstep(-0.10, 0.10, yard + ragged * 0.35) * (1.0 - on_road);
	float bare = (1.0 - on_road) * (1.0 - on_yard);

	vec3 sum_color = vec3(0.0); vec4 sum_nra = vec4(0.0); float sum_w = 0.0;
	float swap = mid.g;
	// Roads: new and old asphalt in long stretches, sand gathering along the edges.
	float old = smoothstep(0.47, 0.53, texture(noise_tex, world.xz / 1500.0 + 0.13).g + (mid.b - 0.5) * 0.03);
	float sand = on_road * (1.0 - gravel) * smoothstep(0.75, 0.0, road + (fine.r - 0.5) * 0.7) * smoothstep(0.25, 0.8, mid.g) * 0.75;
	float tar = on_road * (1.0 - gravel) * (1.0 - concrete) * (1.0 - sand);
	add(sum_color, sum_nra, sum_w, ASPHALT, 4.6, tar * (1.0 - old), swap, vec4(0.80, 0.80, 0.82, 0.3));
	add(sum_color, sum_nra, sum_w, ASPHALT_OLD, 4.2, tar * old, swap, vec4(0.72, 0.72, 0.73, 0.5));
	add(sum_color, sum_nra, sum_w, CONCRETE, 3.4, on_road * concrete * (1.0 - sand), swap, vec4(0.92, 0.90, 0.86, 0.0));
	add(sum_color, sum_nra, sum_w, LATERITE, 2.6, on_road * gravel, swap, vec4(1.12, 0.98, 0.84, 0.50));
	// House yards: swept concrete, interlock pavers or packed earth, one kind per plot sized area.
	float plot = texture(noise_tex, floor(world.xz / 22.0) * 0.173).r;
	float pav = step(0.72, plot); float earth = step(plot, 0.24);
	add(sum_color, sum_nra, sum_w, DIRTY, 3.6, on_yard * (1.0 - pav) * (1.0 - earth), swap, vec4(0.95, 0.92, 0.88, 0.0));
	add(sum_color, sum_nra, sum_w, PAVERS, 2.2, on_yard * pav, 0.0, vec4(0.95, 0.88, 0.84, 0.0));
	add(sum_color, sum_nra, sum_w, LATERITE, 3.1, on_yard * earth, swap, vec4(1.06, 0.96, 0.84, 0.80));
	// Open ground: grass, worn to red soil beside roads, leaf litter under trees, mud in the paddies.
	float verge = smoothstep(-1.9, -0.2, road + (mid.r - 0.5) * 2.4) * (1.0 - soil.g);
	float dirt = clamp(max(verge * 0.9, soil.b * 0.9) + (mid.g - 0.62) * 0.9, 0.0, 1.0);
	dirt = smoothstep(0.25, 0.75, dirt + (fine.g - 0.5) * 0.5);
	float shade_ = smoothstep(0.35, 0.95, soil.r + (mid.b - 0.5) * 0.5) * (1.0 - soil.g);
	float paddy = smoothstep(0.35, 0.65, soil.g);
	vec3 green = mix(vec3(0.60, 0.84, 0.28), vec3(0.42, 0.68, 0.22), wide.r) * mix(0.85, 1.15, mid.b);
	float open = bare * (1.0 - dirt);
	add(sum_color, sum_nra, sum_w, LATERITE, 2.4, bare * dirt * (1.0 - shade_ * 0.6), swap, vec4(1.04, 0.92, 0.74, 0.70));
	add(sum_color, sum_nra, sum_w, GRASS, 2.3, open * (1.0 - shade_) * (1.0 - paddy) * (1.0 - smoothstep(0.45, 0.7, mid.r)), swap, vec4(green, 0.72));
	add(sum_color, sum_nra, sum_w, LEAFY, 2.7, open * (1.0 - shade_ * 0.6) * (1.0 - paddy) * smoothstep(0.45, 0.7, mid.r), swap, vec4(green, 0.60));
	add(sum_color, sum_nra, sum_w, MUD_LEAVES, 2.4, bare * shade_ * (1.0 - fine.b * 0.4), swap, vec4(0.72, 0.78, 0.52, 0.4));
	add(sum_color, sum_nra, sum_w, LITTER, 2.1, bare * shade_ * fine.b * 0.4, swap, vec4(0.85, 0.82, 0.70, 0.2));
	add(sum_color, sum_nra, sum_w, MUD, 3.2, open * paddy * 0.45, swap, vec4(0.62, 0.62, 0.50, 0.3));
	add(sum_color, sum_nra, sum_w, GRASS, 1.7, open * paddy * 0.55, swap, vec4(0.72, 1.35, 0.26, 0.85));
	add(sum_color, sum_nra, sum_w, LATERITE, 2.0, sand, swap, vec4(1.02, 0.96, 0.86, 0.85));

	vec3 color = sum_color / max(sum_w, 0.001);
	vec4 nra = sum_nra / max(sum_w, 0.001);
	color *= mix(0.80, 1.16, wide.b) * mix(0.90, 1.08, mid.r);
	// Dark patches where the road was repaired, and oil stains.
	float patch_ = tar * smoothstep(0.70, 0.74, texture(noise_tex, world.xz / 97.0 + 0.6).a + (fine.r - 0.5) * 0.06);
	color *= 1.0 - patch_ * 0.38;
	color *= 1.0 - tar * smoothstep(0.80, 0.95, mid.a) * 0.25;

	// Rain: everything darkens, then water stands in the dips of hard ground.
	float hard = clamp(on_road * (1.0 - gravel * 0.5) + on_yard * 0.8, 0.0, 1.0);
	float dip = smoothstep(0.50, 0.70, mid.b * 0.65 + wide.a * 0.2 + fine.g * 0.22 + (1.0 - smoothstep(0.0, 1.2, road)) * on_road * 0.10);
	float pool = smoothstep(0.45, 0.95, wet) * dip * mix(0.55, 1.0, hard);
	pool = max(pool, paddy * open * smoothstep(0.56, 0.72, mid.g) * 0.85);
	float damp = wet * mix(0.7, 1.0, hard);
	color *= mix(1.0, 0.52, damp * 0.85);
	color = mix(color, color * 0.55, pool);
	float rough = mix(nra.b, 0.34, damp * 0.75);
	rough = mix(rough, 0.035, pool);

	ALBEDO = color;
	ROUGHNESS = clamp(rough, 0.03, 1.0);
	SPECULAR = mix(0.35, 0.5, max(damp, pool));
	AO = mix(1.0, nra.a, 0.8) * mix(1.0, 0.72, shade_ * bare);
	TANGENT = normalize((VIEW_MATRIX * vec4(1.0, 0.0, 0.0, 0.0)).xyz);
	BINORMAL = normalize((VIEW_MATRIX * vec4(0.0, 0.0, -1.0, 0.0)).xyz);
	float depth = mix(1.0, 0.25, smoothstep(15.0, 120.0, far)) * (1.0 - pool);
	NORMAL_MAP = unpack_normal(vec2(nra.x, nra.y), depth * 1.15);
	TRACED_LIGHT
}
