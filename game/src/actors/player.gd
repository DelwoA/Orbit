class_name Player
extends CharacterBody3D
## The person you play: on foot, fighting, climbing, getting into vehicles and driving them, and the camera that follows.

signal passed_out

const WALK := 1.45
const JOG := 3.2
const SPRINT := 6.7
const REACH := 4.2
const SWIM := 1.3                                                 # deeper than this the feet leave the ground
const COMBO := ["jab", "cross", "jab", "uppercut"]
const KICKS := ["push_kick", "roundhouse"]
const HEAL_AFTER := 6.0                                           # seconds without a blow until the strength comes back

var car: Vehicle
var body: Person
var fighter: Fighter
var boarding: Boarding
var climbing: Climbing
var _leap := 0.0                                                  # seconds left of a jump in which the hands look for an edge
var camera := Camera3D.new()
var yaw := 0.0
var pitch := -0.12
var swimming := false
var locked := false                                              # true while a menu or the map is open
var target: Vehicle                                              # vehicle that can be entered right now
var foe: Crowd.Walker                                            # who the fists are up against
var look_speed := 0.0025
var hurt := 0.0                                                  # 1 right after a blow, for the red edge of the screen

var _zoom := 3.0
var _view := 0                                                   # 0 behind, 1 far behind, 2 through the eyes
var _idle := 0.0                                                 # seconds since the mouse last moved the camera
var _back := 0.0                                                 # how far behind the camera is now
var _lag := Vector3.ZERO                                         # the camera is still on its way from an earlier place
var _head := Vector3.ZERO
var _mode := -1
var _air := 0.0
var _fall := 0.0                                                 # fastest fall since the feet left the ground
var _shake := 0.0
var _shape: CollisionShape3D
var _step := 0.0
var _smooth_y := 0.0
var _told := false                                                # the message about the flooded engine was shown
var _at_edge := false
var _still := 0.0
var _speed_was := Vector3.ZERO
var _combo := 0
var _wish := ""                                                   # the blow asked for while another one was on its way
var _quiet := 99.0                                                # seconds since the last blow taken
var _rising := false
var _share := 1.0                                                 # how much of its distance the camera has, with walls in the way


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
	body = Person.make(Person.PLAYER)
	add_child(body)
	body.idle()
	fighter = Fighter.new(body)
	camera.fov = 60.0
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
	elif event is InputEventMouseButton and event.pressed and event.button_index == MOUSE_BUTTON_WHEEL_UP:
		_zoom = maxf(_zoom - 0.4, 1.6)
	elif event is InputEventMouseButton and event.pressed and event.button_index == MOUSE_BUTTON_WHEEL_DOWN:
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
	elif event.is_action_pressed("attack"):
		attack(COMBO[_combo % COMBO.size()])
	elif event.is_action_pressed("kick"):
		attack(KICKS[0] if randf() < 0.6 else KICKS[1])


func is_down() -> bool:
	return body.ragdoll != null or _rising


## Free to walk about: not driving, lying, climbing or getting into something.
func _on_foot() -> bool:
	return car == null and boarding == null and climbing == null and not is_down()


## Where the body is, also when it lies on the ground or sits in a vehicle.
func hips_at() -> Vector3:
	return body.hips() if is_down() or boarding or climbing else global_position


func _physics_process(dt: float) -> void:
	var pad := Vector2(Input.get_joy_axis(0, JOY_AXIS_RIGHT_X), Input.get_joy_axis(0, JOY_AXIS_RIGHT_Y))
	if pad.length() > 0.15 and not locked:
		yaw -= pad.x * dt * 2.6
		pitch = clampf(pitch - pad.y * dt * 1.8, -1.25, 0.9)
		_idle = 0.0
	hurt = move_toward(hurt, 0.0, dt * 1.4)
	_shake = move_toward(_shake, 0.0, dt * 2.5)
	_quiet += dt
	if _quiet > HEAL_AFTER and not is_down():
		fighter.health = minf(fighter.health + dt * 6.0, 100.0)
	if is_down():
		_lie(dt)
	elif boarding:
		_board(dt)
	elif climbing:
		_climb_on(dt)
	elif car:
		_drive(dt)
	else:
		_walk(dt)
	if boarding or not _on_foot():
		target = null
	if global_position.y < Land.rough_height(global_position.x, global_position.z) - 25.0:
		put(global_position)                                      # fell through a gap: back onto the ground
	var to_edge := Land.SIZE * 0.5 - (Vector2(global_position.x, global_position.z) - Land.ORIGIN - Land.SIZE * 0.5).abs()
	var near_edge := minf(to_edge.x, to_edge.y) < 10.0
	if near_edge and not _at_edge and Game.hud:
		Game.hud.say("The map ends here.")
	_at_edge = near_edge


