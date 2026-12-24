extends Node
## Draws movement clips on a person, one row per clip, and saves the sheet as a picture:
##   godot --path game res://tests/clips.tscn -- <picture.png> <columns> <person> <clip>[:first:last] ...

const CELL := Vector2i(200, 250)


func _ready() -> void:
	var args := OS.get_cmdline_user_args()
	var columns := int(args[1])
	var view := SubViewport.new()
	view.size = CELL
	view.own_world_3d = true
	view.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	view.msaa_3d = Viewport.MSAA_4X
	add_child(view)
	var world := WorldEnvironment.new()
	world.environment = Environment.new()
	world.environment.background_mode = Environment.BG_COLOR
	world.environment.background_color = Color(0.62, 0.66, 0.7)
	world.environment.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	world.environment.ambient_light_color = Color.WHITE
	world.environment.ambient_light_energy = 0.5
	view.add_child(world)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 30, 0)
	sun.shadow_enabled = true
	view.add_child(sun)
	var floor_mesh := MeshInstance3D.new()
	var plane := PlaneMesh.new()
	plane.size = Vector2(30, 30)
	floor_mesh.mesh = plane
	view.add_child(floor_mesh)
	var eye := Camera3D.new()
	eye.fov = 32.0
	view.add_child(eye)
	Person.prepare()
	var person := Person.make(args[2])
	view.add_child(person)
	var sheet := Image.create(CELL.x * columns, CELL.y * (args.size() - 3), false, Image.FORMAT_RGB8)
	for row in args.size() - 3:
		var part := args[row + 3].split(":")
		var length := person.player.get_animation(part[0]).length
		var first := float(part[1]) if part.size() > 1 else 0.0
		var last := float(part[2]) if part.size() > 2 else length
		person.play(part[0], 0.0)
		for column in columns:
			person.player.seek(lerpf(first, last, column / float(columns - 1)), true)
			var hips := person.skeleton.global_transform * person.skeleton.get_bone_global_pose(person.skeleton.find_bone("Bip01 Pelvis")).origin
			var middle := Vector3(hips.x, 0.9, hips.z)
			eye.look_at_from_position(middle + Vector3(3.4, 0.35, 2.4), middle)
			for i in 3:
				await get_tree().process_frame
			await RenderingServer.frame_post_draw
			var shot := view.get_texture().get_image()
			shot.convert(Image.FORMAT_RGB8)
			sheet.blit_rect(shot, Rect2i(Vector2i.ZERO, CELL), Vector2i(column, row) * CELL)
	sheet.save_png(args[0])
	get_tree().quit()
