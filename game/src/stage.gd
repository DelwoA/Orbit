class_name Stage
extends SubViewport
## The surface the 3D world is drawn on. It is kept separate from the window so that a very large screen
## does not multiply the work: the picture is drawn at a sensible size and stretched, while the interface stays sharp.

var widest := 2560                                               # most pixels across, set by the graphics option
var _shown := TextureRect.new()


func _init() -> void:
	name = "Stage"
	audio_listener_enable_3d = true
	render_target_update_mode = SubViewport.UPDATE_ALWAYS
	positional_shadow_atlas_size = 2048
	use_debanding = true
	gui_disable_input = true
	handle_input_locally = false


func _ready() -> void:
	var layer := CanvasLayer.new()
	layer.layer = -10
	_shown.texture = get_texture()
	_shown.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
	_shown.stretch_mode = TextureRect.STRETCH_SCALE
	_shown.texture_filter = CanvasItem.TEXTURE_FILTER_LINEAR
	_shown.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_shown.set_anchors_preset(Control.PRESET_FULL_RECT)
	layer.add_child(_shown)
	get_parent().add_child.call_deferred(layer)
	get_window().size_changed.connect(fit)
	fit()


func fit() -> void:
	var window := Vector2(get_window().size)
	if window.x < 16.0 or window.y < 16.0:                         # minimised
		return
	var share := minf(1.0, widest / window.x)
	size = Vector2i((window * share).round())
