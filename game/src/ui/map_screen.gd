class_name MapScreen
extends CanvasLayer
## The full map: drag to move, scroll to zoom, search 2,288 real places, click to travel or set a route.

signal travel(where: Vector3, title: String, heading: float)
signal closed

var _root := Control.new()
var _view := Control.new()
var _texture: Texture2D
var _middle := Vector2.ZERO                                       # world metres at the middle of the view
var _scale := 0.35                                                # pixels per metre
var _drag := false
var _moved := 0.0
var _pick := Vector3.INF
var _pick_name := ""
var _pick_heading := NAN
var _card: PanelContainer
var _card_title: Label
var _card_note: Label
var _search: LineEdit
var _list: VBoxContainer
var _title: Label


func _ready() -> void:
	layer = 10
	process_mode = Node.PROCESS_MODE_ALWAYS
	visible = false
	_texture = load("res://world/map.jpg")
	_root.set_anchors_preset(Control.PRESET_FULL_RECT)
	add_child(_root)
	var back := ColorRect.new()
	back.color = Color(0.10, 0.13, 0.12)
	back.set_anchors_preset(Control.PRESET_FULL_RECT)
	_root.add_child(back)
	_view.set_anchors_preset(Control.PRESET_FULL_RECT)
	_view.clip_contents = true
	_view.draw.connect(_draw)
	_view.gui_input.connect(_on_input)
	_root.add_child(_view)

	var side := Style.panel(8, Vector4(18, 16, 18, 16))
	_root.add_child(side)
	side.anchor_bottom = 1.0
	side.offset_left = 24
	side.offset_top = 24
	side.offset_right = 384
	side.offset_bottom = -24
	var column := VBoxContainer.new()
	column.add_theme_constant_override("separation", 12)
	side.add_child(column)
	_title = Style.label("Where to?", 36, true, Style.PAPER, 700)
	column.add_child(_title)
	_search = LineEdit.new()
	_search.placeholder_text = "Search shops, temples, streets"
	_search.add_theme_font_override("font", Style.font(false, 500))
	_search.add_theme_font_size_override("font_size", 19)
	_search.add_theme_color_override("font_color", Style.PAPER)
	_search.add_theme_color_override("font_placeholder_color", Color(Style.PAPER, 0.5))
	_search.add_theme_stylebox_override("normal", Style.box(Color(Style.PAPER, 0.08), 5, Vector4(12, 9, 12, 9), Style.LINE))
	_search.add_theme_stylebox_override("focus", Style.box(Color.TRANSPARENT, 5, Vector4(12, 9, 12, 9), Style.PLATE))
	_search.clear_button_enabled = true
	_search.text_changed.connect(_fill)
	column.add_child(_search)
	var scroll := ScrollContainer.new()
	scroll.size_flags_vertical = Control.SIZE_EXPAND_FILL
	scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
	column.add_child(scroll)
	_list = VBoxContainer.new()
	_list.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_list.add_theme_constant_override("separation", 4)
	scroll.add_child(_list)
	column.add_child(Style.label("© OpenStreetMap contributors, Overture Maps", 13, false, Color(Style.PAPER, 0.5)))

	_card = Style.panel(8, Vector4(18, 14, 18, 16))
	_card.visible = false
	_root.add_child(_card)
	var rows := VBoxContainer.new()
	rows.add_theme_constant_override("separation", 8)
	_card.add_child(rows)
	_card_title = Style.label("", 26, true, Style.PAPER, 600)
	_card_title.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_card_title.custom_minimum_size.x = 280
	_card_note = Style.label("", 16, false, Style.FADED)
	rows.add_child(_card_title)
	rows.add_child(_card_note)
	rows.add_child(Style.button("Travel here now", func() -> void: _go(), true))
	rows.add_child(Style.button("Show the way by road", func() -> void: _route()))
	_fill("")


func open() -> void:
	visible = true
	var p := Game.player.global_position
	_middle = Vector2(p.x + 180.0 / _scale * 0.9, p.z)
	_card.visible = false
	_pick = Vector3.INF
	_view.queue_redraw()


func close() -> void:
	visible = false
	_search.release_focus()
	closed.emit()


func _unhandled_input(event: InputEvent) -> void:
	if visible and (event.is_action_pressed("map") or event.is_action_pressed("pause")):
		get_viewport().set_input_as_handled()
		close()


