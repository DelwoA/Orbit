class_name Chunk
extends Node3D
## One 256 m square of the map. `build_far` and `build_near` run on worker threads; the results are attached on the main thread.

const CELL := 64.0

var at: Vector2i
var origin: Vector3
var data: BinFile
var near_ready := false
var busy := false
var fronts := PackedFloat32Array()                               # shop fronts in world space, see Buildings.fronts
var lamps := PackedVector3Array()                                # street lamps, in world space
var height := PackedFloat32Array()
var grass_material: ShaderMaterial

var rays: RaySquare                                              # what the ray tracer needs, kept only until it is copied
var _far_buildings: MeshInstance3D
var _far_trees: Array[MultiMeshInstance3D] = []
var _ground: MeshInstance3D
var _near: Node3D
var water := PackedFloat32Array()                                # empty when the chunk has none
var _pending: Node3D
var _full_ctrl: Texture2D
var _small_ctrl: Texture2D


static func make(c: Vector2i) -> Chunk:
	var out := Chunk.new()
	out.at = c
	out.origin = Vector3(c.x * Land.CHUNK, 0, c.y * Land.CHUNK)
	out.position = out.origin
	return out


static func _instance(mesh: Mesh, shadows: bool) -> MeshInstance3D:
	var m := MeshInstance3D.new()
	m.mesh = mesh
	m.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_ON if shadows else GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	return m


# ---- worker thread ----

## Ground, water, roads, plain buildings and flat trees. Returns false when the file cannot be read.
func build_far() -> bool:
	data = BinFile.open("res://world/chunks/%d_%d.bin" % [at.x, at.y])
	if data == null:
		push_error("Missing map chunk %s" % at)
		return false
	height = data.floats("height")
	var control := Image.new()
	if control.load_webp_from_buffer(data.bytes("ctrl")) != OK:
		push_error("Damaged ground map in chunk %s" % at)
		return false
	control.convert(Image.FORMAT_RGB8)
	control.shrink_x2()
	control.shrink_x2()
	control.generate_mipmaps()
	_small_ctrl = ImageTexture.create_from_image(control)
	var material := Land.ground.duplicate() as ShaderMaterial
	material.set_shader_parameter("height_tex", ImageTexture.create_from_image(Image.create_from_data(65, 65, false, Image.FORMAT_RF, height.to_byte_array())))
	material.set_shader_parameter("ctrl_tex", _small_ctrl)
	material.set_shader_parameter("soil_tex", ImageTexture.create_from_image(Image.create_from_data(64, 64, false, Image.FORMAT_RGB8, data.bytes("soil"))))
	_ground = _instance(Land.grid, false)
	_ground.material_override = material
	add_child(_ground)

	if data.has("water"):
		water = data.floats("water")
		_add_water()
	rays = RaySquare.new()
	var ground_colours := _ground_colours(control)
	_strips("line", Land.paint, 0.0)
	_strips("deck", null, 0.0)
	_strips("body", null, 1.0)

	var b := data.floats("bld")
	var marks := data.floats("marks")
	if not b.is_empty() or not marks.is_empty():
		var pen := Pen.new()
		var maker := Buildings.new()
		var rects := data.floats("rects")
		for i in range(0, b.size(), 19):
			maker.build_far(pen, b, i, rects, origin)
		var special := Landmarks.new()
		special.solid = pen
		special.build(marks, origin)
		rays.add_pen(pen)
		_far_buildings = _instance(pen.to_mesh(Land.building), false)
		add_child(_far_buildings)

	rays.add_walls(data.floats("walls"), origin)
	for c in Flora.crowns(_trees(marks), origin):
		rays.add_crown(c[0], c[1], c[2])
	rays.finish(height, ground_colours)

	var far: Dictionary = Flora.place(_trees(marks), origin).far
	for model: int in far:
		var m := MultiMeshInstance3D.new()
		m.multimesh = Flora.multimesh(Flora.far_mesh[model], far[model])
		m.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		_far_trees.append(m)
		add_child(m)
	return true


