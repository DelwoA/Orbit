extends Node3D
## Draws every vehicle with its driver: from outside, with the door open, and as the driver sees it.
##   godot --path game res://tests/cabins.tscn -- <picture.png> [types...]
const CELL := Vector2i(480, 300)


func _ready() -> void:
	var args := OS.get_cmdline_user_args()
	var types: Array = args.slice(1) if args.size() > 1 else Garage.TYPES.keys()
	var view := SubViewport.new()
	view.size = CELL
	view.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	view.world_3d = get_world_3d()
	view.msaa_3d = Viewport.MSAA_4X
	add_child(view)
	var world := WorldEnvironment.new()
	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	env.sky = Sky.new()
	env.sky.sky_material = ProceduralSkyMaterial.new()
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.tonemap_mode = Environment.TONE_MAPPER_AGX
	world.environment = env
	add_child(world)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-48, 35, 0)
	sun.shadow_enabled = true
	add_child(sun)
	var ground := MeshInstance3D.new()
	ground.mesh = PlaneMesh.new()
	(ground.mesh as PlaneMesh).size = Vector2(60, 60)
	add_child(ground)
	var eye := Camera3D.new()
	eye.near = 0.04
	view.add_child(eye)
	Person.prepare()
	var rng := RandomNumberGenerator.new()
	var sheet := Image.create(CELL.x * 4, CELL.y * types.size(), false, Image.FORMAT_RGB8)
	for row in types.size():
		rng.seed = 3 + row
		var car := Vehicle.make(types[row], rng)
		car.freeze = true
		add_child(car)
		var p := Person.make(Person.MEN[row % Person.MEN.size()])
		car.add_child(p)
		p.ride(car)
		car.set_process(false)
		for column in 4:
			var h := car.hips
			if column == 2 and car.door_node:
				car.door_node.basis = Basis(Vector3.UP, 1.12)
			var spots: Array = [[h + Vector3(2.6, 0.7, -2.6), h + Vector3(0, 0.3, -0.2), 38.0], [h + Vector3(2.7, 0.45, 0.2), h + Vector3(0, 0.25, -0.3), 40.0],
					[h + Vector3(2.0, 0.8, 1.5), h + Vector3(0, 0.15, -0.25), 48.0], [h + Vector3(0, 0.72, -0.08), h + Vector3(0, 0.42, -1.0), 82.0]]
			eye.fov = spots[column][2]
			eye.look_at_from_position(spots[column][0], spots[column][1])
			if column == 3:
				p.visible = true
			for i in 4:
				await get_tree().process_frame
			await RenderingServer.frame_post_draw
			var shot := view.get_texture().get_image()
			shot.convert(Image.FORMAT_RGB8)
			sheet.blit_rect(shot, Rect2i(Vector2i.ZERO, CELL), Vector2i(column, row) * CELL)
		car.free()
	sheet.save_png(args[0])
	get_tree().quit()