func _process(dt: float) -> void:
	if not visible:
		return
	if not _search.has_focus():
		var stick := Input.get_vector("left", "right", "forward", "back")
		if stick.length() > 0.1:
			_middle += stick * dt * 700.0 / _scale
			_view.queue_redraw()
	if Input.is_action_just_pressed("ui_cancel") and _search.has_focus():
		_search.release_focus()


func _fill(text: String) -> void:
	for c in _list.get_children():
		c.queue_free()
	var words := text.strip_edges().to_lower()
	if words.is_empty():
		for l: Dictionary in Land.info.landmarks:
			_row(l.name, "", Vector3(l.x, l.y, l.z), l.heading)
		return
	var found: Array[Array] = []
	for l: Dictionary in Land.info.landmarks:
		_match(found, words, l.name, "", Vector3(l.x, 0, l.z), 0.0)
	for t: Dictionary in Land.info.temples:
		_match(found, words, t.name, "temple", Vector3(t.x, 0, t.z), 1.0)
	for p: Dictionary in Land.info.places:
		_match(found, words, p.name, String(p.kind).replace("_", " "), Vector3(p.x, 0, p.z), 2.0)
	var seen := {}
	for e in Roads.length.size():
		var n := Roads.street_name(e)
		if n != "" and not seen.has(n):
			seen[n] = true
			_match(found, words, n, "street", Roads.along(e * 2, Roads.length[e] * 0.5)[0], 1.5)
	found.sort_custom(func(a: Array, b: Array) -> bool: return a[0] < b[0])
	for f in found.slice(0, 40):
		_row(f[1], f[2], f[3], NAN)
	if found.is_empty():
		var none := Style.label("Nothing by that name here. Try part of the name, or a street.", 17, false, Style.FADED)
		none.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		_list.add_child(none)


static func _match(found: Array[Array], words: String, name: String, kind: String, at: Vector3, order: float) -> void:
	var where := name.to_lower().find(words)
	if where < 0 and kind.find(words) < 0:
		return
	found.append([order + (0.0 if where == 0 else 3.0) + (4.0 if where < 0 else 0.0), name, kind, at])


func _row(name: String, note: String, at: Vector3, heading: float) -> void:
	var b := Style.button(name if note == "" else "%s\n%s" % [name, note], func() -> void: _choose(at, name, note, heading))
	b.text_overrun_behavior = TextServer.OVERRUN_TRIM_ELLIPSIS
	b.clip_text = true
	b.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_list.add_child(b)


func _choose(at: Vector3, name: String, note: String, heading: float) -> void:
	_scale = maxf(_scale, 0.7)
	_middle = Vector2(at.x + 180.0 / _scale, at.z)
	_show_card(at, name, note, heading)


func _show_card(at: Vector3, name: String, note: String, heading: float) -> void:
	_pick = at
	_pick_name = name
	_pick_heading = heading
	_card_title.text = name
	var away := Vector2(at.x - Game.player.global_position.x, at.z - Game.player.global_position.z).length()
	_card_note.text = (note + ", " if note != "" else "") + ("%d m away" % roundi(away) if away < 1000.0 else "%.1f km away" % (away / 1000.0))
	_card.visible = true
	_card.reset_size()
	_view.queue_redraw()


func _go() -> void:
	close()
	travel.emit(_pick, _pick_name, _pick_heading)


func _route() -> void:
	close()
	Game.hud.set_goal(_pick)


func _to_screen(p: Vector2) -> Vector2:
	return (p - _middle) * _scale + _view.size * 0.5


func _on_input(event: InputEvent) -> void:
	if event is InputEventMouseButton:
		var b := event as InputEventMouseButton
		if b.button_index == MOUSE_BUTTON_LEFT:
			_drag = b.pressed
			if b.pressed:
				_moved = 0.0
				_search.release_focus()
			elif _moved < 6.0:
				_click(b.position)
		elif b.pressed and b.button_index in [MOUSE_BUTTON_WHEEL_UP, MOUSE_BUTTON_WHEEL_DOWN]:
			_zoom(1.13 if b.button_index == MOUSE_BUTTON_WHEEL_UP else 1.0 / 1.13, b.position)
	elif event is InputEventMouseMotion and _drag:
		_moved += event.relative.length()
		_middle = (_middle - event.relative / _scale).clamp(Land.ORIGIN, Land.ORIGIN + Land.SIZE)
		_view.queue_redraw()
	elif event is InputEventMagnifyGesture:
		_zoom(event.factor, event.position)
	elif event is InputEventPanGesture:
		_middle += event.delta * 18.0 / _scale
		_view.queue_redraw()


