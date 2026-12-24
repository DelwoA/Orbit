class_name Menu
extends CanvasLayer
## Title screen while the map loads, and the pause menu with the options.

signal started
signal resumed
signal wants_map

const PREPARED := "user://prepared"
const SAVE := "user://options.cfg"
# Name, most pixels across, share of them that is really drawn (the rest is filled in by MetalFX), shadow size, reflections, light bounce, volumetric haze
const QUALITY := [["Fast", 1728, 0.55, 2048, false, false, false, false], ["Balanced", 2048, 0.60, 4096, true, false, true, true],
	["High", 2560, 0.60, 4096, true, false, true, true], ["Ultra", 3456, 0.70, 8192, true, true, true, true]]

var options := {"quality": 2, "volume": 0.8, "mouse": 1.0, "traffic": 1.0}
var _title := Control.new()
var _pause := Control.new()
var _bar: ColorRect
var _bar_back: ColorRect
var _note: Label
var _go: HBoxContainer
var _ready_to_start := false
var _begun := false
var _stage: Stage


func _ready() -> void:
	layer = 20
	process_mode = Node.PROCESS_MODE_ALWAYS
	var file := ConfigFile.new()
	if file.load(SAVE) == OK:
		for k: String in options:
			var v: Variant = file.get_value("options", k, options[k])
			if typeof(v) == typeof(options[k]):
				options[k] = v
		options.quality = clampi(options.quality, 0, QUALITY.size() - 1)
	_make_title()
	_make_pause()


func _make_title() -> void:
	_title.set_anchors_preset(Control.PRESET_FULL_RECT)
	add_child(_title)
	var back := ColorRect.new()
	back.color = Style.INK
	back.set_anchors_preset(Control.PRESET_FULL_RECT)
	back.name = "Back"
	_title.add_child(back)
	var name_ := Style.shadow(Style.label("Orbit", 168, true, Style.PAPER, 800))
	_title.add_child(name_)
	Hud._pin(name_, Vector2(0, 1), Rect2(76, -372, 900, 190))
	var line := Style.shadow(Style.label("Piliyandala, Mavittara, Kesbewa and Polgasowita, yours to walk and drive.", 25, false, Style.PAPER))
	_title.add_child(line)
	Hud._pin(line, Vector2(0, 1), Rect2(84, -186, 1000, 36))
	_bar_back = ColorRect.new()
	_bar_back.color = Color(Style.PAPER, 0.16)
	_title.add_child(_bar_back)
	Hud._pin(_bar_back, Vector2(0, 1), Rect2(84, -118, 420, 4))
	_bar = ColorRect.new()
	_bar.color = Style.PLATE
	_bar_back.add_child(_bar)
	_bar.size = Vector2(0, 4)
	_note = Style.label("Loading the map", 18, false, Style.FADED)
	_title.add_child(_note)
	Hud._pin(_note, Vector2(0, 1), Rect2(84, -104, 700, 28))
	_go = HBoxContainer.new()
	_go.add_theme_constant_override("separation", 12)
	_go.add_child(Style.key("Enter"))
	_go.add_child(Style.shadow(Style.label("Start", 23, false, Style.PAPER, 600)))
	_go.visible = false
	_title.add_child(_go)
	Hud._pin(_go, Vector2(0, 1), Rect2(84, -126, 400, 36))


func progress(share: float, text: String) -> void:
	_bar.size.x = 420.0 * clampf(share, 0.0, 1.0)
	_note.text = text + ("" if _prepared() else ". The first start prepares the graphics, which can take a few minutes.")
	if text != "":
		print("[%5.1f s] %s" % [Time.get_ticks_msec() / 1000.0, text])


## True when this version has loaded completely before. The system keeps the shaders it compiled then, so later starts are quick.
static func _prepared() -> bool:
	return FileAccess.file_exists(PREPARED) and FileAccess.get_file_as_string(PREPARED) == ProjectSettings.get_setting("application/config/version")


## The map is there: fade the cover away and show the place behind the title.
func ready_to_start() -> void:
	_ready_to_start = true
	var done := FileAccess.open(PREPARED, FileAccess.WRITE)
	if done:
		done.store_string(ProjectSettings.get_setting("application/config/version"))
	_bar_back.visible = false
	_note.visible = false
	_go.visible = true
	create_tween().tween_property(_title.get_node("Back"), "color:a", 0.0, 1.2)


func _input(event: InputEvent) -> void:
	if _ready_to_start and not _begun and ((event is InputEventKey and event.pressed and not event.echo) or (event is InputEventMouseButton and event.pressed) \
			or (event is InputEventJoypadButton and event.pressed)):
		_begun = true
		get_viewport().set_input_as_handled()
		var t := create_tween()
		t.tween_property(_title, "modulate:a", 0.0, 0.5)
		t.tween_callback(_title.hide)
		started.emit()
	elif _pause.visible and event.is_action_pressed("pause"):
		get_viewport().set_input_as_handled()
		_close()


