class_name Player
extends CharacterBody3D
## The person you play: walking, getting into vehicles, and the camera that follows.


const WALK := 1.7
const JOG := 3.6
const SPRINT := 6.4
const REACH := 4.2
const SWIM := 1.3                                                 # deeper than this the feet leave the ground

var car: Vehicle
var body: Person
var camera := Camera3D.new()
var yaw := 0.0
var pitch := -0.12
var swimming := false
var locked := false                                              # true while a menu or the map is open
var target: Vehicle                                              # vehicle that can be entered right now
var look_speed := 0.0025

var _zoom := 3.4
var _view := 0                                                   # 0 behind, 1 far behind, 2 driver's eyes
var _idle := 0.0                                                 # seconds since the mouse last moved the camera
var _cam := Vector3.ZERO
var _air := 0.0
var _busy := false
var _shake := 0.0
var _shape: CollisionShape3D
var _step := 0.0
var _smooth_y := 0.0
var _told := false                                                # the message about the flooded engine was shown
var _at_edge := false


func _ready() -> void:
	collision_layer = 4
	collision_mask = 1 | 2
	floor_max_angle = deg_to_rad(52.0)
	floor_snap_length = 0.45
	_shape = CollisionShape3D.new()
	var capsule := CapsuleShape3D.new()
	capsule.radius = 0.28
	capsule.height = 1.76
	_shape.shape = capsule
	_shape.position.y = 0.90
	add_child(_shape)
	body = Person.make("male_adult_09")
	add_child(body)
	body.idle()
	camera.fov = 62.0
	camera.near = 0.08
	camera.far = 9000.0
	camera.top_level = true
	camera.physics_interpolation_mode = Node.PHYSICS_INTERPOLATION_MODE_OFF
	add_child(camera)


## Mouse and keys, passed on by main.gd when no menu wants them.
func control(event: InputEvent) -> void:
	if event is InputEventMouseMotion and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED:
		var m := event as InputEventMouseMotion
		yaw = wrapf(yaw - m.screen_relative.x * look_speed, -PI, PI)
		pitch = clampf(pitch - m.screen_relative.y * look_speed, -1.25, 0.9)
		_idle = 0.0
	elif event is InputEventMouseButton and event.pressed:
		if event.button_index == MOUSE_BUTTON_WHEEL_UP:
			_zoom = maxf(_zoom - 0.4, 1.6)
		elif event.button_index == MOUSE_BUTTON_WHEEL_DOWN:
			_zoom = minf(_zoom + 0.4, 9.0)
	elif event.is_action_pressed("use"):
		if car:
			leave()
		elif target:
			enter(target)
	elif event.is_action_pressed("view"):
		_view = (_view + 1) % 3
	elif event.is_action_pressed("flip") and car:
		car.upright()


func _physics_process(dt: float) -> void:
	var pad := Vector2(Input.get_joy_axis(0, JOY_AXIS_RIGHT_X), Input.get_joy_axis(0, JOY_AXIS_RIGHT_Y))
	if pad.length() > 0.15 and not locked:
		yaw -= pad.x * dt * 2.6
		pitch = clampf(pitch - pad.y * dt * 1.8, -1.25, 0.9)
		_idle = 0.0
	if car:
		_drive(dt)
	else:
		_walk(dt)
	if global_position.y < Land.rough_height(global_position.x, global_position.z) - 25.0:
		put(global_position)                                      # fell through a gap: back onto the ground
	var to_edge := Land.SIZE * 0.5 - (Vector2(global_position.x, global_position.z) - Land.ORIGIN - Land.SIZE * 0.5).abs()
	var near_edge := minf(to_edge.x, to_edge.y) < 10.0
	if near_edge and not _at_edge and Game.hud:
		Game.hud.say("The map ends here.")
	_at_edge = near_edge


