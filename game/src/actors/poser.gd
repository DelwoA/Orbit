class_name Poser
extends SkeletonModifier3D
## Adds to the recorded movement what depends on the moment: leaning, reeling from a blow, looking at something,
## and hands and feet that reach real places. It also copies a limp body onto the skeleton, and blends from that into the next clip.

enum Limb { LEFT_HAND, RIGHT_HAND, LEFT_FOOT, RIGHT_FOOT }
const BONES := [["Bip01 L UpperArm", "Bip01 L Forearm", "Bip01 L Hand"], ["Bip01 R UpperArm", "Bip01 R Forearm", "Bip01 R Hand"],
	["Bip01 L Thigh", "Bip01 L Calf", "Bip01 L Foot"], ["Bip01 R Thigh", "Bip01 R Calf", "Bip01 R Foot"]]
const TORSO := [["Bip01 Spine1", 0.5, 0.35], ["Bip01 Spine2", 0.5, 0.35], ["Bip01 Neck", -0.35, 0.3], ["Bip01 Head", -0.35, 0.35]]   # share of a lean, share of a blow

class Goal:
	var point := Vector3.INF                                      # INF: the limb follows the clip
	var on: Node3D                                                # the point is in the space of this node, or in the world
	var weight := 1.0
	var quick := 6.0                                              # how fast the limb gets there, per second
	var hold := 0.0                                               # how far it has gone over to the point
	var last := Vector3.ZERO

var person: Node3D
var lean := Vector2.ZERO                                         # radians: x to the right, y forward
var look_at_point := Vector3.INF
var fists := 0.0                                                 # 0 open hands .. 1 clenched
var limp: Ragdoll
var goals: Array[Goal] = []

var _lean := Vector2.ZERO
var _reel := Vector3.ZERO                                        # turn of the upper body after a blow, in radians
var _reel_speed := Vector3.ZERO
var _head := Vector2.ZERO
var _fists := 0.0
var _from: Array[Transform3D] = []                               # the pose to blend away from; the hips are in the space of _from_on, or in the world
var _from_on: Node3D
var _from_left := 0.0
var _from_time := 1.0
var _bones := {}
var _curl := {}


func _init() -> void:
	for i in 4:
		goals.append(Goal.new())


func bone(title: String) -> int:
	if not _bones.has(title):
		_bones[title] = (get_parent() as Skeleton3D).find_bone(title)
	return _bones[title]


## Hold a hand or foot at a point. `on`: the node that the point moves with, or null for a place in the world.
func reach(limb: Limb, point: Vector3, on: Node3D = null, quick := 6.0) -> void:
	var g := goals[limb]
	g.point = point
	g.on = on
	g.quick = quick


func let_go(limb: Limb, quick := 6.0) -> void:
	goals[limb].point = Vector3.INF
	goals[limb].quick = quick


func let_go_all(quick := 6.0) -> void:
	for i in 4:
		let_go(i as Limb, quick)


## A blow pushes the upper body along `dir` (in the world); a high one turns the head further.
func hit(dir: Vector3, strength: float, high: bool) -> void:
	var into := (get_parent() as Node3D).global_basis.orthonormalized().inverse()
	_reel_speed += (into * Vector3.UP).cross((into * dir).normalized()) * strength * (9.0 if high else 6.0)


## Go over from the last limp pose to the clip that plays now.
func melt(seconds: float) -> void:
	_from_left = seconds if not _from.is_empty() else 0.0
	_from_time = seconds


## Remember the pose of this moment and go over from it to whatever comes next. `on`: the vehicle this happens in.
func cut(seconds: float, on: Node3D = null) -> void:
	var sk := get_parent() as Skeleton3D
	_from.resize(sk.get_bone_count())
	for b in sk.get_bone_count():
		_from[b] = Transform3D(Basis(sk.get_bone_pose_rotation(b)), sk.get_bone_pose_position(b))
	_from_on = on
	var place := sk.global_transform if on == null else on.global_transform.affine_inverse() * sk.global_transform
	_from[0] = Transform3D(place.basis.orthonormalized() * _from[0].basis, place * sk.get_bone_pose_position(0))
	_from_left = seconds
	_from_time = seconds