func _zoom(by: float, at: Vector2) -> void:
	var world := (at - _view.size * 0.5) / _scale + _middle
	_scale = clampf(_scale * by, 0.12, 4.0)
	_middle = world - (at - _view.size * 0.5) / _scale
	_view.queue_redraw()


func _click(at: Vector2) -> void:
	for l: Dictionary in Land.info.landmarks:
		if _to_screen(Vector2(l.x, l.z)).distance_to(at) < 14.0:
			_show_card(Vector3(l.x, l.y, l.z), l.name, "", l.heading)
			return
	var w := (at - _view.size * 0.5) / _scale + _middle
	if not Rect2(Land.ORIGIN, Land.SIZE).has_point(w):
		_card.visible = false
		_pick = Vector3.INF
		_view.queue_redraw()
		return
	var p := Vector3(w.x, Land.rough_height(w.x, w.y), w.y)
	var road := Roads.nearest(p, 60.0)
	var street := Roads.street_name(road.edge) if not road.is_empty() else ""
	_show_card(p, street if street != "" else "This spot", "", NAN)


func _draw() -> void:
	_view.draw_texture_rect(_texture, Rect2(_to_screen(Land.ORIGIN), Land.SIZE * _scale), false)
	var route := Game.hud.route
	if route.size() > 1:
		var line := PackedVector2Array()
		for p in route:
			line.append(_to_screen(Vector2(p.x, p.z)))
		_view.draw_polyline(line, Color(Style.INK, 0.85), 9.0, true)
		_view.draw_polyline(line, Style.PLATE, 5.0, true)
	var small := Style.font(false, 600)
	if _scale > 1.1:
		var area := Rect2(Vector2.ZERO, _view.size)
		var shown := 0
		var taken: Array[Rect2] = []
		for p: Dictionary in Land.info.places:
			var at := _to_screen(Vector2(p.x, p.z))
			if not area.has_point(at) or shown > 90:
				continue
			_view.draw_circle(at, 3.0, Style.INK, true, -1.0, true)
			var size := small.get_string_size(p.name, HORIZONTAL_ALIGNMENT_LEFT, -1, 14)
			var r := Rect2(at + Vector2(7, -10), size)
			if taken.any(func(q: Rect2) -> bool: return q.intersects(r)):
				continue
			taken.append(r)
			shown += 1
			_view.draw_string_outline(small, at + Vector2(7, 5), p.name, HORIZONTAL_ALIGNMENT_LEFT, -1, 14, 5, Color(Style.PAPER, 0.85))
			_view.draw_string(small, at + Vector2(7, 5), p.name, HORIZONTAL_ALIGNMENT_LEFT, -1, 14, Style.INK)
	var big := Style.font(true, 700)
	for l: Dictionary in Land.info.landmarks:
		var at := _to_screen(Vector2(l.x, l.z))
		_view.draw_circle(at, 8.0, Style.INK, true, -1.0, true)
		_view.draw_circle(at, 5.0, Style.PLATE if l.group == "town" else Style.PAPER, true, -1.0, true)
		if _scale > 0.2 or l.group == "town":
			var size := 21 if l.group == "town" else 17
			_view.draw_string_outline(big, at + Vector2(13, 6), l.name, HORIZONTAL_ALIGNMENT_LEFT, -1, size, 7, Color(Style.PAPER, 0.9))
			_view.draw_string(big, at + Vector2(13, 6), l.name, HORIZONTAL_ALIGNMENT_LEFT, -1, size, Style.INK)
	var here := _to_screen(Vector2(Game.player.global_position.x, Game.player.global_position.z))
	_view.draw_circle(here, 11.0, Style.PAPER, true, -1.0, true)
	_view.draw_circle(here, 7.5, Color(0.12, 0.36, 0.80), true, -1.0, true)
	if _pick.is_finite():
		var at := _to_screen(Vector2(_pick.x, _pick.z))
		_view.draw_line(at, at + Vector2(0, -22), Style.INK, 3.0, true)
		_view.draw_circle(at + Vector2(0, -26), 9.0, Style.INK, true, -1.0, true)
		_view.draw_circle(at + Vector2(0, -26), 6.0, Style.PLATE, true, -1.0, true)
		var spot := at + Vector2(24, -40)
		_card.position = spot.clamp(Vector2(400, 24), _view.size - _card.size - Vector2(24, 24))
