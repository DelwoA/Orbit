class_name StreetLamps
extends Node3D
## Real light from the closest street lamps. There are hundreds around, so a few lights move to wherever the player is.

const LIGHTS := 9
const REACH := 85.0

var _lights: Array[SpotLight3D] = []
var _spot: Array[Vector3] = []                                   # which lamp each light stands in for
var _wait := 0.0


## Newer lamps are white, older ones are the orange sodium kind.
static func color_of(p: Vector3) -> Color:
	return Color(0.93, 0.95, 1.0) if fposmod(p.x * 0.7331 + p.z * 0.3179, 1.0) < 0.55 else Color(1.0, 0.66, 0.30)


func _ready() -> void:
	for i in LIGHTS:
		var l := SpotLight3D.new()
		l.rotation.x = -PI / 2
		l.spot_range = 19.0
		l.spot_angle = 66.0
		l.spot_angle_attenuation = 0.9
		l.spot_attenuation = 0.9
		l.light_volumetric_fog_energy = 1.2
		l.light_specular = 0.6
		l.visible = false
		add_child(l)
		_lights.append(l)
		_spot.append(Vector3.INF)


func _process(dt: float) -> void:
	var on := smoothstep(0.25, 0.6, Game.darkness)
	_wait -= dt
	if on > 0.0 and _wait < 0.0:
		_wait = 0.3
		_choose()
	for i in LIGHTS:
		var l := _lights[i]
		l.visible = on > 0.0 and _spot[i].is_finite()
		if l.visible:
			l.light_energy = 9.0 * on * smoothstep(REACH, REACH * 0.6, _spot[i].distance_to(Game.streamer.focus))


func _choose() -> void:
	var eye := Game.streamer.focus
	var near: Array[Vector3] = []
	for c: Chunk in Game.streamer.chunks.values():
		if c.near_ready:
			for p in c.lamps:
				if p.distance_squared_to(eye) < REACH * REACH:
					near.append(p)
	near.sort_custom(func(a: Vector3, b: Vector3) -> bool: return a.distance_squared_to(eye) < b.distance_squared_to(eye))
	near.resize(mini(near.size(), LIGHTS))
	for i in LIGHTS:                                              # lights whose lamp is still close stay where they are
		var kept := near.find(_spot[i])
		if kept >= 0:
			near.remove_at(kept)
		else:
			_spot[i] = Vector3.INF
	for i in LIGHTS:
		if not _spot[i].is_finite() and not near.is_empty():
			_spot[i] = near.pop_front()
			_lights[i].global_position = _spot[i]
			_lights[i].light_color = color_of(_spot[i])
