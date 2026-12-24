class_name Tour
extends Node
## Developer tool: visits the places in a JSON list, presses keys, takes pictures and prints timings, then quits.
## Each entry: {name, x, z, yaw, pitch, up, hour, weather, frames, fov, vehicle, look, view, zoom, walk, beside, person, hud, traffic, rays, keys, measure}.
## Without "vehicle" or "walk" the camera is placed freely, `up` metres above the ground.
## "keys" is a list of [action, seconds]; "+action" holds it down, "-action" lets go, "wait" does nothing, "shot:<name>" takes a picture,
## "update" presses the update button, "travel:<name>" searches the map for a name and goes there, "say:<text>" prints the state of the player, "drive:<x>,<z>" steers the vehicle along the roads to that point and prints the frame times.

var main: Node
var file: String
var out: String
var _view: Stage


func _init(owner_: Node, list: String, folder: String) -> void:
	main = owner_
	file = list
	out = folder


func _ready() -> void:
	main.menu.ready_to_start()                                    # a picture of the title first
	await get_tree().create_timer(1.6).timeout
	_shot("title")
	main.menu._title.visible = false
	main.atmosphere.running = false
	_view = main.stage
	RenderingServer.viewport_set_measure_render_time(_view.get_viewport_rid(), true)
	var free := Camera3D.new()
	free.near = 0.08
	free.far = 9000.0
	_view.add_child(free)
	var stops: Variant = JSON.parse_string(FileAccess.get_file_as_string(file))
	if not stops is Array:
		push_error("The tour %s is not a JSON list" % file)
		get_tree().quit(1)
		return
	for s: Dictionary in stops:
		await _visit(s, free)
	get_tree().quit()


func _frames(n: int) -> void:
	for i in n:
		await get_tree().process_frame


func _visit(s: Dictionary, free: Camera3D) -> void:
	var player: Player = main.player
	var p := Vector3(s.x, 0, s.z)
	main.atmosphere.hour = s.get("hour", 16.0)
	main.atmosphere.set_weather(int(s.get("weather", 0)) as Atmosphere.Weather, true)
	if player.car:
		player.leave()
	Game.traffic.clear()
	Game.crowd.clear()
	Game.traffic_amount = s.get("traffic", 1.0)
	var from := Time.get_ticks_msec()
	main.travelling = true
	main.streamer.jump(p)
	await main.wait_settled(20.0)
	var loaded := Time.get_ticks_msec() - from
	player.put(p, deg_to_rad(s.get("yaw", 0.0)))
	player.pitch = deg_to_rad(s.get("pitch", -6.0))
	main.travelling = false
	player.locked = false
	main.hud.show_play(s.get("hud", false))
	if s.has("vehicle"):
		var car := Vehicle.make(s.vehicle, RandomNumberGenerator.new())
		car.freeze = true
		Game.traffic.add_child(car)
		car.global_transform = Transform3D(Basis(Vector3.UP, player.yaw), player.global_position + Vector3(0, 0.2, 0))
		Game.traffic.parked.append(car)
		player.sit_in(car)
		player.yaw += deg_to_rad(s.get("look", 0.0))
		player._idle = -1000.0 if s.has("look") else 0.0
	if s.has("beside"):                                          # somebody waits at the wheel: [type, metres ahead, metres to the right, degrees turned]
		var taken := Vehicle.make(s.beside[0], RandomNumberGenerator.new())
		taken.freeze = true
		Game.traffic.add_child(taken)
		taken.global_transform = Transform3D(Basis(Vector3.UP, player.yaw + deg_to_rad(s.beside[3])), _near(s.beside[1], s.beside[2]) + Vector3(0, 0.02, 0))
		Game.traffic.parked.append(taken)
		var chance := RandomNumberGenerator.new()
		chance.seed = int(s.get("seed", 1))
		Traffic.seat_driver(taken, chance)
		taken.engine_on = true
	if s.has("person"):                                          # somebody stands there: [name, metres ahead, metres to the right]
		var other := Person.make(s.person[0])
		Game.crowd.add_child(other)
		other.global_position = _near(s.person[1], s.person[2])
		other.rotation.y = player.yaw
		other.idle()
		Game.crowd.adopt(other)
	player._view = int(s.get("view", 0))
	player._zoom = s.get("zoom", 3.4)
	if s.has("vehicle") or s.has("walk"):
		player.camera.make_current()
	else:
		free.fov = s.get("fov", 62.0)
		free.global_position = p + Vector3(0, main.streamer.height_at(p) + s.get("up", 1.7), 0)
		free.rotation_degrees = Vector3(s.get("pitch", 0.0), s.get("yaw", 0.0), 0)
		free.make_current()
	player.body.visible = s.has("vehicle") or s.has("walk")
	for k: String in s.get("light", {}):                          # try out settings of the environment: {"sdfgi_enabled": true}
		main.atmosphere.environment.set(k, s.light[k])
	if s.has("rays"):
		Game.rays.turn(s.rays)
	await _frames(int(s.get("frames", 100)))
	await _press(s.get("keys", []))
	var t := Time.get_ticks_usec()
	await _frames(40)
	var ms := (Time.get_ticks_usec() - t) / 40000.0
	_shot(s.name)
	print("SHOT %s: loaded in %d ms, %.1f ms per frame (gpu %.1f), %d draws, %.1f M triangles, %d MB video memory, %d cars, %d people" % [s.name, loaded, ms,
		RenderingServer.viewport_get_measured_render_time_gpu(_view.get_viewport_rid()),
		RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_DRAW_CALLS_IN_FRAME),
		RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_PRIMITIVES_IN_FRAME) / 1e6,
		RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_VIDEO_MEM_USED) / 1048576, Game.traffic.all().size(), Game.crowd.walkers.size()])
	if s.has("measure"):
		await _measure(s.measure)


