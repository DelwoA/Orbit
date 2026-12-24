class_name Ragdoll
extends Node3D
## A limp body: eleven rigid bodies tied together at the joints. The Poser copies them onto the skeleton.
## Built when somebody falls and removed when they get up again.

# Bone, the part it hangs on, radius and length in metres, kilograms, joint (how far it swings and twists, or how far it bends).
const PARTS := [
	["Bip01 Pelvis", "", 0.115, 0.32, 13.0, []],
	["Bip01 Spine1", "Bip01 Pelvis", 0.13, 0.42, 23.0, [28.0, 24.0]],
	["Bip01 Head", "Bip01 Spine1", 0.10, 0.22, 5.0, [38.0, 42.0]],
	["Bip01 L UpperArm", "Bip01 Spine1", 0.045, 0.30, 2.4, [78.0, 50.0]],
	["Bip01 R UpperArm", "Bip01 Spine1", 0.045, 0.30, 2.4, [78.0, 50.0]],
	["Bip01 L Forearm", "Bip01 L UpperArm", 0.038, 0.40, 1.9, [0.0, 138.0, 1.0]],
	["Bip01 R Forearm", "Bip01 R UpperArm", 0.038, 0.40, 1.9, [0.0, 138.0, 1.0]],
	["Bip01 L Thigh", "Bip01 Pelvis", 0.07, 0.42, 8.5, [52.0, 22.0]],
	["Bip01 R Thigh", "Bip01 Pelvis", 0.07, 0.42, 8.5, [52.0, 22.0]],
	["Bip01 L Calf", "Bip01 L Thigh", 0.052, 0.46, 4.4, [0.0, 135.0, -1.0]],
	["Bip01 R Calf", "Bip01 R Thigh", 0.052, 0.46, 4.4, [0.0, 135.0, -1.0]],
]
const LAYER := 8

var bodies := {}                                                  # bone name: RigidBody3D
var age := 0.0
var rest := 0.0                                                   # seconds without moving
var _joints: Array[RID] = []
var _skip: CollisionObject3D
var _skip_left := 0.0


## Let `person` drop from the pose they are in now.
static func drop(person: Person, velocity: Vector3, skip: CollisionObject3D = null) -> Ragdoll:
	var r := Ragdoll.new()
	r.name = "Ragdoll"
	person.add_child(r)
	var sk := person.skeleton
	var size := sk.global_basis.get_scale().x                     # the skeleton is stored in centimetres
	for part: Array in PARTS:
		var bone := person.poser.bone(part[0])
		var body := RigidBody3D.new()
		body.top_level = true
		body.mass = part[4]
		body.collision_layer = LAYER
		body.collision_mask = 1 | 2
		body.angular_damp = 2.6
		body.linear_damp = 0.12
		body.continuous_cd = part[4] > 4.5
		body.physics_material_override = _skin()
		var shape := CollisionShape3D.new()
		var capsule := CapsuleShape3D.new()
		capsule.radius = part[2]
		capsule.height = part[3]
		shape.shape = capsule
		if part[1] == "":                                         # the hips are wide, everything else runs along its bone (+x)
			shape.basis = Basis(Vector3.RIGHT, PI / 2)
		else:
			shape.basis = Basis(Vector3.BACK, PI / 2)
			shape.position.x = part[3] * 0.5 - (part[2] if part[0] != "Bip01 Head" else 0.0)
		body.add_child(shape)
		r.add_child(body)
		var pose := sk.global_transform * sk.get_bone_global_pose(bone)
		body.global_transform = pose.orthonormalized()
		body.linear_velocity = velocity
		body.reset_physics_interpolation()
		r.bodies[part[0]] = body
		if skip:
			body.add_collision_exception_with(skip)
	r._skip = skip
	r._skip_left = 1.2
	for part: Array in PARTS:
		if part[1] != "":
			r._tie(sk, size, part)
	return r


static func _skin() -> PhysicsMaterial:
	var m := PhysicsMaterial.new()
	m.friction = 0.85
	m.bounce = 0.0
	return m


