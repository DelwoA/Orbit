class_name Climbing
extends RefCounted
## Getting over and up things: a hand on a low wall and over it, a jump to an edge and a pull up, or hand over hand up the side of a house.

enum Way { VAULT, JUMP, PULL, WALL, DONE }
const FREE_AT := 3.35                                              # an edge up to here is reached with a jump
const HANDS := 2.0                                                 # where the hands are in the clips for hanging and pulling up
const OFF := 0.24                                                  # from the wall to the middle of the body
const CLIMB_PACE := 0.57                                           # metres per second going up in the clip for walls
const PLACES := 1 | 2

var way := Way.DONE
var player: Player
var body: Person
var dir := Vector3.FORWARD                                         # into the wall
var _edge := Vector3.ZERO                                          # on top, right above the face of the wall
var _from := Vector3.ZERO
var _over := false                                                 # nothing to stand on behind the edge: go over it
var _time := 0.0
var _start := 0.0


## Look for something to climb in this direction. Returns null when there is nothing. `square`: how directly it has to be in front, up to 1.
static func find(who: Player, toward: Vector3, square := 0.35) -> Climbing:
	toward.y = 0.0
	if toward.length() < 0.1:
		return null
	var c := Climbing.new()
	c.player = who
	c.body = who.body
	c.dir = toward.normalized()
	var face := c._face(0.45, 0.95)
	if face.is_empty():
		face = c._face(1.0, 0.95)
	if face.is_empty():
		face = c._face(1.55, 0.95)
	if face.is_empty() or absf(face.normal.y) > 0.5:
		return null
	if face.collider is Vehicle and absf((face.collider as Vehicle).speed) > 0.8:
		return null
	c.dir = -Vector3(face.normal.x, 0, face.normal.z).normalized()
	if c.dir.dot(toward.normalized()) < square:
		return null
	c._from = who.global_position
	var up := c._find_edge(face.position, 0.45, FREE_AT)
	if up.is_finite():
		c._edge = up
		c._over = c._drops_behind(up)
		var high := up.y - who.global_position.y
		if high < 1.25:
			c._begin_vault()
		elif high > HANDS + 0.15:
			c._begin_jump()
		else:
			c._begin_pull()
		return c
	if c._face(0.5, 0.95).is_empty() or c._face(1.6, 0.95).is_empty() or c._face(2.3, 0.95).is_empty() or face.collider is Vehicle:
		return null
	c._begin_wall(face.position)
	return c


func going() -> bool:
	return way != Way.DONE


func _ray(from: Vector3, to: Vector3) -> Dictionary:
	return player.get_world_3d().direct_space_state.intersect_ray(PhysicsRayQueryParameters3D.create(from, to, PLACES, [player.get_rid()]))


## The wall in front at this height, or nothing. Two rays side by side, so that posts and tree trunks do not count.
func _face(height: float, far: float) -> Dictionary:
	var side := dir.cross(Vector3.UP) * 0.2
	var p := player.global_position + Vector3(0, height, 0)
	var a := _ray(p - side, p - side + dir * far)
	var b := _ray(p + side, p + side + dir * far)
	if a.is_empty() or b.is_empty():
		return {}
	a.position = (a.position + b.position) * 0.5
	return a


## The top of the wall at `face`, between two heights above the feet, or infinity.
func _find_edge(face: Vector3, low: float, high: float) -> Vector3:
	var foot := player.global_position.y
	for deep: float in [0.07, 0.22]:
		var p := Vector3(face.x, foot + high + 0.1, face.z) + dir * deep
		var top := _ray(p, Vector3(p.x, foot + low, p.z))
		if top.is_empty() or top.normal.y < 0.6:
			continue
		var over: Vector3 = top.position + Vector3(0, 0.25, 0) - dir * (deep + 0.35)
		if not _ray(over, over + dir * 0.75).is_empty():          # that was a floor inside a house
			continue
		if not _ray(top.position + Vector3(0, 0.1, 0), top.position + Vector3(0, 1.2, 0)).is_empty():
			continue
		return Vector3(face.x, top.position.y, face.z)
	return Vector3.INF


