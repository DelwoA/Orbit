class_name Person
extends Node3D
## A dressed character that can play the shared movements.

const MEN := ["male_adult_01", "male_adult_02", "male_adult_04", "male_adult_08", "male_adult_10", "male_adult_11", "male_adult_14", "male_adult_15", "male_adult_17",
	"business_male_06", "business_male_06", "business_male_07"]
const WOMEN := ["female_adult_02", "female_adult_02", "female_adult_03", "female_adult_05", "female_adult_06", "female_adult_08", "female_adult_10", "female_adult_14",
	"female_adult_15", "female_adult_15", "medical_female_01"]
const PLAYER := "male_adult_08"
# Colours clothes are dyed in, so that people who share a model do not look the same.
const SHIRTS := [Color(0.86, 0.86, 0.84), Color(0.72, 0.80, 0.88), Color(0.84, 0.78, 0.64), Color(0.42, 0.52, 0.66), Color(0.52, 0.20, 0.18), Color(0.30, 0.42, 0.34),
	Color(0.78, 0.62, 0.30), Color(0.36, 0.36, 0.40), Color(0.66, 0.70, 0.60), Color(0.74, 0.52, 0.44)]
const BLOUSES := [Color(0.80, 0.24, 0.26), Color(0.90, 0.84, 0.72), Color(0.24, 0.50, 0.46), Color(0.86, 0.54, 0.22), Color(0.48, 0.26, 0.52), Color(0.84, 0.50, 0.60),
	Color(0.30, 0.40, 0.66), Color(0.84, 0.74, 0.34), Color(0.88, 0.88, 0.86), Color(0.44, 0.60, 0.32)]
const TROUSERS := [Color(0.13, 0.13, 0.15), Color(0.20, 0.22, 0.28), Color(0.34, 0.29, 0.23), Color(0.46, 0.41, 0.33), Color(0.18, 0.24, 0.34), Color(0.26, 0.25, 0.24)]
const UNIFORMS := ["medical_female_01", "female_adult_10"]       # never dyed
const LOOPS := ["m_walk_neutral_01", "m_walk_neutral_02", "m_walk_cool_01", "m_walk_stroll_01", "m_walk_fast_01", "m_walk_fast_02", "m_walk_bruised", "m_run_slow_01",
	"m_run_neutral", "m_run_neutral_01", "m_run_fast_01", "m_run_fast_02", "f_walk_neutral_01", "f_walk_neutral_02", "f_walk_stroll_01", "f_walk_fast_01", "f_run_neutral",
	"f_run_fast_01", "m_idle_neutral_01", "m_idle_neutral_04", "m_idle_look_around_01", "m_idle_angry_01", "m_idle_nervous_01", "m_crouch_idle", "m_sit_chair_idle_neutral_01",
	"m_cell_phone_talk_01", "m_cell_phone_textmessage", "m_gestic_talk_neutral_01", "m_gestic_talk_angry_01", "m_gestic_talk_angry_02", "m_gestic_listen_neutral_01",
	"f_idle_neutral_01", "f_idle_angry_01", "f_idle_nervous_01", "f_crouch_idle", "f_gestic_talk_neutral_01", "f_gestic_talk_angry_01", "f_cell_phone_textmessage",
	"f_sit_chair_idle_neutral_01", "guard", "hang", "climb_wall", "in_air", "swim", "tread_water", "drive"]
const ONCE := ["jab", "cross", "hook", "uppercut", "push_kick", "roundhouse", "block", "step_in", "step_back", "hit_head", "hit_chest", "get_up_back", "get_up_front", "fall_back",
	"drag_out", "dragged_out", "pull_person", "is_pulled", "stumble", "vault", "pull_up", "jump", "land", "m_run_start", "m_run_stop", "m_walk_start", "m_walk_stop",
	"m_sit_down_chair_left", "m_sit_down_chair_right", "m_sit_stand_up_chair_left", "m_sit_stand_up_chair_right", "m_try_door_outwards"]
