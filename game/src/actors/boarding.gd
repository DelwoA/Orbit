class_name Boarding
extends RefCounted
## Getting into and out of vehicles, one step after the other: walk to the door, open it, pull out whoever sits there, sit down, pull it shut.
## From the moment the door is opened everything happens in the space of the vehicle, so it also works on a slope or while the vehicle still rolls.

enum Step { WALK, OPEN, PULL, SIT, LEAVE, DONE, FAILED }
const LENGTH := {Step.OPEN: 0.72, Step.PULL: 1.55, Step.SIT: 1.30, Step.LEAVE: 1.45}
const WALK_LIMIT := 7.0                                            # seconds to reach the door

var step := Step.WALK
var car: Vehicle
var victim: Person                                                # who sat at the wheel
var player: Player
var body: Person
var leaving := false
var side := 1.0                                                   # +1: from the right, -1: from the left (motorbikes only)
var _time := 0.0
var _flank := 0.0                                                 # how far out the side of the vehicle is
var _ground := 0.0                                                # height of the road in the space of the vehicle
var _thrown := false
var _stuck := 0.0
var _from := Vector3.ZERO                                         # where the player stood before sitting down


static func enter(who: Player, v: Vehicle) -> Boarding:
	var b := Boarding.new()
	b.player = who
	b.body = who.body
	b.car = v
	b.victim = v.occupant()
	if v.type == "pulsar" and v.to_local(who.global_position).x < 0.0:
		b.side = -1.0
	b._flank = (v.door_node.transform * v.grip).x if v.door_node else float(v.spec.side) - 0.42
	v.braked = true
	Game.traffic.hold(v)
	return b


static func leave(who: Player, v: Vehicle) -> Boarding:
	var b := Boarding.new()
	b.player = who
	b.body = who.body
	b.car = v
	b._flank = (v.door_node.transform * v.grip).x if v.door_node else float(v.spec.side) - 0.42
	b._measure_ground()
	b.step = Step.LEAVE
	b.leaving = true
	v.braked = true
	v.door_goal = 1.0
	var clip := "m_sit_stand_up_chair_right"
	b.body.cut(clip, b.body.transform, 0.3, 1.5, 0.35, v)
	b.body.poser.let_go(Poser.Limb.LEFT_HAND, 4.0)
	b.body.poser.fists = 0.0
	if v.door_node:
		b.body.poser.reach(Poser.Limb.RIGHT_HAND, v.grip + Vector3(-0.10, 0.0, 0.0), v.door_node, 7.0)
	else:
		b.body.poser.let_go(Poser.Limb.RIGHT_HAND, 4.0)
	return b


## Changed their mind on the way, or something else came first.
func cancel() -> void:
	if step == Step.PULL and not _thrown and is_instance_valid(victim):
		_thrown = true
		Game.crowd.adopt(victim, car.global_basis * Vector3(1.6 * side, 0.7, 0.0), car)      # half way out of the door already
	if is_instance_valid(car):
		car.braked = false
		Game.traffic.hold(car, false)
	step = Step.FAILED


func going() -> bool:
	return step != Step.DONE and step != Step.FAILED


## Where the player stands beside the seat, in the space of the vehicle.
func stance() -> Vector3:
	return Vector3((_flank + 0.42) * side, _ground, car.hips.z + 0.10)


func _measure_ground() -> void:
	var p := car.global_transform * Vector3((_flank + 0.42) * side, 0.0, car.hips.z)
	var hit := car.get_world_3d().direct_space_state.intersect_ray(PhysicsRayQueryParameters3D.create(p + Vector3.UP, p + Vector3.DOWN * 2.0, 1))
	_ground = clampf((car.global_transform.affine_inverse() * (hit.position if not hit.is_empty() else p)).y, -0.6, 0.5)


func tick(dt: float) -> void:
	if not is_instance_valid(car) or not car.is_inside_tree():
		step = Step.FAILED
		return
	_time += dt
	match step:
		Step.WALK: _walk(dt)
		Step.OPEN: _open()
		Step.PULL: _pull()
		Step.SIT: _sit()
		Step.LEAVE: _leave()


func _next(to: Step) -> void:
	step = to
	_time = 0.0


# ---- to the door

func _walk(dt: float) -> void:
	var here := car.global_transform.affine_inverse() * player.global_position
	var goal := Vector3((_flank + 0.42) * side, 0, car.hips.z + 0.10)
	if car.door_node:                                             # beside the edge of the door that opens, not in its way
		goal = Vector3(_flank + 0.40, 0, (car.door_node.transform * car.grip).z + 0.34)
	var at := goal
	var half := car.size.size.x * 0.5 + 0.42
	if here.x * side < _flank * 0.8 and absf(here.z - car.size.get_center().z) < car.size.size.z * 0.5 + 0.35:
		var rear := here.z > goal.z                               # on the wrong side: round the nearer end
		var end := (car.size.end.z + 0.55) if rear else (car.size.position.z - 0.55)
		at = Vector3(-half * side if absf(here.z - end) > 0.5 else (half + 0.1) * side, 0, end)
	elif here.x * side < _flank * 0.8:
		at = Vector3((half + 0.1) * side, 0, here.z)
	var to := car.global_basis * (at - Vector3(here.x, 0, here.z))
	to.y = 0.0
	var close := Vector2(here.x - goal.x, here.z - goal.z).length()
	var speed := 3.2 if close > 1.6 else 1.5
	var before := player.global_position
	player.stride(to.normalized() * speed, dt)
	_stuck = _stuck + dt if player.global_position.distance_to(before) < speed * dt * 0.25 else 0.0
	if close < 0.22 and absf(car.speed) < 1.2:
		_arrive()
	elif _time > WALK_LIMIT or _stuck > 0.9 or player.global_position.distance_to(car.global_position) > car.size.size.z * 0.5 + 9.0:
		if close < 1.3 and absf(car.speed) < 1.2:
			_arrive()
		else:
			cancel()


