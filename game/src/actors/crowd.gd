class_name Crowd
extends Node3D
## People walking beside the roads, waiting and talking, and a few street dogs and cows.

const PEOPLE := 24
const AT_SHOPS := 32                                              # besides those who walk along the road, where there are shops
const ANIMALS := 5
const REACH := 110.0

enum Mood { WALKS, STANDS, FLEES, FIGHTS, COWERS, ARGUES, LIES, RISES }

class Walker:
	var body: Node3D
	var person: Person
	var way := 0
	var at := 0.0
	var side := 1.0
	var pace := 1.3
	var mood := Mood.STANDS
	var left := 0.0                                               # seconds left in this mood
	var next := Mood.FLEES                                        # what they do once they are up again
	var flee := Vector3.ZERO
	var fighter: Fighter
	var plan := 1.0                                               # seconds until the next blow
	var circle := 1.0                                             # which way they go round the one they fight
	var speed := 0.0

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
	if _tick % 7 == 0 and walkers.size() < wanted + AT_SHOPS * wanted / PEOPLE:
		_add_customers(eye, _tick < 60 or walkers.size() < wanted)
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
	var w := _new_walker(s.way, s.at)
	w.side = 1.0 if _rng.randf() < 0.5 else -1.0
	w.mood = Mood.STANDS if _rng.randf() < 0.25 else Mood.WALKS
	w.body.global_position = _beside(w)
	if w.mood == Mood.STANDS:
		w.body.rotation.y = _rng.randf() * TAU
		_stand(w)
	else:
		w.person.move(w.pace)
	w.body.reset_physics_interpolation()


func _new_walker(way: int, at: float) -> Walker:
	var w := Walker.new()
	w.way = way
	w.at = at
	w.pace = _rng.randf_range(0.95, 1.55)
	w.person = Person.any(_rng)
	w.body = w.person
	w.fighter = Fighter.new(w.person, _rng.randf_range(55.0, 100.0))
	add_child(w.body)
	walkers.append(w)
	return w


## One to three people in front of a shop: they talk to each other, look at their phone or wait.
func _add_customers(eye: Vector3, first: bool) -> void:
	var fronts := Game.streamer.fronts_near(eye, REACH * 0.8)
	if fronts.is_empty():
		return
	var f: Array = fronts[_rng.randi() % fronts.size()]
	var camera := get_viewport().get_camera_3d()
	var middle: Vector3 = f[0] + f[1] * 1.2
	if middle.distance_to(eye) < 5.0 or (not first and middle.distance_to(eye) < 60.0 and camera and camera.is_position_in_frustum(middle + Vector3.UP)):
		return
	var road := Roads.nearest(middle, 40.0, true)
	if road.is_empty():
		return
	middle += Vector3(f[1].z, 0, -f[1].x) * _rng.randf_range(-0.45, 0.45) * f[2]
	var many := _rng.randi_range(1, 3)
	var turn := _rng.randf() * TAU
	for i in many:
		var p := middle + (Vector3(0.62, 0, 0).rotated(Vector3.UP, turn + TAU * i / many) if many > 1 else Vector3.ZERO)
		p.y = Game.streamer.height_at(p)
		var probe := PhysicsPointQueryParameters3D.new()
		probe.position = p + Vector3.UP
		probe.collision_mask = 1 | 2
		if not get_world_3d().direct_space_state.intersect_point(probe, 1).is_empty():
			continue
		var w := _new_walker(road.edge * 2, road.at)
		w.body.global_position = p
		var look: Vector3 = middle - p if many > 1 else f[1]
		w.body.rotation.y = atan2(look.x, look.z)
		_stand(w)
		w.body.reset_physics_interpolation()


func _beside(w: Walker) -> Vector3:
	var spot := Roads.along(w.way, w.at)
	var left := Vector3(spot[1].z, 0, -spot[1].x).normalized()
	var p := spot[0] + left * w.side * (Roads.shape[(w.way >> 1) * 2] * 0.5 + 0.35)
	p.y = Game.streamer.height_at(p)
	return p