## The ground so many metres ahead of the player and to the right.
func _near(ahead: float, right: float) -> Vector3:
	var p: Vector3 = main.player.global_position + Basis(Vector3.UP, main.player.yaw) * Vector3(right, 0, -ahead)
	p.y = main.streamer.height_at(p)
	return p


func _shot(title: String) -> void:
	get_viewport().get_texture().get_image().save_png(out.path_join(title + ".png"))


func _press(keys: Array) -> void:
	for k: Array in keys:
		var word: String = k[0]
		if word.begins_with("shot:"):
			await RenderingServer.frame_post_draw
			_shot(word.trim_prefix("shot:"))
		elif word.begins_with("say:"):
			var player: Player = main.player
			print("  %s (frame %d): at %s, height above ground %.2f, %s, %.0f km/h, %d loose vehicles, target %s" % [word.trim_prefix("say:"), Engine.get_frames_drawn(), player.global_position.snapped(Vector3.ONE * 0.1),
				player.global_position.y - main.streamer.height_at(player.global_position), "in " + player.car.type if player.car else "on foot",
				(player.car.speed if player.car else player.velocity.length()) * 3.6, Game.traffic.loose.size(), player.target.type if player.target else "none"])
		elif word.begins_with("drive:"):
			var goal := word.trim_prefix("drive:").split_floats(",")
			await _drive(Vector3(goal[0], 0, goal[1]), k[1])
			continue
		elif word.begins_with("travel:"):                          # through the map, as a player does it
			main._open_map()
			main.map._fill(word.trim_prefix("travel:"))
			(main.map._list.get_children().filter(func(c: Node) -> bool: return not c.is_queued_for_deletion())[0] as Button).pressed.emit()
			main.map._go()
			await get_tree().process_frame
			while main.travelling:
				await get_tree().process_frame
		elif word == "update":
			main.updates.act()
		elif word != "wait":
			var event := InputEventAction.new()
			event.action = word.trim_prefix("+").trim_prefix("-")
			event.pressed = not word.begins_with("-")
			Input.parse_input_event(event)
		await get_tree().create_timer(k[1]).timeout
		if word not in ["wait", "update"] and not word.contains(":") and word[0] not in "+-":
			var up := InputEventAction.new()
			up.action = word
			up.pressed = false
			Input.parse_input_event(up)
			await _frames(2)


## Switch parts off one after another and print how much of the frame each one costs on the graphics chip.
func _measure(parts: Array) -> void:
	var e: Environment = main.atmosphere.environment
	var rid := _view.get_viewport_rid()
	var cost := func() -> String:
		await _frames(10)
		var total := 0.0
		var from := Time.get_ticks_usec()
		for i in 20:
			await get_tree().process_frame
			total += RenderingServer.viewport_get_measured_render_time_gpu(rid)
		return "gpu %.1f ms, whole frame %.1f ms, setting up the picture %.1f ms, scripts %.1f ms, physics %.1f ms, %d draws" % [total / 20.0, (Time.get_ticks_usec() - from) / 20000.0,
			RenderingServer.viewport_get_measured_render_time_cpu(rid) + RenderingServer.get_frame_setup_time_cpu(), Performance.get_monitor(Performance.TIME_PROCESS) * 1000.0,
			Performance.get_monitor(Performance.TIME_PHYSICS_PROCESS) * 1000.0, RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_DRAW_CALLS_IN_FRAME)]
	print("  all on: %s at %s, scale %.2f" % [await cost.call(), _view.size, _view.scaling_3d_scale])
	for part: String in parts:
		match part:
			"ssr": e.ssr_enabled = false
			"ssil": e.ssil_enabled = false
			"rays": Game.rays.turn(false)
			"traced light": RenderingServer.global_shader_parameter_set("rays", 0.0)
			"empty effect": Game.rays.effect.enabled = false
			"trace", "settle", "smooth", "spread": Game.rays.effect.skip.append(part)
			"ssao": e.ssao_enabled = false
			"haze": e.volumetric_fog_enabled = false
			"glow": e.glow_enabled = false
			"shadow": main.atmosphere._sun.shadow_enabled = false
			"grass": for g: Node3D in main.streamer._grass: g.scale = Vector3.ZERO
			"trees": for m: MultiMeshInstance3D in main.streamer.find_children("*", "MultiMeshInstance3D", true, false): m.layers = 0
			"cars": Game.traffic.visible = false
			"driving": Game.traffic.process_mode = Node.PROCESS_MODE_DISABLED
			"walking": Game.crowd.process_mode = Node.PROCESS_MODE_DISABLED
			"streaming": main.streamer.process_mode = Node.PROCESS_MODE_DISABLED
			"sound": Game.sound.process_mode = Node.PROCESS_MODE_DISABLED
			"car shadows": for m: GeometryInstance3D in Game.traffic.find_children("*", "GeometryInstance3D", true, false): m.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
			"people": Game.crowd.visible = false
			"sky": e.background_mode = Environment.BG_COLOR
			"half": _view.scaling_3d_scale = 0.5
			"tiny": _view.scaling_3d_scale = 0.25
			"bilinear": _view.scaling_3d_mode = Viewport.SCALING_3D_MODE_BILINEAR
			"taa":
				_view.scaling_3d_mode = Viewport.SCALING_3D_MODE_BILINEAR
				_view.use_taa = true
			"fsr2":
				_view.use_taa = false
				_view.scaling_3d_mode = Viewport.SCALING_3D_MODE_FSR2
			"metalfx":
				_view.use_taa = false
				_view.scaling_3d_mode = Viewport.SCALING_3D_MODE_METALFX_TEMPORAL
			"spatial": _view.scaling_3d_mode = Viewport.SCALING_3D_MODE_METALFX_SPATIAL
			"world": main.streamer.visible = false
			"hud": main.hud.visible = false
			"nothing": _view.disable_3d = true
		print("  without %s: %s" % [part, await cost.call()])


