class_name Traffic
extends Node3D
## Vehicles that drive on the left along the road network, plus parked ones by the roadside. Only the surroundings of the eye are filled.

const MOVING := 44
const PARKED := 18
const AT_SHOPS := 32                                              # more of them where there are shops
const SHOP_REACH := 130.0
const NEAR_LIMIT := 75.0                                         # never appear closer than this while in view
const FAR_LIMIT := 200.0

class Ride:
	var car: Vehicle
	var way := 0
	var at := 0.0                                                 # metres along the way
	var next := -1
	var speed := 0.0
	var wish := 1.0
	var tilt := Vector3.UP
	var gap := 60.0                                               # metres to whatever is ahead
	var angry := 0.0                                              # seconds until the horn sounds again
	var held := false                                             # somebody is at the door

var rides: Array[Ride] = []
var parked: Array[Vehicle] = []
var at_shops: Array[Vehicle] = []                                # parked in front of shops
var bread_van: Vehicle                                           # a three-wheeler selling bread, with its tune
var loose: Array[Vehicle] = []                                   # left behind by the player or shoved out of traffic
var clock := 0.0                                                  # seconds, for the traffic lights
var _rng := RandomNumberGenerator.new()
var _tick := 28                                                   # so the first tidy-up comes at once
var _all: Array[Vehicle] = []
var _spots := PackedVector3Array()                               # their positions, in the same order
var _all_tick := -1


func _ready() -> void:
	_rng.randomize()


func clear() -> void:
	_all_tick = -1
	for r in rides:
		r.car.queue_free()
	for v in parked + at_shops + loose:
		if not _in_use(v):
			v.queue_free()
	rides.clear()
	parked.clear()
	at_shops.clear()
	loose = loose.filter(_in_use)


func _physics_process(dt: float) -> void:
	_tick += 1
	clock += dt
	RenderingServer.global_shader_parameter_set("light_clock", fposmod(clock, 60.0))
	var eye := Game.streamer.focus
	if _tick % 6 == 0:
		_fill(eye)
	if _tick % 9 == 0:
		_fill_shops(eye)
	for i in range(rides.size() - 1, -1, -1):
		var r := rides[i]
		if not r.car.freeze:                                      # something hit it: leave it to physics
			rides.remove_at(i)
			loose.append(r.car)
			continue
		var d := r.car.global_position.distance_to(eye)
		if d > FAR_LIMIT + 60.0 or not Land.inside(Land.chunk_of(r.car.global_position)):
			rides.remove_at(i)
			r.car.queue_free()
			continue
		_drive(r, dt)
	if _tick % 30 == 0:
		_tidy(eye)
		_give_beams(eye)
		for v in all():
			v.set_detail(v.driver != null or v.global_position.distance_squared_to(eye) < 45.0 * 45.0)


## Every vehicle around, collected once per physics step because many things ask for it.
func all() -> Array[Vehicle]:
	if _all_tick != Engine.get_physics_frames():
		_all_tick = Engine.get_physics_frames()
		_all.clear()
		for r in rides:
			_all.append(r.car)
		_all.append_array(parked)
		_all.append_array(at_shops)
		_all.append_array(loose)
		_spots.clear()
		for v in _all:
			_spots.append(v.global_position)
	return _all


func _seen(p: Vector3, eye: Vector3) -> bool:
	var camera := get_viewport().get_camera_3d()
	return p.distance_to(eye) < NEAR_LIMIT or (p.distance_to(eye) < 170.0 and camera and camera.is_position_in_frustum(p + Vector3.UP))


func _fill(eye: Vector3) -> void:
	var first := rides.is_empty()
	var moving := int(MOVING * Game.traffic_amount)
	if rides.size() < moving or parked.size() < PARKED:
		var near := Roads.edges_near(eye, FAR_LIMIT)
		if near.is_empty():
			return
		for attempt in (120 if first else 16):
			var e := near[_rng.randi() % near.size()]
			var rank := Roads.edges[e * 8 + 4]
			if rides.size() >= moving and parked.size() >= PARKED:
				return
			var way := e * 2 + (0 if Roads.edges[e * 8 + 5] == 1 else _rng.randi() % 2)
			var at := _rng.randf() * Roads.length[e]
			var spot := Roads.along(way, at)
			var p := spot[0]
			if p.distance_to(eye) > FAR_LIMIT or (not first and _seen(p, eye)) or (first and p.distance_to(eye) < 14.0) or not Game.streamer.ready_at(p):
				continue
			if not _free(p, 11.0):
				continue
			if rides.size() < moving and _rng.randf() < [0.01, 0.05, 0.12, 0.35, 0.8, 1.0, 1.0][rank]:
				_add_ride(way, at, rank)
			elif parked.size() < PARKED and rank >= 1 and Roads.edges[e * 8 + 7] == 0:
				_park(spot[0], spot[1], Roads.shape[e * 2])