func _busy() -> bool:
	if limp or _from_left > 0.0 or lean != Vector2.ZERO or _lean.length() > 0.004 or _reel.length() + _reel_speed.length() > 0.01:
		return true
	if look_at_point.is_finite() or _head.length() > 0.01 or fists > 0.0 or _fists > 0.01:
		return true
	return goals.any(func(g: Goal) -> bool: return g.point.is_finite() or g.hold > 0.0)


func _process_modification_with_delta(dt: float) -> void:
	if not _busy():
		return
	var sk := get_skeleton()
	if limp:
		_copy(sk)
		return
	if _from_left > 0.0:
		_blend(sk, dt)
	_lean = _lean.lerp(lean, 1.0 - exp(-7.0 * dt))
	if lean == Vector2.ZERO and _lean.length() < 0.004:
		_lean = Vector2.ZERO
	var ds := minf(dt, 0.033)
	_reel_speed += (-_reel * 130.0 - _reel_speed * 13.0) * ds
	_reel = (_reel + _reel_speed * ds).limit_length(1.0)
	if _reel.length() + _reel_speed.length() < 0.01:
		_reel = Vector3.ZERO
		_reel_speed = Vector3.ZERO
	var into := sk.global_basis.orthonormalized().inverse()
	var right := into * -person.global_basis.x.normalized()       # people face +z, so their right hand is at -x
	var ahead := into * person.global_basis.z.normalized()
	if _lean != Vector2.ZERO or _reel != Vector3.ZERO:
		for part: Array in TORSO:
			var q := Quaternion(right, -_lean.y * part[1]) * Quaternion(ahead, _lean.x * part[1])
			if _reel.length() > 0.004:
				q = Quaternion(_reel.normalized(), _reel.length() * part[2]) * q
			_turn(sk, bone(part[0]), q)
	_look(sk, into, dt)
	_fists = move_toward(_fists, fists, dt * 6.0)
	if _fists > 0.01:
		_clench(sk)
	for i in 4:
		_limb(sk, i, dt)


## Turn a bone around its own place, by a rotation in the space of the skeleton.
static func _turn(sk: Skeleton3D, b: int, q: Quaternion) -> void:
	var now := sk.get_bone_global_pose(b)
	sk.set_bone_global_pose(b, Transform3D(Basis(q) * now.basis, now.origin))


func _copy(sk: Skeleton3D) -> void:
	var into := sk.get_global_transform_interpolated().affine_inverse()
	var turn := into.basis.orthonormalized()
	for part: Array in Ragdoll.PARTS:
		var body := (limp.bodies[part[0]] as Node3D).get_global_transform_interpolated()
		var b := bone(part[0])
		var at := into * body.origin if part[1] == "" else sk.get_bone_global_pose(b).origin
		sk.set_bone_global_pose(b, Transform3D(turn * body.basis.orthonormalized(), at))
	_from.resize(sk.get_bone_count())
	for b in sk.get_bone_count():
		_from[b] = Transform3D(Basis(sk.get_bone_pose_rotation(b)), sk.get_bone_pose_position(b))
	_from_on = null
	_from[0] = sk.get_global_transform_interpolated().orthonormalized() * Transform3D(_from[0].basis, Vector3.ZERO)
	_from[0].origin = sk.get_global_transform_interpolated() * sk.get_bone_pose_position(0)


func _blend(sk: Skeleton3D, dt: float) -> void:
	_from_left -= dt
	var w := smoothstep(0.0, 1.0, clampf(_from_left / _from_time, 0.0, 1.0))
	var into := sk.get_global_transform_interpolated().affine_inverse()
	if is_instance_valid(_from_on):
		into = sk.global_transform.affine_inverse() * _from_on.global_transform
	for b in sk.get_bone_count():
		var from := _from[b].basis.get_rotation_quaternion()
		if b == 0:
			from = (into.basis.orthonormalized() * _from[0].basis).get_rotation_quaternion()
			sk.set_bone_pose_position(0, sk.get_bone_pose_position(0).lerp(into * _from[0].origin, w))
		sk.set_bone_pose_rotation(b, sk.get_bone_pose_rotation(b).slerp(from, w))