# ---- on foot

func _stick() -> Vector2:
	return Vector2.ZERO if locked else Input.get_vector("left", "right", "forward", "back")


func _walk(dt: float) -> void:
	var stick := _stick()
	var dir := (Basis(Vector3.UP, yaw) * Vector3(stick.x, 0, stick.y)).limit_length(1.0)
	var hit := Game.traffic.hitting(global_position)
	if hit != Vector3.ZERO:
		_run_over(hit)
		return
	var landed := fighter.tick(dt)
	if landed:
		_land_blow()
	if _wish != "" and (fighter.blow == "" or fighter._landed) and fighter.stunned <= 0.0:
		_strike(_wish)
		_wish = ""
	fighter.guarding = not locked and Input.is_action_pressed("block") and fighter.blow == "" and is_on_floor() and not swimming
	var pace := 0.0
	if stick.length() > 0.05:
		pace = SPRINT if Input.is_action_pressed("run") else lerpf(WALK, JOG, clampf((stick.length() - 0.5) * 2.0, 0.0, 1.0))
		if Input.is_action_pressed("stroll") or fighter.guarding:
			pace = WALK
	var want := dir * pace
	var flat := Vector3(velocity.x, 0, velocity.z)
	var grip := 10.0 if pace < flat.length() else (9.0 if flat.length() < JOG else 5.0)      # speeding up to a sprint takes about a second
	if fighter.busy():
		want = _lunge()
		grip = 26.0
	if fighter.push.length() > 0.2:
		want = fighter.push
		grip = 60.0
	flat = flat.move_toward(want, dt * (grip if is_on_floor() else 2.5))
	velocity.x = flat.x
	velocity.z = flat.z
	if is_on_floor():
		if _air > 0.28:
			_touch_down()
		_air = 0.0
		_fall = 0.0
		velocity.y = -0.5
	else:
		_air += dt
		velocity.y -= 9.81 * dt * 1.15
		_fall = maxf(_fall, -velocity.y)
	if not locked and Input.is_action_just_pressed("jump") and not fighter.busy():
		climbing = Climbing.find(self, dir if dir.length() > 0.3 else body.global_basis.z)
		if climbing:
			velocity = Vector3.ZERO
			fighter.guarding = false
			return
		if is_on_floor():
			velocity.y = 4.4
			body.play("jump", 0.10, 1.35, 0.12)
			_leap = 0.9
	elif _leap > 0.0:                                            # who jumps at a wall gets hold of it on the way
		_leap = 0.0 if locked or fighter.busy() or (is_on_floor() and _leap < 0.8) else _leap - dt
		if _leap > 0.0 and dir.length() > 0.3:
			climbing = Climbing.find(self, dir, 0.75)
			if climbing:
				_leap = 0.0
				velocity = Vector3.ZERO
				return
	var deep := Game.streamer.water_at(global_position) - global_position.y
	swimming = deep > SWIM - 0.05
	if swimming:
		_air = 0.0                                                # the water ends a fall
		_fall = 0.0
		velocity.y = clampf((deep - SWIM) * 3.0, -1.5, 2.0)
	if deep > 0.4:
		var most := 1.9 if swimming else 2.4
		var slow := Vector2(velocity.x, velocity.z).limit_length(most)
		velocity = Vector3(slow.x, velocity.y, slow.y)
	floor_snap_length = 0.0 if swimming or velocity.y > 0.1 else 0.45
	if not Game.streamer.ready_at(global_position):
		velocity = Vector3.ZERO                                   # the ground is not there yet
	_slide(dt)
	_brush_past()
	_look_alive(dt)
	target = _reachable()