func _make_pause() -> void:
	_pause.set_anchors_preset(Control.PRESET_FULL_RECT)
	_pause.visible = false
	add_child(_pause)
	var dim := ColorRect.new()
	dim.color = Color(Style.INK, 0.55)
	dim.set_anchors_preset(Control.PRESET_FULL_RECT)
	_pause.add_child(dim)
	var panel := Style.panel(8, Vector4(28, 24, 28, 26))
	_pause.add_child(panel)
	Hud._pin(panel, Vector2(0, 0.5), Rect2(76, 0, 460, 0))
	panel.grow_vertical = Control.GROW_DIRECTION_BOTH             # as tall as its rows, around the middle of the window
	var rows := VBoxContainer.new()
	rows.add_theme_constant_override("separation", 9)
	panel.add_child(rows)
	rows.add_child(Style.label("Paused", 46, true, Style.PAPER, 700))
	rows.add_child(Style.button("Resume", _close, true))
	rows.add_child(Style.button("Map and fast travel", func() -> void:
		_close()
		wants_map.emit()))
	_choice(rows, "Graphics", QUALITY.map(func(q: Array) -> String: return q[0]), func() -> int: return options.quality, func(i: int) -> void:
		options.quality = i
		apply())
	_choice(rows, "Weather", ["Clear", "Cloudy", "Monsoon"], func() -> int: return Game.atmosphere.weather, func(i: int) -> void:
		Game.atmosphere.set_weather(i as Atmosphere.Weather, true))
	_slide(rows, "Time of day", 0.0, 23.99, func() -> float: return Game.atmosphere.hour, func(v: float) -> void: Game.atmosphere.hour = v)
	_slide(rows, "Traffic", 0.0, 1.6, func() -> float: return options.traffic, func(v: float) -> void:
		options.traffic = v
		apply())
	_slide(rows, "Volume", 0.0, 1.0, func() -> float: return options.volume, func(v: float) -> void:
		options.volume = v
		apply())
	_slide(rows, "Mouse speed", 0.2, 3.0, func() -> float: return options.mouse, func(v: float) -> void:
		options.mouse = v
		apply())
	var help := Style.label("W A S D  move or drive      Shift  run      Alt  stroll\nSpace  jump, climb or handbrake      F  get in or out\nLeft click  punch      Q  kick      Right click  guard\nC  camera      M  map      H  horn\nR  turn a rolled vehicle over      P  photo", 16, false, Style.FADED)
	rows.add_child(help)
	rows.add_child(Style.button("Quit the game", func() -> void: get_tree().quit()))


var _refresh: Array[Callable] = []


func _choice(rows: VBoxContainer, title: String, names: Array, read: Callable, write: Callable) -> void:
	rows.add_child(Style.label(title, 16, false, Style.FADED))
	var line := HBoxContainer.new()
	line.add_theme_constant_override("separation", 6)
	rows.add_child(line)
	var buttons: Array[Button] = []
	var paint := func() -> void:
		for i in buttons.size():
			var on: bool = i == read.call()
			buttons[i].add_theme_stylebox_override("normal", Style.box(Style.PLATE if on else Color(Style.PAPER, 0.06), 5, Vector4(10, 7, 10, 7)))
			buttons[i].add_theme_color_override("font_color", Style.INK if on else Style.PAPER)
	for i in names.size():
		var b := Style.button(names[i], func() -> void:
			write.call(i)
			paint.call())
		b.alignment = HORIZONTAL_ALIGNMENT_CENTER
		b.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		buttons.append(b)
		line.add_child(b)
	_refresh.append(paint)


func _slide(rows: VBoxContainer, title: String, low: float, high: float, read: Callable, write: Callable) -> void:
	var line := HBoxContainer.new()
	var l := Style.label(title, 16, false, Style.FADED)
	l.custom_minimum_size.x = 120
	line.add_child(l)
	var s := HSlider.new()
	s.min_value = low
	s.max_value = high
	s.step = (high - low) / 200.0
	s.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	s.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	s.add_theme_stylebox_override("slider", Style.box(Color(Style.PAPER, 0.18), 2, Vector4(0, 2, 0, 2)))
	s.add_theme_stylebox_override("grabber_area", Style.box(Style.PLATE, 2, Vector4(0, 2, 0, 2)))
	s.add_theme_stylebox_override("grabber_area_highlight", Style.box(Style.PLATE, 2, Vector4(0, 2, 0, 2)))
	s.value_changed.connect(func(v: float) -> void: write.call(v))
	line.add_child(s)
	rows.add_child(line)
	_refresh.append(func() -> void: s.set_value_no_signal(read.call()))


func open() -> void:
	for f in _refresh:
		f.call()
	_pause.visible = true


func _close() -> void:
	_pause.visible = false
	_save()
	resumed.emit()


func _exit_tree() -> void:                                         # quitting, from the menu or with Cmd+Q
	_save()


func _save() -> void:
	var file := ConfigFile.new()
	for k: String in options:
		file.set_value("options", k, options[k])
	file.save(SAVE)


func apply(stage: Stage = null) -> void:
	_stage = stage if stage else _stage
	var q: Array = QUALITY[options.quality]
	_stage.widest = q[1]
	_stage.fit()
	_stage.scaling_3d_mode = Viewport.SCALING_3D_MODE_METALFX_TEMPORAL
	_stage.scaling_3d_scale = q[2]
	RenderingServer.directional_shadow_atlas_set_size(q[3], true)
	var e := Game.atmosphere.environment
	e.ssr_enabled = q[4] and not q[7]                             # traced light and reflections do the same work better
	e.ssil_enabled = q[5] and not q[7]
	e.volumetric_fog_enabled = q[6]
	Game.rays.turn(q[7])
	AudioServer.set_bus_volume_linear(0, options.volume)
	Game.player.look_speed = 0.0025 * options.mouse
	Game.traffic_amount = options.traffic
