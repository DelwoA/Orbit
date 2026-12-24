class_name Hud
extends CanvasLayer
## Everything shown while playing: small map, speed, street name, prompts.

const RADIUS := 118.0

var route := PackedVector3Array()
var goal := Vector3.INF
var _root := Control.new()
var _map := ColorRect.new()
var _over := Control.new()
var _shader: ShaderMaterial
var _speed: Label
var _car: Label
var _dash: Control
var _revs := 0.0
var _street: Label
var _area: Label
var _place: Label
var _clock: Label
var _prompt: HBoxContainer
var _prompt_text: Label
var _notice: Label
var _notice_left := 0.0
var _fade: ColorRect
var _fade_title: Label
var _fade_note: Label
var _slow := 0.0
var _reach := 170.0
var _place_at := {}                                                # 64 m square -> places
var _street_now := ""
var _fading: Tween
var _off_route := 0.0
var _health := 100.0
var _health_shown := 0.0                                           # how clearly the bar can be seen
var _hurt := TextureRect.new()


func _ready() -> void:
	layer = 5
	_root.set_anchors_preset(Control.PRESET_FULL_RECT)
	_root.mouse_filter = Control.MOUSE_FILTER_IGNORE
	add_child(_root)
	_shader = ShaderMaterial.new()
	_shader.shader = load("res://src/shaders/minimap.gdshader")
	_shader.set_shader_parameter("map_tex", load("res://world/map.jpg"))
	_shader.set_shader_parameter("origin", Land.ORIGIN)
	_shader.set_shader_parameter("extent", Land.SIZE)
	_map.material = _shader
	_map.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_root.add_child(_map)
	_pin(_map, Vector2(0, 1), Rect2(28, -28 - RADIUS * 2, RADIUS * 2, RADIUS * 2))
	_over.set_anchors_preset(Control.PRESET_FULL_RECT)
	_over.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_over.draw.connect(_draw_map_marks)
	_map.add_child(_over)
	var red := Gradient.new()                                     # the edges of the screen turn red after a blow
	red.colors = PackedColorArray([Color(0.5, 0.0, 0.0, 0.0), Color(0.5, 0.0, 0.0, 0.0), Color(0.45, 0.01, 0.0, 0.75)])
	red.offsets = PackedFloat32Array([0.0, 0.55, 1.0])
	var picture := GradientTexture2D.new()
	picture.gradient = red
	picture.fill = GradientTexture2D.FILL_RADIAL
	picture.fill_from = Vector2(0.5, 0.5)
	picture.fill_to = Vector2(1.0, 1.0)
	_hurt.texture = picture
	_hurt.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
	_hurt.stretch_mode = TextureRect.STRETCH_SCALE
	_hurt.set_anchors_preset(Control.PRESET_FULL_RECT)
	_hurt.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_hurt.modulate.a = 0.0
	_root.add_child(_hurt)

	var names := VBoxContainer.new()
	names.add_theme_constant_override("separation", -2)
	names.alignment = BoxContainer.ALIGNMENT_END
	names.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_root.add_child(names)
	_pin(names, Vector2(0, 1), Rect2(28 + RADIUS * 2 + 18, -148, 560, 118))
	_place = Style.shadow(Style.label("", 17, false, Style.PLATE, 600))
	_street = Style.shadow(Style.label("", 30, true, Style.PAPER, 600))
	_area = Style.shadow(Style.label("", 17, false, Style.FADED))
	for l: Label in [_place, _street, _area]:
		names.add_child(l)

	_clock = Style.shadow(Style.label("", 22, true, Style.PAPER, 500))
	_clock.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
	_root.add_child(_clock)
	_pin(_clock, Vector2(1, 0), Rect2(-328, 22, 300, 32))

	_dash = Control.new()
	_dash.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_dash.draw.connect(_draw_dash)
	_root.add_child(_dash)
	_pin(_dash, Vector2(1, 1), Rect2(-268, -138, 240, 110))
	_speed = Style.shadow(Style.label("0", 76, true, Style.PAPER, 700))
	_speed.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
	_dash.add_child(_speed)
	_speed.position = Vector2(0, -8)
	_speed.size = Vector2(178, 80)
	var unit := Style.shadow(Style.label("km/h", 19, false, Style.FADED))
	unit.position = Vector2(188, 45)
	_dash.add_child(unit)
	_car = Style.shadow(Style.label("", 17, false, Style.FADED))
	_car.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
	_car.position = Vector2(0, 84)
	_car.size = Vector2(240, 24)
	_dash.add_child(_car)

	_prompt = HBoxContainer.new()
	_prompt.alignment = BoxContainer.ALIGNMENT_CENTER
	_prompt.add_theme_constant_override("separation", 10)
	_prompt.add_child(Style.key("F"))
	_prompt_text = Style.shadow(Style.label("", 21, false, Style.PAPER, 600))
	_prompt.add_child(_prompt_text)
	_root.add_child(_prompt)
	_pin(_prompt, Vector2(0.5, 1), Rect2(-300, -96, 600, 36))
	_notice = Style.shadow(Style.label("", 21, false, Style.PAPER, 500))
	_notice.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	_root.add_child(_notice)
	_pin(_notice, Vector2(0.5, 0), Rect2(-450, 64, 900, 64))

	_fade = ColorRect.new()
	_fade.color = Style.INK
	_fade.set_anchors_preset(Control.PRESET_FULL_RECT)
	_fade.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_fade.modulate.a = 0.0
	add_child(_fade)
	_fade_title = Style.label("", 64, true, Style.PAPER, 700)
	_fade_title.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	_fade.add_child(_fade_title)
	_pin(_fade_title, Vector2(0.5, 0.5), Rect2(-600, -60, 1200, 76))
	_fade_note = Style.label("", 20, false, Style.FADED)
	_fade_note.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	_fade.add_child(_fade_note)
	_pin(_fade_note, Vector2(0.5, 0.5), Rect2(-600, 24, 1200, 32))
	for p: Dictionary in Land.info.places:
		var key := Vector2i(floori(p.x / 64.0), floori(p.z / 64.0))
		if not _place_at.has(key):
			_place_at[key] = []
		_place_at[key].append(p)