func _slide(dt: float) -> void:
	_climb(dt)
	move_and_slide()
	for i in get_slide_collision_count():                         # lean on a parked car and it rocks
		var hit := get_slide_collision(i).get_collider()
		if hit is Vehicle and not (hit as Vehicle).freeze:
			(hit as Vehicle).apply_impulse(-get_slide_collision(i).get_normal() * 20.0, get_slide_collision(i).get_position() - (hit as Vehicle).global_position)


## Boarding uses this to walk to the door.
func stride(speed: Vector3, dt: float) -> void:
	var flat := Vector3(velocity.x, 0, velocity.z).move_toward(speed, dt * 12.0)
	velocity = Vector3(flat.x, -0.5 if is_on_floor() else velocity.y - 11.0 * dt, flat.z)
	_slide(dt)
	_look_alive(dt)


## The right movement for what the feet do, steps you can hear, and a body that leans into turns and starts.
func _look_alive(dt: float) -> void:
	var flat := Vector3(velocity.x, 0, velocity.z)
	var going := flat.length()
	var pull := (flat - _speed_was) / maxf(dt, 0.001)
	_speed_was = flat
	var foe_near := foe != null and fighter.alert > 0.0 and foe.mood != Crowd.Mood.LIES and is_instance_valid(foe.body) and foe.body.global_position.distance_to(global_position) < 5.0
	if fighter.busy():
		_still = 0.0
		return
	var lean := Vector2.ZERO
	if going > 0.25 and is_on_floor():
		var local := body.global_basis.orthonormalized().inverse() * pull
		lean = Vector2(clampf(-local.x * 0.016, -0.17, 0.17), clampf(local.z * 0.014, -0.10, 0.16) + smoothstep(JOG, SPRINT, going) * 0.07)
	body.poser.lean = body.poser.lean.lerp(lean, 1.0 - exp(-8.0 * dt)) if lean != Vector2.ZERO or body.poser.lean.length() > 0.01 else Vector2.ZERO
	if swimming:
		if going > 0.3:
			_face(flat, 5.0 * dt)
			body.play("swim", 0.35, clampf(going / 1.4, 0.7, 1.4))
		else:
			body.play("tread_water", 0.35)
		return
	if not is_on_floor() and _air > 0.12:
		if body.playing() != "jump" or body.finished():
			body.play("in_air", 0.25)
		return
	if body.playing() == "land" and not body.finished() and going < 1.0:
		return
	if body.playing() == "jump" and _air == 0.0 and velocity.y > 0.0:
		return
	if fighter.guarding:
		body.poser.fists = 1.0
		if foe_near:
			_face(foe.body.global_position - global_position, 10.0 * dt)
		if going < 0.3:
			body.play("block", 0.1, 0.9)
			return
	if going > 0.25:
		_still = 0.0
		var backwards := false
		if foe_near and going < 2.0:                               # keep the eyes on them and step back
			_face(foe.body.global_position - global_position, 9.0 * dt)
			backwards = body.global_basis.z.dot(flat) < 0.0
		else:
			_face(flat, (12.0 if going < 4.0 else 8.0) * dt)
		body.move(going, 0.2)
		if backwards:
			body.player.speed_scale = -body.player.speed_scale
		_step += going * dt
		if _step > (0.72 if going < 2.0 else (1.05 if going < 4.5 else 1.65)) and is_on_floor():
			_step = 0.0
			if Game.sound:
				Game.sound.footstep(global_position, going)
	elif fighter.alert > 0.0:
		if foe_near:
			_face(foe.body.global_position - global_position, 9.0 * dt)
		body.play("guard", 0.2)
	else:
		_still += dt
		if _still > 9.0:
			body.play("m_idle_look_around_01", 0.6)
		else:
			body.idle()


func _face(dir: Vector3, amount: float) -> void:
	body.rotation.y = lerp_angle(body.rotation.y, atan2(dir.x, dir.z), 1.0 - exp(-amount))


## The feet touch the ground after a jump or a drop.
func _touch_down() -> void:
	if Game.sound:
		Game.sound.thump(global_position, clampf(_fall / 16.0, 0.02, 0.6))
	if _fall > 11.5:                                              # more than about six metres
		_harm((_fall - 9.0) * 9.0)
		_go_down(Vector3(velocity.x, -1.0, velocity.z))
	elif Vector2(velocity.x, velocity.z).length() < 2.0 or _fall > 7.0:
		body.play("land", 0.08, 1.5 if _fall < 6.0 else 1.1, 0.12)


