extends Node3D
## Starts the game and connects its parts. With `-- --tour=<file.json> --out=<folder>` it takes pictures and quits.

const START := "Piliyandala Clock Tower"
const PHOTOS := "user://photos"

var streamer: Streamer
var atmosphere: Atmosphere
var player: Player
var map := MapScreen.new()
var menu := Menu.new()
var hud := Hud.new()
var _travelling := false


func _ready() -> void:
	Game.define_controls()
	add_child(menu)
	await _frames(2)                                              # let the title appear before the heavy work
	Land.prepare()
	menu.progress(0.25, "Drawing 4,777 roads")
	await _frames(1)
	Roads.prepare()
	menu.progress(0.4, "Waking up the neighbourhood")
	await _frames(1)
	Person.prepare()
	atmosphere = Atmosphere.new()
	streamer = Streamer.new()
	player = Player.new()
	Game.atmosphere = atmosphere
	Game.streamer = streamer
	Game.player = player
	Game.hud = hud
	add_child(atmosphere)
	add_child(streamer)
	add_child(player)
	player.camera.make_current()
	player.locked = true
	Game.traffic = Traffic.new()
	Game.crowd = Crowd.new()
	Game.sound = Sound.new()
	var home := _landmark(START)
	player.global_position = Vector3(home.x, home.y + 1.0, home.z)
	streamer.jump(player.global_position)
	menu.progress(0.55, "Building houses, shops and trees")
	await streamer.settled
	add_child(Game.traffic)
	add_child(Game.crowd)
	add_child(Game.sound)
	add_child(hud)
	add_child(map)
	hud.show_play(false)
	menu.apply()
	player.put(Vector3(home.x, home.y, home.z), home.heading)
	map.travel.connect(travel)
	map.closed.connect(_unlock)
	menu.resumed.connect(_unlock)
	menu.wants_map.connect(_open_map)
	menu.started.connect(_begin)
	var args := _arguments()
	if args.has("tour"):
		_tour(args.tour, args.get("out", "user://"))
		return
	menu.progress(1.0, "")
	menu.ready_to_start()


static func _arguments() -> Dictionary:
	var out := {}
	for a in OS.get_cmdline_user_args():
		var parts := a.trim_prefix("--").split("=", true, 1)
		out[parts[0]] = parts[1] if parts.size() > 1 else ""
	return out


static func _landmark(name: String) -> Dictionary:
	for l: Dictionary in Land.info.landmarks:
		if l.name == name:
			return l
	return Land.info.landmarks[0]


func _frames(n: int) -> void:
	for i in n:
		await get_tree().process_frame


func _begin() -> void:
	hud.show_play(true)
	_unlock()
	hud.say("Press M for the map. Walk up to any vehicle and press F to take it.", 9.0)


func _unlock() -> void:
	player.locked = false
	hud.show_play(true)
	Input.mouse_mode = Input.MOUSE_MODE_CAPTURED


func _lock() -> void:
	player.locked = true
	Input.mouse_mode = Input.MOUSE_MODE_VISIBLE


func _open_map() -> void:
	_lock()
	hud.show_play(false)
	map.open()


func _unhandled_input(event: InputEvent) -> void:
	if player == null or player.locked or _travelling:
		return
	if event.is_action_pressed("map"):
		get_viewport().set_input_as_handled()
		_open_map()
	elif event.is_action_pressed("pause"):
		_lock()
		menu.open()
	elif event.is_action_pressed("weather"):
		atmosphere.set_weather(((atmosphere.weather + 1) % 3) as Atmosphere.Weather)
		hud.say(["The sky is clearing.", "Clouds are coming in.", "Rain is on the way."][atmosphere.weather])
	elif event.is_action_pressed("time"):
		atmosphere.hour = fmod(atmosphere.hour + 1.0, 24.0)
	elif event.is_action_pressed("photo"):
		_photo()


func _notification(what: int) -> void:
	if what == NOTIFICATION_APPLICATION_FOCUS_OUT and player and not player.locked and not _travelling and hud.is_inside_tree() and not _arguments().has("tour"):
		_lock()
		menu.open()


func _process(_dt: float) -> void:
	if atmosphere == null:
		return
	Game.wetness = atmosphere.wetness
	Game.darkness = atmosphere.darkness
	if not _travelling:
		streamer.focus = player.global_position


## Fast travel. The vehicle comes along; the arrival point is the nearest road when one is close.
func travel(where: Vector3, title: String, heading: float) -> void:
	if _travelling:
		return
	_travelling = true
	player.locked = true
	await hud.cover(title, "Travelling")
	var road := Roads.nearest(where, 120.0, true)
	if not road.is_empty() and (player.car or is_nan(heading)):
		where = road.point
		var dir: Vector3 = road.dir
		if is_nan(heading):
			heading = atan2(-dir.x, -dir.z)
	where.x = clampf(where.x, Land.ORIGIN.x + 20.0, Land.ORIGIN.x + Land.SIZE.x - 20.0)
	where.z = clampf(where.z, Land.ORIGIN.y + 20.0, Land.ORIGIN.y + Land.SIZE.y - 20.0)
	if player.car:
		player.car.freeze = true
	Game.traffic.clear()
	Game.crowd.clear()
	streamer.jump(where)
	player.global_position = where + Vector3(0, 60, 0)
	if not await _settled(12.0):
		push_warning("The map around %s is still loading" % title)
	player.put(where, 0.0 if is_nan(heading) else heading)
	if player.car:
		player.car.freeze = false
	await _frames(20)
	_travelling = false
	_unlock()
	hud.uncover()


func _settled(limit: float) -> bool:
	var until := Time.get_ticks_msec() + int(limit * 1000.0)
	while not streamer.is_settled():
		if Time.get_ticks_msec() > until:
			return false
		await get_tree().process_frame
	return true