const STRIKES := {"jab": "Bip01 L Hand", "cross": "Bip01 R Hand", "hook": "Bip01 L Hand", "uppercut": "Bip01 R Hand", "push_kick": "Bip01 R Foot", "roundhouse": "Bip01 R Foot"}
const RIDE := "ride"
const HIPS := 0.90                                                # how high the hips stand in every clip
# How long two clips blend into each other, unless the caller says otherwise.
const BLEND := 0.22
# Gaits from slow to fast. A gait is used until the next one fits better, so the feet always match the ground.
const GAITS := ["m_walk_neutral_01", "m_walk_fast_01", "m_run_neutral", "m_run_fast_01"]
const GAITS_WOMAN := ["f_walk_neutral_01", "f_walk_fast_01", "f_run_neutral", "f_run_fast_01"]

static var _library: AnimationLibrary
static var _pace := {}                                            # metres per second each walking clip was recorded at
static var _path := {}                                            # clip played once: where the hips go over the ground, 30 points a second
static var _scenes := {}
static var _cloth := {}                                           # person: usual brightness of the shirt and the trousers in the pictures
static var strikes := {}                                          # clip: when, how far, how high and with which hand or foot it lands
static var _sitting := {}                                         # sitting clip: height of the hips
static var _lying := {}                                           # clip for getting up: direction from the hips to the head at its start
static var _bones: Array[Array] = []                              # name, parent and rest pose of every bone, to work out a pose without drawing it

var player: AnimationPlayer
var skeleton: Skeleton3D
var poser: Poser
var woman := false
var ragdoll: Ragdoll
var seat := -1                                                    # 0 at the wheel, 1 and up behind, -1 on foot
var _meshes: Array[MeshInstance3D] = []
var _clip := ""
var _gone := 0.0                                                  # how much of the path of the current clip was handed out


## Load the clips once. Walking plays on the spot; its speed is kept in _pace. Clips that play once keep their path in _path.
static func prepare() -> void:
	_library = AnimationLibrary.new()
	for clip: String in LOOPS + ONCE:
		var scene: Node = (load("res://assets/people/anim/%s.glb" % clip) as PackedScene).instantiate()
		var source := scene.find_children("*", "AnimationPlayer", true, false)[0] as AnimationPlayer
		var anim := source.get_animation(source.get_animation_list()[0]).duplicate(true) as Animation
		scene.free()
		anim.loop_mode = Animation.LOOP_LINEAR if clip in LOOPS else Animation.LOOP_NONE
		for t in range(anim.get_track_count() - 1, -1, -1):
			var path := anim.track_get_path(t)
			var bone := path.get_concatenated_subnames()
			var kind := anim.track_get_type(t)
			var root := bone == "" and String(path).get_file() == "Bip01"   # the hips are a node of their own, above the skeleton
			if kind == Animation.TYPE_SCALE_3D or (bone == "" and not root) or (kind == Animation.TYPE_POSITION_3D and not root):
				anim.remove_track(t)
				continue
			anim.track_set_path(t, NodePath(".") if root else NodePath("Skeleton3D:" + bone))
			if root and kind == Animation.TYPE_POSITION_3D:
				_split_path(clip, anim, t)
		_library.add_animation(clip, anim)
	assert(_pace.size() == LOOPS.size(), "A clip has no path for the hips")
	var model := make(MEN[0])
	_bones.clear()
	for b in model.skeleton.get_bone_count():
		_bones.append([model.skeleton.get_bone_name(b), model.skeleton.get_bone_parent(b), model.skeleton.get_bone_rest(b)])
	for clip: String in STRIKES:
		_study_strike(clip, STRIKES[clip])
	for clip: String in ["get_up_back", "get_up_front"]:
		var pose := pose_of(clip, 0.0)
		var to: Vector3 = pose["Bip01 Head"].origin - pose["Bip01 Pelvis"].origin
		_lying[clip] = atan2(to.x, to.z)
	_make_ride_clip(model)
	for clip: String in [RIDE, "drive", "m_sit_chair_idle_neutral_01", "f_sit_chair_idle_neutral_01"]:
		_sitting[clip] = pose_of(clip, 0.0)["Bip01 Pelvis"].origin.y
	model.free()