## People are not made of air: walk into somebody and both give way, run into them and they fall.
func _brush_past() -> void:
	for w in Game.crowd.walkers:
		var to := w.body.global_position - global_position
		if absf(to.y) > 1.4 or w.mood == Crowd.Mood.LIES:
			continue
		to.y = 0.0
		var far := to.length()
		if far > 0.52 or far < 0.01:
			continue
		var dir := to / far
		var into := Vector3(velocity.x, 0, velocity.z).dot(dir)
		global_position -= dir * (0.52 - far) * 0.5
		if into > 5.2:
			Game.crowd.bowl_over(w, dir, into)
			velocity *= 0.45
			body.poser.hit(-dir, 0.5, false)
		elif into > 0.6 and w.fighter.push.length() < 0.5:
			w.fighter.push = dir * minf(into, 2.0)
			w.person.poser.hit(dir, 0.15 + into * 0.06, false)


# ---- fighting

func attack(kind: String) -> void:
	if locked or not _on_foot() or swimming or not is_on_floor():
		return
	if fighter.busy() and not fighter._landed:
		_wish = kind
		return
	_strike(kind)


func _strike(kind: String) -> void:
	foe = Game.crowd.nearest(global_position, body.global_basis.z, 3.4)
	if not fighter.throw_blow(kind):
		return
	_combo = _combo + 1 if kind == COMBO[_combo % COMBO.size()] else 0
	if Game.sound:
		Game.sound.whoosh(global_position)


## Turn to the one in front and step in until the blow reaches.
func _lunge() -> Vector3:
	if foe == null or not is_instance_valid(foe.body) or fighter.blow == "":
		return Vector3.ZERO
	var to := foe.body.global_position - global_position
	to.y = 0.0
	body.rotation.y = lerp_angle(body.rotation.y, atan2(to.x, to.z), 0.3)
	var wanted: float = float(Person.strikes[fighter.blow].reach) * 0.82
	var left := fighter.lands_in()
	if left == INF:
		return Vector3.ZERO
	return to.normalized() * clampf((to.length() - wanted) / maxf(left, 0.06), -1.5, 6.5)


func _land_blow() -> void:
	if foe == null or not is_instance_valid(foe.body) or not fighter.reaches(foe.body.global_position):
		return
	var dir := foe.body.global_position - global_position
	dir.y = 0.0
	var did := Game.crowd.struck(foe, fighter.blow, dir.normalized())
	if did == "":
		return
	Game.crowd.alarm(global_position, 13.0, foe)
	_shake = maxf(_shake, 0.10 if did != "down" else 0.2)
	if Game.sound:
		Game.sound.punch(foe.body.global_position + Vector3(0, 1.4, 0), float(Fighter.BLOWS[fighter.blow].harm) / 24.0, did == "blocked")


## A blow from somebody else arrives.
func struck(kind: String, dir: Vector3) -> void:
	if not _on_foot() or locked:
		return
	var guarded := fighter.guarding
	var down := fighter.take(kind, dir, 0.55)
	_quiet = 0.0
	if not guarded:
		hurt = 1.0
		_wish = ""
	_shake = maxf(_shake, 0.12 if guarded else 0.3)
	if Game.sound:
		Game.sound.punch(global_position + Vector3(0, 1.4, 0), 0.5, guarded)
		if not guarded and randf() < 0.5:
			Game.sound.groan(body)
	if down:
		fighter.drop(kind, dir)
		_out()


func _harm(amount: float) -> void:
	fighter.health = maxf(fighter.health - amount, 0.0)
	_quiet = 0.0
	hurt = 1.0


## Fall over with this speed.
func _go_down(speed: Vector3, from: Vehicle = null) -> void:
	fighter.stop()
	_wish = ""
	climbing = null
	body.fall(speed, from)
	velocity = Vector3.ZERO
	_shape.set_deferred("disabled", true)
	if fighter.health <= 0.0:
		_out()