func _walk(dt: float) -> void:
	var stick := Vector2.ZERO if locked or _busy else Input.get_vector("left", "right", "forward", "back")
	var dir := Basis(Vector3.UP, yaw) * Vector3(stick.x, 0, stick.y)
	var pace := 0.0
	if stick.length() > 0.05:
		pace = SPRINT if Input.is_action_pressed("run") else lerpf(WALK, JOG, clampf((stick.length() - 0.5) * 2.0, 0.0, 1.0))
	var flat := Vector3(velocity.x, 0, velocity.z).move_toward(dir.limit_length(1.0) * pace, dt * (14.0 if is_on_floor() else 3.0))
	velocity.x = flat.x
	velocity.z = flat.z
	if is_on_floor():
		_air = 0.0
		velocity.y = -0.5
		if not locked and Input.is_action_just_pressed("jump"):
			velocity.y = 4.3
	else:
		_air += dt
		velocity.y -= 9.81 * dt * 1.15
	var deep := Game.streamer.water_at(global_position) - global_position.y
	swimming = deep > SWIM - 0.05
	if swimming:
		velocity.y = clampf((deep - SWIM) * 3.0, -1.5, 2.0)
	if deep > 0.4:
		var most := 1.9 if swimming else 2.4
		var slow := Vector2(velocity.x, velocity.z).limit_length(most)
		velocity = Vector3(slow.x, velocity.y, slow.y)
	floor_snap_length = 0.0 if swimming else 0.45
	if not Game.streamer.ready_at(global_position):
		velocity = Vector3.ZERO                                   # the ground is not there yet
	_climb(dt)
	move_and_slide()
	for i in get_slide_collision_count():                         # lean on a parked car and it rocks
		var hit := get_slide_collision(i).get_collider()
		if hit is Vehicle and not (hit as Vehicle).freeze:
			(hit as Vehicle).apply_impulse(-get_slide_collision(i).get_normal() * 20.0, get_slide_collision(i).get_position() - (hit as Vehicle).global_position)
	var going := Vector2(velocity.x, velocity.z).length()
	if going > 0.25:
		body.rotation.y = lerp_angle(body.rotation.y, atan2(velocity.x, velocity.z), 1.0 - exp(-11.0 * dt))
		body.move(going, 0.18)
		_step += going * dt
		if _step > (0.78 if going < 3.0 else 1.25) and is_on_floor():
			_step = 0.0
			if Game.sound:
				Game.sound.footstep(global_position, going)
	else:
		body.idle()
	target = null if _busy else _reachable()


## Kerbs, steps and low walls up to half a metre are walked over.
func _climb(dt: float) -> void:
	var flat := Vector3(velocity.x, 0, velocity.z)
	if not is_on_floor() or flat.length() < 0.3:
		return
	var ahead := flat * dt + flat.normalized() * 0.12
	if not test_move(global_transform, ahead):
		return
	var lifted := global_transform.translated(Vector3(0, 0.5, 0))
	if test_move(global_transform, Vector3(0, 0.5, 0)) or test_move(lifted, ahead):
		return
	global_position.y += 5.0 * dt


func _reachable() -> Vehicle:
	var best: Vehicle = null
	var least := REACH
	for v in Game.traffic.all():
		var to := v.global_position - global_position
		if to.length() > 9.0 or v.global_basis.y.y < 0.3:
			continue
		var local := v.global_transform.affine_inverse() * global_position
		var d := Vector2(maxf(absf(local.x) - v.size.size.x * 0.5, 0.0), maxf(absf(local.z) - v.size.size.z * 0.5, 0.0)).length()
		if d < least * 0.6 and absf(v.speed) < 9.0:
			least = d / 0.6
			best = v
	return best


func enter(v: Vehicle) -> void:
	if _busy or car:
		return
	_busy = true
	var driver := Game.traffic.release(v)
	v.wake(-v.global_basis.z * v.speed * 0.3)
	if Game.sound:
		Game.sound.door(v.global_position)
	if driver or (v.engine_on and not v.has_meta("driverless")):   # someone was driving: they get out and complain
		var out := v.door() + v.global_basis.x * 0.7
		if driver == null:
			driver = Person.make(Person.MEN[randi() % Person.MEN.size()])
			add_child(driver)
		Game.crowd.add_driver(driver, out, v.global_basis.x)
	v.set_meta("driverless", true)
	_shape.set_deferred("disabled", true)
	velocity = Vector3.ZERO
	car = v
	target = null
	v.driver = self
	v.engine_on = true
	v.sleeping = false
	v.can_sleep = false
	v.crashed.connect(_on_crash)
	body.reparent(v, false)
	body.ride(v.spec)
	body.visible = v.spec.open
	yaw = v.global_rotation.y
	pitch = -0.14
	_idle = 5.0
	_busy = false
	v.set_beams(Game.darkness > 0.3)