## Where every bone is at one moment of a clip, in metres, in the space of the person.
static func pose_of(clip: String, time: float) -> Dictionary:
	var anim := _library.get_animation(clip)
	var turn := Quaternion.IDENTITY
	var at := Vector3(0, HIPS, 0)
	var found := {}
	for t in anim.get_track_count():
		var bone := anim.track_get_path(t).get_concatenated_subnames()
		if anim.track_get_type(t) == Animation.TYPE_ROTATION_3D:
			if bone == "":
				turn = anim.rotation_track_interpolate(t, time)
			else:
				found[bone] = anim.rotation_track_interpolate(t, time)
		elif bone == "":
			at = anim.position_track_interpolate(t, time)
	var root := Transform3D(Basis(turn).scaled(Vector3.ONE * 0.01), at)
	var all: Array[Transform3D] = []
	var out := {}
	for b: Array in _bones:
		var local: Transform3D = b[2]
		if found.has(b[0]):
			local.basis = Basis(found[b[0]] as Quaternion)
		all.append((root if b[1] < 0 else all[b[1]]) * local)
		out[b[0]] = all[-1]
	return out


## Find the moment a punch or kick lands, and turn the clip so that it lands straight ahead.
static func _study_strike(clip: String, limb: String) -> void:
	var length := _library.get_animation(clip).length
	var best := {"time": 0.0, "reach": 0.0, "height": 0.0, "limb": limb, "turn": 0.0}
	for i in int(length * 60.0):
		var pose := pose_of(clip, i / 60.0)
		var way := _at(clip, i / 60.0)
		var to: Vector3 = pose[limb].origin + way
		var flat := Vector2(to.x, to.z)
		if flat.length() > best.reach:
			best = {"time": i / 60.0, "reach": flat.length(), "height": to.y, "limb": limb, "turn": atan2(to.x, to.z)}
	strikes[clip] = best
	var turn := Basis(Vector3.UP, -best.turn)
	var anim := _library.get_animation(clip)
	for t in anim.get_track_count():
		if anim.track_get_path(t).get_concatenated_subnames() == "" and anim.track_get_type(t) == Animation.TYPE_ROTATION_3D:
			for k in anim.track_get_key_count(t):
				anim.track_set_key_value(t, k, turn.get_rotation_quaternion() * (anim.track_get_key_value(t, k) as Quaternion))
	var points: PackedVector3Array = _path[clip]
	for i in points.size():
		points[i] = turn * points[i]
	_path[clip] = points


## Take the way over the ground out of a clip: walking keeps only its average speed, other clips keep the whole path.
static func _split_path(clip: String, anim: Animation, track: int) -> void:
	var a := anim.position_track_interpolate(track, 0.0)
	var b := anim.position_track_interpolate(track, anim.length)
	var drift := Vector3(b.x - a.x, 0, b.z - a.z)
	var looped := anim.loop_mode == Animation.LOOP_LINEAR
	if looped:
		_pace[clip] = drift.length() / anim.length
	else:
		var way := PackedVector3Array()
		for i in int(anim.length * 30.0) + 2:
			var p := anim.position_track_interpolate(track, minf(i / 30.0, anim.length))
			way.append(Vector3(p.x - a.x, 0, p.z - a.z))
		_path[clip] = way
	for k in anim.track_get_key_count(track):
		var p: Vector3 = anim.track_get_key_value(track, k)
		if looped:
			p -= drift * anim.track_get_key_time(track, k) / anim.length + Vector3(a.x, 0, a.z)
		else:
			p = Vector3(0, p.y, 0)
		anim.track_set_key_value(track, k, p)


static func make(who: String) -> Person:
	var p := Person.new()
	if not _scenes.has(who):
		_scenes[who] = load("res://assets/people/%s.glb" % who)
	var model: Node3D = _scenes[who].instantiate()
	p.add_child(model)
	p.woman = who.contains("female")
	p.skeleton = model.find_children("*", "Skeleton3D", true, false)[0]
	model.position.y = (p.skeleton.get_parent() as Node3D).position.y - HIPS      # longer or shorter legs than the person in the clips
	for m: MeshInstance3D in model.find_children("*", "MeshInstance3D", true, false):
		p._meshes.append(m)
		if m.mesh.surface_get_material(0) is ShaderMaterial:
			continue                                              # every copy of a person shares one mesh
		for i in m.mesh.get_surface_count():
			m.mesh.surface_set_material(i, _material(who, m.mesh.surface_get_material(i).resource_name))
	p.player = AnimationPlayer.new()
	p.skeleton.get_parent().add_child(p.player)
	p.player.root_node = p.player.get_path_to(p.skeleton.get_parent()) if p.player.is_inside_tree() else NodePath("..")
	p.player.add_animation_library("", _library)
	p.poser = Poser.new()
	p.poser.person = p
	p.skeleton.add_child(p.poser)
	return p