## Vehicles that stand in front of the shops: motorbikes and three-wheelers side by side with the nose to the road, cars along it.
func _fill_shops(eye: Vector3) -> void:
	if at_shops.size() >= AT_SHOPS:
		return
	var first := at_shops.is_empty()
	var fronts := Game.streamer.fronts_near(eye, SHOP_REACH)
	if fronts.is_empty():
		return
	for attempt in (90 if first else 5):
		if at_shops.size() >= AT_SHOPS:
			return
		var f: Array = fronts[_rng.randi() % fronts.size()]
		var out: Vector3 = f[1]
		var space: float = f[3]
		if space < 1.9 or (not first and _seen(f[0], eye)):
			continue
		var type := "pulsar"
		if space > 2.9 and _rng.randf() < 0.5:
			type = "tuktuk"
		if space > 2.4 and _rng.randf() < 0.3:
			type = ["micra", "chr", "corolla_e80", "van", "sedan"][_rng.randi() % 5]
		var along := Vector3(out.z, 0, -out.x)
		var slide := _rng.randf_range(-0.5, 0.5) * maxf(0.0, f[2] - 1.0)
		var turned := type in ["pulsar", "tuktuk"]                 # these stand across, the others along the road
		var nose := out.rotated(Vector3.UP, _rng.randf_range(-0.35, 0.35)) if turned else (along if _rng.randf() < 0.5 else -along)
		var away := minf(space - 1.2, 2.6) if turned else maxf(1.3, space - 1.1)
		var many := _rng.randi_range(1, 4) if type == "pulsar" else (_rng.randi_range(1, 3) if type == "tuktuk" else 1)
		for i in many:
			if at_shops.size() < AT_SHOPS:
				var spot: Vector3 = f[0] + out * away + along * (slide + i * (0.85 if type == "pulsar" else 1.6))
				if not _in_lane(spot, 0.9 if turned else 0.7):
					_stand(type, spot, nose.rotated(Vector3.UP, _rng.randf_range(-0.08, 0.08)), at_shops)


func _free(p: Vector3, room: float) -> bool:
	for v in all():
		if v.global_position.distance_squared_to(p) < room * room:
			return false
	return Game.player == null or Game.player.global_position.distance_to(p) > 6.0


func _add_ride(way: int, at: float, rank: int) -> void:
	var r := Ride.new()
	r.car = Vehicle.make(Garage.pick(_rng, rank <= 1), _rng)
	r.car.freeze = true
	r.car.engine_on = true
	r.way = way
	r.at = at
	r.wish = _rng.randf_range(0.78, 1.12)
	r.speed = 5.0
	add_child(r.car)
	if r.car.type == "tuktuk" and not is_instance_valid(bread_van) and _rng.randf() < 0.35:
		bread_van = r.car
		_add_bread_box(r.car)
	seat_driver(r.car, _rng)
	var t := _pose(r, r.at)
	r.car.global_transform = t
	r.car.reset_physics_interpolation()
	rides.append(r)
	_all_tick = -1                                                # so that the next one keeps its distance from this one


## Glass cabinet with loaves on the back of a three-wheeler.
func _add_bread_box(car: Vehicle) -> void:
	var pen := Pen.new()
	var cream := Color(0.93, 0.80, 0.30, 0.2)
	var code := Vector2(Buildings.SMOOTH, 1)
	pen.box(-0.62, 0.78, 0.15, 0.62, 0.86, 1.42, code, cream, true, true, true)
	pen.box(-0.64, 1.70, 0.13, 0.64, 1.80, 1.44, code, cream, true, true, true)
	for x: float in [-0.62, 0.57]:
		for z: float in [0.15, 1.37]:
			pen.box(x, 0.86, z, x + 0.05, 1.70, z + 0.05, code, cream, false, false, true)
	for shelf: float in [0.87, 1.27]:
		pen.box(-0.57, shelf - 0.02, 0.2, 0.57, shelf, 1.37, code, Color(0.7, 0.7, 0.7, 0.1), true, true, true)
		for i in 5:
			for k in 4:
				var x := -0.50 + 0.21 * i
				var z := 0.26 + 0.28 * k
				pen.box(x, shelf, z, x + 0.15, shelf + 0.11, z + 0.22, code, Color(0.62, 0.36, 0.14, 0.0).lightened(_rng.randf() * 0.25), true, false, true)
	var m := MeshInstance3D.new()
	m.mesh = pen.to_mesh(Land.building)
	car.add_child(m)