func _stand(w: Walker) -> void:
	var clips: Array = ["f_idle_neutral_01", "f_gestic_talk_neutral_01", "f_cell_phone_textmessage"] if w.person.woman else \
			["m_idle_neutral_04", "m_idle_look_around_01", "m_cell_phone_talk_01", "m_cell_phone_textmessage", "m_gestic_talk_neutral_01"]
	w.person.play(clips[_rng.randi() % clips.size()], 0.4)


## Someone who was in a vehicle comes to the street. With a speed they are thrown out of it and fall.
func adopt(p: Person, velocity := Vector3.ZERO, from: Vehicle = null) -> Walker:
	var w := Walker.new()
	p.reparent(self, true)
	p.seat = -1
	w.person = p
	w.body = p
	w.fighter = Fighter.new(p, _rng.randf_range(60.0, 100.0))
	walkers.append(w)
	if velocity.length() > 0.5:
		p.fall(velocity, from)
		_lie(w, _rng.randf_range(1.6, 2.6), _temper(0.5, 0.25))
	return w


## Fight back, argue, or run: `fights` and `argues` are shares of one.
func _temper(fights: float, argues: float) -> Mood:
	var dice := _rng.randf()
	return Mood.FIGHTS if dice < fights else (Mood.ARGUES if dice < fights + argues else Mood.FLEES)


func _lie(w: Walker, seconds: float, next: Mood) -> void:
	w.mood = Mood.LIES
	w.left = seconds
	w.next = next


## Something frightening happens at `p`: most people run, some stop and stare.
func alarm(p: Vector3, reach: float, except: Walker = null) -> void:
	for w in walkers:
		if w == except or w.mood not in [Mood.WALKS, Mood.STANDS] or w.body.global_position.distance_to(p) > reach:
			continue
		if _rng.randf() < 0.6:
			_scare(w, w.body.global_position - p, _rng.randf_range(3.0, 7.0))
		else:
			w.mood = Mood.STANDS
			w.person.play("f_idle_nervous_01" if w.person.woman else "m_idle_nervous_01", 0.35)
			w.person.poser.look_at_point = p + Vector3(0, 1.4, 0)
			w.left = 8.0


func _scare(w: Walker, away: Vector3, seconds: float) -> void:
	_straighten(w)
	away.y = 0.0
	w.mood = Mood.FLEES
	w.left = seconds
	w.flee = away.normalized().rotated(Vector3.UP, _rng.randf_range(-0.4, 0.4)) if away.length() > 0.1 else Vector3.RIGHT
	w.person.poser.look_at_point = Vector3.INF
	w.person.poser.fists = 0.0


## The nearest person in front of someone who strikes, or null.
func nearest(p: Vector3, ahead: Vector3, reach: float) -> Walker:
	var best: Walker = null
	var least := reach
	for w in walkers:
		if w.mood == Mood.LIES:
			continue
		var to := w.body.global_position - p
		var flat := Vector3(to.x, 0, to.z)
		if absf(to.y) > 1.5 or flat.length() > reach:
			continue
		var cost := flat.length() * (1.6 - flat.normalized().dot(ahead) * 0.6)
		if flat.normalized().dot(ahead) > -0.2 and cost < least:
			least = cost
			best = w
	return best


