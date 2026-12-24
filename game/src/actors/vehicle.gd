class_name Vehicle
extends RigidBody3D
## One vehicle. In traffic it is moved along the road (frozen body); when a player drives it or something hits it,
## it becomes a full physics body on ray cast suspension.

signal crashed(strength: float)

const REST := 0.11                                               # metres the springs give under the parked weight
const REACH := 0.40                                              # the ray starts this far above the hub

class Wheel:
	var node: Node3D
	var hub: Vector3
	var radius: float
	var steers: bool
	var drives: bool
	var side: float
	var squash := 0.0
	var spin := 0.0
	var slip := 0.0
	var on_ground := false

var type: String
var spec: Dictionary
var size: AABB
var colour := Color(0.5, 0.5, 0.5)                               # of the paint
var wheels: Array[Wheel] = []
var driver: Node3D                                               # Player, or null
var throttle := 0.0                                              # -1..1
var steer := 0.0                                                 # -1 left .. 1 right
var handbrake := false
var braking := false
var horn := false
var speed := 0.0                                                 # metres per second along the nose
var revs := 0.0                                                  # 0..1, for the engine sound
var gear := 1
var lamps := false
var lean := 0.0
var engine_on := false
var flooded := false                                             # stood in deep water; the engine will not run until the vehicle is moved
var hips := Vector3.ZERO                                         # where the driver sits, in the space of the vehicle
var grip := Vector3.ZERO                                         # the handle of the driver's door, in the space of the door
var door_node: Node3D                                            # null when there is no door
var door_goal := 0.0                                             # 0 shut .. 1 open
var door_at := 0.0
var steering: Node3D                                             # the steering wheel turns about its y axis
var rim := 0.18
var floor_y := 0.3                                               # height of the cabin floor
var braked := false                                              # the brakes are held while somebody gets in or out
var still := 0.0                                                 # seconds without moving, for traffic to recover after a knock

var _model: Node3D
var _lights: Dictionary
var _angle := 0.0
var _beams: Array[SpotLight3D] = []
var _two_wheels := false
var _detail := true
var _last_velocity := Vector3.ZERO
var _steering_rest := Basis.IDENTITY


static func make(kind: String, rng: RandomNumberGenerator) -> Vehicle:
	var v := Vehicle.new()
	v.type = kind
	v.spec = Garage.TYPES[kind]
	v._model = Garage.scene(kind).instantiate()
	v._lights = Garage.dress(v._model, kind, rng)
	v.colour = v._lights.colour
	v.add_child(v._model)
	v._build()
	Garage.add_plates(v._model, kind, rng.randi() % 32)           # after _build, which measures the model
	return v


func _build() -> void:
	mass = spec.mass
	collision_layer = 2
	collision_mask = 1 | 2                                        # not people: the player's body counts as infinitely heavy and would throw the vehicle about
	contact_monitor = true
	max_contacts_reported = 4
	continuous_cd = true
	can_sleep = true
	freeze_mode = RigidBody3D.FREEZE_MODE_KINEMATIC
	var rough := PhysicsMaterial.new()
	rough.friction = 0.35
	rough.bounce = 0.05
	physics_material_override = rough
	var found := {}
	for m: MeshInstance3D in _model.find_children("*", "MeshInstance3D", true, false):
		var box := m.get_aabb()
		if String(m.name).begins_with("wheel_"):
			found[String(m.name)] = m
		else:
			size = box if size.size == Vector3.ZERO else size.merge(box)
	_two_wheels = type == "pulsar"
	_find_marks()
	for key: String in found:
		var m: MeshInstance3D = found[key]
		var tag := key.trim_prefix("wheel_")
		var hub: Vector3 = _model.transform * m.position
		var sides: Array[float] = [0.0]
		if tag[1] == "c":                                        # a middle wheel stands on two rays so the vehicle stays upright
			sides = [-0.22, 0.22]
		for s in sides:
			var w := Wheel.new()
			w.node = m
			w.hub = hub + Vector3(s, 0, 0)
			w.radius = m.get_aabb().size.y * 0.5
			w.steers = tag[0] == "f"
			w.drives = tag[0] == "r"
			w.side = s
			wheels.append(w)
	# Two boxes: the lower body and the cabin.
	var low := maxf(size.position.y, 0.26)
	var top := size.end.y
	var waist := lerpf(low, top, 0.55)
	_box(Vector3(size.size.x * 0.90, waist - low, size.size.z * 0.97), Vector3(size.get_center().x, (waist + low) * 0.5, size.get_center().z))
	_box(Vector3(size.size.x * 0.78, top - waist, size.size.z * (0.88 if type in ["bus", "lorry", "van", "tuktuk"] else 0.52)), Vector3(size.get_center().x, (waist + top) * 0.5, size.get_center().z + size.size.z * 0.04))
	center_of_mass_mode = RigidBody3D.CENTER_OF_MASS_MODE_CUSTOM
	center_of_mass = Vector3(0, minf(0.42, top * 0.22) if not _two_wheels else 0.2, 0.0)
	inertia = Vector3(size.size.z ** 2 + top ** 2, size.size.z ** 2 + size.size.x ** 2, (size.size.x ** 2 + top ** 2) * 1.6) * mass / 12.0
	angular_damp = 0.6
	linear_damp = 0.02
	linear_damp_mode = RigidBody3D.DAMP_MODE_REPLACE              # otherwise the 0.1 of the project comes on top, which halves the top speed
	body_entered.connect(_on_hit)