func _run_over(speed: Vector3) -> void:
	_harm(speed.length() * 3.2)
	_shake = 0.6
	if Game.sound:
		Game.sound.thump(global_position, clampf(speed.length() / 14.0, 0.3, 1.0))
	_go_down(speed.limit_length(13.0) * 0.8 + Vector3(0, minf(speed.length() * 0.18, 2.4), 0))


## No strength left. main.gd takes the player to a hospital.
func _out() -> void:
	_shape.set_deferred("disabled", true)
	velocity = Vector3.ZERO
	passed_out.emit()


func _lie(dt: float) -> void:
	if _rising:
		var p := global_position + body.travelled()
		p.y = lerpf(p.y, Game.streamer.height_at(p), 1.0 - exp(-10.0 * dt)) if absf(p.y - Game.streamer.height_at(p)) < 1.0 else p.y
		global_position = p
		var u := body.player.current_animation_position / Person.length(body.playing())
		if body.finished() or (u > 0.72 and _stick().length() > 0.3):
			_rising = false
			_shape.set_deferred("disabled", false)
		return
	var r := body.ragdoll
	var at := r.hips().global_position
	var floor_y := _floor_under(at)
	global_position = Vector3(at.x, floor_y, at.z)
	body.position = Vector3.ZERO
	var deep := Game.streamer.water_at(at) - floor_y > SWIM
	if fighter.health > 0.0 and ((r.rest > 0.25 and r.age > 0.9) or r.age > 7.0 or (deep and r.age > 1.5)):
		body.rise(floor_y)
		global_position = body.global_position
		body.position = Vector3.ZERO
		_rising = true
		if deep:
			_rising = false
			global_position.y = Game.streamer.water_at(at) - SWIM
			_shape.set_deferred("disabled", false)
		reset_physics_interpolation()


func _floor_under(p: Vector3) -> float:
	var hit := get_world_3d().direct_space_state.intersect_ray(PhysicsRayQueryParameters3D.create(p + Vector3(0, 0.4, 0), p - Vector3(0, 1.6, 0), 1))
	return hit.position.y if not hit.is_empty() else Game.streamer.height_at(p)


# ---- climbing

func _climb_on(dt: float) -> void:
	climbing.tick(dt, _stick(), not locked and Input.is_action_just_pressed("jump") and climbing._time > 0.2)
	if climbing and not climbing.going():
		climbing = null
		_air = 0.0
		_fall = 0.0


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


## Walk up to a vehicle and take it: open the door, pull out whoever sits there, get in.
func enter(v: Vehicle) -> void:
	if not _on_foot() or _air > 0.28:                             # nobody opens a door in the middle of a fall
		return
	target = null
	fighter.stop()
	_wish = ""
	boarding = Boarding.enter(self, v)


func _board(dt: float) -> void:
	if boarding.step == Boarding.Step.WALK and _stick().length() > 0.5 and boarding._time > 0.5:      # changed their mind
		boarding.cancel()
	boarding.tick(dt)
	if boarding.step not in [Boarding.Step.WALK, Boarding.Step.FAILED]:
		global_position = boarding.car.global_position
	if boarding.going():
		return
	var b := boarding
	boarding = null
	if b.step == Boarding.Step.FAILED:
		_back_on_foot(global_position, Vector3.ZERO)
	elif b.leaving:
		var at := body.global_position
		at.y = _floor_under(at + Vector3(0, 0.5, 0))
		step_out(at)
	else:
		sit_in(b.car)


## From now on the body moves with the vehicle.
func ride_along(v: Vehicle) -> void:
	_shape.set_deferred("disabled", true)
	velocity = Vector3.ZERO
	body.reparent(v, true)
	body.poser.lean = Vector2.ZERO
	fighter.guarding = false


## At the wheel of a vehicle, ready to drive. Boarding ends with this.
func sit_in(v: Vehicle) -> void:
	if car:
		return
	boarding = null
	climbing = null
	Game.traffic.release(v)
	var there := v.occupant()
	if there and there != body:
		Game.crowd.adopt(there, v.global_basis.x * 2.5 + Vector3(0, 1, 0), v)
	v.wake(-v.global_basis.z * v.speed * 0.3)
	v.set_meta("driverless", true)
	_shape.set_deferred("disabled", true)
	velocity = Vector3.ZERO
	car = v
	target = null
	v.braked = false
	v.driver = self
	v.engine_on = true
	v.sleeping = false
	v.can_sleep = false
	v.crashed.connect(_on_crash)
	if body.get_parent() != v:
		body.reparent(v, false)
	if body.seat != 0:
		body.ride(v)
	_idle = 5.0
	v.set_beams(Game.darkness > 0.3)
	if Game.sound:
		Game.sound.starter(v)