func _photo() -> void:
	DirAccess.make_dir_recursive_absolute(PHOTOS)
	hud.visible = false
	await _frames(2)
	await RenderingServer.frame_post_draw
	var file := "%s/%s.png" % [PHOTOS, Time.get_datetime_string_from_system().replace(":", ".")]
	var ok := get_viewport().get_texture().get_image().save_png(file)
	hud.visible = true
	hud.say("Photo saved in %s" % ProjectSettings.globalize_path(PHOTOS) if ok == OK else "The photo could not be saved.")


## Each picture: {name, x, z, yaw, pitch, up, hour, weather, frames, vehicle, view, hud}. Without "vehicle" or "walk" the camera is placed freely.
func _tour(file: String, out: String) -> void:
	menu.visible = false
	atmosphere.running = false
	RenderingServer.viewport_set_measure_render_time(get_viewport().get_viewport_rid(), true)
	var free := Camera3D.new()
	free.near = 0.08
	free.far = 9000.0
	add_child(free)
	for s: Dictionary in JSON.parse_string(FileAccess.get_file_as_string(file)):
		var p := Vector3(s.x, 0, s.z)
		atmosphere.hour = s.get("hour", 16.0)
		atmosphere.set_weather(int(s.get("weather", 0)) as Atmosphere.Weather, true)
		if player.car:
			player.leave()
		Game.traffic.clear()
		Game.crowd.clear()
		var from := Time.get_ticks_msec()
		_travelling = true
		streamer.jump(p)
		await _settled(20.0)
		var loaded := Time.get_ticks_msec() - from
		player.put(p, deg_to_rad(s.get("yaw", 0.0)))
		player.pitch = deg_to_rad(s.get("pitch", -6.0))
		_travelling = false
		player.locked = false
		hud.show_play(s.get("hud", false))
		if s.has("vehicle"):
			var car := Vehicle.make(s.vehicle, RandomNumberGenerator.new())
			car.freeze = true
			Game.traffic.add_child(car)
			car.global_transform = Transform3D(Basis(Vector3.UP, player.yaw), player.global_position + Vector3(0, 0.2, 0))
			Game.traffic.parked.append(car)
			player.enter(car)
			player.yaw += deg_to_rad(s.get("look", 0.0))
			player._idle = -1000.0
			player._view = int(s.get("view", 0))
		if s.has("vehicle") or s.has("walk"):
			player.camera.make_current()
		else:
			player._view = 0
			free.fov = s.get("fov", 62.0)
			free.global_position = p + Vector3(0, streamer.height_at(p) + s.get("up", 1.7), 0)
			free.rotation_degrees = Vector3(s.get("pitch", 0.0), s.get("yaw", 0.0), 0)
			free.make_current()
		await _frames(int(s.get("frames", 100)))
		var t := Time.get_ticks_usec()
		await _frames(40)
		var ms := (Time.get_ticks_usec() - t) / 40000.0
		get_viewport().get_texture().get_image().save_png(out.path_join(s.name + ".png"))
		print("SHOT %s: loaded in %d ms, %.1f ms per frame (gpu %.1f), %d draws, %.1f M triangles, %d MB video memory, %d cars, %d people" % [s.name, loaded, ms,
			RenderingServer.viewport_get_measured_render_time_gpu(get_viewport().get_viewport_rid()),
			RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_DRAW_CALLS_IN_FRAME),
			RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_PRIMITIVES_IN_FRAME) / 1e6,
			RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_VIDEO_MEM_USED) / 1048576, Game.traffic.all().size(), Game.crowd.walkers.size()])
		if s.has("measure"):
			await _measure(s.measure)
	get_tree().quit()


## Switch parts off one by one and print how much of the frame each one costs on the graphics chip.
func _measure(parts: Array) -> void:
	var e := atmosphere.environment
	var view := get_viewport()
	var rid := view.get_viewport_rid()
	var cost := func() -> float:
		await _frames(12)
		var total := 0.0
		for i in 24:
			await get_tree().process_frame
			total += RenderingServer.viewport_get_measured_render_time_gpu(rid)
		return total / 24.0
	print("  all on: %.1f ms at %s, scale %.2f; scripts %.1f ms, physics %.1f ms, drawing calls %.1f ms" % [await cost.call(), view.get_visible_rect().size, view.scaling_3d_scale,
		Performance.get_monitor(Performance.TIME_PROCESS) * 1000.0, Performance.get_monitor(Performance.TIME_PHYSICS_PROCESS) * 1000.0, RenderingServer.viewport_get_measured_render_time_cpu(rid)])
	for part: String in parts:
		match part:
			"ssr": e.ssr_enabled = false
			"ssil": e.ssil_enabled = false
			"ssao": e.ssao_enabled = false
			"haze": e.volumetric_fog_enabled = false
			"glow": e.glow_enabled = false
			"shadow": atmosphere._sun.shadow_enabled = false
			"grass": for g in streamer._grass: g.transparency = 1.0; g.visibility_range_end = 0.01
			"trees": for m in streamer.find_children("*", "MultiMeshInstance3D", true, false): (m as MultiMeshInstance3D).layers = 0
			"cars": Game.traffic.visible = false
			"people": Game.crowd.visible = false
			"sky": e.background_mode = Environment.BG_COLOR
			"half": view.scaling_3d_scale = 0.5
			"buildings": for m in streamer.find_children("*", "MeshInstance3D", true, false): if (m as MeshInstance3D).mesh is ArrayMesh and (m as MeshInstance3D).mesh.surface_get_material(0) == Land.building: (m as MeshInstance3D).layers = 0
		print("  without %s: %.1f ms" % [part, await cost.call()])