func leave() -> void:
	if car == null or _busy:
		return
	var v := car
	var out := v.door()
	var other := v.global_transform * Vector3(-v.spec.side, 0.3, v.spec.seat.z)
	for spot: Vector3 in [out, other, v.global_position + Vector3(0, v.size.end.y + 0.3, 0)]:
		out = spot
		if not _blocked(spot, v):
			break
	v.driver = null
	v.engine_on = false
	v.throttle = 0.0
	v.steer = 0.0
	v.handbrake = false
	v.can_sleep = true
	v.crashed.disconnect(_on_crash)
	v.set_beams(false)
	car = null
	body.reparent(self, false)
	body.transform = Transform3D(Basis(Vector3.UP, v.global_rotation.y + PI), Vector3.ZERO)
	body.visible = true
	var floor_y := Game.streamer.height_at(out)
	global_position = Vector3(out.x, maxf(out.y - 0.25, floor_y + 0.02) if absf(out.y - floor_y) < 6.0 else out.y, out.z)
	velocity = v.linear_velocity * 0.4
	_shape.set_deferred("disabled", false)
	body.stand_up()
	reset_physics_interpolation()
	if Game.sound:
		Game.sound.door(global_position)


func _blocked(spot: Vector3, v: Vehicle) -> bool:
	var probe := PhysicsShapeQueryParameters3D.new()
	var shape := CapsuleShape3D.new()
	shape.radius = 0.25
	shape.height = 1.5
	probe.shape = shape
	probe.transform = Transform3D(Basis.IDENTITY, spot + Vector3(0, 0.95, 0))
	probe.collision_mask = 1 | 2
	probe.exclude = [v.get_rid(), get_rid()]
	return not get_world_3d().direct_space_state.intersect_shape(probe, 1).is_empty()


func _drive(dt: float) -> void:
	if locked:
		car.throttle = 0.0
		car.steer = 0.0
		car.handbrake = true
	else:
		car.throttle = Input.get_axis("back", "forward")
		var pull := Input.get_joy_axis(0, JOY_AXIS_TRIGGER_RIGHT) - Input.get_joy_axis(0, JOY_AXIS_TRIGGER_LEFT)
		if absf(pull) > 0.05:
			car.throttle = pull
		car.steer = Input.get_axis("left", "right")
		car.handbrake = Input.is_action_pressed("jump")
		car.horn = Input.is_action_pressed("horn")
	global_position = car.global_position
	if car.flooded and not _told and Game.hud:
		Game.hud.say("The engine is full of water. Press F to get out.")
	_told = car.flooded
	_shake = move_toward(_shake, 0.0, dt * 2.5)


func _on_crash(strength: float) -> void:
	_shake = clampf(_shake + strength * 0.05, 0.0, 0.7)
	if Game.sound:
		Game.sound.thump(global_position, clampf(strength / 9.0, 0.15, 1.0))


## Move to another place at once (fast travel). A vehicle comes along.
func put(p: Vector3, heading := NAN) -> void:
	p.y = maxf(Game.streamer.height_at(p) + 0.1, Game.streamer.water_at(p) - SWIM)
	if car:
		car.flooded = false
		car.engine_on = true
		var turn := car.global_rotation.y if is_nan(heading) else heading
		car.global_transform = Transform3D(Basis(Vector3.UP, turn), p + Vector3(0, 0.35, 0))
		car.linear_velocity = Vector3.ZERO
		car.angular_velocity = Vector3.ZERO
		car.reset_physics_interpolation()
	global_position = p
	velocity = Vector3.ZERO
	if not is_nan(heading):
		yaw = heading
		body.rotation.y = heading + PI if car == null else PI
	_cam = Vector3.ZERO
	reset_physics_interpolation()