func leave() -> void:
	if car == null or boarding:
		return
	var v := car
	if v.global_basis.y.y < 0.5:                                  # on its side or roof: crawl out
		_let_go_of(v)
		_back_on_foot(_free_spot(v), v.linear_velocity * 0.3)
		body.play("get_up_front", 0.0, 1.3, 0.6)
		_rising = true
		return
	if v.linear_velocity.length() > 4.0:                          # still moving: jump out and roll
		_let_go_of(v)
		var speed := v.linear_velocity * 0.85 + v.global_basis.x * 2.4 + Vector3(0, 0.6, 0)
		var pose := body.global_transform
		body.reparent(self, true)
		global_position = pose.origin
		body.global_transform = Transform3D(pose.basis.orthonormalized(), pose.origin + v.global_basis.x * 0.35)
		body.seat = -1
		v.door_goal = 1.0
		_harm(clampf(v.linear_velocity.length() - 6.0, 0.0, 30.0) * 2.2)
		_go_down(speed, v)
		return
	if Game.streamer.water_at(v.global_position) - v.global_position.y > 0.9 or _blocked(v.door() + v.global_basis.x * 0.1, v):
		_let_go_of(v)
		_back_on_foot(_free_spot(v), v.linear_velocity * 0.4)
		return
	_let_go_of(v)
	boarding = Boarding.leave(self, v)


## Hands off the wheel; the vehicle stands on its own again.
func _let_go_of(v: Vehicle) -> void:
	v.driver = null
	v.engine_on = false
	v.throttle = 0.0
	v.steer = 0.0
	v.handbrake = false
	v.horn = false
	v.can_sleep = true
	if v.crashed.is_connected(_on_crash):
		v.crashed.disconnect(_on_crash)
	v.set_beams(false)
	car = null


## Beside the door, on the other side, or on the roof when both sides are blocked.
func _free_spot(v: Vehicle) -> Vector3:
	var top := v.global_position + Vector3(0, v.size.end.y + 0.3, 0)
	for spot: Vector3 in [v.door(), v.global_transform * Vector3(-v.spec.side, 0.3, v.hips.z)]:
		if not _blocked(spot, v):
			return spot
	return top


## The last step out of a vehicle: standing on the road at `at`.
func step_out(at: Vector3) -> void:
	var turn := body.global_rotation.y
	body.reparent(self, true)
	body.poser.cut(0.35)
	global_position = at
	body.transform = Transform3D(Basis(Vector3.UP, turn), Vector3.ZERO)
	body.stand_up()
	_shape.set_deferred("disabled", false)
	velocity = Vector3.ZERO
	reset_physics_interpolation()


## Stand on foot at another place at once.
func _back_on_foot(out: Vector3, speed: Vector3) -> void:
	var turn := body.global_rotation.y
	if body.get_parent() != self:
		body.reparent(self, false)
	body.transform = Transform3D(Basis(Vector3.UP, turn), Vector3.ZERO)
	body.poser.lean = Vector2.ZERO
	var floor_y := Game.streamer.height_at(out)
	global_position = Vector3(out.x, maxf(out.y - 0.25, floor_y + 0.02) if absf(out.y - floor_y) < 6.0 else out.y, out.z)
	velocity = speed
	_shape.set_deferred("disabled", false)
	body.stand_up()
	reset_physics_interpolation()


## Where somebody arrives who travels to a place in the middle of a road: the nearest free ground beside it, with no wall in between.
func beside_the_road(p: Vector3) -> Vector3:
	if not Roads.in_lane(p, 0.4):
		return p
	var chest := Vector3(0, 1.2, 0)
	var from := Vector3(p.x, Game.streamer.height_at(p), p.z) + chest
	for far in range(2, 16):
		for i in 16:
			var spot := p + Vector3(far, 0, 0).rotated(Vector3.UP, i * TAU / 16.0)
			spot.y = Game.streamer.height_at(spot)
			if Roads.in_lane(spot, 0.6) or _blocked(spot):
				continue
			if get_world_3d().direct_space_state.intersect_ray(PhysicsRayQueryParameters3D.create(from, spot + chest, 1)).is_empty():
				return spot
	return p


