class_name Style
## Colours, type and small building blocks of the interface.

const INK := Color(0.055, 0.075, 0.070)
const PLATE := Color(0.985, 0.745, 0.075)                         # the yellow of Sri Lankan rear number plates
const PAPER := Color(0.955, 0.945, 0.905)
const FADED := Color(0.955, 0.945, 0.905, 0.62)
const LINE := Color(0.955, 0.945, 0.905, 0.14)

static var _fonts := {}


static func font(display := false, weight := 500) -> Font:
	var key := "%s%d" % [display, weight]
	if not _fonts.has(key):
		var f := FontVariation.new()
		f.base_font = load("res://assets/fonts/%s" % ("StickNoBills_wght.ttf" if display else "Yaldevi_wght.ttf"))
		f.variation_opentype = {TextServerManager.get_primary_interface().name_to_tag("wght"): weight}
		f.fallbacks = [load("res://assets/fonts/NotoSansSinhala_wdth_wght.ttf")]
		_fonts[key] = f
	return _fonts[key]


static func label(text: String, size: int, display := false, color := PAPER, weight := 500) -> Label:
	var l := Label.new()
	l.text = text
	l.add_theme_font_override("font", font(display, weight))
	l.add_theme_font_size_override("font_size", size)
	l.add_theme_color_override("font_color", color)
	l.mouse_filter = Control.MOUSE_FILTER_IGNORE
	return l


static func shadow(l: Label) -> Label:
	l.add_theme_color_override("font_shadow_color", Color(0, 0, 0, 0.55))
	l.add_theme_constant_override("shadow_offset_x", 0)
	l.add_theme_constant_override("shadow_offset_y", 1)
	l.add_theme_constant_override("shadow_outline_size", 6)
	return l


static func box(color: Color, radius := 6, pad := Vector4(14, 10, 14, 10), border := Color.TRANSPARENT) -> StyleBoxFlat:
	var s := StyleBoxFlat.new()
	s.bg_color = color
	s.set_corner_radius_all(radius)
	s.content_margin_left = pad.x
	s.content_margin_top = pad.y
	s.content_margin_right = pad.z
	s.content_margin_bottom = pad.w
	if border.a > 0.0:
		s.border_color = border
		s.set_border_width_all(1)
	return s


static func panel(radius := 8, pad := Vector4(20, 18, 20, 18)) -> PanelContainer:
	var p := PanelContainer.new()
	p.add_theme_stylebox_override("panel", box(Color(INK, 0.90), radius, pad, LINE))
	return p


## The key to press, drawn like a small number plate.
static func key(text: String) -> PanelContainer:
	var p := PanelContainer.new()
	p.add_theme_stylebox_override("panel", box(PLATE, 4, Vector4(9, 1, 9, 1)))
	p.add_child(label(text, 19, true, INK, 700))
	p.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	return p


static func button(text: String, action: Callable, strong := false) -> Button:
	var b := Button.new()
	b.text = text
	b.add_theme_font_override("font", font(false, 600))
	b.add_theme_font_size_override("font_size", 18)
	b.alignment = HORIZONTAL_ALIGNMENT_LEFT
	var pad := Vector4(14, 9, 14, 9)
	b.add_theme_stylebox_override("normal", box(PLATE if strong else Color(PAPER, 0.06), 5, pad))
	b.add_theme_stylebox_override("hover", box(PLATE.lightened(0.15) if strong else Color(PAPER, 0.15), 5, pad))
	b.add_theme_stylebox_override("pressed", box(PLATE.darkened(0.12) if strong else Color(PAPER, 0.22), 5, pad))
	b.add_theme_stylebox_override("focus", box(Color.TRANSPARENT, 5, pad, PLATE))
	for state: String in ["font_color", "font_hover_color", "font_pressed_color", "font_focus_color", "font_hover_pressed_color"]:
		b.add_theme_color_override(state, INK if strong else PAPER)
	b.pressed.connect(action)
	return b
