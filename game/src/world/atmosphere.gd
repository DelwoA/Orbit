class_name Atmosphere
extends Node3D
## Sun, moon, sky, clouds, haze and rain. `hour` runs from 0 to 24.

enum Weather { CLEAR, CLOUDY, RAIN }

const LATITUDE := deg_to_rad(6.8)
const DECLINATION := deg_to_rad(-23.4)                           # late December
# Measured from the sky itself by tests/sky_light.gd: sine of the sun's height, then the light when clear, cloudy and raining.
const SKY := [[-0.30, Vector3(0.0105, 0.0135, 0.0199), Vector3(0.0130, 0.0161, 0.0230), Vector3(0.0122, 0.0148, 0.0207)],
	[-0.17, Vector3(0.0107, 0.0137, 0.0203), Vector3(0.0132, 0.0164, 0.0237), Vector3(0.0123, 0.0151, 0.0215)],
	[-0.10, Vector3(0.0122, 0.0130, 0.0214), Vector3(0.0150, 0.0165, 0.0291), Vector3(0.0133, 0.0153, 0.0282)],
	[-0.05, Vector3(0.0508, 0.0349, 0.0401), Vector3(0.0528, 0.0375, 0.0502), Vector3(0.0310, 0.0251, 0.0424)],
	[0.00, Vector3(0.1837, 0.1274, 0.1364), Vector3(0.1809, 0.1296, 0.1411), Vector3(0.0903, 0.0740, 0.0909)],
	[0.05, Vector3(0.3330, 0.2812, 0.2832), Vector3(0.3228, 0.2727, 0.2720), Vector3(0.1545, 0.1385, 0.1495)],
	[0.10, Vector3(0.3884, 0.3770, 0.4080), Vector3(0.3745, 0.3579, 0.3799), Vector3(0.1782, 0.1737, 0.1926)],
	[0.20, Vector3(0.4399, 0.4810, 0.5674), Vector3(0.4258, 0.4529, 0.5200), Vector3(0.2014, 0.2120, 0.2462)],
	[0.35, Vector3(0.4736, 0.5562, 0.7036), Vector3(0.4648, 0.5278, 0.6489), Vector3(0.2181, 0.2430, 0.2993)],
	[0.55, Vector3(0.4976, 0.6104, 0.8110), Vector3(0.4954, 0.5869, 0.7598), Vector3(0.2323, 0.2708, 0.3535)],
	[0.86, Vector3(0.5293, 0.6704, 0.9302), Vector3(0.5200, 0.6455, 0.8877), Vector3(0.2517, 0.3105, 0.4358)]]
const DAY_LENGTH := 48.0 * 60.0                                  # real seconds for one game day

var hour := 16.2
var weather := Weather.CLEAR
var running := true
var wetness := 0.0                                               # 0 dry .. 1 standing water
var rain := 0.0
var darkness := 0.0                                              # 0 day .. 1 night
var environment: Environment
var holder := WorldEnvironment.new()

var _sun := DirectionalLight3D.new()
var _moon := DirectionalLight3D.new()
var _sky := ShaderMaterial.new()
var _cover := 0.42
var _storm := 0.0
var _time := 0.0
var _refresh := 0.0
var _drops: GPUParticles3D
var lightning := 0.0                                             # 1 at the moment of a flash