func _blocked(spot: Vector3, v: Vehicle = null) -> bool:
	var probe := PhysicsShapeQueryParameters3D.new()
	var shape := CapsuleShape3D.new()
	shape.radius = 0.25
	shape.height = 1.5
	probe.shape = shape
	probe.transform = Transform3D(Basis.IDENTITY, spot + Vector3(0, 0.95, 0))
	probe.collision_mask = 1 | 2
	probe.exclude = [v.get_rid(), get_rid()] if v else [get_rid()]
	return not get_world_3d().direct_space_state.intersect_shape(probe, 1).is_empty()


func _drive(_dt: float) -> void:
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


func _on_crash(strength: float) -> void:
	_shake = clampf(_shake + strength * 0.05, 0.0, 0.7)
	body.poser.hit(-car.global_basis.z, clampf(strength * 0.08, 0.1, 0.9), true)
	if strength > 9.0:
		_harm(minf((strength - 9.0) * 3.0, fighter.health - 1.0))  # nobody passes out at the wheel
	if Game.sound:
		Game.sound.thump(global_position, clampf(strength / 9.0, 0.15, 1.0))


## Stop getting into or out of a vehicle, and stand at `p` instead.
func break_off(p: Vector3) -> void:
	if boarding:
		boarding.cancel()
		boarding = null
		_back_on_foot(p, Vector3.ZERO)


## Move to another place at once (fast travel). A vehicle comes along.
func put(p: Vector3, heading := NAN) -> void:
	p.y = maxf(Game.streamer.height_at(p) + 0.1, Game.streamer.water_at(p) - SWIM)
	break_off(p)
	climbing = null
	_air = 0.0
	_fall = 0.0
	if body.ragdoll:
		body.rise(p.y)
		body.position = Vector3.ZERO
	if _rising or (car == null and body.playing().begins_with("get_up")):
		_rising = false
		body.stand_up()
	if car:
		car.flooded = false
		car.engine_on = true
		var turn := car.global_rotation.y if is_nan(heading) else heading
		car.global_transform = Transform3D(Basis(Vector3.UP, turn), p + Vector3(0, 0.35, 0))
		car.linear_velocity = Vector3.ZERO
		car.angular_velocity = Vector3.ZERO
		car.reset_physics_interpolation()
	else:
		_shape.set_deferred("disabled", false)
	global_position = p
	velocity = Vector3.ZERO
	foe = null
	if not is_nan(heading):
		yaw = heading
		if car == null:
			body.rotation.y = heading + PI
	_back = 0.0
	_mode = -1
	reset_physics_interpolation()


# ---- the camera

