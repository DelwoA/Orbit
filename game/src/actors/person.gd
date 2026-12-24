class_name Person
extends Node3D
## A dressed character that can play the shared movements.

const MEN := ["male_adult_01", "male_adult_02", "male_adult_04", "male_adult_08", "male_adult_11", "male_adult_14", "male_adult_16", "business_male_06"]
const WOMEN := ["female_adult_01", "female_adult_03", "female_adult_06", "female_adult_08", "female_adult_14", "female_adult_17"]
const CLIPS := ["m_walk_neutral_01", "m_walk_neutral_02", "m_walk_cool_01", "m_walk_stroll_01", "m_run_neutral", "m_run_fast_01", "f_walk_neutral_01", "f_walk_neutral_02",
	"f_walk_stroll_01", "f_run_neutral", "m_idle_neutral_01", "m_idle_neutral_04", "m_idle_look_around_01", "m_sit_chair_idle_neutral_01", "m_cell_phone_talk_01",
	"m_cell_phone_textmessage", "m_gestic_talk_neutral_01", "m_gestic_listen_neutral_01", "f_idle_neutral_01", "f_gestic_talk_neutral_01", "f_cell_phone_textmessage",
	"f_sit_chair_idle_neutral_01"]

static var _library: AnimationLibrary
static var _pace := {}                                            # metres per second each walking clip was recorded at
static var _scenes := {}

var player: AnimationPlayer
var skeleton: Skeleton3D
var woman := false
var _clip := ""


## Load the clips once and make them play on the spot; how fast they moved is kept in _pace.
static func prepare() -> void:
	_library = AnimationLibrary.new()
	for clip: String in CLIPS:
		var scene: Node = (load("res://assets/people/anim/%s.glb" % clip) as PackedScene).instantiate()
		var source := scene.find_children("*", "AnimationPlayer", true, false)[0] as AnimationPlayer
		var anim := source.get_animation(source.get_animation_list()[0]).duplicate(true) as Animation
		scene.free()
		anim.loop_mode = Animation.LOOP_LINEAR
		for t in range(anim.get_track_count() - 1, -1, -1):
			var path := anim.track_get_path(t)
			var bone := path.get_concatenated_subnames()
			var kind := anim.track_get_type(t)
			if bone == "" or kind == Animation.TYPE_SCALE_3D or (kind == Animation.TYPE_POSITION_3D and bone not in ["Bip01", "Bip01 Pelvis"]):
				anim.remove_track(t)
				continue
			anim.track_set_path(t, NodePath("Skeleton3D:" + bone))
			if kind == Animation.TYPE_POSITION_3D and bone == "Bip01":
				var keys := anim.track_get_key_count(t)
				var a: Vector3 = anim.track_get_key_value(t, 0)
				var b: Vector3 = anim.track_get_key_value(t, keys - 1)
				var drift := b - a
				drift.y = 0.0
				_pace[clip] = drift.length() / anim.length
				for k in keys:
					var p: Vector3 = anim.track_get_key_value(t, k)
					var u := anim.track_get_key_time(t, k) / anim.length
					p -= drift * u
					p.x -= a.x
					p.z -= a.z
					anim.track_set_key_value(t, k, p)
		_library.add_animation(clip, anim)


static func make(who: String) -> Person:
	var p := Person.new()
	if not _scenes.has(who):
		_scenes[who] = load("res://assets/people/%s.glb" % who)
	var model: Node3D = _scenes[who].instantiate()
	p.add_child(model)
	p.woman = who.begins_with("female")
	p.skeleton = model.find_children("*", "Skeleton3D", true, false)[0]
	for m: MeshInstance3D in model.find_children("*", "MeshInstance3D", true, false):
		for i in m.mesh.get_surface_count():
			var mat := m.mesh.surface_get_material(i) as BaseMaterial3D
			if mat == null:
				continue
			if mat.transparency == BaseMaterial3D.TRANSPARENCY_ALPHA:    # hair and lashes: cut out, so they sort and cast shadows properly
				mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA_SCISSOR
				mat.alpha_scissor_threshold = 0.35
				mat.cull_mode = BaseMaterial3D.CULL_DISABLED
			mat.metallic = 0.0
			mat.roughness = 0.62 if "head" in mat.resource_name else 0.82
			mat.metallic_specular = 0.35
	p.player = AnimationPlayer.new()
	p.skeleton.get_parent().add_child(p.player)
	p.player.root_node = p.player.get_path_to(p.skeleton.get_parent()) if p.player.is_inside_tree() else NodePath("..")
	p.player.add_animation_library("", _library)
	return p


static func any(rng: RandomNumberGenerator) -> Person:
	return make(MEN[rng.randi() % MEN.size()] if rng.randf() < 0.55 else WOMEN[rng.randi() % WOMEN.size()])


func play(clip: String, blend := 0.25, pace := 1.0) -> void:
	if _clip != clip:
		_clip = clip
		player.play(clip, blend)
		player.seek(randf() * _library.get_animation(clip).length)
	player.speed_scale = pace


## Walk or run with feet that match the ground speed.
func move(metres_per_second: float, blend := 0.25) -> void:
	var clip := "f_walk_neutral_01" if woman else "m_walk_neutral_01"
	if metres_per_second > 4.6 and not woman:
		clip = "m_run_fast_01"
	elif metres_per_second > 2.3:
		clip = "f_run_neutral" if woman else "m_run_neutral"
	play(clip, blend, metres_per_second / maxf(_pace.get(clip, 1.4), 0.4))


func idle() -> void:
	play("f_idle_neutral_01" if woman else "m_idle_neutral_01")


func sit() -> void:
	play("f_sit_chair_idle_neutral_01" if woman else "m_sit_chair_idle_neutral_01", 0.1)