## How far in front of the hips the driver's feet are. In a van the front is close, and the shoes have to stay behind it.
func feet_ahead() -> float:
	return minf(0.62 if type in ["bus", "lorry"] else 0.74, hips.z - size.position.z - 0.34)


## The model says where its seat, door handle and steering wheel are.
func _find_marks() -> void:
	hips = spec.get("seat", Vector3.ZERO)
	for m: Node3D in _model.find_children("*", "Node3D", true, false):
		match String(m.name):
			"door": door_node = m
			"steering": steering = m
			"mark_seat": hips = m.position
			"mark_handle": grip = m.position
			"mark_rim": rim = m.position.length()
	if door_node:
		grip = door_node.transform.affine_inverse() * grip
	if steering:
		_steering_rest = steering.basis
	floor_y = hips.y - (0.42 if type in ["bus", "lorry"] else (0.30 if not spec.open else 0.36))


func _box(extent: Vector3, at: Vector3) -> void:
	var shape := CollisionShape3D.new()
	var b := BoxShape3D.new()
	b.size = extent
	shape.shape = b
	shape.position = at
	add_child(shape)


## Switch from following the road to real physics, keeping the current speed.
func wake(velocity := Vector3.INF) -> void:
	if not freeze:
		return
	freeze = false
	still = 0.0
	sleeping = false
	linear_velocity = velocity if velocity.is_finite() else -global_basis.z * speed
	_last_velocity = linear_velocity


func _on_hit(other: Node) -> void:
	var hit := (linear_velocity - _last_velocity).length()
	if other is Vehicle and (other as Vehicle).freeze and not freeze:
		# The other one was fixed in place, so the physics engine has just stopped this vehicle dead.
		# Share out the speed it had before the hit instead, by weight.
		var hit_car := other as Vehicle
		var theirs := -hit_car.global_basis.z * hit_car.speed
		var share := mass / (mass + hit_car.mass)
		var together := _last_velocity * share + theirs * (1.0 - share)
		hit_car.wake(theirs + (together - theirs) * 1.15)
		linear_velocity = _last_velocity + (together - _last_velocity) * 0.9
	if hit > 1.5:
		crashed.emit(hit)