## Skin and clothes, or hair, of one person.
static func _material(who: String, part: String) -> ShaderMaterial:
	if _cloth.is_empty():
		_cloth = JSON.parse_string(FileAccess.get_file_as_string("res://assets/people/cloth.json"))
	var path := "res://assets/people/%s_%s" % [who, part]
	if part == "hair":
		return Land.shader("hair", {"color_tex": load(path + ".webp")})
	return Land.shader("person", {"color_tex": load(path + ".webp"), "surface_tex": load(path + "_surface.webp"), "noise_tex": Land.noise, "dressed": 1.0 if part == "body" else 0.0,
		"woman": 1.0 if who.contains("female") else 0.0, "usual": Vector2(_cloth[who][0], _cloth[who][1])})


## Dye the clothes. The alpha of a colour is how much of it is used.
func dress(shirt: Color, lower: Color) -> void:
	for m in _meshes:
		m.set_instance_shader_parameter("shirt", shirt)
		m.set_instance_shader_parameter("lower", lower)


## People further away do without a shadow, which saves many draw calls.
func set_shadow(on: bool) -> void:
	for m in _meshes:
		m.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_ON if on else GeometryInstance3D.SHADOW_CASTING_SETTING_OFF


static func any(rng: RandomNumberGenerator) -> Person:
	var man := rng.randf() < 0.58
	var who: String = MEN[rng.randi() % MEN.size()] if man else WOMEN[rng.randi() % WOMEN.size()]
	var p := make(who)
	var shirt: Color = SHIRTS[rng.randi() % SHIRTS.size()] if man else BLOUSES[rng.randi() % BLOUSES.size()]
	var lower: Color = TROUSERS[rng.randi() % TROUSERS.size()]
	if who not in UNIFORMS:
		shirt.a = 0.92 if rng.randf() < 0.75 else 0.0             # some wear what the model came with
		lower.a = 0.85 if rng.randf() < 0.6 else 0.0
		p.dress(shirt, lower)
	return p


## Loops start at a random moment, so that a crowd does not move in step.
func play(clip: String, blend := BLEND, pace := 1.0, from := -1.0) -> void:
	if _clip != clip or from >= 0.0:
		var looped := _library.get_animation(clip).loop_mode == Animation.LOOP_LINEAR
		if _clip == clip:
			player.stop(true)
		_clip = clip
		player.play(clip, blend)
		_gone = maxf(from, 0.0)
		player.seek(from if from >= 0.0 else (randf() * _library.get_animation(clip).length if looped else 0.0))
	player.speed_scale = pace


## Change to another clip and place at once, but let the body go over smoothly. `on`: the vehicle this happens in.
func cut(clip: String, place: Transform3D, seconds := 0.3, pace := 1.0, from := 0.0, on: Node3D = null) -> void:
	poser.cut(seconds, on)
	transform = place
	play(clip, 0.0, pace, from)
	reset_physics_interpolation()


## How high the hips are at one moment of a clip.
static func hip_height(clip: String, time: float) -> float:
	var anim := _library.get_animation(clip)
	for t in anim.get_track_count():
		if anim.track_get_type(t) == Animation.TYPE_POSITION_3D:
			return anim.position_track_interpolate(t, time).y
	return HIPS


func playing() -> String:
	return _clip


## Seconds of a clip that is played once, at normal speed.
static func length(clip: String) -> float:
	return _library.get_animation(clip).length


## True when a clip that plays once has come to its end.
func finished() -> bool:
	return not player.is_playing() or player.current_animation_position >= _library.get_animation(_clip).length - 0.02


