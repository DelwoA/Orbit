extends Node3D
## Measures the light of the sky for Atmosphere.SKY and checks that the table still matches.
## `-- --write` prints a new table: use it after a change to sky.gdshader.

const HEIGHTS := [-0.30, -0.17, -0.10, -0.05, 0.0, 0.05, 0.10, 0.20, 0.35, 0.55, 0.86]


func _ready() -> void:
	Land.noise = load("res://assets/noise.png")
	var a := Atmosphere.new()
	a.running = false
	add_child(a)
	add_child(Camera3D.new())
	var write := "--write" in OS.get_cmdline_user_args()
	var rows: Array[String] = []
	var worst := 0.0
	for up: float in HEIGHTS:
		var lo := 12.0
		var hi := 24.0
		for i in 30:
			var mid := (lo + hi) * 0.5
			if Atmosphere.sun_direction(mid).y > up: lo = mid
			else: hi = mid
		var cells: Array[String] = []
		for w in 3:
			a.hour = lo
			a.set_weather(w as Atmosphere.Weather, true)
			a._apply(true)
			for i in 26:                                              # the sky is filtered over several frames
				await get_tree().process_frame
			var im := RenderingServer.sky_bake_panorama(a.environment.sky.get_rid(), 1.0, true, Vector2i(8, 8))
			var c := Color(0, 0, 0)
			for x in 8:
				c += im.get_pixel(x, 0) / 8.0
			cells.append("Vector3(%.4f, %.4f, %.4f)" % [c.r, c.g, c.b])
			var kept := a.sky_colour()
			worst = maxf(worst, Vector3(kept.x - c.r, kept.y - c.g, kept.z - c.b).length() / maxf(0.02, Vector3(c.r, c.g, c.b).length()))
		rows.append("[%.2f, %s]" % [up, ", ".join(cells)])
	if write:
		print("PRINT const SKY := [" + ",\nPRINT \t".join(rows) + "]")
	else:
		print("%s the sky table is within %.0f %% of the sky" % ["ok  " if worst < 0.12 else "FAIL", worst * 100.0])
	get_tree().quit(0 if write or worst < 0.12 else 1)
