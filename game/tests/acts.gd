extends Node3D
## Draws one movement as a row of pictures, to judge it by eye:
##   godot --path game res://tests/acts.tscn -- <picture.png> <act> [more]
## Acts: steal <type>, enter <type>, leave <type>, bail <type>, fight, brawl, climb <height>, run, look <type>, cast
const FlatWorld = preload("res://tests/flat.gd")
const CELL := Vector2i(300, 250)
const COLUMNS := 8

var _view := SubViewport.new()
var _eye := Camera3D.new()
var _sheet: Image
var _shots := 0


func _ready() -> void:
	var args := OS.get_cmdline_user_args()
	_view.size = CELL
	_view.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	_view.world_3d = get_world_3d()
	_view.msaa_3d = Viewport.MSAA_4X
	add_child(_view)
	_view.add_child(_eye)
	var world := WorldEnvironment.new()
	world.environment = Environment.new()
	world.environment.background_mode = Environment.BG_SKY
	world.environment.sky = Sky.new()
	world.environment.sky.sky_material = ProceduralSkyMaterial.new()
	world.environment.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	add_child(world)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 40, 0)
	sun.shadow_enabled = true
	add_child(sun)
	var plane := MeshInstance3D.new()
	plane.mesh = PlaneMesh.new()
	(plane.mesh as PlaneMesh).size = Vector2(200, 200)
	add_child(plane)
	FlatWorld.build(self)
	_eye.fov = 38.0
	seed(int(args[3]) if args.size() > 3 else 3)
	await _wait(0.2)
	await call("_act_" + args[1], args[2] if args.size() > 2 else "")
	var rows := ceili(_shots / float(COLUMNS))
	_sheet.crop(CELL.x * COLUMNS, CELL.y * rows)
	_sheet.save_png(args[0])
	get_tree().quit()


func _wait(seconds: float) -> void:
	for i in int(seconds * 60.0):
		await get_tree().physics_frame


## Take a picture of `at` from the direction `from`.
func _snap(at: Vector3, from: Vector3) -> void:
	_eye.look_at_from_position(at + from, at)
	await RenderingServer.frame_post_draw
	var shot := _view.get_texture().get_image()
	shot.convert(Image.FORMAT_RGB8)
	if _sheet == null:
		_sheet = Image.create(CELL.x * COLUMNS, CELL.y * 8, false, Image.FORMAT_RGB8)
	_sheet.blit_rect(shot, Rect2i(Vector2i.ZERO, CELL), Vector2i(_shots % COLUMNS, _shots / COLUMNS) * CELL)
	_shots += 1


func _take(kind: String, driver: bool) -> void:
	var car := FlatWorld.car(kind, Transform3D.IDENTITY, driver)
	Game.player.put(Vector3(2.4, 0, 1.6), 0.0)
	await _wait(0.2)
	Game.player.enter(car)
	var from := Vector3(3.6, 1.7, 1.6) * (1.0 if car.size.size.z < 5.5 else 1.35)
	var ticks := 0
	while Game.player.boarding and ticks < 900:
		if ticks % 14 == 0 and _shots < COLUMNS * 5 - 2 and Game.player.boarding.step != Boarding.Step.WALK:
			await _snap(car.global_transform * (car.hips + Vector3(0.6, 0.15, 0.2)), from)
		await get_tree().physics_frame
		ticks += 1
	print("PRINT %s took %.2f s, in: %s" % [kind, ticks / 60.0, Game.player.car == car])
	for i in 2:
		await _wait(0.4)
		await _snap(car.global_transform * (car.hips + Vector3(0.6, 0.15, 0.2)), from)


func _act_steal(kind: String) -> void:
	await _take(kind, true)


func _act_enter(kind: String) -> void:
	await _take(kind, false)


func _act_leave(kind: String) -> void:
	var car := FlatWorld.car(kind, Transform3D.IDENTITY, false)
	Game.player.sit_in(car)
	await _wait(1.0)
	Game.player.leave()
	for i in 16:
		await _snap(car.global_transform * (car.hips + Vector3(0.6, 0.15, 0.2)), Vector3(3.6, 1.7, 1.6))
		await _wait(0.13)


