shader_type canvas_item;
uniform sampler2D map_tex : source_color, filter_linear_mipmap, repeat_disable;
uniform vec2 middle;                    // world position in metres
uniform float turn;
uniform float reach = 170.0;            // metres from the middle to the rim
uniform vec2 origin; uniform vec2 extent;
uniform float dim = 0.0;

void fragment() {
	vec2 p = UV * 2.0 - 1.0;
	float r = length(p);
	vec2 w = mat2(vec2(cos(turn), -sin(turn)), vec2(sin(turn), cos(turn))) * p * reach + middle;
	vec2 uv = (w - origin) / extent;
	vec3 c = texture(map_tex, uv).rgb;
	if (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) { c = vec3(0.10, 0.13, 0.12); }
	c = mix(c, c * vec3(0.42, 0.48, 0.55), dim);
	float px = fwidth(r);
	float rim = smoothstep(0.955 - px, 0.955, r);
	c = mix(c, vec3(0.055, 0.075, 0.070), rim);
	COLOR = vec4(c, 1.0 - smoothstep(1.0 - px * 1.5, 1.0, r));
}