## Fix a control to a corner or edge: anchor from 0 to 1, rectangle measured from there.
static func _pin(c: Control, anchor: Vector2, r: Rect2) -> void:
	c.anchor_left = anchor.x
	c.anchor_right = anchor.x
	c.anchor_top = anchor.y
	c.anchor_bottom = anchor.y
	c.offset_left = r.position.x
	c.offset_top = r.position.y
	c.offset_right = r.end.x
	c.offset_bottom = r.end.y


func show_play(on: bool) -> void:
	_root.visible = on


func say(text: String, seconds := 4.0) -> void:
	_notice.text = text
	_notice_left = seconds


## Cover the screen while the map loads somewhere else.
func cover(title: String, note: String) -> void:
	_fade_title.text = title
	_fade_note.text = note
	_fade_to(1.0, 0.25)
	await _fading.finished


func uncover() -> void:
	_fade_to(0.0, 0.7)


## Only one fade at a time, or an old one would take the cover away while the next place loads. It goes on while the game is paused.
func _fade_to(alpha: float, seconds: float) -> void:
	if _fading:
		_fading.kill()
	_fading = create_tween().set_pause_mode(Tween.TWEEN_PAUSE_PROCESS)
	_fading.tween_property(_fade, "modulate:a", alpha, seconds)


func set_goal(p: Vector3) -> void:
	goal = p
	route = Roads.route(Game.player.global_position, p) if p.is_finite() else PackedVector3Array()
	if p.is_finite() and route.is_empty():
		say("No road leads there from here.")
		goal = Vector3.INF


func _process(dt: float) -> void:
	var player := Game.player
	if player == null:
		return
	var here := player.global_position
	var fast := absf(player.car.speed) if player.car else 0.0
	_reach = lerpf(_reach, 150.0 + fast * 7.0, 1.0 - exp(-1.5 * dt))
	_shader.set_shader_parameter("middle", Vector2(here.x, here.z))
	_shader.set_shader_parameter("turn", player.yaw)
	_shader.set_shader_parameter("reach", _reach)
	_shader.set_shader_parameter("dim", Game.darkness * 0.6)
	_over.queue_redraw()
	_dash.visible = player.car != null
	if player.car:
		_speed.text = str(roundi(absf(player.car.speed) * 3.6))
		_car.text = player.car.spec.name
		_revs = player.car.revs
		_dash.queue_redraw()
	_prompt.visible = not player.locked and (player.target != null or (player.car != null and fast < 1.5 and player._idle > 3.0))
	if player.target:
		_prompt_text.text = "Get into the %s" % String(player.target.spec.name).to_lower() if not player.target.spec.name in ["Micra", "Tucson", "Sportage", "C-HR", "Mazda 3", "Corolla DX", "Corolla KE80", "Pulsar motorbike"] \
				else "Take the %s" % player.target.spec.name
	elif player.car:
		_prompt_text.text = "Get out"
	_health = lerpf(_health, player.fighter.health, 1.0 - exp(-8.0 * dt))
	_health_shown = move_toward(_health_shown, 1.0 if player.fighter.health < 99.5 or player.fighter.alert > 0.0 else 0.0, dt * 2.0)
	_hurt.modulate.a = maxf(player.hurt * 0.8, clampf(1.0 - _health / 35.0, 0.0, 0.7))
	_notice_left -= dt
	_notice.modulate.a = clampf(_notice_left, 0.0, 1.0)
	_slow -= dt
	if _slow < 0.0:
		_slow = 0.3
		_look_around(here)
	_follow_route(here, dt)