func _act_bail(kind: String) -> void:
	var car := FlatWorld.car(kind, Transform3D.IDENTITY, false)
	Game.player.sit_in(car)
	await _wait(0.5)
	car.linear_velocity = Vector3(0, 0, -11)
	await _wait(0.2)
	Game.player.leave()
	for i in 24:
		await _snap(Game.player.hips_at(), Vector3(4.5, 2.2, 2.5))
		await _wait(0.2)


func _act_fight(who: String) -> void:
	var w := FlatWorld.person(who if who else "male_adult_04", Vector3(0, 0, -1.9))
	w.body.rotation.y = 0.0
	Game.player.put(Vector3.ZERO, 0.0)
	await _wait(0.3)
	for kind: String in ["jab", "cross", "uppercut", "push_kick", "roundhouse"]:
		Game.player.attack(kind)
		for i in 6:
			await _wait(0.085)
			await _snap((Game.player.hips_at() + w.person.hips()) * 0.5 + Vector3(0, 0.25, 0), Vector3(3.4, 0.7, 1.0))
		await _wait(0.25)


func _act_brawl(who: String) -> void:
	var w := FlatWorld.person(who if who else "male_adult_04", Vector3(0, 0, -3.5))
	Game.player.put(Vector3.ZERO, 0.0)
	Game.crowd._take_up(w, Crowd.Mood.FIGHTS)
	for i in 32:
		await _wait(0.16)
		await _snap((Game.player.hips_at() + w.person.hips()) * 0.5 + Vector3(0, 0.25, 0), Vector3(3.6, 0.8, 1.2))
	print("PRINT the player has %.0f left" % Game.player.fighter.health)


func _act_climb(height: String) -> void:
	var high := height.to_float()
	FlatWorld.block(self, Vector3(0, 0, -2.0 if high > 0 else -1.2), Vector3(6, absf(high), 2.0 if high > 0 else 0.2))
	Game.player.put(Vector3(0, 0, -0.35), 0.0)
	await _wait(0.2)
	Input.action_press("forward")
	Input.action_press("jump")
	await _wait(0.03)
	Input.action_release("jump")
	if absf(high) < 3.4:
		Input.action_release("forward")
	print("PRINT climbing: ", Game.player.climbing.way if Game.player.climbing else "nothing")
	for i in 32:
		await _snap(Game.player.hips_at() + Vector3(0, 0.1, 0), Vector3(3.4, 0.9, 2.2))
		await _wait(0.1 if absf(high) < 3.4 else 0.2)
	print("PRINT ends at ", Game.player.global_position, " on foot: ", Game.player._on_foot())


func _act_run(_more: String) -> void:
	Game.player.put(Vector3.ZERO, 0.0)
	Input.action_press("forward")
	for i in 24:
		if i == 8:
			Input.action_press("run")
		if i == 18:
			Input.action_release("run")
			Input.action_release("forward")
		await _wait(0.12)
		await _snap(Game.player.hips_at(), Vector3(4.2, 0.6, 0.4))
		if i in [7, 17, 23]:
			print("PRINT speed %.2f m/s, %s at pace %.2f" % [Game.player.velocity.length(), Game.player.body.playing(), Game.player.body.player.speed_scale])


## What the player sees through their own eyes in a vehicle and with the fists up.
func _act_look(kind: String) -> void:
	var car := FlatWorld.car(kind, Transform3D.IDENTITY, false)
	Game.player.sit_in(car)
	Game.player._view = 2
	await _wait(0.6)
	for turn: float in [0.0, 0.8, -0.8]:
		Game.player.yaw = turn
		await _wait(0.1)
		_eye.fov = Game.player.camera.fov
		await _snap(Game.player.camera.global_position - Game.player.camera.global_basis.z, Game.player.camera.global_basis.z)


## Faces and clothes of everybody in the cast, seen close from the front and from behind.
func _act_cast(_unused: String) -> void:
	_eye.fov = 26.0
	var rng := RandomNumberGenerator.new()
	rng.seed = 5
	for who: String in Person.MEN + Person.WOMEN:
		var p := Person.make(who)
		add_child(p)
		p.position = Vector3(3, 0, 3)
		p.idle()
		await _wait(0.1)
		await _snap(Vector3(3, 1.55, 3), Vector3(0.45, 0.05, 1.15))
		await _snap(Vector3(3, 0.95, 3), Vector3(1.6, 0.4, 3.9))
		p.queue_free()
