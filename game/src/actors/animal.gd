class_name Animal
extends Node3D
## A street dog or a cow. The models have bones but no recorded movement, so the legs are swung here.

const KINDS := ["dog_beagle_01", "cow_brown_01"]

var home := Vector3.ZERO
var _skeleton: Skeleton3D
var _legs: Array[Array] = []                                      # [bone, resting rotation, phase, size]
var _tail := -1
var _head := -1
var _tail_rest := Quaternion.IDENTITY
var _head_rest := Quaternion.IDENTITY
var _goal := Vector3.ZERO
var _wait := 0.0
var _phase := 0.0
var _speed := 0.0
var _cow := false


static func make(kind: String) -> Animal:
	var a := Animal.new()
	a._cow = kind.begins_with("cow")
	var model: Node3D = (load("res://assets/animals/%s.glb" % kind) as PackedScene).instantiate()
	a.add_child(model)
	Rays.connect_materials(model)
	a._skeleton = model.find_children("*", "Skeleton3D", true, false)[0]
	for i in a._skeleton.get_bone_count():
		var n := a._skeleton.get_bone_name(i)
		var left := " L " in n
		if n.ends_with("Thigh"):
			a._legs.append([i, a._skeleton.get_bone_rest(i).basis.get_rotation_quaternion(), 0.0 if left else PI, 1.0])
		elif n.ends_with("UpperArm"):
			a._legs.append([i, a._skeleton.get_bone_rest(i).basis.get_rotation_quaternion(), PI * 1.5 if left else PI * 0.5, 1.0])
		elif n.ends_with("Calf") or n.ends_with("Forearm"):
			a._legs.append([i, a._skeleton.get_bone_rest(i).basis.get_rotation_quaternion(), (0.0 if left else PI) + (0.0 if n.ends_with("Calf") else PI * 1.5) + 0.9, 0.6])
		elif n.ends_with("Tail") or n.ends_with("Tail1"):
			a._tail = i
			a._tail_rest = a._skeleton.get_bone_rest(i).basis.get_rotation_quaternion()
		elif n.ends_with("Neck"):
			a._head = i
			a._head_rest = a._skeleton.get_bone_rest(i).basis.get_rotation_quaternion()
	return a


func _physics_process(dt: float) -> void:
	_wait -= dt
	var to := _goal - global_position
	to.y = 0.0
	if _wait < 0.0 and to.length() < 0.6:
		_wait = randf_range(3.0, 14.0)
		_goal = home + Vector3(randf_range(-9, 9), 0, randf_range(-9, 9))
		_speed = 0.0
	elif _wait < 0.0:
		_speed = move_toward(_speed, 0.7 if _cow else 1.3, dt)
		var dir := to.normalized()
		Crowd._face(self, dir, dt * 3.0)
		global_position += Vector3(sin(rotation.y), 0, cos(rotation.y)) * _speed * dt
	else:
		_speed = 0.0
	global_position.y = Game.streamer.height_at(global_position)


func _process(dt: float) -> void:
	_phase += dt * _speed * (5.0 if _cow else 9.0)
	var swing := 0.38 if _speed > 0.05 else 0.0
	for leg in _legs:
		_skeleton.set_bone_pose_rotation(leg[0], (leg[1] as Quaternion) * Quaternion(Vector3.BACK, sin(_phase + leg[2]) * swing * leg[3]))
	var t := Time.get_ticks_msec() / 1000.0
	if _tail >= 0:
		_skeleton.set_bone_pose_rotation(_tail, _tail_rest * Quaternion(Vector3.UP, sin(t * (2.0 if _cow else 7.0)) * 0.4))
	if _head >= 0:
		_skeleton.set_bone_pose_rotation(_head, _head_rest * Quaternion(Vector3.BACK, sin(t * 0.5) * 0.15))