static func seat_driver(car: Vehicle, rng: RandomNumberGenerator) -> void:
	var p := Person.make(Person.MEN[rng.randi() % Person.MEN.size()])
	car.add_child(p)
	p.ride(car)


func _park(p: Vector3, dir: Vector3, width: float) -> void:
	var type := Garage.pick(_rng, true)
	var side := dir.cross(Vector3.UP).normalized() * -1.0          # left edge of the road
	_stand(type, p + side * (width * 0.5 + 0.95), dir if _rng.randf() < 0.85 else -dir, parked)


## Whether a vehicle that needs `room` metres on each side would stand in the road here. A shop on a corner has a road on two sides.
func _in_lane(p: Vector3, room: float) -> bool:
	var road := Roads.nearest(p, 20.0, true)
	return not road.is_empty() and road.distance < Roads.shape[road.edge * 2] * 0.5 + room


## Whether a vehicle of this size would touch another one. The physics space does not know vehicles that were added in the same step.
func _touches(size: Vector3, spot: Vector3, heading: Vector3) -> bool:
	var own := _outline(size, spot, heading)
	for v in all():
		if v.global_position.distance_squared_to(spot) > 144.0:
			continue
		var nose := -v.global_basis.z
		var other := _outline(v.size.size, v.global_position, Vector3(nose.x, 0, nose.z).normalized())
		if not Geometry2D.intersect_polygons(own, other).is_empty():
			return true
	return false


## The ground a vehicle covers, with a hand's width around it.
static func _outline(size: Vector3, at: Vector3, heading: Vector3) -> PackedVector2Array:
	var middle := Vector2(at.x, at.z)
	var ahead := Vector2(heading.x, heading.z) * (size.z * 0.5 + 0.15)
	var aside := Vector2(-heading.z, heading.x) * (size.x * 0.5 + 0.1)
	return PackedVector2Array([middle + ahead + aside, middle + ahead - aside, middle - ahead - aside, middle - ahead + aside])


## Put a parked vehicle here if nothing is in the way.
func _stand(type: String, spot: Vector3, heading: Vector3, list: Array[Vehicle]) -> void:
	var car := Vehicle.make(type, _rng)
	if _touches(car.size.size, spot, heading):
		car.free()
		return
	spot.y = Game.streamer.height_at(spot)
	var probe := PhysicsShapeQueryParameters3D.new()
	var room := BoxShape3D.new()
	room.size = car.size.size * Vector3(1.0, 0.6, 1.05)
	probe.shape = room
	probe.transform = Transform3D(Basis.looking_at(heading), spot + Vector3(0, car.size.size.y * 0.5 + 0.35, 0))
	probe.collision_mask = 1 | 2
	if not get_world_3d().direct_space_state.intersect_shape(probe, 1).is_empty():
		car.free()
		return
	car.freeze = true
	add_child(car)
	car.global_transform = Transform3D(_on_slope(heading, spot), spot)
	car.reset_physics_interpolation()
	list.append(car)
	_all_tick = -1


func _on_slope(heading: Vector3, p: Vector3) -> Basis:
	var ahead := p + heading * 1.3
	var behind := p - heading * 1.3
	var side := heading.cross(Vector3.UP).normalized() * 0.7
	var f := Vector3(ahead.x, Game.streamer.height_at(ahead), ahead.z) - Vector3(behind.x, Game.streamer.height_at(behind), behind.z)
	var a := p + side
	var b := p - side
	var s := Vector3(a.x, Game.streamer.height_at(a), a.z) - Vector3(b.x, Game.streamer.height_at(b), b.z)
	return Basis.looking_at(f.normalized(), s.cross(f).normalized())


## Where a car stands when it is this far along its way: left lane, resting on the road.
func _pose(r: Ride, at: float) -> Transform3D:
	var e := r.way >> 1
	var spot := _lane(r.way, at, r)
	var ahead := _lane(r.way, at + 2.4, r)
	var dir := ahead - spot
	if dir.length() < 0.05:
		dir = Roads.along(r.way, at)[1]
	if Roads.edges[e * 8 + 7] == 0:
		var flat := Vector3(dir.x, 0, dir.z).normalized()
		spot.y = Game.streamer.height_at(spot)
		return Transform3D(_on_slope(flat, spot), spot)
	return Transform3D(Basis.looking_at(dir.normalized()), spot)