func _look(sk: Skeleton3D, into: Basis, dt: float) -> void:
	var goal := Vector2.ZERO
	if look_at_point.is_finite():
		var eyes := sk.global_transform * sk.get_bone_global_pose(bone("Bip01 Head")).origin
		var to := person.global_basis.orthonormalized().inverse() * (look_at_point - eyes)
		var turn := atan2(to.x, to.z)
		if absf(turn) < 2.0:
			goal = Vector2(clampf(turn, -1.1, 1.1), clampf(atan2(to.y, Vector2(to.x, to.z).length()), -0.6, 0.5))
	_head = _head.lerp(goal, 1.0 - exp(-6.0 * dt))
	if _head.length() < 0.01:
		return
	var up := into * Vector3.UP
	var side := into * person.global_basis.x.normalized()
	for part: Array in [["Bip01 Neck", 0.4], ["Bip01 Head", 0.6]]:
		_turn(sk, bone(part[0]), Quaternion(up, _head.x * part[1]) * Quaternion(side, -_head.y * part[1]))


func _clench(sk: Skeleton3D) -> void:
	if _curl.is_empty():
		for arm: String in ["Bip01 L ", "Bip01 R "]:
			for finger in 5:
				for joint: String in ["", "1", "2"]:
					var b := bone("%sFinger%d%s" % [arm, finger, joint])
					if b >= 0:
						_curl[b] = sk.get_bone_rest(b).basis.get_rotation_quaternion() * Quaternion(Vector3.BACK, 0.45 if finger == 0 else 1.35)
	for b: int in _curl:
		sk.set_bone_pose_rotation(b, sk.get_bone_pose_rotation(b).slerp(_curl[b], _fists))


## Bend an arm or a leg so that its end is at the goal. The elbow or knee keeps pointing where the clip has it.
func _limb(sk: Skeleton3D, slot: int, dt: float) -> void:
	var g := goals[slot]
	g.hold = move_toward(g.hold, g.weight if g.point.is_finite() else 0.0, dt * g.quick)
	if g.point.is_finite():
		if g.on == null:
			g.last = sk.get_global_transform_interpolated().affine_inverse() * g.point
		elif is_instance_valid(g.on):
			g.last = sk.global_transform.affine_inverse() * (g.on.global_transform * g.point)
	var w := smoothstep(0.0, 1.0, g.hold)
	if w < 0.01:
		return
	var a := bone(BONES[slot][0])
	var b := bone(BONES[slot][1])
	var c := bone(BONES[slot][2])
	var pa := sk.get_bone_global_pose(a)
	var pb := sk.get_bone_global_pose(b)
	var pc := sk.get_bone_global_pose(c)
	var upper := pa.origin.distance_to(pb.origin)
	var lower := pb.origin.distance_to(pc.origin)
	var way := pc.origin.lerp(g.last, w) - pa.origin
	var far := clampf(way.length(), absf(upper - lower) + 1.0, upper + lower - 0.2)
	way = way.normalized()
	var bend := pb.origin - pa.origin
	bend -= way * bend.dot(way)
	if bend.length() < 0.3:                                       # a straight limb: elbows bend back, knees forward
		var out := sk.global_basis.orthonormalized().inverse() * person.global_basis.z.normalized() * (-1.0 if slot < 2 else 1.0)
		bend = out - way * out.dot(way)
	var along := (upper * upper - lower * lower + far * far) / (2.0 * far)
	var joint := pa.origin + way * along + bend.normalized() * sqrt(maxf(upper * upper - along * along, 0.0))
	_turn(sk, a, Quaternion((pb.origin - pa.origin).normalized(), (joint - pa.origin).normalized()))
	pb = sk.get_bone_global_pose(b)
	var end := sk.get_bone_global_pose(c).origin
	_turn(sk, b, Quaternion((end - pb.origin).normalized(), (pa.origin + way * far - pb.origin).normalized()))
	sk.set_bone_global_pose(c, Transform3D(pc.basis, sk.get_bone_global_pose(c).origin))
