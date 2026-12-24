class_name Sound
extends Node
## Engine, tyres, horns, steps, and the voices of the place around the player.

const LOOPS := ["tuk", "bike", "car", "diesel", "skid", "wind", "rain", "day", "night"]
# How loud each engine is at full throttle. The sound files are as loud as they can be, so without this one car alone fills the whole range.
const ENGINE := {"tuk": 0.46, "bike": 0.34, "car": 0.22, "diesel": 0.30}

var _streams: Dictionary[String, AudioStream] = {}
var _engine: AudioStreamPlayer
var _skid: AudioStreamPlayer
var _wind: AudioStreamPlayer
var _rain: AudioStreamPlayer
var _day: AudioStreamPlayer
var _night: AudioStreamPlayer
var _horn: AudioStreamPlayer
var _near: Array[AudioStreamPlayer3D] = []                        # engines of the closest traffic
var _once: Array[AudioStreamPlayer3D] = []
var _tune: AudioStreamPlayer3D
var _thunder := 0.0


func _ready() -> void:
	for name: String in ["tuk", "bike", "car", "diesel", "horn_car", "horn_tuk", "horn_bus", "skid", "wind", "rain", "thunder", "step_0", "step_1", "step_2", "step_3",
			"door", "latch", "starter", "whoosh", "punch_0", "punch_1", "punch_2", "punch_3", "block",
			"hurt_m_0", "hurt_m_1", "hurt_m_2", "hurt_m_3", "hurt_m_4", "hurt_f_0", "hurt_f_1", "hurt_f_2", "shout_m_0", "shout_m_1", "shout_m_2", "shout_f_0", "thump", "chime", "day", "night", "bread_tune"]:
		var s := load("res://assets/sounds/%s.wav" % name) as AudioStreamWAV
		if name in LOOPS:
			s.loop_mode = AudioStreamWAV.LOOP_FORWARD
			s.loop_begin = 0
			s.loop_end = int(s.get_length() * s.mix_rate)
		_streams[name] = s
	if AudioServer.get_bus_effect_count(0) == 0:                  # the bus outlives the scene
		var low := AudioEffectHighPassFilter.new()                # rumble nobody hears, but that uses up the loudness
		low.cutoff_hz = 45.0
		AudioServer.add_bus_effect(0, low)
		var top := AudioEffectHardLimiter.new()                   # thunder, a horn and an engine at once must not crackle
		top.ceiling_db = -1.0
		AudioServer.add_bus_effect(0, top)
	_engine = _flat("car", -80.0)
	_skid = _flat("skid", -80.0)
	_wind = _flat("wind", -80.0)
	_rain = _flat("rain", -80.0)
	_day = _flat("day", -80.0)
	_night = _flat("night", -80.0)
	_horn = _flat("horn_car", -4.0, false)
	for i in 6:
		_near.append(_spatial(9.0, 90.0))
	for i in 10:
		_once.append(_spatial(7.0, 120.0))
	_tune = _spatial(10.0, 110.0)
	_tune.stream = _streams["bread_tune"]


func _flat(name: String, db: float, play := true) -> AudioStreamPlayer:
	var p := AudioStreamPlayer.new()
	p.stream = _streams[name]
	p.volume_db = db
	add_child(p)
	if play:
		p.play()
	return p


func _spatial(unit: float, reach: float) -> AudioStreamPlayer3D:
	var p := AudioStreamPlayer3D.new()
	p.unit_size = unit
	p.max_distance = reach
	p.attenuation_filter_cutoff_hz = 9000.0
	add_child(p)
	return p


func _process(dt: float) -> void:
	var player := Game.player
	if player == null:
		return
	var car := player.car
	if car:
		var want := _streams[car.spec.sound]
		if _engine.stream != want:
			_engine.stream = want
			_engine.play()
		_engine.pitch_scale = lerpf(0.42, 1.9, car.revs)
		_fade(_engine, engine_level(car.spec.sound, car.throttle, car.revs), dt)
		var slip := 0.0
		for w in car.wheels:
			slip = maxf(slip, w.slip)
		_fade(_skid, slip * 0.6 * lerpf(1.0, 0.25, Game.wetness), dt)
		_fade(_wind, clampf(absf(car.speed) / 38.0, 0.0, 1.0) ** 1.5 * 0.7, dt)
		if car.horn and not _horn.playing:
			_horn.stream = _streams[_horn_of(car)]
			_horn.play()
	else:
		_fade(_engine, 0.0, dt)
		_fade(_skid, 0.0, dt)
		_fade(_wind, 0.05, dt)
	var inside := 0.45 if car and not car.spec.open else 1.0
	_fade(_day, (1.0 - Game.darkness) * (1.0 - Game.atmosphere.rain * 0.8) * 0.55 * inside, dt)
	_fade(_night, Game.darkness * (1.0 - Game.atmosphere.rain * 0.6) * 0.6 * inside, dt)
	_fade(_rain, Game.atmosphere.rain * 0.6 * lerpf(1.0, 1.3, 1.0 - inside), dt)
	_traffic(player)
	if Game.atmosphere.lightning > 0.95 and _thunder <= 0.0:
		_thunder = randf_range(0.8, 3.0)
	if _thunder > 0.0:
		_thunder -= dt
		if _thunder <= 0.0:
			play_at("thunder", player.global_position + Vector3(randf_range(-20, 20), 10, randf_range(-20, 20)), 4.0)