func _look_around(here: Vector3) -> void:
	var minutes := int(Game.atmosphere.hour * 60.0)
	var h := (minutes / 60) % 24
	_clock.text = "%d:%02d %s" % [(h + 11) % 12 + 1, minutes % 60, "am" if h < 12 else "pm"]
	var road := Roads.nearest(here, 40.0)
	var street := Roads.street_name(road.edge) if not road.is_empty() else ""
	if street != "" and street != _street_now:
		_street_now = street
		_street.modulate.a = 0.0
		create_tween().tween_property(_street, "modulate:a", 1.0, 0.4)
	elif road.is_empty():
		_street_now = ""
	_street.text = _street_now
	var town := ""
	var least := INF
	for l: Dictionary in Land.info.landmarks:
		if l.group == "road":
			continue
		var d := Vector2(l.x - here.x, l.z - here.z).length()
		if d < least:
			least = d
			town = l.name
	_area.text = ("Near %s" if least > 250.0 else "%s") % town
	var best := 34.0
	_place.text = ""
	var mid := Vector2i(floori(here.x / 64.0), floori(here.z / 64.0))
	for x in range(mid.x - 1, mid.x + 2):
		for z in range(mid.y - 1, mid.y + 2):
			for p: Dictionary in _place_at.get(Vector2i(x, z), []):
				var d := Vector2(p.x - here.x, p.z - here.z).length()
				if d < best:
					best = d
					_place.text = p.name


func _follow_route(here: Vector3, dt: float) -> void:
	if not goal.is_finite():
		return
	if Vector2(goal.x - here.x, goal.z - here.z).length() < 22.0:
		say("You have arrived.")
		set_goal(Vector3.INF)
		return
	var best := INF
	var at := 0
	for i in mini(route.size() - 1, 60):
		var q := Geometry3D.get_closest_point_to_segment(here, route[i], route[i + 1])
		var d := here.distance_to(q)
		if d < best:
			best = d
			at = i
	if best < 25.0:
		_off_route = 0.0
		if at > 0:
			route = route.slice(at)
	else:
		_off_route += dt
		if _off_route > 2.5:
			_off_route = 0.0
			set_goal(goal)


func _draw_dash() -> void:
	var w := 240.0
	_dash.draw_rect(Rect2(0, 78, w, 4), Color(Style.PAPER, 0.18))
	_dash.draw_rect(Rect2(0, 78, w * _revs, 4), Style.PLATE)


func _to_map(p: Vector3, here: Vector3, turn: float) -> Vector2:
	var d := Vector2(p.x - here.x, p.z - here.z).rotated(turn)
	return Vector2(RADIUS, RADIUS) + d / _reach * RADIUS


func _draw_map_marks() -> void:
	var player := Game.player
	var here := player.global_position
	var turn := player.yaw
	var middle := Vector2(RADIUS, RADIUS)
	var rim := RADIUS * 0.94
	if route.size() > 1:
		var circle := PackedVector2Array()
		for i in 40:
			circle.append(middle + Vector2.from_angle(TAU * i / 40.0) * rim)
		var line := PackedVector2Array()
		for i in mini(route.size(), 160):
			line.append(_to_map(route[i], here, turn))
		line[0] = middle
		for piece in Geometry2D.intersect_polyline_with_polygon(line, circle):
			if piece.size() > 1:
				_over.draw_polyline(piece, Color(Style.INK, 0.8), 8.0, true)
				_over.draw_polyline(piece, Style.PLATE, 5.0, true)
	if goal.is_finite():
		var g := _to_map(goal, here, turn)
		g = middle + (g - middle).limit_length(rim)
		_over.draw_circle(g, 8.0, Style.INK, true, -1.0, true)
		_over.draw_circle(g, 5.5, Style.PLATE, true, -1.0, true)
	if _health_shown > 0.0:                                       # strength left, as a ring around the map from the bottom upwards on the left
		var full := PI * 0.9
		var low := PI * 0.55
		_over.draw_arc(middle, RADIUS + 7.0, low, low + full, 48, Color(Style.INK, 0.65 * _health_shown), 9.0, true)
		_over.draw_arc(middle, RADIUS + 7.0, low, low + full * clampf(_health / 100.0, 0.001, 1.0), 48, Color(Style.PAPER.lerp(Color(0.86, 0.12, 0.08), clampf(1.4 - _health / 50.0, 0.0, 1.0)), _health_shown), 5.0, true)
	var north := middle + Vector2(0, -1).rotated(turn) * (RADIUS - 11.0)
	_over.draw_circle(north, 11.0, Style.INK, true, -1.0, true)
	_over.draw_string(Style.font(true, 700), north + Vector2(-5, 6), "N", HORIZONTAL_ALIGNMENT_LEFT, -1, 17, Style.PAPER)
	var facing := player.car.global_rotation.y if player.car else player.body.global_rotation.y + PI
	var a := turn - facing
	var arrow := PackedVector2Array([Vector2(0, -12), Vector2(8, 9), Vector2(0, 4.5), Vector2(-8, 9)])
	var outline := PackedVector2Array([Vector2(0, -16), Vector2(11.5, 13), Vector2(0, 8), Vector2(-11.5, 13)])
	var t := Transform2D(a, middle)
	_over.draw_colored_polygon(t * outline, Style.INK)
	_over.draw_colored_polygon(t * arrow, Style.PLATE if player.car else Style.PAPER)