func _process(dt: float) -> void:
	_idle += dt
	var space := get_world_3d().direct_space_state
	if car:
		_follow_car(dt, space)
	else:
		var foot := get_global_transform_interpolated().origin
		_smooth_y = foot.y if absf(_smooth_y - foot.y) > 1.5 else lerpf(_smooth_y, foot.y, 1.0 - exp(-14.0 * dt))
		var head := Vector3(foot.x, _smooth_y + 1.58, foot.z)
		var look := Basis.from_euler(Vector3(pitch, yaw, 0))
		body.visible = _view != 2
		if _view == 2:
			camera.global_transform = Transform3D(look, head + Vector3(0, 0.06, 0) - look.z * 0.12)
		else:
			var back := _zoom * (1.0 if _view == 0 else 1.7)
			var side := look.x * 0.42
			_place_camera(space, head + side * 0.6, look, side * 0.4 + look.z * back, [get_rid()], dt)
		camera.fov = lerpf(camera.fov, 62.0 + clampf((Vector2(velocity.x, velocity.z).length() - 3.5) * 1.6, 0.0, 6.0), 1.0 - exp(-4.0 * dt))


func _follow_car(dt: float, space: PhysicsDirectSpaceState3D) -> void:
	var t := car.get_global_transform_interpolated()
	var speed := car.speed
	if _idle > 1.4 and absf(speed) > 1.5:                         # drift back behind the vehicle
		var behind := t.basis.get_euler().y + (PI if speed < -2.0 else 0.0)
		yaw = lerp_angle(yaw, behind, 1.0 - exp(-2.6 * dt))
		pitch = lerpf(pitch, -0.13, 1.0 - exp(-1.6 * dt))
	var look := Basis.from_euler(Vector3(pitch, yaw, 0))
	var jolt := Vector3(sin(_step * 91.0), cos(_step * 77.0), 0) * _shake * 0.12
	_step += dt
	if _view == 2:
		var eye: Vector3 = t * (car.spec.seat + Vector3(0, 0.66, -0.15 if not car.spec.open else -0.05))
		body.visible = false
		camera.global_transform = Transform3D(Basis.from_euler(Vector3(pitch + 0.10, yaw, t.basis.get_euler().z * 0.6)), eye + jolt)
	else:
		body.visible = car.spec.open
		var long := car.size.size.z
		var back := (long * 0.55 + 3.4 + (_zoom - 3.4) * 0.8) * (1.0 if _view == 0 else 1.55)
		var head := t.origin + Vector3(0, car.size.end.y * 0.80 + 0.35, 0)
		_place_camera(space, head, look, look.z * back + jolt, [car.get_rid(), get_rid()], dt)
	camera.fov = lerpf(camera.fov, 62.0 + clampf(absf(speed) * 0.55, 0.0, 20.0), 1.0 - exp(-3.0 * dt))


## Pull the camera in front of walls and keep it above the ground.
func _place_camera(space: PhysicsDirectSpaceState3D, from: Vector3, look: Basis, offset: Vector3, skip: Array[RID], dt: float) -> void:
	var q := PhysicsRayQueryParameters3D.create(from, from + offset * 1.08, 1, skip)
	var hit := space.intersect_ray(q)
	var share := 1.0
	if not hit.is_empty():
		share = clampf((from.distance_to(hit.position) - 0.25) / offset.length(), 0.08, 1.0)
	var now := _cam.x if _cam != Vector3.ZERO else share
	now = share if share < now else lerpf(now, share, 1.0 - exp(-4.0 * dt))
	_cam = Vector3(now, 1, 1)
	var p := from + offset * now
	p.y = maxf(p.y, Game.streamer.height_at(p) + 0.25) if p.y > Game.streamer.height_at(p) - 3.0 else p.y
	p.y = maxf(p.y, Game.streamer.water_at(p) + 0.3)
	camera.global_transform = Transform3D(look, p)
