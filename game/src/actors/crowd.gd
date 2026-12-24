class_name Crowd
extends Node3D
## People walking beside the roads, waiting and talking, and a few street dogs and cows.

const PEOPLE := 20
const ANIMALS := 5
const REACH := 110.0

class Walker:
	var body: Node3D
	var person: Person
	var way := 0
	var at := 0.0
	var side := 1.0
	var pace := 1.3
	var stands := false
	var scare := 0.0                                              # seconds left of running away
	var flee := Vector3.ZERO
	var down := 0.0                                               # seconds left lying on the ground
	var thrown := Vector3.ZERO

var walkers: Array[Walker] = []
var animals: Array[Animal] = []
var _rng := RandomNumberGenerator.new()
var _tick := 0


func _ready() -> void:
	_rng.randomize()


func clear() -> void:
	for w in walkers:
		w.body.queue_free()
	for a in animals:
		a.queue_free()
	walkers.clear()
	animals.clear()


func _physics_process(dt: float) -> void:
	_tick += 1
	var eye := Game.streamer.focus
	var wanted := int(PEOPLE * lerpf(1.0, 0.35, Game.darkness) * lerpf(1.0, 0.5, Game.wetness))
	if _tick % 5 == 0 and walkers.size() < wanted:
		_add(eye, walkers.is_empty())
	if _tick % 60 == 0 and animals.size() < ANIMALS:
		_add_animal(eye)
	for i in range(walkers.size() - 1, -1, -1):
		var w := walkers[i]
		if w.body.global_position.distance_to(eye) > REACH + 25.0 or not Land.inside(Land.chunk_of(w.body.global_position)):
			w.body.queue_free()
			walkers.remove_at(i)
			continue
		_step(w, dt)
		if (_tick + i) % 40 == 0:
			w.person.set_shadow(w.body.global_position.distance_squared_to(eye) < 1200.0)
	for i in range(animals.size() - 1, -1, -1):
		if animals[i].global_position.distance_to(eye) > REACH + 50.0:
			animals[i].queue_free()
			animals.remove_at(i)


func _spot(eye: Vector3, first: bool) -> Dictionary:
	var near := Roads.edges_near(eye, REACH)
	if near.is_empty():
		return {}
	var e := near[_rng.randi() % near.size()]
	if Roads.edges[e * 8 + 7] == 1:
		return {}
	var way := e * 2 + _rng.randi() % 2
	var at := _rng.randf() * Roads.length[e]
	var p := Roads.along(way, at)[0]
	var d := p.distance_to(eye)
	var camera := get_viewport().get_camera_3d()
	if d > REACH or d < 5.0 or not Game.streamer.ready_at(p):
		return {}
	if not first and d < 70.0 and camera and camera.is_position_in_frustum(p + Vector3.UP):
		return {}
	return {"way": way, "at": at}


func _add(eye: Vector3, first: bool) -> void:
	var s := _spot(eye, first)
	if s.is_empty():
		return
	var w := Walker.new()
	w.way = s.way
	w.at = s.at
	w.side = 1.0 if _rng.randf() < 0.5 else -1.0
	w.pace = _rng.randf_range(0.95, 1.55)
	w.stands = _rng.randf() < 0.25
	w.person = Person.any(_rng)
	w.body = w.person
	add_child(w.body)
	w.body.global_position = _beside(w)
	if w.stands:
		w.body.rotation.y = _rng.randf() * TAU
		var clips: Array = ["f_idle_neutral_01", "f_gestic_talk_neutral_01", "f_cell_phone_textmessage"] if w.person.woman else \
				["m_idle_neutral_04", "m_idle_look_around_01", "m_cell_phone_talk_01", "m_cell_phone_textmessage", "m_gestic_talk_neutral_01"]
		w.person.play(clips[_rng.randi() % clips.size()])
	else:
		w.person.move(w.pace)
	w.body.reset_physics_interpolation()
	walkers.append(w)


func _beside(w: Walker) -> Vector3:
	var spot := Roads.along(w.way, w.at)
	var left := Vector3(spot[1].z, 0, -spot[1].x).normalized()
	var p := spot[0] + left * w.side * (Roads.shape[(w.way >> 1) * 2] * 0.5 + 0.35)
	p.y = Game.streamer.height_at(p)
	return p