func _physics_process(dt: float) -> void:
	if freeze:
		return
	var space := get_world_3d().direct_space_state
	var basis := global_basis
	var up := basis.y
	var forward := -basis.z
	speed = linear_velocity.dot(forward)
	still = still + dt if linear_velocity.length() < 0.6 else 0.0
	var top: float = spec.top / 3.6
	var fast := clampf(absf(speed) / 32.0, 0.0, 1.0)
	var goal: float = -steer * spec.steer * lerpf(1.0, 0.16, sqrt(fast))
	_angle = move_toward(_angle, goal, dt * lerpf(2.6, 1.2, fast))
	var count := wheels.size()
	var driven := 0
	for w in wheels:
		if w.drives:
			driven += 1
	var load_ := mass * 9.81 / count
	var spring := load_ / REST
	var damper := 2.0 * 0.42 * sqrt(spring * mass / count)
	var push := 0.0
	var brake := 0.0
	braking = false
	var deep := Game.streamer.water_at(global_position) - global_position.y
	if deep > 0.0:                                                # water slows it down and carries some of the weight
		apply_central_force((Vector3.UP * 5.5 - linear_velocity * 1.6) * mass * minf(deep, 1.2))
		flooded = flooded or deep > 0.9
	if flooded:
		engine_on = false
	elif engine_on or driver:
		if throttle > 0.01:
			if speed < -0.8:
				brake = throttle
			else:
				var left := clampf(1.0 - pow(maxf(speed, 0.0) / top, 2.2), 0.0, 1.0)
				# The last part makes up for what rolling takes (see f_along and linear_damp), so that only air and hills hold it back.
				push = throttle * (spec.force * left * lerpf(1.0, 0.42, clampf(speed / top * 1.6, 0.0, 1.0)) + mass * maxf(speed, 0.0) * 0.055 * minf(left * 8.0, 1.0))
		elif throttle < -0.01:
			if speed > 0.8:
				brake = -throttle
			else:
				push = throttle * spec.force * 0.45 * clampf(1.0 + speed / 7.0, 0.0, 1.0)
		braking = brake > 0.05
	if braked:
		push = 0.0
		brake = 1.0
	elif not engine_on and driver == null and not flooded:
		brake = 0.6                                              # nobody inside: parking brake
	var wet := Game.wetness
	var touching := 0
	for w in wheels:
		var hub := global_transform * w.hub
		var from := hub + up * REACH
		var query := PhysicsRayQueryParameters3D.create(from, hub - up * (w.radius + REST), 1, [get_rid()])
		var hit := space.intersect_ray(query)
		w.on_ground = not hit.is_empty()
		w.slip = 0.0
		if not w.on_ground:
			w.squash = move_toward(w.squash, -REST, dt)
			w.spin += speed / w.radius * dt
			continue
		touching += 1
		var gone := from.distance_to(hit.position)
		var press := clampf(REACH + w.radius + REST - gone, 0.0, REST + 0.28)
		w.squash = press - REST
		var arm: Vector3 = hit.position - global_position
		var v := linear_velocity + angular_velocity.cross(arm - basis * center_of_mass)
		var normal: Vector3 = hit.normal
		var hold := maxf(0.0, spring * press - damper * v.dot(up))
		if press > REST + 0.12:                                  # bump stop
			hold += spring * 3.0 * (press - REST - 0.12)
		hold = minf(hold, load_ * 6.0)
		apply_force(up * hold, arm)
		var turn := basis.rotated(up, _angle) if w.steers else basis
		var along := turn.z * -1.0
		along = (along - normal * along.dot(normal)).normalized()
		var side := along.cross(normal).normalized()
		var grip := hold * lerpf(1.15, 0.80, wet) * (0.62 if handbrake and w.drives else 1.0)
		var v_side := v.dot(side)
		var v_along := v.dot(along)
		var f_side := -v_side * (mass / count) / dt * 0.38
		var f_along := 0.0
		if w.drives:
			f_along += push / driven
			if handbrake:
				f_along -= signf(v_along) * minf(absf(v_along) * mass / count / dt * 0.5, grip)
		if brake > 0.0:
			f_along -= signf(v_along) * minf(absf(v_along) * mass / count / dt * 0.5, brake * grip * 0.85)
		f_along -= v_along * mass / count * 0.035
		var total := Vector2(f_side, f_along)
		if total.length() > grip:
			w.slip = clampf(total.length() / maxf(grip, 1.0) - 1.0, 0.0, 1.0) * clampf(linear_velocity.length() / 6.0, 0.0, 1.0)
			total = total.normalized() * grip
		# Applied a little above the road so the body rolls in corners without tipping over.
		apply_force(side * total.x + along * total.y, arm + up * w.radius * (1.1 if _two_wheels else 0.75))
		w.spin += v_along / w.radius * dt
	apply_central_force(-linear_velocity * linear_velocity.length() * 0.42 * (size.size.x * size.end.y / 2.4))
	if touching > 0 and absf(speed) > 6.0:
		apply_central_force(-up * absf(speed) * mass * 0.05)
	if _two_wheels or type == "tuktuk":                          # the rider keeps it upright
		var tip := up.cross(Vector3.UP)
		apply_torque(tip * mass * 9.0 - angular_velocity * Vector3(1, 0.2, 1) * mass * 0.8)
	_engine(dt, top)
	_last_velocity = linear_velocity


func _engine(dt: float, top: float) -> void:
	var gears := 4 if spec.sound == "tuk" else 5
	var step := top / gears
	var v := absf(speed)
	gear = clampi(int(v / step) + 1, 1, gears)
	var part := clampf((v - (gear - 1) * step) / step, 0.0, 1.0)
	var goal := clampf((0.18 if gear == 1 else 0.38) + part * 0.6 + absf(throttle) * 0.08, 0.0, 1.0)
	revs = move_toward(revs, goal if engine_on else 0.0, dt * 2.2)