## The usual colour of the ground on every square of 4 m, for light that bounces off it.
func _ground_colours(control: Image) -> PackedFloat32Array:
	var small := control.duplicate() as Image
	small.clear_mipmaps()
	small.resize(64, 64, Image.INTERPOLATE_BILINEAR)
	var soil := data.bytes("soil")
	var out := PackedFloat32Array()
	out.resize(64 * 64)
	for z in 64:
		for x in 64:
			var c := small.get_pixel(x, z)
			var road := clampf((c.r * 255.0 - 128.0) * 4.0 / 127.0 + 0.5, 0.0, 1.0)
			var yard := clampf((c.b * 255.0 - 128.0) * 4.0 / 127.0 + 0.5, 0.0, 1.0)
			var bare := soil[(z * 64 + x) * 3 + 2] / 255.0
			var open := Color(0.085, 0.115, 0.035).lerp(Color(0.20, 0.115, 0.06), bare)
			out[z * 64 + x] = RaySquare.packed(open.lerp(Color(0.17, 0.155, 0.135), yard).lerp(Color(0.075, 0.073, 0.070), road))
	return out


## Vertices x, y, z, u, v with their own index list: road paint and the expressway.
func _strips(name: String, material: Material, kind: float) -> void:
	if not data.has(name + "_v"):
		return
	var raw := data.floats(name + "_v")
	var index := data.ints(name + "_i")
	if index.is_empty():
		return
	var count := raw.size() / 5
	var v := PackedVector3Array(); v.resize(count)
	var uv := PackedVector2Array(); uv.resize(count)
	for i in count:
		v[i] = Vector3(raw[i * 5] - origin.x, raw[i * 5 + 1], raw[i * 5 + 2] - origin.z)
		if material == Land.paint:                                # lines painted on the ground follow the drawn triangles exactly
			var y := ground_height(raw[i * 5], raw[i * 5 + 2])
			if absf(y - v[i].y) < 0.4:
				v[i].y = y + 0.015
		uv[i] = Vector2(raw[i * 5 + 3], raw[i * 5 + 4])
	var n := PackedVector3Array(); n.resize(count)
	for i in range(0, index.size(), 3):
		var a := v[index[i]]
		var face := (v[index[i + 2]] - a).cross(v[index[i + 1]] - a)
		for k in 3:
			n[index[i + k]] += face
	for i in count:
		n[i] = n[i].normalized() if n[i].length_squared() > 1e-12 else Vector3.UP
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = v
	arrays[Mesh.ARRAY_NORMAL] = n
	arrays[Mesh.ARRAY_TEX_UV] = uv
	arrays[Mesh.ARRAY_INDEX] = index
	if material == null:                                         # the expressway uses the building textures: concrete
		var code := PackedVector2Array(); code.resize(count)
		code.fill(Vector2(Buildings.GREY if kind > 0.5 else Buildings.DIRTY, 0.6 if kind > 0.5 else 0.9))
		var col := PackedColorArray(); col.resize(count)
		col.fill(Color(0.72, 0.71, 0.68, 0.7) if kind > 0.5 else Color(0.36, 0.36, 0.37, 0.1))
		arrays[Mesh.ARRAY_TEX_UV2] = code
		arrays[Mesh.ARRAY_COLOR] = col
		material = Land.building
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	mesh.surface_set_material(0, material)
	add_child(_instance(mesh, kind > 0.5))


func _add_water() -> void:
	var v := PackedVector3Array()
	var step := 4.0
	for z in 64:
		for x in 64:
			var h := _water_in(x, z)
			if h < -900.0:
				continue
			var x0 := x * step
			var z0 := z * step
			v.append_array(PackedVector3Array([Vector3(x0, h, z0), Vector3(x0 + step, h, z0), Vector3(x0, h, z0 + step),
				Vector3(x0 + step, h, z0), Vector3(x0 + step, h, z0 + step), Vector3(x0, h, z0 + step)]))
	if v.is_empty():
		return
	var n := PackedVector3Array(); n.resize(v.size())
	n.fill(Vector3.UP)
	var a := []
	a.resize(Mesh.ARRAY_MAX)
	a[Mesh.ARRAY_VERTEX] = v
	a[Mesh.ARRAY_NORMAL] = n
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, a)
	mesh.surface_set_material(0, Land.water)
	add_child(_instance(mesh, false))


