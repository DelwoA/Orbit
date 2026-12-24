class_name TowerClock
extends Node3D
## The four faces of the clock tower. They show the time of the game and light up at night.

const RADIUS := 0.80

var _hours: Array[Node3D] = []
var _minutes: Array[Node3D] = []
var _face := StandardMaterial3D.new()
var _last_hour := -1


func _init() -> void:
	var picture := load("res://assets/clock_face.png")
	_face.albedo_texture = picture
	_face.roughness = 0.5
	_face.emission_enabled = true
	_face.emission_texture = picture
	_face.emission_energy_multiplier = 0.0
	var black := StandardMaterial3D.new()
	black.albedo_color = Color(0.02, 0.02, 0.02)
	var disc := _disc()
	for k in 4:
		var side := Node3D.new()
		side.transform = Transform3D(Basis(Vector3.UP, k * PI / 2)) * Transform3D(Basis.IDENTITY, Vector3(0, Landmarks.CLOCK_HEIGHT, 1.985))
		add_child(side)
		var m := MeshInstance3D.new()
		m.mesh = disc
		m.material_override = _face
		m.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		side.add_child(m)
		_hours.append(_hand(side, 0.50, 0.075, 0.02, black))
		_minutes.append(_hand(side, 0.74, 0.045, 0.035, black))


static func _disc() -> ArrayMesh:
	var tool := SurfaceTool.new()
	tool.begin(Mesh.PRIMITIVE_TRIANGLES)
	tool.set_normal(Vector3(0, 0, 1))
	for k in 28:
		for a: float in [-1.0, TAU * (k + 1) / 28.0, TAU * k / 28.0]:
			var p := Vector2.ZERO if a < 0.0 else Vector2(cos(a), sin(a))
			tool.set_uv(Vector2(0.5 + p.x * 0.5, 0.5 - p.y * 0.5))
			tool.add_vertex(Vector3(p.x, p.y, 0) * RADIUS)
	return tool.commit()


static func _hand(side: Node3D, length: float, width: float, z: float, material: Material) -> Node3D:
	var pivot := Node3D.new()
	pivot.position.z = z
	var m := MeshInstance3D.new()
	var box := BoxMesh.new()
	box.size = Vector3(width, length + 0.14, 0.012)
	m.mesh = box
	m.material_override = material
	m.position.y = length * 0.5 - 0.07
	pivot.add_child(m)
	side.add_child(pivot)
	return pivot


func _process(_dt: float) -> void:
	var hour := Game.atmosphere.hour
	for h in _hours:
		h.rotation.z = -hour / 12.0 * TAU
	for m in _minutes:
		m.rotation.z = -fmod(hour, 1.0) * TAU
	_face.emission_energy_multiplier = Game.darkness * 0.55
	if int(hour) != _last_hour:
		if _last_hour >= 0 and Game.sound:
			Game.sound.chime(global_position + Vector3(0, 19, 0), (int(hour) + 11) % 12 + 1)
		_last_hour = int(hour)