func _process(dt: float) -> void:
	if door_node and (door_at != door_goal or door_at > 0.0):
		if driver and door_goal > 0.0 and absf(speed) > 4.0:      # the wind shuts it
			door_goal = 0.0
		var before := door_at
		door_at = move_toward(door_at, door_goal, dt * (2.6 if door_goal > door_at else 4.2))
		door_node.basis = Basis(Vector3.UP, smoothstep(0.0, 1.0, door_at) * 1.12)
		if door_at == 0.0 and before > 0.0 and Game.sound:
			Game.sound.door(global_position)
	if steering:
		steering.basis = _steering_rest * Basis(Vector3.UP, _angle * 3.4)
	lean = lerpf(lean, clampf(-_angle * absf(speed) * 0.22, -0.65, 0.65) if _two_wheels else 0.0, 1.0 - exp(-6.0 * dt))
	_model.rotation.z = -lean
	var done: Array[Node3D] = []
	for w in wheels:
		if w.node in done:
			continue
		done.append(w.node)
		w.node.position.y = w.hub.y + w.squash
		w.node.basis = Basis(Vector3.UP, _angle if w.steers else 0.0) * Basis(Vector3.RIGHT, -w.spin)
	var dark := Game.darkness
	lamps = dark > 0.35 and (engine_on or driver != null)
	(_lights.front as StandardMaterial3D).emission_energy_multiplier = 6.0 if lamps else 0.0
	(_lights.rear as StandardMaterial3D).emission_energy_multiplier = (5.0 if braking else 1.4) if lamps else (3.0 if braking else 0.0)
	for b in _beams:
		b.visible = lamps


## Used by traffic: put the frozen body somewhere and turn its wheels to match.
func follow(t: Transform3D, v: float, angle: float, dt: float) -> void:
	global_transform = t
	speed = v
	_angle = lerpf(_angle, angle, 0.15)
	revs = clampf(0.2 + v / 18.0 * 0.6, 0.0, 1.0)
	for w in wheels:
		w.spin += v / w.radius * dt
		w.squash = 0.0


## Real light cones are costly, so only the player's vehicle and the closest few get them.
func set_beams(on: bool) -> void:
	if on == not _beams.is_empty():
		return
	for b in _beams:
		b.queue_free()
	_beams.clear()
	if not on:
		return
	var width := size.size.x * 0.34
	var xs := PackedFloat32Array([0.0] if type in ["pulsar", "tuktuk"] else [-width, width])
	for x in xs:
		var b := SpotLight3D.new()
		b.position = Vector3(x, minf(0.75, size.end.y * 0.5), size.position.z - 0.05)
		b.rotation.x = -0.075
		b.spot_range = 48.0
		b.spot_angle = 32.0
		b.spot_angle_attenuation = 0.7
		b.spot_attenuation = 1.1
		b.light_color = Color(1.0, 0.92, 0.78)
		b.light_energy = 9.0 if xs.size() == 2 else 13.0
		b.light_volumetric_fog_energy = 1.4
		b.shadow_enabled = driver != null and x <= 0.0
		b.visible = false
		add_child(b)
		_beams.append(b)


## Back on its wheels after a roll, without moving it anywhere useful.
func upright() -> void:
	var heading := -global_basis.z
	heading.y = 0.0
	if heading.length() < 0.1:
		heading = Vector3.FORWARD
	global_transform = Transform3D(Basis.looking_at(heading.normalized()), global_position + Vector3(0, 0.8, 0))
	linear_velocity = Vector3.ZERO
	angular_velocity = Vector3.ZERO
	reset_physics_interpolation()


## Shadows of many small parts are costly, so only vehicles close to the eye throw them.
func set_detail(on: bool) -> void:
	if on == _detail:
		return
	_detail = on
	for m: GeometryInstance3D in _model.find_children("*", "GeometryInstance3D", true, false):
		m.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_ON if on else GeometryInstance3D.SHADOW_CASTING_SETTING_OFF


func door() -> Vector3:
	return global_transform * Vector3(spec.side, 0.3, hips.z)


## True when somebody sits at the wheel.
func occupant() -> Person:
	for c in get_children():
		if c is Person and (c as Person).seat == 0:
			return c
	return null
