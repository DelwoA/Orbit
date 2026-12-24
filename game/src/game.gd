class_name Game
## State that many parts of the game read. main.gd keeps it up to date.

static var streamer: Streamer
static var atmosphere: Atmosphere
static var traffic: Traffic
static var crowd: Crowd
static var player: Player
static var sound: Sound
static var hud: Hud
static var rays: Rays
static var wetness := 0.0
static var darkness := 0.0
static var traffic_amount := 1.0                                  # set in the options menu


static func define_controls() -> void:
	var keys := {
		"forward": [KEY_W, KEY_UP], "back": [KEY_S, KEY_DOWN], "left": [KEY_A, KEY_LEFT], "right": [KEY_D, KEY_RIGHT],
		"run": [KEY_SHIFT], "jump": [KEY_SPACE], "use": [KEY_F, KEY_E], "horn": [KEY_H], "view": [KEY_C], "map": [KEY_M],
		"flip": [KEY_R], "pause": [KEY_ESCAPE], "weather": [KEY_T], "time": [KEY_Y], "photo": [KEY_P], "kick": [KEY_Q], "stroll": [KEY_ALT]}
	for name: String in keys:
		if InputMap.has_action(name):
			continue
		InputMap.add_action(name, 0.2)
		for k: Key in keys[name]:
			var e := InputEventKey.new()
			e.physical_keycode = k
			InputMap.action_add_event(name, e)
	for name: String in {"attack": MOUSE_BUTTON_LEFT, "block": MOUSE_BUTTON_RIGHT}:
		InputMap.add_action(name, 0.2)
		var e := InputEventMouseButton.new()
		e.button_index = MOUSE_BUTTON_LEFT if name == "attack" else MOUSE_BUTTON_RIGHT
		InputMap.action_add_event(name, e)
	var pads := {"attack": JOY_BUTTON_X, "kick": JOY_BUTTON_B, "block": JOY_BUTTON_LEFT_SHOULDER, "use": JOY_BUTTON_Y, "jump": JOY_BUTTON_A, "run": JOY_BUTTON_LEFT_STICK, "horn": JOY_BUTTON_DPAD_UP, "view": JOY_BUTTON_RIGHT_SHOULDER,
		"map": JOY_BUTTON_BACK, "pause": JOY_BUTTON_START, "flip": JOY_BUTTON_X}
	for name: String in pads:
		var e := InputEventJoypadButton.new()
		e.button_index = pads[name]
		InputMap.action_add_event(name, e)
	for spec: Array in [["left", JOY_AXIS_LEFT_X, -1.0], ["right", JOY_AXIS_LEFT_X, 1.0], ["forward", JOY_AXIS_LEFT_Y, -1.0], ["back", JOY_AXIS_LEFT_Y, 1.0]]:
		var e := InputEventJoypadMotion.new()
		e.axis = spec[1]
		e.axis_value = spec[2]
		InputMap.action_add_event(spec[0], e)