## Point in the left lane; past the end of this way it carries on into the next one.
func _lane(way: int, at: float, r: Ride) -> Vector3:
	var e := way >> 1
	if at > Roads.length[e] and way == r.way:
		if r.next < 0:
			r.next = _choose(r.way)
		return _lane(r.next, at - Roads.length[e], r)
	var spot := Roads.along(way, at)
	var width := Roads.shape[e * 2]
	var off := width * 0.24 if Roads.edges[e * 8 + 5] == 0 else width * 0.2
	var left := Vector3(spot[1].z, 0, -spot[1].x).normalized()
	return spot[0] + left * off


func _choose(way: int) -> int:
	var node := Roads.end_node(way)
	var options := Roads.leaving[node]
	var picks: Array[int] = []
	var weights: Array[float] = []
	var total := 0.0
	var out := Roads.along(way, INF)[1]
	for o in options:
		if o >> 1 == way >> 1:
			continue
		var turn := out.dot(Roads.along(o, 0.0)[1])
		var w := (1.0 + Roads.rank(o) * 2.0) * (2.5 if turn > 0.7 else (1.0 if turn > -0.4 else 0.1))
		if Roads.length[o >> 1] < 25.0 and Roads.leaving[Roads.end_node(o)].size() < 2:
			w *= 0.1
		picks.append(o)
		weights.append(w)
		total += w
	if picks.is_empty():
		return way ^ 1                                             # dead end: turn round
	var at := _rng.randf() * total
	for i in picks.size():
		at -= weights[i]
		if at <= 0.0:
			return picks[i]
	return picks[-1]


func _drive(r: Ride, dt: float) -> void:
	var e := r.way >> 1
	var limit := Roads.shape[e * 2 + 1] / 3.6 * r.wish * lerpf(1.0, 0.8, Game.wetness)
	limit = minf(limit, r.car.spec.top / 3.6 * 0.85)
	var left := Roads.length[e] - r.at
	if r.next < 0 and left < 40.0:
		r.next = _choose(r.way)
	if r.next >= 0:                                               # slow for the corner ahead
		var bend := Roads.along(r.way, INF)[1].dot(Roads.along(r.next, 0.0)[1])
		var corner := lerpf(2.6, 14.0, clampf((bend + 0.1) / 1.05, 0.0, 1.0) ** 2)
		limit = minf(limit, sqrt(corner * corner + 2.0 * 2.2 * maxf(left - 3.0, 0.0)))
	var here := r.car.global_position
	var nose := -r.car.global_basis.z
	if (_tick + r.car.get_instance_id()) % 4 == 0:                # looking ahead 15 times a second is enough
		r.gap = _gap(r, here, nose)
	else:
		r.gap -= r.speed * dt
	var gap := r.gap
	var line := Roads.stop_line(r.way)
	var red := line >= 0.0 and Roads.is_red(r.way, clock)
	if red:
		var ahead := left - line - r.car.size.size.z * 0.5
		if ahead > -1.0 and ahead + 1.0 > r.speed * r.speed / 11.0:      # whoever is over the line or too close to stop drives on
			limit = minf(limit, sqrt(6.0 * maxf(ahead - 0.4, 0.0)))
	var room := maxf(gap - 2.2, 0.0)
	limit = 0.0 if r.held else minf(limit, sqrt(2.0 * 4.0 * room))
	var before := r.speed
	r.speed = move_toward(r.speed, limit, dt * (2.0 if limit > r.speed else 6.5))
	r.car.braking = r.speed < before - 0.03
	if room < 1.0 and r.speed < 0.3 and not r.held and not red:
		r.angry -= dt
		if r.angry < 0.0:
			r.angry = _rng.randf_range(2.5, 9.0)
			if Game.sound:
				Game.sound.beep(r.car)
	r.at += r.speed * dt
	if r.at > Roads.length[e]:
		r.at -= Roads.length[e]
		r.way = r.next if r.next >= 0 else _choose(r.way)
		r.next = -1
	var goal := _pose(r, r.at)
	var now := r.car.global_transform
	# Ease the heading so corners between two straight pieces are driven as a curve.
	var q := now.basis.get_rotation_quaternion().slerp(goal.basis.get_rotation_quaternion(), 1.0 - exp(-dt * (1.2 + r.speed * 0.55)))
	var p := now.origin.lerp(goal.origin, 1.0 - exp(-dt * (3.0 + r.speed * 1.1)))
	var turn := wrapf(goal.basis.get_euler().y - now.basis.get_euler().y, -PI, PI)
	r.car.follow(Transform3D(Basis(q), p), r.speed, clampf(turn * 1.6, -0.6, 0.6), dt)