func _ready() -> void:
	_sky.shader = load("res://src/shaders/sky.gdshader")
	_sky.set_shader_parameter("noise_tex", Land.noise)
	_sky.set_shader_parameter("fair_tex", load("res://assets/sky/fair.png"))
	_sky.set_shader_parameter("overcast_tex", load("res://assets/sky/overcast.png"))
	var sky := Sky.new()
	sky.sky_material = _sky
	sky.radiance_size = Sky.RADIANCE_SIZE_256
	sky.process_mode = Sky.PROCESS_MODE_INCREMENTAL
	environment = Environment.new()
	environment.background_mode = Environment.BG_SKY
	environment.sky = sky
	environment.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	environment.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	environment.tonemap_mode = Environment.TONE_MAPPER_AGX
	environment.tonemap_exposure = 1.45
	environment.tonemap_agx_contrast = 1.45
	environment.ssao_enabled = true
	environment.ssao_radius = 1.6
	environment.ssao_intensity = 1.4
	environment.ssao_power = 1.4
	environment.ssao_light_affect = 0.12
	environment.ssil_enabled = true
	environment.ssil_radius = 5.0
	environment.ssil_intensity = 0.9
	environment.ssr_enabled = true
	environment.ssr_max_steps = 48
	environment.ssr_depth_tolerance = 0.4
	environment.glow_enabled = true
	environment.glow_blend_mode = Environment.GLOW_BLEND_MODE_SOFTLIGHT
	environment.glow_intensity = 0.4
	environment.glow_bloom = 0.04
	environment.glow_hdr_threshold = 1.2
	environment.fog_enabled = true
	environment.fog_mode = Environment.FOG_MODE_EXPONENTIAL
	environment.fog_aerial_perspective = 0.55
	environment.fog_sky_affect = 0.0
	environment.volumetric_fog_enabled = true
	environment.volumetric_fog_length = 140.0
	environment.volumetric_fog_anisotropy = 0.65
	environment.volumetric_fog_sky_affect = 0.0
	holder.environment = environment
	var lens := CameraAttributesPractical.new()
	lens.auto_exposure_enabled = true
	lens.auto_exposure_scale = 0.38
	lens.auto_exposure_speed = 1.2
	lens.auto_exposure_min_sensitivity = 45.0
	lens.auto_exposure_max_sensitivity = 420.0
	holder.camera_attributes = lens
	add_child(holder)

	_sun.shadow_enabled = true
	_sun.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_4_SPLITS
	_sun.directional_shadow_max_distance = 260.0
	_sun.directional_shadow_split_1 = 0.05
	_sun.directional_shadow_split_2 = 0.15
	_sun.directional_shadow_split_3 = 0.42
	_sun.directional_shadow_blend_splits = true
	_sun.directional_shadow_fade_start = 0.85
	_sun.light_angular_distance = 0.53
	_sun.shadow_bias = 0.04
	_sun.shadow_normal_bias = 1.4
	add_child(_sun)
	_moon.light_color = Color(0.62, 0.74, 1.0)
	_moon.shadow_enabled = false
	add_child(_moon)
	_make_rain()
	set_weather(weather, true)
	process_mode = Node.PROCESS_MODE_ALWAYS
	_apply(true)


static func sun_direction(h: float) -> Vector3:
	var a := (h - 12.0) / 12.0 * PI
	var up := sin(LATITUDE) * sin(DECLINATION) + cos(LATITUDE) * cos(DECLINATION) * cos(a)
	var north := cos(LATITUDE) * sin(DECLINATION) - sin(LATITUDE) * cos(DECLINATION) * cos(a)
	return Vector3(-cos(DECLINATION) * sin(a), up, -north).normalized()


## Colour of the sky straight up for a sun at this height (sine of its angle): the same sums as air() in sky.gdshader.
static func zenith(sun_up: float) -> Vector3:
	const RAY := Vector3(5.8e-3, 13.5e-3, 33.1e-3)
	const OZONE := Vector3(0.65e-3, 1.88e-3, 0.085e-3)
	const MIE := 9.0e-3 * 1.1
	var once := Vector3.ZERO
	var often := Vector3.ZERO                                     # light that has bounced more than once
	var above := Vector3.ZERO                                     # air passed so far, as thickness of gas, haze and ozone
	var last := 0.0
	var slant := 1.0 / maxf(sun_up + 0.09, 0.03)                  # path towards the sun, longer when it is low
	for i in 14:
		var h := 60.0 * ((i + 1) / 14.0) ** 2
		var mid := (h + last) * 0.5
		var part := Vector3(exp(-mid / 8.0), exp(-mid / 1.2), maxf(0.0, 1.0 - absf(mid - 25.0) / 15.0)) * (h - last)
		last = h
		above += part
		var to_sun := Vector3(exp(-mid / 8.0) * 8.0, exp(-mid / 1.2) * 1.2, 15.0 * smoothstep(40.0, 10.0, mid)) * slant
		var filter := OZONE * (above.z + to_sun.z) + Vector3.ONE * MIE * above.y
		once += _fade(RAY * (above.x + to_sun.x) + filter + Vector3.ONE * MIE * to_sun.y) * smoothstep(-0.10, 0.04, sun_up + sqrt(mid / 3200.0)) * part.x
		often += _fade(RAY * (above.x + to_sun.x * 0.12) + filter) * smoothstep(-0.17, 0.10, sun_up) * part.x
	return RAY * (once * 0.0597 * (1.0 + sun_up * sun_up) * 20.0 + often * 0.55)