## A blow from the player arrives. Returns what it did: "blocked", "hit" or "down".
func struck(w: Walker, blow: String, dir: Vector3) -> String:
	if w.mood == Mood.LIES:
		return ""
	var first := w.mood not in [Mood.FIGHTS, Mood.RISES]
	var guarded := w.fighter.guarding
	var down := w.fighter.take(blow, dir)
	w.person.poser.look_at_point = Vector3.INF
	if Game.sound and not guarded and (down or _rng.randf() < 0.6):
		Game.sound.groan(w.person)
	if down or (not guarded and blow == "roundhouse" and _rng.randf() < 0.5):
		w.fighter.drop(blow, dir)
		_lie(w, _rng.randf_range(12.0, 20.0) if down else _rng.randf_range(1.5, 3.0), Mood.FLEES if down else Mood.FIGHTS)
		if down:
			w.fighter.health = 40.0
		return "down"
	if first:
		w.next = _temper(0.45, 0.0)
		if w.next == Mood.FLEES and _rng.randf() < 0.35:
			w.next = Mood.COWERS
		if w.next == Mood.FIGHTS and walkers.filter(func(o: Walker) -> bool: return o.mood == Mood.FIGHTS).size() >= 3:
			w.next = Mood.FLEES
		_take_up(w, w.next)
	elif w.fighter.health < 28.0 and _rng.randf() < 0.4:
		_take_up(w, Mood.FLEES)
	return "blocked" if guarded else "hit"


## The player ran into somebody.
func bowl_over(w: Walker, dir: Vector3, speed: float) -> void:
	w.person.fall(dir * speed * 0.55 + Vector3(0, 0.4, 0))
	_lie(w, _rng.randf_range(1.0, 2.0), _temper(0.35, 0.45))
	if Game.sound:
		Game.sound.punch(w.body.global_position + Vector3.UP, 0.4, true)


## Before a new mood: up from cowering, and the guard down.
func _straighten(w: Walker) -> void:
	w.person.poser.lean = Vector2.ZERO
	w.fighter.guarding = false


func _take_up(w: Walker, mood: Mood) -> void:
	_straighten(w)
	w.mood = mood
	w.left = 6.0
	match mood:
		Mood.FLEES:
			_scare(w, w.body.global_position - Game.player.global_position, _rng.randf_range(5.0, 10.0))
			_shout(w, 0.4)
		Mood.FIGHTS:
			_shout(w, 0.7)
			w.left = 40.0
			w.plan = _rng.randf_range(0.5, 1.1)
			w.circle = 1.0 if _rng.randf() < 0.5 else -1.0
		Mood.COWERS:
			w.left = _rng.randf_range(4.0, 7.0)
		Mood.ARGUES:
			w.left = _rng.randf_range(6.0, 11.0)
			_shout(w, 0.6)


func _shout(w: Walker, chance: float) -> void:
	if Game.sound and _rng.randf() < chance:
		Game.sound.shout(w.person)


## Move along the ground and slide along walls. Returns how far it went.
func _go(w: Walker, dir: Vector3, speed: float, dt: float) -> float:
	if dir.length() < 0.01 or speed <= 0.0:
		return 0.0
	var here := w.body.global_position
	var chest := here + Vector3(0, 0.9, 0)
	var hit := get_world_3d().direct_space_state.intersect_ray(PhysicsRayQueryParameters3D.create(chest, chest + dir * (0.45 + speed * dt), 1 | 2))
	if not hit.is_empty() and absf(hit.normal.y) < 0.7:
		var n := Vector3(hit.normal.x, 0, hit.normal.z).normalized()
		dir -= n * dir.dot(n)
		w.flee = dir.normalized() if dir.length() > 0.2 else n.cross(Vector3.UP)
	var p := here + dir * speed * dt
	p.y = lerpf(here.y, Game.streamer.height_at(p), 1.0 - exp(-14.0 * dt))
	w.body.global_position = p
	return Vector2(p.x - here.x, p.z - here.z).length()