## Everything with detail or collision.
func build_near() -> void:
	var root := Node3D.new()
	var control := Image.new()
	control.load_webp_from_buffer(data.bytes("ctrl"))
	control.convert(Image.FORMAT_RGB8)
	control.generate_mipmaps()
	_full_ctrl = ImageTexture.create_from_image(control)
	grass_material = Land.grass.duplicate()
	grass_material.set_shader_parameter("height_tex", _ground.material_override.get_shader_parameter("height_tex"))
	grass_material.set_shader_parameter("soil_tex", _ground.material_override.get_shader_parameter("soil_tex"))
	grass_material.set_shader_parameter("ctrl_tex", _full_ctrl)
	grass_material.set_shader_parameter("chunk_origin", Vector2(origin.x, origin.z))

	var solid: Array[Pen] = []
	var glass: Array[Pen] = []
	var signs := Pen.new()
	for i in 16:
		solid.append(Pen.new())
		glass.append(Pen.new())
	var hard := PackedVector3Array()

	var b := data.floats("bld")
	var rects := data.floats("rects")
	var ids := data.ints("signs")
	var maker := Buildings.new()
	maker.signs = signs
	maker.land = ground_height
	for i in range(0, b.size(), 19):
		var cell := _cell(b[i] - origin.x, b[i + 2] - origin.z)
		maker.solid = solid[cell]
		maker.glass = glass[cell]
		maker.build(b, i, rects, ids, origin)
	hard.append_array(maker.hard)
	fronts = maker.fronts

	var street := Street.new()
	street.wires = Pen.new()
	street.signs = signs
	for spec: Array in [["walls", 9, street.wall], ["gates", 7, street.gate], ["poles", 7, street.pole], ["stops", 4, street.stop], ["boards", 10, street.board], ["lights", 7, street.light]]:
		var rows := data.floats(spec[0])
		for i in range(0, rows.size(), spec[1]):
			street.solid = solid[_cell(rows[i] - origin.x, rows[i + 2] - origin.z)]
			(spec[2] as Callable).call(rows, i, origin)
	var wires := data.floats("wires")
	for i in range(0, wires.size(), 9):
		street.wire(wires, i, origin)
	hard.append_array(street.hard)

	var special := Landmarks.new()
	special.solid = Pen.new()
	special.build(data.floats("marks"), origin)
	hard.append_array(special.hard)
	if not special.solid.is_empty():
		root.add_child(_instance(special.solid.to_mesh(Land.building), true))
	if special.has_tower:
		var clock := TowerClock.new()
		clock.transform = special.tower
		root.add_child(clock)

	street.lamps.append_array(special.lamps)
	if not street.lamps.is_empty():
		var rows := PackedFloat32Array()
		for p in street.lamps:
			lamps.append(p + origin)
			var c := StreetLamps.color_of(p + origin)
			rows.append_array(PackedFloat32Array([1, 0, 0, p.x, 0, 1, 0, p.y, 0, 0, 1, p.z, c.r, c.g, c.b, 1]))
		var glow := MultiMeshInstance3D.new()
		glow.multimesh = Flora.multimesh(Land.lamp_glow, rows)
		glow.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		root.add_child(glow)

	for i in 16:
		if not solid[i].is_empty():
			root.add_child(_instance(solid[i].to_mesh(Land.building), true))
		if not glass[i].is_empty():
			root.add_child(_instance(glass[i].to_mesh(Land.glass), false))
	if not signs.is_empty():
		root.add_child(_instance(signs.to_mesh(Land.sign_board), false))
	if not street.lenses.is_empty():
		root.add_child(_instance(street.lenses.to_mesh(Land.lens), false))
	if not street.wires.is_empty():
		root.add_child(_instance(street.wires.to_mesh(Land.wire), false))
	if not street.hedges.is_empty():
		var h := MultiMeshInstance3D.new()
		h.multimesh = Flora.multimesh(Flora.hedge_mesh, street.hedges)
		root.add_child(h)

	var trees := Flora.place(_trees(data.floats("marks")), origin)
	for key: Vector3i in trees.cells:
		var near := MultiMeshInstance3D.new()
		near.multimesh = Flora.multimesh(Flora.near_mesh[key.z], trees.cells[key])
		near.visibility_range_end = Flora.NEAR + 56.0            # nothing of this cell can be closer than its middle minus half its diagonal
		root.add_child(near)
		var mid := MultiMeshInstance3D.new()
		mid.multimesh = Flora.multimesh(Flora.mid_mesh[key.z], trees.cells[key])
		mid.visibility_range_end = Flora.MID + 66.0
		root.add_child(mid)

	root.add_child(_body(hard, trees.trunks, street.posts))
	_pending = root


func _trees(marks: PackedFloat32Array) -> PackedFloat32Array:
	var rows := data.floats("trees")
	rows.append_array(Landmarks.trees(marks))
	return rows