## Metres to whatever is in the way ahead.
func _gap(r: Ride, here: Vector3, nose: Vector3) -> float:
	var best := 60.0
	var own := r.car.size.size.z * 0.5
	var half := r.car.size.size.x * 0.5
	var cars := all()
	var right := r.car.global_basis.x
	for i in cars.size():
		var to := _spots[i] - here
		var ahead := to.dot(nose)
		if ahead < 0.5 or ahead > 60.0:
			continue
		var v := cars[i]
		if v == r.car:
			continue
		var facing := v.global_basis.z.dot(nose) * -1.0
		var aside := absf(to.dot(right))
		if aside < half + v.size.size.x * 0.5 + 0.25 and (facing > -0.3 or v.speed < 1.0):
			best = minf(best, ahead - own - v.size.size.z * 0.5)
	if Game.player and not Game.player.car:
		best = minf(best, _body_gap(Game.player.hips_at() * Vector3(1, 0, 1) + Vector3(0, Game.player.global_position.y, 0), here, nose, half, own, r))
	if Game.crowd:
		for w in Game.crowd.walkers:
			best = minf(best, _body_gap(w.body.global_position, here, nose, half, own, r))
	return best


func _body_gap(p: Vector3, here: Vector3, nose: Vector3, half: float, own: float, r: Ride) -> float:
	var to := p - here
	var ahead := to.dot(nose)
	if ahead < 0.0 or ahead > 30.0 or absf(to.dot(r.car.global_basis.x)) > half + 0.45 or absf(to.y) > 3.0:
		return 60.0
	return ahead - own


## Whether the player drives it or is just getting in or out: then their body hangs on the vehicle and would go with it.
func _in_use(v: Vehicle) -> bool:
	return v.driver != null or (Game.player != null and v.is_ancestor_of(Game.player.body))


func _tidy(eye: Vector3) -> void:
	for list: Array[Vehicle] in [parked, at_shops, loose]:
		for i in range(list.size() - 1, -1, -1):
			var v := list[i]
			if _in_use(v):
				continue
			var d := v.global_position.distance_to(eye)
			if d > (SHOP_REACH + 40.0 if list == at_shops else FAR_LIMIT + 80.0) or v.global_position.y < -30.0:
				list.remove_at(i)
				v.queue_free()
			elif list != loose and not v.freeze:
				list.remove_at(i)
				loose.append(v)
			elif list == loose and v.still > 20.0 and not v.has_meta("driverless") and not _seen(v.global_position, eye):
				list.remove_at(i)                                 # a knocked vehicle would block its lane; one the player used stays
				v.queue_free()


func _give_beams(eye: Vector3) -> void:
	var cars: Array[Vehicle] = all().duplicate()                                 # all() must keep its order
	cars.sort_custom(func(a: Vehicle, b: Vehicle) -> bool: return a.global_position.distance_squared_to(eye) < b.global_position.distance_squared_to(eye))
	var given := 0
	for v in cars:
		var want := Game.darkness > 0.3 and given < 7 and (v.engine_on or v.driver != null)
		v.set_beams(want or (v.driver != null and Game.darkness > 0.3))
		if want:
			given += 1


## Stop a vehicle while somebody walks up to its door, or let it drive on.
func hold(v: Vehicle, on := true) -> void:
	for r in rides:
		if r.car == v:
			r.held = on


## How fast a vehicle drives into somebody who stands at `p`, or zero when none does.
func hitting(p: Vector3) -> Vector3:
	for v in all():
		if absf(v.speed) < 3.0 or p.distance_squared_to(v.global_position) > 80.0:
			continue
		var local := v.global_transform.affine_inverse() * p
		var middle := v.size.get_center()
		if absf(local.x - middle.x) < v.size.size.x * 0.5 + 0.22 and absf(local.z - middle.z) < v.size.size.z * 0.5 + 0.3 and absf(local.y) < 2.0:
			var move := v.linear_velocity if not v.freeze else -v.global_basis.z * v.speed
			if move.length() > 3.5 and move.normalized().dot((p - v.global_transform * middle).normalized()) > -0.2:
				return move
	return Vector3.ZERO


## The player takes over a vehicle. Returns the driver who sits in it and has to leave, or null.
func release(v: Vehicle) -> Person:
	var out := v.occupant()
	for i in rides.size():
		if rides[i].car == v:
			rides.remove_at(i)
			break
	parked.erase(v)
	at_shops.erase(v)
	if v not in loose:
		loose.append(v)
	return out