func _drops_behind(edge: Vector3) -> bool:
	var p := edge + dir * 0.62
	return _ray(p + Vector3(0, 0.3, 0), p - Vector3(0, 0.45, 0)).is_empty()


func _grab(quick: float) -> void:
	var side := dir.cross(Vector3.UP) * 0.23                      # to the right of the climber
	body.poser.reach(Poser.Limb.LEFT_HAND, _edge - side + dir * 0.06 + Vector3(0, 0.03, 0), null, quick)
	body.poser.reach(Poser.Limb.RIGHT_HAND, _edge + side + dir * 0.06 + Vector3(0, 0.03, 0), null, quick)


func _turn() -> Basis:
	return Basis(Vector3.UP, atan2(dir.x, dir.z))


# ---- the ways up

func _begin_vault() -> void:
	way = Way.VAULT
	_time = 0.0
	_start = 0.0
	body.cut("vault", Transform3D(_turn(), Vector3.ZERO), 0.12, 1.25, 0.0)
	var side := dir.cross(Vector3.UP) * 0.2
	body.poser.reach(Poser.Limb.LEFT_HAND, _edge - side + dir * 0.08 + Vector3(0, 0.05, 0), null, 9.0)


func _begin_jump() -> void:
	way = Way.JUMP
	_time = 0.0
	body.cut("jump", Transform3D(_turn(), Vector3.ZERO), 0.15, 0.9, 0.0)


func _begin_pull() -> void:
	way = Way.PULL
	_time = 0.0
	_from = player.global_position
	var low := maxf(HANDS - (_edge.y - _from.y), 0.0)             # a lower edge: start further on in the clip
	_start = 0.0
	while _start < 1.0 and Person.hip_height("pull_up", _start) < 0.88 + low:
		_start += 0.05
	body.cut("pull_up", Transform3D(_turn(), Vector3.ZERO), 0.22, 1.45, _start)
	player.global_position = Vector3(_edge.x, _edge.y - HANDS, _edge.z) - dir * OFF
	player.reset_physics_interpolation()
	body.poser._from_on = null
	_grab(9.0)


func _begin_wall(face: Vector3) -> void:
	way = Way.WALL
	_time = 0.0
	body.cut("climb_wall", Transform3D(_turn(), Vector3.ZERO), 0.25, 1.0, 0.0)
	body.poser.let_go_all(6.0)
	player.global_position = Vector3(face.x, _from.y + 0.12, face.z) - dir * 0.30
	player.reset_physics_interpolation()


## `stick`: right and back, as for walking. `leap`: the jump key was pressed.
func tick(dt: float, stick: Vector2, leap: bool) -> void:
	_time += dt
	match way:
		Way.VAULT: _vault()
		Way.JUMP: _jump()
		Way.PULL: _pull()
		Way.WALL: _wall(dt, stick, leap)


func _vault() -> void:
	var whole := Person.length("vault") / 1.25
	var u := clampf(_time / whole, 0.0, 1.0)
	var on_top := Vector3(_edge.x, _edge.y - 1.0, _edge.z) + dir * 0.10
	var p := _from.lerp(on_top, u)
	p.y = lerpf(_from.y, _edge.y - 1.0, smoothstep(0.0, 0.6, u))
	player.global_position = p
	if u > 0.75:
		body.poser.let_go(Poser.Limb.LEFT_HAND, 6.0)
	if u < 1.0:
		return
	body.cut("in_air" if _over else "land", body.transform, 0.22, 1.0, -1.0 if _over else 0.35)
	player.global_position = Vector3(_edge.x, _edge.y + 0.06, _edge.z) + dir * 0.24
	_finish(dir * (3.4 if _over else 1.0))