static func _fade(depth: Vector3) -> Vector3:
	return Vector3(exp(-depth.x), exp(-depth.y), exp(-depth.z))


## The stronger of sun and moon, for the ray tracer: the way towards it, and its light.
func light_from() -> Vector4:
	var d := (_sun if _sun.visible else _moon).global_basis.z
	return Vector4(d.x, d.y, d.z, 0)


func light_colour() -> Vector4:
	var lamp := _sun if _sun.visible else _moon
	var c := lamp.light_color.srgb_to_linear() * lamp.light_energy
	return Vector4(c.r, c.g, c.b, 0) if lamp.visible else Vector4.ZERO


## Light of the whole sky on level ground, from the table SKY.
func sky_colour() -> Vector4:
	var up := sun_direction(hour).y
	var i := 1
	while i < SKY.size() - 1 and SKY[i][0] < up:
		i += 1
	var k := clampf(inverse_lerp(SKY[i - 1][0], SKY[i][0], up), 0.0, 1.0)
	var out := Vector3.ZERO
	var cloudy := clampf((_cover - 0.42) / 0.20, 0.0, 1.0)
	for w: Array in [[1, (1.0 - _storm) * (1.0 - cloudy)], [2, (1.0 - _storm) * cloudy], [3, _storm]]:
		out += (SKY[i - 1][w[0]] as Vector3).lerp(SKY[i][w[0]], k) * w[1]
	return Vector4(out.x, out.y, out.z, 0)


func set_weather(w: Weather, now := false) -> void:
	weather = w
	if now:
		_cover = _cover_goal()
		_storm = 1.0 if w == Weather.RAIN else 0.0
		rain = _storm
		wetness = _storm


func _cover_goal() -> float:
	return [0.42, 0.62, 0.95][weather]


func _process(dt: float) -> void:
	_time += dt
	if get_tree().paused:                                         # the menu still shows its changes to the hour and the weather
		_apply(false)
		return
	if running:
		hour = fmod(hour + dt * 24.0 / DAY_LENGTH, 24.0)
	var storm := 1.0 if weather == Weather.RAIN else 0.0
	_cover = move_toward(_cover, _cover_goal(), dt * 0.02)
	_storm = move_toward(_storm, storm, dt * 0.05)
	rain = clampf((_storm - 0.5) * 2.0, 0.0, 1.0) if weather == Weather.RAIN else move_toward(rain, 0.0, dt * 0.2)
	wetness = move_toward(wetness, 1.0 if rain > 0.3 else 0.0, dt * (0.05 if rain > 0.3 else 0.008))
	lightning = move_toward(lightning, 0.0, dt * 4.0)
	if rain > 0.8 and randf() < dt * 0.03:
		lightning = 1.0
	_apply(false)
	var eye := get_viewport().get_camera_3d()
	if eye:
		RenderingServer.global_shader_parameter_set("eye", eye.global_position)
		_drops.global_position = eye.global_position + Vector3(0, 9, 0) - eye.global_basis.z * 7.0