func _fade(p: AudioStreamPlayer, level: float, dt: float) -> void:
	p.volume_linear = lerpf(p.volume_linear, clampf(level, 0.0, 1.2), 1.0 - exp(-7.0 * dt))


static func engine_level(kind: String, throttle: float, revs: float) -> float:
	return ENGINE[kind] * (0.36 + 0.42 * absf(throttle) + 0.22 * revs)


static func _horn_of(car: Vehicle) -> String:
	return "horn_bus" if car.type in ["bus", "lorry"] else ("horn_tuk" if car.type in ["tuktuk", "pulsar"] else "horn_car")


## Give the six closest running engines a voice.
func _traffic(player: Player) -> void:
	var here := player.global_position
	var close: Array[Vehicle] = []
	for r in Game.traffic.rides:
		if r.car.global_position.distance_squared_to(here) < 8100.0:
			close.append(r.car)
	close.sort_custom(func(a: Vehicle, b: Vehicle) -> bool: return a.global_position.distance_squared_to(here) < b.global_position.distance_squared_to(here))
	for i in _near.size():
		var p := _near[i]
		if i >= close.size():
			p.stop()
			continue
		var s := _streams[close[i].spec.sound]
		if p.stream != s or not p.playing:
			p.stream = s
			p.play(randf() * s.get_length())
		p.global_position = close[i].global_position + Vector3.UP
		p.pitch_scale = lerpf(0.45, 1.6, close[i].revs) * (1.0 + 0.04 * (i - 3))
		p.volume_linear = engine_level(close[i].spec.sound, 0.3, close[i].revs)
	var bread := Game.traffic.bread_van
	if is_instance_valid(bread):
		_tune.global_position = bread.global_position + Vector3.UP * 2.0
		if not _tune.playing and bread.global_position.distance_to(here) < 120.0:
			_tune.play()
	elif _tune.playing:
		_tune.stop()


func play_at(name: String, p: Vector3, db := 0.0, pitch := 1.0) -> void:
	for o in _once:
		if not o.playing:
			o.stream = _streams[name]
			o.global_position = p
			o.volume_db = db
			o.pitch_scale = pitch
			o.play()
			return


func beep(car: Vehicle) -> void:
	play_at(_horn_of(car), car.global_position + Vector3.UP, -8.0, randf_range(0.94, 1.06))


func footstep(p: Vector3, pace: float) -> void:
	play_at("step_%d" % (randi() % 4), p, lerpf(-22.0, -12.0, clampf(pace / 6.0, 0.0, 1.0)), randf_range(0.85, 1.15))


## The tower strikes the hour.
func chime(p: Vector3, times: int) -> void:
	for i in times:
		play_at("chime", p, 6.0)
		await get_tree().create_timer(1.9).timeout


func door(p: Vector3) -> void:
	play_at("door", p, -8.0)


## The handle of a door, before it opens.
func latch(p: Vector3) -> void:
	play_at("latch", p, -10.0, randf_range(0.95, 1.05))


func starter(car: Vehicle) -> void:
	play_at("starter", car.global_position + Vector3.UP, -10.0, 1.25 if car.spec.sound in ["tuk", "bike"] else (0.8 if car.spec.sound == "diesel" else 1.0))


func whoosh(p: Vector3) -> void:
	play_at("whoosh", p + Vector3(0, 1.4, 0), -14.0, randf_range(0.85, 1.2))


func punch(p: Vector3, strength: float, blocked: bool) -> void:
	play_at("block" if blocked else "punch_%d" % (randi() % 4), p, lerpf(-9.0, 0.0, strength), randf_range(0.9, 1.1))


## Somebody is in pain.
func groan(who: Person) -> void:
	play_at("hurt_f_%d" % (randi() % 3) if who.woman else "hurt_m_%d" % (randi() % 5), who.global_position + Vector3(0, 1.6, 0), -7.0, _voice(who))


## Somebody shouts in anger or fear.
func shout(who: Person) -> void:
	play_at("shout_f_0" if who.woman else "shout_m_%d" % (randi() % 3), who.global_position + Vector3(0, 1.6, 0), -5.0, _voice(who))


## Everybody keeps their own voice.
static func _voice(who: Person) -> float:
	return 0.84 + 0.05 * (who.get_instance_id() / 7 % 6)


func thump(p: Vector3, strength: float) -> void:
	play_at("thump", p, lerpf(-16.0, 0.0, strength), randf_range(0.85, 1.1))