## How far a clip that plays once has moved over the ground since the last call, in the space of the parent.
func travelled() -> Vector3:
	if not _path.has(_clip):
		return Vector3.ZERO
	var now := player.current_animation_position if player.is_playing() else _library.get_animation(_clip).length
	var step := _at(_clip, now) - _at(_clip, _gone)
	_gone = now
	return Basis(Vector3.UP, rotation.y) * step * scale.x


static func _at(clip: String, time: float) -> Vector3:
	var way: PackedVector3Array = _path[clip]
	var i := clampf(time * 30.0, 0.0, way.size() - 1.001)
	return way[int(i)].lerp(way[int(i) + 1], i - floorf(i))


## Walk or run with feet that match the ground speed. The new gait starts on the same foot as the old one.
func move(metres_per_second: float, blend := BLEND) -> void:
	var gaits: Array = GAITS_WOMAN if woman else GAITS
	var best := 0
	for i in gaits.size():
		var off := absf(log(maxf(metres_per_second, 0.1) / float(_pace[gaits[i]])))
		if _clip == gaits[i]:
			off -= 0.12                                           # not back and forth between two gaits
		if i == 0 or off < absf(log(maxf(metres_per_second, 0.1) / float(_pace[gaits[best]]))) - (0.12 if _clip == gaits[best] else 0.0):
			best = i
	var clip: String = gaits[best]
	var from := -1.0
	if _clip != clip and _clip in gaits:
		from = player.current_animation_position / _library.get_animation(_clip).length * _library.get_animation(clip).length
	play(clip, blend, metres_per_second / float(_pace[clip]), from)


## Go limp. `skip` is a vehicle this body starts inside of.
func fall(velocity: Vector3, skip: CollisionObject3D = null) -> Ragdoll:
	if ragdoll:
		return ragdoll
	poser.let_go_all(99.0)
	poser.lean = Vector2.ZERO
	poser.look_at_point = Vector3.INF
	ragdoll = Ragdoll.drop(self, velocity, skip)
	poser.limp = ragdoll
	return ragdoll


## Where the hips are, also while the body is limp.
func hips() -> Vector3:
	if ragdoll:
		return ragdoll.hips().global_position
	return skeleton.global_transform * skeleton.get_bone_global_pose(0).origin


## Get up from the ground. The person is moved to where the body lies and turned to match it.
func rise(floor_y: float) -> void:
	if ragdoll == null:
		return
	var clip := "get_up_back" if ragdoll.on_back(self) else "get_up_front"
	var along := ragdoll.along()
	var at := ragdoll.hips().global_position
	ragdoll.queue_free()
	ragdoll = null
	poser.limp = null
	global_transform = Transform3D(Basis(Vector3.UP, atan2(along.x, along.z) - float(_lying[clip])), Vector3(at.x, floor_y, at.z))
	reset_physics_interpolation()
	play(clip, 0.0, 1.25, 0.0)
	poser.melt(0.55)


func idle() -> void:
	play("f_idle_neutral_01" if woman else "m_idle_neutral_01")


## Sit in or on a vehicle: at the wheel (seat 0), or behind as a passenger. Vehicles face -z and people +z.
func ride(car: Vehicle, place := 0) -> void:
	seat = place
	var size: float = car.spec.get("rider", 1.0)
	var clip := RIDE if car.spec.open else "drive"
	var hip := car.hips
	var back: float = car.spec.get("back", 0.0) - car.spec.get("lean", 0.0)
	if place > 0:
		clip = "f_sit_chair_idle_neutral_01" if woman else "m_sit_chair_idle_neutral_01"
		hip = car.spec.back_seat[place - 1]
		back = 0.1
	transform = seated(clip, hip, back, size)
	play(clip, 0.0)
	poser.let_go_all(99.0)
	poser.fists = 0.0
	if place == 0:
		hold_wheel(car)


## Where a person has to be so that the hips are at `hip`.
static func seated(clip: String, hip: Vector3, back: float, size: float) -> Transform3D:
	var pose := Basis(Vector3.RIGHT, back) * Basis(Vector3.UP, PI)
	var height: float = _sitting[clip]
	return Transform3D(pose.scaled(Vector3.ONE * size), hip - pose * Vector3(0, height * size, 0))