func _step(w: Walker, dt: float) -> void:
	w.left -= dt
	var landed := w.fighter.tick(dt)
	if w.fighter.push.length() > 0.1 and w.mood != Mood.LIES:
		_go(w, w.fighter.push.normalized(), w.fighter.push.length(), dt)
	if w.mood != Mood.LIES and w.mood != Mood.FIGHTS and (_tick + w.body.get_instance_id()) % 3 == 0:
		_watch(w)
	match w.mood:
		Mood.LIES: _step_lying(w)
		Mood.RISES: _step_rising(w)
		Mood.FIGHTS: _step_fight(w, landed, dt)
		Mood.WALKS: _step_walk(w, dt)
		Mood.FLEES:
			if w.fighter.busy():
				return
			w.speed = move_toward(w.speed, 4.9, dt * 7.0)
			var flee := w.flee
			_go(w, flee, w.speed, dt)
			_face(w.body, w.flee, dt * 9.0)
			w.person.move(w.speed, 0.16)
			if w.left <= 0.0 and not _leave_the_road(w):
				w.speed = 0.0
				w.mood = Mood.STANDS
				w.left = 5.0
				w.person.play("f_idle_nervous_01" if w.person.woman else "m_idle_nervous_01", 0.4)
		Mood.COWERS:
			if not w.fighter.busy():
				w.person.play("f_crouch_idle" if w.person.woman else "m_crouch_idle", 0.3)
				w.person.poser.lean = Vector2(0, 0.35)
			if w.left <= 0.0:
				_take_up(w, Mood.FLEES)
		Mood.ARGUES: _step_argue(w, dt)
		Mood.STANDS:
			if w.person.poser.look_at_point.is_finite() and w.left <= 0.0:
				w.person.poser.look_at_point = Vector3.INF
				_stand(w)


func _step_lying(w: Walker) -> void:
	var r := w.person.ragdoll
	if r == null:
		w.mood = Mood.STANDS
		return
	var p := r.hips().global_position                             # the person stays with the body, so that it is drawn and found where it lies
	var floor_y := Game.streamer.height_at(p)
	w.body.global_position = Vector3(p.x, floor_y, p.z)
	if w.left <= 0.0 and (r.rest > 0.4 or r.age > 9.0) and Game.streamer.water_at(p) < p.y + 0.4:
		w.person.rise(floor_y)
		w.mood = Mood.RISES
	elif w.left < -40.0:
		w.left = 0.0


func _step_rising(w: Walker) -> void:
	var p := w.body.global_position + w.person.travelled()
	p.y = Game.streamer.height_at(p)
	w.body.global_position = p
	if w.fighter.busy():
		return
	if w.person.finished() or w.person.playing() not in ["get_up_back", "get_up_front"]:
		_take_up(w, w.next)


## Angry words and gestures, following whoever took the car for a few steps.
func _step_argue(w: Walker, dt: float) -> void:
	if w.fighter.busy():
		return
	var to := Game.player.global_position - w.body.global_position
	to.y = 0.0
	_face(w.body, to.normalized(), dt * 7.0)
	if to.length() > 3.2 and to.length() < 30.0 and w.left > 2.0:
		w.speed = move_toward(w.speed, 4.6 if to.length() > 7.0 else 1.5, dt * 6.0)
		_go(w, to.normalized(), w.speed, dt)
		w.person.move(w.speed)
	else:
		w.speed = 0.0
		w.person.play("f_gestic_talk_angry_01" if w.person.woman else "m_gestic_talk_angry_01", 0.3)
	if w.left <= 0.0 and not _leave_the_road(w):
		w.mood = Mood.STANDS
		w.left = 0.0
		_stand(w)


## Vehicles wait for people, so nobody may stay in the road: walk on along the nearer side of it. Returns false for who is not in a road.
func _leave_the_road(w: Walker) -> bool:
	var here := w.body.global_position
	if not Roads.in_lane(here, 0.2):
		return false
	var road := Roads.nearest(here, 20.0, true)
	var left := Vector3(road.dir.z, 0, -road.dir.x)
	w.way = road.edge * 2
	w.at = road.at
	w.side = 1.0 if left.dot(here - road.point) >= 0.0 else -1.0
	w.mood = Mood.WALKS
	return true