func _apply(now: bool) -> void:
	var dir := sun_direction(hour)
	var up := dir.y
	darkness = smoothstep(0.0, -0.17, up)                         # dusk lasts about 40 minutes this close to the equator
	var length := 1.0 / maxf(up + 0.06, 0.05)
	var red := Vector3(exp(-0.060 * length), exp(-0.125 * length), exp(-0.27 * length))
	var clear := 1.0 - _storm * 0.93 - clampf(_cover - 0.42, 0.0, 0.2) * 1.2
	_sun.light_color = (Color(red.x, red.y, red.z) / maxf(red.x, 0.001)).linear_to_srgb()
	_sun.light_energy = 3.6 * red.x * clear * smoothstep(-0.03, 0.04, up)
	_sun.visible = _sun.light_energy > 0.01
	_sun.look_at_from_position(Vector3.ZERO, -dir, Vector3.FORWARD if absf(dir.y) > 0.99 else Vector3.UP)
	var moon := -dir
	moon.x += 0.35
	moon = moon.normalized()
	_moon.look_at_from_position(Vector3.ZERO, -moon, Vector3.FORWARD if absf(moon.y) > 0.99 else Vector3.UP)
	_moon.light_energy = 0.10 * darkness * (1.0 - _storm * 0.8) + lightning * 3.0
	_moon.visible = _moon.light_energy > 0.003
	RenderingServer.global_shader_parameter_set("night", darkness)
	RenderingServer.global_shader_parameter_set("wet", wetness)
	RenderingServer.global_shader_parameter_set("wind", lerpf(0.45, 1.5, _storm))
	RenderingServer.global_shader_parameter_set("sky_time", _time)
	RenderingServer.global_shader_parameter_set("tick", float(Engine.get_process_frames() % 64))
	_refresh += get_process_delta_time()
	if now or _refresh > 0.5:                                     # every change re-renders the reflections of the sky
		_refresh = 0.0
		_sky.set_shader_parameter("sun_dir", dir)
		_sky.set_shader_parameter("moon_dir", moon)
		_sky.set_shader_parameter("zenith_color", zenith(up))
		_sky.set_shader_parameter("cover", _cover)
		_sky.set_shader_parameter("storm", _storm)
	var day := 1.0 - darkness
	var haze := Color(0.66, 0.74, 0.82).lerp(Color(0.93, 0.80, 0.68), smoothstep(0.35, 0.02, up) * day)
	environment.fog_light_color = haze.lerp(Color(0.10, 0.12, 0.17), darkness).lerp(Color(0.55, 0.58, 0.60), _storm * day * 0.8)
	environment.fog_light_energy = lerpf(0.06, lerpf(0.55, 0.30, _storm), day)
	environment.fog_density = lerpf(0.00042, 0.0036, _storm)
	environment.fog_sun_scatter = 0.12 * day * clear
	environment.volumetric_fog_density = lerpf(0.0011, 0.010, _storm) + 0.004 * smoothstep(0.30, 0.0, up) * smoothstep(-0.05, 0.02, up)
	environment.volumetric_fog_albedo = Color(0.92, 0.94, 0.96)
	_drops.emitting = rain > 0.02
	_drops.amount_ratio = clampf(rain, 0.02, 1.0)


func _make_rain() -> void:
	_drops = _particles(5000, 0.75, Vector3(16, 2, 16))
	var fall := _drops.process_material as ParticleProcessMaterial
	fall.direction = Vector3(0.08, -1, 0.03)
	fall.spread = 1.5
	fall.initial_velocity_min = 16.0
	fall.initial_velocity_max = 20.0
	var streak := QuadMesh.new()
	streak.size = Vector2(0.008, 0.55)
	var m := StandardMaterial3D.new()
	m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	m.albedo_color = Color(0.72, 0.78, 0.84, 0.17)
	m.billboard_mode = BaseMaterial3D.BILLBOARD_FIXED_Y
	m.distance_fade_mode = BaseMaterial3D.DISTANCE_FADE_PIXEL_ALPHA
	m.distance_fade_min_distance = 1.0
	m.distance_fade_max_distance = 6.0
	streak.material = m
	_drops.draw_pass_1 = streak


func _particles(amount: int, life: float, box: Vector3) -> GPUParticles3D:
	var p := GPUParticles3D.new()
	p.amount = amount
	p.lifetime = life
	p.visibility_aabb = AABB(Vector3(-30, -30, -30), Vector3(60, 60, 60))
	p.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	var m := ParticleProcessMaterial.new()
	m.emission_shape = ParticleProcessMaterial.EMISSION_SHAPE_BOX
	m.emission_box_extents = box
	m.gravity = Vector3.ZERO
	p.process_material = m
	add_child(p)
	return p
