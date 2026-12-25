extends Node3D
## Starts the game and connects its parts. With `-- --tour=<file.json> --out=<folder>` it takes pictures and quits.

const START := "Piliyandala Clock Tower"
const PHOTOS := "user://photos"

var stage := Stage.new()
var streamer: Streamer
var atmosphere: Atmosphere
var player: Player
var map := MapScreen.new()
var menu := Menu.new()
var hud := Hud.new()
var updates := Updates.new()
var travelling := false
var _told := Updates.State.OFF                                    # the last news about an update
var _loader := Thread.new()                                       # not load_threaded_request: see the note in streamer.gd
var _models: Array[Resource] = []                                 # every vehicle, person and animal, kept so load() finds them at once


func _ready() -> void:
	Game.define_controls()
	if _arguments().has("tour"):                                  # the developer may be working in another window
		get_window().unfocusable = true
		get_window().mouse_passthrough = true
	add_child(stage)
	add_child(updates)
	menu.updates = updates
	add_child(menu)
	if not _arguments().has("tour") or OS.has_environment("ORBIT_RELEASES"):    # a rehearsal of an update, see release.sh
		updates.look()
	await _frames(2)                                              # let the title appear before the heavy work
	_loader.start(_load_models)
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
	stage.add_child(atmosphere)
	stage.add_child(streamer)
	stage.add_child(player)
	player.camera.make_current()
	player.locked = true
	Game.traffic = Traffic.new()
	Game.crowd = Crowd.new()
	var home := _landmark(START)
	player.global_position = Vector3(home.x, home.y + 1.0, home.z)
	streamer.jump(player.global_position)
	menu.progress(0.55, "Building houses, shops and trees")
	await streamer.settled
	while _loader.is_alive():
		await _frames(1)
	_models = _loader.wait_to_finish()
	await _show_once()
	stage.add_child(Game.traffic)
	stage.add_child(Game.crowd)
	Game.sound = Sound.new()                                      # others may use it from here on, so not earlier
	stage.add_child(Game.sound)
	stage.add_child(StreetLamps.new())
	Game.rays = Rays.new()
	stage.add_child(Game.rays)
	add_child(hud)
	add_child(map)
	hud.show_play(false)
	menu.apply(stage)
	player.put(Vector3(home.x, home.y, home.z), home.heading)
	map.travel.connect(travel)
	map.closed.connect(_unlock)
	menu.resumed.connect(_unlock)
	menu.wants_map.connect(_open_map)
	menu.started.connect(_begin)
	updates.changed.connect(_tell_update)
	player.passed_out.connect(_wake_in_hospital)
	var args := _arguments()
	if args.has("tour"):
		add_child(Tour.new(self, args.tour, args.get("out", "user://")))
		return
	menu.progress(1.0, "")
	menu.ready_to_start()


static func _load_models() -> Array[Resource]:
	var out: Array[Resource] = []
	for kind: String in Garage.TYPES:
		out.append(load("res://assets/vehicles/%s.glb" % kind))
	for who: String in Person.MEN + Person.WOMEN:
		out.append(load("res://assets/people/%s.glb" % who))
	for kind: String in Animal.KINDS:
		out.append(load("res://assets/animals/%s.glb" % kind))
	return out


## Draw one of everything behind the title, so the graphics chip has it ready and the game does not stop when it first comes into view.
func _show_once() -> void:
	var parade := Node3D.new()
	parade.process_mode = Node.PROCESS_MODE_DISABLED
	var all: Array[Node3D] = []
	for kind: String in Garage.TYPES:
		var car := Vehicle.make(kind, RandomNumberGenerator.new())
		car.freeze = true
		car.collision_layer = 0
		all.append(car)
	for who: String in Person.MEN + Person.WOMEN:
		all.append(Person.make(who))
	for kind: String in Animal.KINDS:
		all.append(Animal.make(kind))
	for i in all.size():
		all[i].position = Vector3((i % 6 - 2.5) * 4.0, i / 6 * 2.5 - 5.0, -16.0)
		parade.add_child(all[i])
	player.camera.add_child(parade)
	atmosphere.set_weather(Atmosphere.Weather.RAIN, true)
	await _frames(4)
	atmosphere.set_weather(Atmosphere.Weather.CLEAR, true)
	parade.queue_free()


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
	hud.say("Press M for the map. Walk up to any vehicle and press F to take it.\nClick to punch, Q to kick, right click to guard, Space to jump and climb.", 11.0)