func _process(dt: float) -> void:
	_idle += dt
	var look := Basis.from_euler(Vector3(pitch, yaw, 0))
	var skip: Array[RID] = [get_rid()]
	var head: Vector3
	var back := _zoom
	var fov := 60.0
	var mode := 0
	if car or boarding:
		var v := car if car else boarding.car
		var t := v.get_global_transform_interpolated()
		var share := 1.0 if car else 0.0                          # beside the vehicle the camera stays close to the body
		mode = 2 if car else 1
		skip.append(v.get_rid())
		if car and _idle > 1.4 and absf(v.speed) > 1.5:           # drift back behind the vehicle
			var behind := t.basis.get_euler().y + (PI if v.speed < -2.0 else 0.0)
			yaw = lerp_angle(yaw, behind, 1.0 - exp(-2.6 * dt))
			pitch = lerpf(pitch, -0.13, 1.0 - exp(-1.6 * dt))
			look = Basis.from_euler(Vector3(pitch, yaw, 0))
		var near := body.hips() + Vector3(0, 0.62, 0)
		if boarding and boarding.step == Boarding.Step.WALK:
			near = get_global_transform_interpolated().origin + Vector3(0, 1.52, 0)
		var height := v.size.end.y * 0.72 + (0.55 if v.spec.open else 0.35)      # over the roof, so that the road can be seen
		head = near.lerp(t.origin + Vector3(0, height, 0), share)
		back = lerpf(_zoom + 0.5, v.size.size.z * 0.55 + 3.2 + (_zoom - 3.0) * 0.8, share)
		fov += clampf(absf(v.speed) * 0.42, 0.0, 14.0) * share
	elif is_down() or climbing:
		mode = 3
		head = body.hips() + Vector3(0, 0.75, 0)
		back = _zoom + 0.6
	else:
		var foot := get_global_transform_interpolated().origin
		_smooth_y = foot.y if absf(_smooth_y - foot.y) > 1.5 else lerpf(_smooth_y, foot.y, 1.0 - exp(-14.0 * dt))
		var fast := smoothstep(JOG, SPRINT, Vector2(velocity.x, velocity.z).length())
		head = Vector3(foot.x, _smooth_y + 1.56, foot.z) + look.x * (0.40 if fighter.alert <= 0.0 else 0.55)
		back += fast * 0.35
		fov += fast * 3.0
	if mode != _mode:                                             # from the feet to the wheel and back in one smooth move
		_lag = _head - head if _mode >= 0 and _head.distance_to(head) < 12.0 else Vector3.ZERO
		_mode = mode
	_lag = _lag.lerp(Vector3.ZERO, 1.0 - exp(-4.5 * dt))
	_head = head + _lag
	_back = lerpf(_back, back * (1.0 if _view == 0 else 1.6), 1.0 - exp(-4.0 * dt)) if _back > 0.0 else back
	camera.fov = lerpf(camera.fov, fov, 1.0 - exp(-3.0 * dt))
	var jolt := Vector3(sin(Time.get_ticks_msec() * 0.091), cos(Time.get_ticks_msec() * 0.077), 0) * _shake * 0.12
	if _view == 2 and mode != 1 and mode != 3:
		_through_the_eyes(look, jolt, dt)
	else:
		_place_camera(get_world_3d().direct_space_state, _head, look, look.z * _back + jolt, skip, dt)


## The camera sits just in front of the face, so that your own arms and the steering wheel can be seen.
func _through_the_eyes(look: Basis, jolt: Vector3, dt: float) -> void:
	var sk := body.skeleton
	var face: Vector3 = sk.global_transform * sk.get_bone_global_pose(body.poser.bone("Bip01 Head")).origin
	if car:
		var t := car.get_global_transform_interpolated()
		var eye := car.global_transform.affine_inverse() * face
		var turned := Basis.from_euler(Vector3(pitch + 0.10, yaw, t.basis.get_euler().z * 0.6))
		camera.global_transform = Transform3D(turned, t * (eye + Vector3(0, 0.07, -0.15)) + jolt)
	else:
		body.rotation.y = lerp_angle(body.rotation.y, yaw + PI, 1.0 - exp(-26.0 * dt)) if fighter.alert <= 0.0 else body.rotation.y
		var foot := get_global_transform_interpolated().origin
		var eye := Vector3(foot.x, maxf(face.y, foot.y + 0.9) + 0.07, foot.z)
		camera.global_transform = Transform3D(look, eye - Basis(Vector3.UP, yaw).z * 0.17 + jolt)


## Pull the camera in front of walls and keep it above the ground.
func _place_camera(space: PhysicsDirectSpaceState3D, from: Vector3, look: Basis, offset: Vector3, skip: Array[RID], dt: float) -> void:
	var hit := space.intersect_ray(PhysicsRayQueryParameters3D.create(from, from + offset * 1.08, 1, skip))
	var share := 1.0
	if not hit.is_empty():
		share = clampf((from.distance_to(hit.position) - 0.25) / offset.length(), 0.08, 1.0)
	_share = share if share < _share else lerpf(_share, share, 1.0 - exp(-4.0 * dt))
	var p := from + offset * _share
	p.y = maxf(p.y, Game.streamer.height_at(p) + 0.25) if p.y > Game.streamer.height_at(p) - 3.0 else p.y
	p.y = maxf(p.y, Game.streamer.water_at(p) + 0.3)
	camera.global_transform = Transform3D(look, p)