func _arrive() -> void:
	_measure_ground()
	Game.traffic.release(car)
	car.wake(Vector3.ZERO)
	car.can_sleep = false
	car.sleeping = false
	player.ride_along(car)
	if car.door_node:
		_next(Step.OPEN)
		var at := Vector3(_flank + 0.40, _ground, (car.door_node.transform * car.grip).z + 0.34)
		body.cut("m_try_door_outwards", Transform3D(Basis(Vector3.UP, deg_to_rad(-112.0)), at), 0.25, 1.5, 1.25, car)
		body.poser.reach(Poser.Limb.RIGHT_HAND, car.grip, car.door_node, 6.0)
		body.poser.look_at_point = car.global_transform * car.hips
	else:
		_after_door()


func _open() -> void:
	if _time > 0.24:
		car.door_goal = 1.0
	if car.door_at > 0.55:
		body.poser.let_go(Poser.Limb.RIGHT_HAND, 5.0)
	if Game.sound and _time > 0.24 and _time - 1.0 / Engine.physics_ticks_per_second <= 0.24:
		Game.sound.latch(car.global_position)
	if _time > LENGTH[Step.OPEN]:
		_after_door()


func _after_door() -> void:
	body.poser.look_at_point = Vector3.INF
	if victim and is_instance_valid(victim):
		_next(Step.PULL)
		body.cut("drag_out", Transform3D(Basis(Vector3.UP, -PI / 2 * side), stance()), 0.3, 1.15, 0.75, car)
		victim.seat = -1
		victim.poser.let_go_all(5.0)
		victim.poser.fists = 0.0
		victim.cut("dragged_out", victim.transform, 0.35, 1.15, 0.8, car)
		if Game.sound:
			Game.sound.shout(victim)
	else:
		_start_sitting()


# ---- the driver comes out

func _pull() -> void:
	var u := clampf(_time / LENGTH[Step.PULL], 0.0, 1.0)
	if not is_instance_valid(victim):
		_start_sitting()
		return
	var out := smoothstep(0.12, 0.80, u)
	var clip_time := 0.8 + _time * 1.15
	if not _thrown:
		var seat := car.hips
		var hips := Vector3(lerpf(seat.x, (_flank + 0.62) * side, out), 0.0, seat.z + 0.10 * out)
		var low := _ground + Person.hip_height("dragged_out", clip_time)
		hips.y = lerpf(seat.y, low, smoothstep(0.35, 0.95, out)) + sin(out * PI) * (0.06 + maxf(seat.y - 0.9, 0.0) * 0.2)
		var turn := lerp_angle(PI, PI / 2 * side, smoothstep(0.0, 0.45, u))   # from facing the road to facing the player
		victim.transform = Transform3D(Basis(Vector3.UP, turn).scaled(victim.scale), hips - Vector3(0, Person.hip_height("dragged_out", clip_time), 0))
		victim.poser.lean = Vector2(0, 0.55 * sin(clampf(out, 0.0, 1.0) * PI)) if not car.spec.open else Vector2.ZERO
		for i in 2:                                               # hold on to the shirt and an arm
			var arm := victim.poser.bone("Bip01 L UpperArm" if i == 0 else "Bip01 R Forearm")
			var at := victim.skeleton.global_transform * victim.skeleton.get_bone_global_pose(arm).origin
			body.poser.reach(Poser.Limb.RIGHT_HAND if i == 0 else Poser.Limb.LEFT_HAND, car.global_transform.affine_inverse() * at, car, 7.0)
		body.poser.fists = 0.7
		body.poser.lean = Vector2(0, 0.42 * (1.0 - smoothstep(0.1, 0.6, u)))
	var back := smoothstep(0.25, 0.8, u)
	body.position = stance() + Vector3((-0.16 + 0.62 * back) * side, 0, -0.10 * back)
	if u > 0.84 and not _thrown:
		_thrown = true
		body.poser.let_go_all(6.0)
		body.poser.fists = 0.0
		var away := car.global_basis * Vector3(1.6 * side, 0.7, 2.9)
		var robbed := Game.crowd.adopt(victim, car.linear_velocity + away, car)
		Game.crowd.alarm(car.global_position, 14.0, robbed)       # whoever sees it runs or stares
	if u >= 1.0:
		_start_sitting()