## Come close, keep the fists up, strike now and then, and guard when a blow is on its way.
func _step_fight(w: Walker, landed: bool, dt: float) -> void:
	var foe := Game.player
	var to := foe.global_position - w.body.global_position
	var high := absf(to.y)
	to.y = 0.0
	var far := to.length()
	var dir := to.normalized()
	if landed:
		if w.fighter.reaches(foe.global_position):
			foe.struck(w.fighter.blow, dir)
		elif Game.sound:
			Game.sound.whoosh(w.body.global_position)
	if w.fighter.stunned > 0.0:
		return
	_face(w.body, dir, dt * 10.0)
	if w.fighter.blow != "":
		if w.fighter.lands_in() < 0.4 and far > 0.95:
			_go(w, dir, 1.8, dt)
		return
	if w.left <= 0.0 or far > 28.0 or foe.car or foe.is_down() or high > 2.2:
		_take_up(w, Mood.ARGUES)
		return
	w.plan -= dt
	var wary := foe.fighter.lands_in() < 0.35 and far < 1.8
	if wary and not w.fighter.guarding and _rng.randf() < 0.03:   # asked about 20 times during one blow, so nearly every second one is seen coming
		w.fighter.guarding = true
		w.person.play("block", 0.08, 0.6, 0.0)
		w.plan = maxf(w.plan, 0.35)
	elif w.fighter.guarding and not wary and w.person.finished():
		w.fighter.guarding = false
	if w.fighter.guarding:
		return
	w.person.poser.fists = 1.0
	if far > 1.45:
		w.speed = move_toward(w.speed, 5.0 if far > 5.0 else (2.6 if far > 2.6 else 1.3), dt * 8.0)
		_go(w, dir, w.speed, dt)
		w.person.move(w.speed, 0.16)
	elif far < 0.75:
		w.speed = 0.0
		_go(w, -dir, 1.4, dt)
		w.person.play("guard", 0.16)
	else:
		w.speed = 0.0
		_go(w, dir.cross(Vector3.UP) * w.circle, 0.35, dt)
		w.person.play("guard", 0.18)
	if w.plan <= 0.0 and far < 1.75:
		var dice := _rng.randf()
		w.fighter.throw_blow("jab" if dice < 0.45 else ("cross" if dice < 0.78 else ("uppercut" if dice < 0.88 else "push_kick")))
		w.plan = _rng.randf_range(0.35, 0.6) if dice < 0.3 else _rng.randf_range(0.9, 2.0)
		w.circle = -w.circle if _rng.randf() < 0.3 else w.circle


func _step_walk(w: Walker, dt: float) -> void:
	if w.fighter.busy():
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
	w.person.move(w.pace)
	if walk.length() > 0.002:
		_face(w.body, walk.normalized(), dt * 5.0)


## People face +z in their model, so turn that side towards where they are going.
static func _face(body: Node3D, dir: Vector3, amount: float) -> void:
	body.rotation.y = lerp_angle(body.rotation.y, atan2(dir.x, dir.z), clampf(amount, 0.0, 1.0))


## Look out for vehicles: jump aside in time, or be knocked over.
func _watch(w: Walker) -> void:
	var here := w.body.global_position
	var blow := Game.traffic.hitting(here)
	if blow != Vector3.ZERO:
		w.person.fall(blow.limit_length(13.0) * 0.8 + Vector3(0, minf(blow.length() * 0.18, 2.4), 0))
		var hard := blow.length() > 9.0
		_lie(w, _rng.randf_range(10.0, 18.0) if hard else _rng.randf_range(2.0, 4.0), Mood.FLEES if hard else _temper(0.0, 0.6))
		if Game.sound:
			Game.sound.thump(here, clampf(blow.length() / 14.0, 0.35, 1.0))
			Game.sound.groan(w.person)
		alarm(here, 14.0, w)
		return
	if w.mood == Mood.FLEES:
		return
	for v in Game.traffic.all():
		if v.driver == null or absf(v.speed) < 3.0 or here.distance_squared_to(v.global_position) > 400.0:
			continue
		var move := v.linear_velocity
		var to := here - v.global_position
		var ahead := to.dot(move.normalized())
		var aside := to - move.normalized() * ahead
		if ahead > 0.0 and ahead < move.length() * 1.1 and aside.length() < 2.2:
			_scare(w, aside if aside.length() > 0.2 else v.global_basis.x, 1.6)
			w.speed = 3.0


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