## Joint between a part and the one it hangs on. Limits count from the way the body stands in its rest pose.
func _tie(sk: Skeleton3D, size: float, part: Array) -> void:
	var joint := PhysicsServer3D.joint_create()
	var child := sk.get_bone_global_rest(sk.find_bone(part[0])).orthonormalized()
	var parent := sk.get_bone_global_rest(sk.find_bone(part[1])).orthonormalized()
	var at_child := Transform3D.IDENTITY
	var at_parent := parent.affine_inverse() * child
	at_parent.origin *= size
	var limits: Array = part[5]
	var a: RID = (bodies[part[1]] as RigidBody3D).get_rid()
	var b: RID = (bodies[part[0]] as RigidBody3D).get_rid()
	if limits.size() == 3:                                        # elbow or knee: bends one way about its z axis
		at_parent.basis = Basis.IDENTITY
		PhysicsServer3D.joint_make_hinge(joint, a, at_parent, b, at_child)
		PhysicsServer3D.hinge_joint_set_flag(joint, PhysicsServer3D.HINGE_JOINT_FLAG_USE_LIMIT, true)
		var bend := deg_to_rad(limits[1])
		PhysicsServer3D.hinge_joint_set_param(joint, PhysicsServer3D.HINGE_JOINT_LIMIT_UPPER, bend if limits[2] > 0.0 else 0.03)
		PhysicsServer3D.hinge_joint_set_param(joint, PhysicsServer3D.HINGE_JOINT_LIMIT_LOWER, -0.03 if limits[2] > 0.0 else -bend)
	else:
		if "Thigh" in part[0]:                                    # legs swing further to the front than to the back
			at_parent.basis = at_parent.basis * Basis(Vector3.BACK, deg_to_rad(32.0))
		PhysicsServer3D.joint_make_cone_twist(joint, a, at_parent, b, at_child)
		PhysicsServer3D.cone_twist_joint_set_param(joint, PhysicsServer3D.CONE_TWIST_JOINT_SWING_SPAN, deg_to_rad(limits[0]))
		PhysicsServer3D.cone_twist_joint_set_param(joint, PhysicsServer3D.CONE_TWIST_JOINT_TWIST_SPAN, deg_to_rad(limits[1]))
	PhysicsServer3D.joint_disable_collisions_between_bodies(joint, true)
	_joints.append(joint)


func _exit_tree() -> void:
	for j in _joints:
		PhysicsServer3D.free_rid(j)
	_joints.clear()


func hips() -> RigidBody3D:
	return bodies["Bip01 Pelvis"]


## Push one part, in kilogram metres per second.
func shove(part: String, impulse: Vector3) -> void:
	(bodies[part] as RigidBody3D).apply_central_impulse(impulse)


## True when the face points at the sky.
func on_back(person: Person) -> bool:
	var sk := person.skeleton
	var front := sk.get_bone_global_rest(sk.find_bone("Bip01 Spine1")).basis.orthonormalized().inverse() * Vector3.RIGHT
	return ((bodies["Bip01 Spine1"] as RigidBody3D).global_basis * front).y > 0.0


## From the hips to the head, along the ground.
func along() -> Vector3:
	var to := (bodies["Bip01 Head"] as RigidBody3D).global_position - hips().global_position
	return Vector3(to.x, 0, to.z).normalized() if Vector2(to.x, to.z).length() > 0.02 else Vector3.FORWARD


func _physics_process(dt: float) -> void:
	age += dt
	var fastest := 0.0
	for part: String in bodies:
		var b: RigidBody3D = bodies[part]
		fastest = maxf(fastest, b.linear_velocity.length())
		if b.linear_velocity.length() > 26.0:                     # a car at full speed must not fire anyone into the sky
			b.linear_velocity = b.linear_velocity.limit_length(26.0)
		if Game.streamer == null:
			continue
		var floor_y := Game.streamer.height_at(b.global_position)
		if b.global_position.y < floor_y - 0.35 and b.global_position.y > floor_y - 6.0:
			b.global_position.y = floor_y + 0.12
			b.linear_velocity.y = maxf(b.linear_velocity.y, 0.0)
		var deep := Game.streamer.water_at(b.global_position) - b.global_position.y
		if deep > 0.0:
			b.apply_central_force((Vector3.UP * 9.81 * minf(deep * 3.0, 1.25) - b.linear_velocity * 2.2) * b.mass)
	rest = rest + dt if fastest < 0.35 else 0.0
	if _skip and is_instance_valid(_skip):
		_skip_left -= dt
		if _skip_left < 0.0:
			for part: String in bodies:
				(bodies[part] as RigidBody3D).remove_collision_exception_with(_skip)
			_skip = null