## Hands on the steering wheel or the handlebars, feet on the floor.
func hold_wheel(car: Vehicle, quick := 99.0) -> void:
	if car.steering:
		poser.fists = 0.55
		poser.reach(Poser.Limb.LEFT_HAND, Vector3(-car.rim * 0.98, 0.0, -car.rim * 0.15), car.steering, quick)
		poser.reach(Poser.Limb.RIGHT_HAND, Vector3(car.rim * 0.98, 0.0, -car.rim * 0.15), car.steering, quick)
		var far: float = car.spec.get("legs", 0.62 if car.type in ["bus", "lorry"] else 0.74)
		for side: float in [-1.0, 1.0]:
			poser.reach(Poser.Limb.LEFT_FOOT if side < 0.0 else Poser.Limb.RIGHT_FOOT, Vector3(car.hips.x + side * 0.12, car.floor_y + 0.10, car.hips.z - far), car, quick)
	elif car.spec.has("bars"):
		poser.fists = 0.8
		var bars: Vector3 = car.spec.bars
		poser.reach(Poser.Limb.LEFT_HAND, Vector3(-bars.x, bars.y, bars.z), car, quick)
		poser.reach(Poser.Limb.RIGHT_HAND, bars, car, quick)
		var pegs: Vector3 = car.spec.pegs
		poser.reach(Poser.Limb.LEFT_FOOT, Vector3(-pegs.x, pegs.y, pegs.z), car, quick)
		poser.reach(Poser.Limb.RIGHT_FOOT, pegs, car, quick)


func stand_up() -> void:
	seat = -1
	scale = Vector3.ONE
	poser.let_go_all()
	poser.fists = 0.0
	idle()


## The pose of a rider: the sitting clip with both arms turned towards the handlebars.
static func _make_ride_clip(person: Person) -> void:
	var clip := _library.get_animation("m_sit_chair_idle_neutral_01").duplicate(true) as Animation
	var sk := person.skeleton
	var pose: Array[Transform3D] = []                             # every bone in the space of the skeleton, at the start of the clip
	var turned := {}
	var to_bones := Basis.IDENTITY                                # from the person (facing +z) to the space the bones are stored in
	var n: Node3D = sk
	while n != person:
		to_bones = to_bones * n.basis.inverse()
		n = n.get_parent()
	for b in sk.get_bone_count():
		var local := sk.get_bone_rest(b)
		var track := _track_of(clip, sk.get_bone_name(b), Animation.TYPE_ROTATION_3D)
		if track >= 0:
			local.basis = Basis(clip.rotation_track_interpolate(track, 0.0))
		var up := sk.get_bone_parent(b)
		pose.append(local if up < 0 else pose[up] * local)
		for aim: Array in [["UpperArm", "Forearm", Vector3(0.16, -0.86, 0.46)], ["Forearm", "Hand", Vector3(0.0, -0.38, 0.92)]]:
			if not sk.get_bone_name(b).ends_with(aim[0]):
				continue
			var side := 1.0 if " L " in sk.get_bone_name(b).replace("_", " ") else -1.0
			for child in sk.get_bone_children(b):
				if not sk.get_bone_name(child).ends_with(aim[1]):
					continue
				var now := (pose[b].basis * sk.get_bone_rest(child).origin).normalized()
				var want: Vector3 = (to_bones * (aim[2] * Vector3(side, 1, 1))).normalized()
				pose[b].basis = Basis(Quaternion(now, want)) * pose[b].basis
				turned[b] = (pose[up].basis.inverse() * pose[b].basis).get_rotation_quaternion()
	for b: int in turned:
		var track := _track_of(clip, sk.get_bone_name(b), Animation.TYPE_ROTATION_3D)
		if track < 0:
			continue
		while clip.track_get_key_count(track) > 0:
			clip.track_remove_key(track, 0)
		clip.rotation_track_insert_key(track, 0.0, turned[b])
	_library.add_animation(RIDE, clip)


static func _track_of(clip: Animation, bone: String, kind: Animation.TrackType) -> int:
	for t in clip.get_track_count():
		if clip.track_get_type(t) == kind and clip.track_get_path(t).get_concatenated_subnames() == bone:
			return t
	return -1