## The title and the pause menu show an update themselves. On the street, say it once.
func _tell_update() -> void:
	if updates.state == _told or player.locked or travelling:
		return
	_told = updates.state
	if _told == Updates.State.FOUND:
		hud.say("Orbit %s is out. Press Esc to update." % updates.version, 8.0)
	elif _told == Updates.State.READY:
		hud.say("Orbit %s is ready. Press Esc to restart%s." % [updates.version, "" if updates.only_restart else ", or quit when you like"], 8.0)
	elif _told == Updates.State.FAILED and updates.fetching():
		hud.say("The update stopped. Press Esc to try again.", 8.0)


func _unlock() -> void:
	get_tree().paused = false
	player.locked = false
	hud.show_play(true)
	Input.mouse_mode = Input.MOUSE_MODE_CAPTURED


## The menu and the map stop the world, so nobody is run over while reading a list.
func _lock() -> void:
	get_tree().paused = true
	player.locked = true
	Input.mouse_mode = Input.MOUSE_MODE_VISIBLE


func _open_map() -> void:
	_lock()
	hud.show_play(false)
	map.open()


func _unhandled_input(event: InputEvent) -> void:
	if player == null or player.locked or travelling:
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
	else:
		player.control(event)


func _notification(what: int) -> void:
	if what == NOTIFICATION_APPLICATION_FOCUS_OUT and player and not player.locked and not travelling and hud.is_inside_tree():
		_pause_away()


## The player went to another app.
func _pause_away() -> void:
	if not _arguments().has("tour"):
		_lock()
		menu.open()


func _exit_tree() -> void:
	if _loader.is_started():                                      # quitting while the models load
		Streamer.finish(_loader)


func _process(_dt: float) -> void:
	if atmosphere == null:
		return
	Game.wetness = atmosphere.wetness
	Game.darkness = atmosphere.darkness
	if not travelling:
		streamer.focus = player.global_position


## Knocked out: a moment to see it, then the nearest hospital.
func _wake_in_hospital() -> void:
	await get_tree().create_timer(2.6, false).timeout
	var best := Vector3.INF
	var title := ""
	for p: Dictionary in Land.info.places:
		var at := Vector3(p.x, 0, p.z)
		if "Hospital" in p.name and not "Animal" in p.name and not "Veterinary" in p.name and at.distance_to(player.global_position) < best.distance_to(player.global_position):
			best = at
			title = p.name
	player.fighter.health = 100.0
	travel(best, title, NAN, "You were knocked out. The nurses have patched you up.")


## Fast travel. The vehicle comes along; the arrival point is the nearest road when one is close.
func travel(where: Vector3, title: String, heading: float, note := "Travelling") -> void:
	if travelling:
		return
	travelling = true
	player.locked = true
	await hud.cover(title, note)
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
	player.break_off(player.global_position)
	Game.traffic.clear()
	Game.crowd.clear()
	streamer.jump(where)
	player.global_position = where + Vector3(0, 60, 0)
	if not await wait_settled(12.0):
		push_warning("The map around %s is still loading" % title)
	if player.car == null:
		await get_tree().physics_frame                            # the new walls exist for the physics from the next step on
		where = player.beside_the_road(where)
	player.put(where, 0.0 if is_nan(heading) else heading)
	if player.car:
		player.car.freeze = false
	await _frames(20)
	travelling = false
	_unlock()
	hud.uncover()
	if not get_window().has_focus():
		_pause_away()


func wait_settled(limit: float) -> bool:
	var until := Time.get_ticks_msec() + int(limit * 1000.0)
	while not streamer.is_settled():
		if Time.get_ticks_msec() > until:
			return false
		await get_tree().process_frame
	return true


func _photo() -> void:
	DirAccess.make_dir_recursive_absolute(PHOTOS)
	await RenderingServer.frame_post_draw
	var file := "%s/%s.png" % [PHOTOS, Time.get_datetime_string_from_system().replace(":", ".")]
	var ok := stage.get_texture().get_image().save_png(file)
	hud.say("Photo saved in %s" % ProjectSettings.globalize_path(PHOTOS) if ok == OK else "The photo could not be saved.")