## Someone who was just asked to leave their vehicle.
func add_driver(p: Person, at: Vector3, away: Vector3) -> void:
	var w := Walker.new()
	p.get_parent().remove_child(p)
	add_child(p)
	w.person = p
	w.body = p
	w.stands = true
	at.y = Game.streamer.height_at(at)
	p.global_transform = Transform3D(Basis.looking_at(-away.normalized() * Vector3(1, 0, 1)).rotated(Vector3.UP, PI), at)
	p.play("f_gestic_talk_neutral_01" if p.woman else "m_gestic_talk_neutral_01")
	p.reset_physics_interpolation()
	walkers.append(w)


func _step(w: Walker, dt: float) -> void:
	if w.down > 0.0:
		w.down -= dt
		w.thrown *= exp(-3.0 * dt)
		var p := w.body.global_position + w.thrown * dt
		p.y = Game.streamer.height_at(p) + 0.12
		w.body.global_position = p
		var lie := 1.0 if w.down > 0.9 else w.down / 0.9
		w.body.rotation.x = lerp_angle(w.body.rotation.x, -PI * 0.5 * lie, 1.0 - exp(-9.0 * dt))
		if w.down <= 0.0:
			w.body.rotation.x = 0.0
			w.scare = 4.0
			w.flee = (w.body.global_position - Game.streamer.focus).normalized()
		return
	if (_tick + w.body.get_instance_id()) % 3 == 0:
		_watch(w)
	if w.scare > 0.0:
		w.scare -= dt
		var p := w.body.global_position + w.flee * 4.0 * dt
		p.y = Game.streamer.height_at(p)
		w.body.global_position = p
		_face(w.body, w.flee, dt * 10.0)
		w.person.move(4.0, 0.12)
		if w.scare <= 0.0:
			w.stands = true
			w.person.idle()
		return
	if w.stands:
		return
	w.at += w.pace * dt
	var e := w.way >> 1
	if w.at > Roads.length[e]:
		w.at -= Roads.length[e]
		var options := Roads.leaving[Roads.end_node(w.way)]
		var turned := w.way ^ 1
		var pick := options[_rng.randi() % options.size()] if options.size() > 0 else turned
		if Roads.edges[(pick >> 1) * 8 + 7] == 1:
			pick = turned
		w.way = pick
	var goal := _beside(w)
	var step := goal - w.body.global_position
	step.y = 0.0
	if step.length() > 12.0:
		w.body.global_position = goal
		return
	var walk := step.limit_length(w.pace * 1.35 * dt)
	var p := w.body.global_position + walk
	p.y = Game.streamer.height_at(p)
	w.body.global_position = p
	if walk.length() > 0.002:
		_face(w.body, walk.normalized(), dt * 5.0)


## People face +z in their model, so turn that side towards where they are going.
static func _face(body: Node3D, dir: Vector3, amount: float) -> void:
	body.rotation.y = lerp_angle(body.rotation.y, atan2(dir.x, dir.z), clampf(amount, 0.0, 1.0))


func _watch(w: Walker) -> void:
	var here := w.body.global_position
	for v in Game.traffic.all():
		var to := here - v.global_position
		if to.length_squared() > 400.0 or absf(v.speed) < 3.0:
			continue
		var move := v.linear_velocity if not v.freeze else -v.global_basis.z * v.speed
		var local := v.global_transform.affine_inverse() * here
		if absf(local.x) < v.size.size.x * 0.5 + 0.25 and absf(local.z) < v.size.size.z * 0.5 + 0.3 and absf(local.y) < 2.0:
			if move.length() > 3.5:
				w.down = 4.5
				w.thrown = move.limit_length(11.0) * 0.8
				if Game.sound:
					Game.sound.thump(here, 0.7)
				return
		if v.driver == null:
			continue
		var ahead := to.dot(move.normalized())
		var aside := to - move.normalized() * ahead
		if ahead > 0.0 and ahead < move.length() * 1.1 and aside.length() < 2.2 and w.scare <= 0.0:
			w.scare = 1.6
			w.flee = Vector3(aside.x, 0, aside.z).normalized() if aside.length() > 0.2 else v.global_basis.x


func _add_animal(eye: Vector3) -> void:
	var s := _spot(eye, false)
	if s.is_empty():
		return
	var a := Animal.make("dog_beagle_01" if _rng.randf() < 0.75 else "cow_brown_01")
	add_child(a)
	var spot := Roads.along(s.way, s.at)
	var left := Vector3(spot[1].z, 0, -spot[1].x).normalized()
	var p := spot[0] + left * (Roads.shape[(int(s.way) >> 1) * 2] * 0.5 + 1.2)
	p.y = Game.streamer.height_at(p)
	a.global_position = p
	a.home = p
	a._goal = p
	a.rotation.y = _rng.randf() * TAU
	a.reset_physics_interpolation()
	animals.append(a)
