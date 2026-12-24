shader_type spatial;
render_mode cull_back;
// The three lenses of a traffic light. COLOR.r which lens (0 red, 0.5 amber, 1 green), g the turn, b the seconds the junction is ahead / 60.
// The times are the same as in Roads.light.

global uniform float light_clock;
global uniform float night;

void fragment() {
	float t = mod(light_clock + COLOR.b * 60.0 - 30.0 * step(0.5, COLOR.g), 60.0);
	float shows = t < 24.0 ? 1.0 : (t < 27.0 ? 0.5 : 0.0);
	bool lit = abs(shows - COLOR.r) < 0.2;
	vec3 tone = COLOR.r < 0.25 ? vec3(1.0, 0.03, 0.02) : (COLOR.r < 0.75 ? vec3(1.0, 0.42, 0.01) : vec3(0.02, 1.0, 0.42));
	float r = length(UV - 0.5) * 2.0;
	if (r > 1.0) { discard; }
	vec2 dots = abs(fract(UV * 11.0) - 0.5);                              // rows of diodes
	ALBEDO = tone * 0.05 + 0.02;
	ROUGHNESS = 0.7;
	SPECULAR = 0.15;
	EMISSION = lit ? tone * mix(6.0, 3.0, night) * smoothstep(0.62, 0.2, length(dots)) * smoothstep(1.0, 0.9, r) : vec3(0.0);
}