# ---- sitting down

func _start_sitting() -> void:
	_next(Step.SIT)
	body.poser.lean = Vector2.ZERO
	body.poser.fists = 0.0
	body.cut("m_sit_down_chair_left" if side > 0.0 else "m_sit_down_chair_right", Transform3D(Basis(Vector3.UP, -PI / 2 * side), Vector3(body.position.x, _ground, body.position.z)), 0.28, 1.65, 0.95, car)
	_from = body.position


func _sit() -> void:
	var u := clampf(_time / LENGTH[Step.SIT], 0.0, 1.0)
	_place(u, "m_sit_down_chair_left" if side > 0.0 else "m_sit_down_chair_right", 0.95 + _time * 1.65, _from)
	if car.steering and u > 0.5:
		body.poser.reach(Poser.Limb.LEFT_HAND, Vector3(-car.rim * 0.98, 0.05, -car.rim * 0.15), car.steering, 5.0)
	if car.door_node and u > 0.72:
		body.poser.reach(Poser.Limb.RIGHT_HAND, car.grip + Vector3(-0.10, 0.0, 0.0), car.door_node, 8.0)
	if u > 0.92:
		car.door_goal = 0.0
	if u >= 1.0:
		var pose := Transform3D.IDENTITY
		var clip := Person.RIDE if car.spec.open else "drive"
		pose = Person.seated(clip, car.hips, car.spec.get("back", 0.0) - car.spec.get("lean", 0.0), car.spec.get("rider", 1.0))
		body.poser.lean = Vector2.ZERO
		body.cut(clip, pose, 0.3, 1.0, 0.0, car)
		body.seat = 0
		car.braked = false
		step = Step.DONE


## Hips and feet on their way between the road and the seat; u = 0 beside the vehicle, u = 1 on the seat.
func _place(u: float, clip: String, clip_time: float, outside: Vector3) -> void:
	var seat := car.hips
	var size := lerpf(1.0, float(car.spec.get("rider", 1.0)), u)
	var over := maxf(seat.y + 0.16, 0.72)                         # the hips pass over the sill or the saddle
	if car.type == "pulsar":
		over = seat.y + 0.24
	var hips := Vector3(lerpf(outside.x, seat.x, smoothstep(0.22, 0.88, u)), 0.0, lerpf(outside.z, seat.z, smoothstep(0.05, 0.7, u)))
	hips.y = lerpf(_ground + 0.88, over, smoothstep(0.1, 0.6, u)) if u < 0.6 else lerpf(over, seat.y, smoothstep(0.6, 1.0, u))
	var turn := body.basis.orthonormalized()
	body.transform = Transform3D(turn.scaled(Vector3.ONE * size), hips - Vector3(0, Person.hip_height(clip, clip_time) * size, 0))
	if not car.spec.open:
		body.poser.lean = Vector2(0.0, 0.62 * sin(clampf(u * 1.05, 0.0, 1.0) * PI))
	var far := car.feet_ahead()
	for i in 2:
		var left := i == 0
		var first := left == (side > 0.0)                         # the leg nearer to the vehicle goes in first
		var w := smoothstep(0.10, 0.55, u) if first else smoothstep(0.45, 0.95, u)
		var x := -0.12 if left else 0.12
		var road := Vector3(outside.x, _ground + 0.10, outside.z + (-0.12 if first else 0.12))
		var rest := Vector3(seat.x + x, car.floor_y + 0.10, seat.z - far)
		var lift := 0.16 + maxf(car.floor_y - 0.3, 0.0) * 0.35
		if car.spec.has("pegs"):
			var pegs: Vector3 = car.spec.pegs
			rest = Vector3(pegs.x * signf(x), pegs.y, pegs.z)
			if car.type == "pulsar":                              # one leg swings over the back of the saddle
				lift = 0.75 if first else 0.10
		var at := road.lerp(rest, w) + Vector3(0, sin(w * PI) * lift, 0)
		if car.type == "pulsar" and first:
			at.z += sin(w * PI) * 0.62
		body.poser.reach(Poser.Limb.LEFT_FOOT if left else Poser.Limb.RIGHT_FOOT, at, car, 7.0)


# ---- getting out

func _leave() -> void:
	var clip := "m_sit_stand_up_chair_right"
	var wait := 0.28 if car.door_node else 0.0
	var u := clampf((_time - wait) / (LENGTH[Step.LEAVE] - wait), 0.0, 1.0)
	var clip_time := minf(0.35 + _time * 1.5, Person.length(clip) - 0.02)
	if u > 0.0:
		body.basis = Basis(Vector3.UP, PI).scaled(body.scale)
		_place(1.0 - u, clip, clip_time, stance() + Vector3(0.12, 0, 0.12))
	if u > 0.30:
		body.poser.let_go(Poser.Limb.RIGHT_HAND, 4.0)
	if u >= 1.0:
		car.braked = false
		body.poser.let_go_all(7.0)
		body.poser.lean = Vector2.ZERO
		car.door_goal = 0.0
		step = Step.DONE