## A simple driver: aim at a point of the route ahead, slow down when it lies to the side.
func _drive(goal: Vector3, seconds: float) -> void:
	var player: Player = main.player
	var car := player.car
	var line := Roads.route(player.global_position, goal)
	if car == null or line.size() < 2:
		push_error("Nothing to drive, or no route")
		return
	if car.speed < 1.0:                                           # start in the left lane, facing along the road
		var ahead := _flat(line[mini(4, line.size() - 1)] - line[1]).normalized()
		player.put(line[1] + Vector3(ahead.y, 0, -ahead.x) * 1.8, atan2(-ahead.x, -ahead.y))
	player.locked = false
	player.set_physics_process(false)
	var times := PackedFloat32Array()
	var i := 0                                                    # the piece of the route the car is on
	var top := 0.0
	var far := 0.0
	var still := 0.0                                              # how long it has not moved, in seconds
	var back := 0.0                                               # how long it will keep reversing
	var last := car.global_position
	var left := seconds                                           # in game time, which a recorded film runs through more slowly
	while left > 0.0 and i < line.size() - 2:
		var from := Time.get_ticks_usec()
		await get_tree().process_frame
		times.append((Time.get_ticks_usec() - from) / 1000.0)
		var step := get_process_delta_time()
		left -= step
		player.global_position = car.global_position
		var here := car.global_position
		far += last.distance_to(here)
		last = here
		var least := INF
		for k in range(i, mini(i + 12, line.size() - 1)):
			var d := _flat(here).distance_to(_flat(Geometry3D.get_closest_point_to_segment(here, line[k], line[k + 1])))
			if d < least - 0.05:
				least = d
				i = k
		var reach := 6.0 + car.speed * 0.7                        # the point to aim at lies this far along the road
		var at := Geometry3D.get_closest_point_to_segment(here, line[i], line[i + 1])
		var n := i
		while n < line.size() - 2 and at.distance_to(line[n + 1]) < reach:
			reach -= at.distance_to(line[n + 1])
			at = line[n + 1]
			n += 1
		at = at.move_toward(line[n + 1], reach)
		var on := _flat(line[n + 1] - line[n]).normalized()
		var to := car.global_transform.affine_inverse() * Vector3(at.x + on.y * 1.8, here.y, at.z - on.x * 1.8)
		var angle := atan2(to.x, -to.z)
		car.steer = clampf(angle * 2.2, -1.0, 1.0)
		var wish := lerpf(19.0, 5.0, clampf(absf(angle) * 1.8, 0.0, 1.0))
		car.throttle = clampf((wish - car.speed) * 0.6, -1.0, 1.0)
		car.handbrake = false
		still = still + step if absf(car.speed) < 0.5 else 0.0
		if still > 2.0:
			print("  stuck at %s, %.1f m from the route, touching %s" % [here, least, car.get_colliding_bodies()])
			still = 0.0
			back = 1.6
		if back > 0.0:
			back -= step
			car.steer = -car.steer
			car.throttle = -0.7
		top = maxf(top, car.speed)
	player.set_physics_process(true)
	times.sort()
	var n := times.size()
	print("  drove %.0f m, top %.0f km/h; frames: middle %.1f ms, slowest 5%% above %.1f ms, slowest 1%% above %.1f ms, worst %.1f ms, %d of %d over 33 ms" % [far, top * 3.6,
		times[n / 2], times[int(n * 0.95)], times[int(n * 0.99)], times[n - 1], Array(times).filter(func(t: float) -> bool: return t > 33.0).size(), n])


static func _flat(p: Vector3) -> Vector2:
	return Vector2(p.x, p.z)