func _jump() -> void:
	if _time < 0.16:
		return
	var rise := _edge.y - HANDS - _from.y
	var whole := 0.20 + rise * 0.16
	var u := clampf((_time - 0.16) / whole, 0.0, 1.0)
	var goal := Vector3(_edge.x, 0, _edge.z) - dir * OFF
	var p := _from.lerp(goal, u)
	p.y = _from.y + rise * (1.0 - (1.0 - u) * (1.0 - u))
	player.global_position = p
	if body.poser.goals[0].on != null or not body.poser.goals[0].point.is_finite():
		_grab(1.0 / whole)
	if u >= 1.0:
		if Game.sound:
			Game.sound.thump(_edge, 0.12)
		_begin_pull()


func _pull() -> void:
	var clip_time := _start + _time * 1.45
	var whole := Person.length("pull_up")
	var u := clampf((clip_time - 1.25) / (whole - 1.5), 0.0, 1.0)  # the body goes over the edge in the second half
	var base := Vector3(_edge.x, _edge.y - HANDS, _edge.z) - dir * OFF
	player.global_position = base + dir * (OFF + 0.24) * smoothstep(0.0, 1.0, u)
	if clip_time > 1.55:
		body.poser.let_go(Poser.Limb.LEFT_HAND, 5.0)
		body.poser.let_go(Poser.Limb.RIGHT_HAND, 5.0)
	if clip_time < whole - (0.55 if _over else 0.12):
		return
	body.cut("in_air" if _over else "m_idle_neutral_01", body.transform, 0.3)
	player.global_position = Vector3(_edge.x, _edge.y + 0.05, _edge.z) + dir * 0.26
	_finish(dir * (1.9 if _over else 0.0))


func _wall(dt: float, stick: Vector2, leap: bool) -> void:
	if leap or player.locked:
		var away := -dir * 2.6 + Vector3(0, 2.6, 0)
		body.cut("in_air", body.transform, 0.2)
		_finish(away)
		return
	var hold := _face(1.2, 0.75)
	if hold.is_empty():
		body.cut("in_air", body.transform, 0.25)
		_finish(Vector3.ZERO)
		return
	dir = -Vector3(hold.normal.x, 0, hold.normal.z).normalized() if absf(hold.normal.y) < 0.6 else dir
	body.basis = _turn()
	var edge := _find_edge(hold.position, 1.3, 2.25)
	if edge.is_finite() and stick.y < 0.0:
		_edge = edge
		_over = _drops_behind(edge)
		_begin_pull()
		return
	var up := -stick.y * 1.05
	var aside := stick.x * 0.7
	var here := player.global_position
	if up > 0.0 and not _ray(here + Vector3(0, 1.7, 0), here + Vector3(0, 2.25, 0)).is_empty():
		up = 0.0                                                  # a roof or a balcony sticks out above
	if up > 0.0 and _face(2.0, 0.75).is_empty():
		up = 0.0
	var side := dir.cross(Vector3.UP)
	if aside != 0.0 and _ray(here + Vector3(0, 1.2, 0) + side * signf(aside) * 0.5, here + Vector3(0, 1.2, 0) + side * signf(aside) * 0.5 + dir * 0.75).is_empty():
		aside = 0.0
	player.global_position = Vector3(hold.position.x, here.y, hold.position.z) - dir * 0.30 + Vector3(0, up * dt, 0) + side * aside * dt
	var going_pace := up if absf(up) > 0.05 else absf(aside)
	body.play("climb_wall", 0.2, going_pace / CLIMB_PACE)
	var foot := player.global_position
	if up < 0.0 and (foot.y < Game.streamer.height_at(foot) + 0.08 or not _ray(foot + Vector3(0, 0.5, 0), foot - Vector3(0, 0.08, 0)).is_empty()):      # the ground, or a lower roof
		body.idle()
		_finish(Vector3.ZERO)


func _finish(speed: Vector3) -> void:
	way = Way.DONE
	body.poser.let_go_all(6.0)
	player.velocity = speed
	player.reset_physics_interpolation()