func _cell(x: float, z: float) -> int:
	return clampi(int(x / CELL), 0, 3) + 4 * clampi(int(z / CELL), 0, 3)


func _body(hard: PackedVector3Array, trunks: Array[Vector4], posts: PackedVector3Array) -> StaticBody3D:
	var body := StaticBody3D.new()
	body.collision_layer = 1
	body.collision_mask = 0
	var land := HeightMapShape3D.new()
	land.map_width = 65
	land.map_depth = 65
	land.map_data = height
	_shape(body, land, Transform3D(Basis.from_scale(Vector3(4, 1, 4)), Vector3(128, 0, 128)))
	if not hard.is_empty():
		var shape := ConcavePolygonShape3D.new()
		shape.backface_collision = true
		shape.set_faces(hard)
		_shape(body, shape, Transform3D.IDENTITY)
	for name: String in ["deck", "body"]:
		if data.has(name + "_v"):
			var raw := data.floats(name + "_v")
			var faces := PackedVector3Array()
			for i in data.ints(name + "_i"):
				faces.append(Vector3(raw[i * 5] - origin.x, raw[i * 5 + 1], raw[i * 5 + 2] - origin.z))
			if not faces.is_empty():
				var shape := ConcavePolygonShape3D.new()
				shape.backface_collision = true
				shape.set_faces(faces)
				_shape(body, shape, Transform3D.IDENTITY)
	var sizes := {}                                              # one shared cylinder for each size of trunk
	for t in trunks:
		_post(body, sizes, Vector3(t.x, t.y, t.z), snappedf(t.w, 0.08))
	for p in posts:
		_post(body, sizes, p, 0.16)
	return body


func _post(body: StaticBody3D, sizes: Dictionary, foot: Vector3, r: float) -> void:
	r = maxf(r, 0.08)
	if not sizes.has(r):
		var c := CylinderShape3D.new()
		c.radius = r
		c.height = 5.0
		sizes[r] = c
	_shape(body, sizes[r], Transform3D(Basis.IDENTITY, foot + Vector3(0, 2.2, 0)))


func _shape(body: StaticBody3D, shape: Shape3D, t: Transform3D) -> void:
	var owner_id := body.create_shape_owner(body)
	body.shape_owner_set_transform(owner_id, t)
	body.shape_owner_add_shape(owner_id, shape)


# ---- main thread ----

func _notification(what: int) -> void:
	if what == NOTIFICATION_PREDELETE and _pending:              # detail that was built but never shown
		_pending.free()


func attach_near() -> void:
	_near = _pending
	_pending = null
	add_child(_near)
	near_ready = true
	_ground.material_override.set_shader_parameter("ctrl_tex", _full_ctrl)
	if _far_buildings:
		_far_buildings.visible = false
	for m in _far_trees:
		m.material_override = Land.far_near


func drop_near() -> void:
	if _near:
		_near.queue_free()
	_near = null
	near_ready = false
	lamps.clear()
	grass_material = null
	_full_ctrl = null
	_ground.material_override.set_shader_parameter("ctrl_tex", _small_ctrl)
	if _far_buildings:
		_far_buildings.visible = true
	for m in _far_trees:
		m.material_override = null


## Level of the water in one 4 m square, below -900 when it is dry.
func _water_in(x: int, z: int) -> float:
	var i := z * 65 + x
	return maxf(maxf(water[i], water[i + 1]), maxf(water[i + 65], water[i + 66]))


## Level of the lake or river at a world position, -INF where there is none.
func water_height(x: float, z: float) -> float:
	if water.is_empty():
		return -INF
	var h := _water_in(clampi(int((x - origin.x) / 4.0), 0, 63), clampi(int((z - origin.z) / 4.0), 0, 63))
	return h if h > -900.0 else -INF


## Exact ground height at a world position, on the same triangles as the mesh.
func ground_height(x: float, z: float) -> float:
	var fx := clampf((x - origin.x) / 4.0, 0.0, 63.999)
	var fz := clampf((z - origin.z) / 4.0, 0.0, 63.999)
	var i := int(fz) * 65 + int(fx)
	var u := fx - int(fx)
	var w := fz - int(fz)
	if u + w < 1.0:
		return height[i] + (height[i + 1] - height[i]) * u + (height[i + 65] - height[i]) * w
	return height[i + 66] + (height[i + 65] - height[i + 66]) * (1.0 - u) + (height[i + 1] - height[i + 66]) * (1.0 - w)
