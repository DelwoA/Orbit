class_name Land
## What every part of the game needs to know about the map: heights, places, materials.

const CHUNK := 256.0
const ORIGIN := Vector2(-5120, -3072)
const SIZE := Vector2(10240, 6144)
const BEYOND := 5000.0                                           # how far the land can be seen past the edge

static var info: Dictionary
static var ground: ShaderMaterial                                # copied for each chunk, with its own textures
static var grass: ShaderMaterial
static var building: ShaderMaterial
static var glass: ShaderMaterial
static var sign_board: ShaderMaterial
static var wire: ShaderMaterial
static var lens: ShaderMaterial                                  # of traffic lights
static var paint: ShaderMaterial
static var water: ShaderMaterial
static var far_land: ShaderMaterial
static var far_near: ShaderMaterial                              # flat trees that start where the models end
static var far_all: ShaderMaterial                               # flat trees at any distance
static var grid: ArrayMesh
static var lamp_glow: QuadMesh
const SUPERMARKET_ROOM := 1                                      # see ROOMS in pipeline/inside.py
static var rooms: PackedByteArray                                # for each shop board, which furnished room lies behind it
static var _signs: PackedFloat32Array                            # for each board: page, left, top, right, bottom (0 to 1), lit, height in metres
static var ad_page := 0                                           # first of the three pages of signs with advertisements and posters
static var noise: Texture2D
static var _far: BinFile
static var _far_height: PackedFloat32Array
static var _far_n := Vector2i.ZERO
static var broad_height: ImageTexture


static func shader(name: String, values := {}) -> ShaderMaterial:
	var m := ShaderMaterial.new()
	m.shader = load("res://src/shaders/%s.gdshader" % name)
	for k: String in values:
		m.set_shader_parameter(k, values[k])
	return m


## Width and height of a board in metres.
static func sign_size(id: int) -> Vector2:
	var k := id * 7
	return Vector2((_signs[k + 3] - _signs[k + 1]) / (_signs[k + 4] - _signs[k + 2]), 1.0) * _signs[k + 6]


## The printed face of a board. `at` is its lower left corner for someone who reads it.
static func sign_face(pen: Pen, id: int, at: Vector3, along: Vector3, up: Vector3) -> void:
	var k := id * 7
	pen.quad(at, at + along, at + along + up, at + up, along.cross(up).normalized(), _signs[k + 1], _signs[k + 4], _signs[k + 3], _signs[k + 2],
			Vector2(_signs[k], 1.5 if _signs[k + 5] > 0.5 else 0.12), Color.WHITE)


static func prepare() -> void:
	Pen.prepare()
	info = JSON.parse_string(FileAccess.get_file_as_string("res://world/world.json"))
	noise = load("res://assets/noise.png")
	_far = BinFile.open("res://world/far.bin")
	_far_height = _far.floats("height")
	_far_n = Vector2i(int(SIZE.x / 16.0) + 1, int(SIZE.y / 16.0) + 1)
	assert(_far_height.size() == _far_n.x * _far_n.y, "far.bin does not match the size of the map")
	broad_height = ImageTexture.create_from_image(Image.create_from_data(_far_n.x, _far_n.y, false, Image.FORMAT_RF, _far_height.to_byte_array()))
	var ground_color := load("res://assets/arrays/ground_color.png")
	var ground_nra := load("res://assets/arrays/ground_nra.png")
	ground = shader("ground", {"noise_tex": noise, "color_tex": ground_color, "nra_tex": ground_nra, "broad_height": broad_height,
		"world_origin": ORIGIN - Vector2(8, 8), "world_size": Vector2(_far_n) * 16.0})
	grass = shader("grass", {"noise_tex": noise})
	var layers := PackedVector4Array()
	var facts: Array = JSON.parse_string(FileAccess.get_file_as_string("res://world/layers.json"))
	RaySquare.prepare(facts)
	for l: Array in facts:
		layers.append(Vector4(l[0], l[1], l[2], l[3]))
	building = shader("building", {"noise_tex": noise, "color_tex": load("res://assets/arrays/wall_color.png"), "nra_tex": load("res://assets/arrays/wall_nra.png"), "layer_info": layers})
	glass = shader("glass", {"noise_tex": noise, "rooms": load("res://assets/arrays/rooms.png")})
	var boards: Dictionary = JSON.parse_string(FileAccess.get_file_as_string("res://world/signs.json"))
	rooms = PackedByteArray(boards.rooms)
	_signs.clear()
	var part := 1.0 / float(boards.page)
	ad_page = 0
	for r: Array in boards.rects:
		ad_page = maxi(ad_page, int(r[0]) + 1)                    # the adverts follow the last page of boards; empty layers can come after them
		_signs.append_array(PackedFloat32Array([r[0], r[1] * part, r[2] * part, r[3] * part, r[4] * part, r[5], r[6]]))
	var pages: TextureLayered = load("res://assets/arrays/signs.png")
	sign_board = shader("sign", {"pages": pages})
	wire = shader("wire")
	lens = shader("signal")
	paint = shader("paint", {"noise_tex": noise})
	water = shader("water", {"noise_tex": noise})
	var tree := {"color_tex": load("res://assets/arrays/tree_color.png"), "normal_tex": load("res://assets/arrays/tree_normal.png")}
	var flat_tree := {"color_tex": load("res://assets/arrays/far_color.png"), "normal_tex": load("res://assets/arrays/far_normal.png")}
	far_near = shader("far_tree", flat_tree.merged({"from": Flora.MID, "to": 1700.0}))
	far_all = shader("far_tree", flat_tree.merged({"from": 0.0, "to": 1700.0}))
	Flora.prepare(shader("tree", tree.merged({"from": 0.0, "to": Flora.NEAR})), shader("tree", tree.merged({"from": Flora.NEAR, "to": Flora.MID, "blend": 12.0})),
			far_all, shader("tree", tree.merged({"from": 0.0, "to": 130.0, "blend": 20.0})))
	grid = _grid(64, 4.0)
	lamp_glow = QuadMesh.new()
	lamp_glow.size = Vector2(2, 2)
	lamp_glow.material = shader("lamp")


## A flat sheet of n by n squares. The ground shader lifts it to the height of the chunk.
static func _grid(count: int, step: float) -> ArrayMesh:
	var v := PackedVector3Array()
	var index := PackedInt32Array()
	for z in count + 1:
		for x in count + 1:
			v.append(Vector3(x * step, 0, z * step))
	for z in count:
		for x in count:
			var i := z * (count + 1) + x
			index.append_array(PackedInt32Array([i, i + 1, i + count + 1, i + 1, i + count + 2, i + count + 1]))
	var a := []
	a.resize(Mesh.ARRAY_MAX)
	a[Mesh.ARRAY_VERTEX] = v
	a[Mesh.ARRAY_INDEX] = index
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, a)
	mesh.custom_aabb = AABB(Vector3(0, -20, 0), Vector3(count * step, 90, count * step))
	return mesh


## Ground height from the coarse map (within about half a metre); good enough before a chunk is loaded.
static func rough_height(x: float, z: float) -> float:
	var f := (Vector2(x, z) - ORIGIN) / 16.0
	f = f.clamp(Vector2.ZERO, Vector2(_far_n) - Vector2(1.001, 1.001))
	var i := Vector2i(f)
	var t := f - Vector2(i)
	var at := i.y * _far_n.x + i.x
	return lerpf(lerpf(_far_height[at], _far_height[at + 1], t.x), lerpf(_far_height[at + _far_n.x], _far_height[at + _far_n.x + 1], t.x), t.y)


static func chunk_of(p: Vector3) -> Vector2i:
	return Vector2i(floori(p.x / CHUNK), floori(p.z / CHUNK))


static func inside(c: Vector2i) -> bool:
	return c.x >= int(info.x0) and c.x < int(info.x1) and c.y >= int(info.z0) and c.y < int(info.z1)


## The land beyond the loaded chunks, as one coarse mesh. It goes on past the edge of the map, so that the edge does not look out over nothing.
static func far_mesh(loaded: Texture2D) -> ArrayMesh:
	var v := PackedVector3Array()
	var index := PackedInt32Array()
	var step := 2
	var w := (_far_n.x - 1) / step + 1
	var h := (_far_n.y - 1) / step + 1
	for z in range(-1, h + 1):
		for x in range(-1, w + 1):
			var ix := clampi(x, 0, w - 1)
			var iz := clampi(z, 0, h - 1)
			v.append(Vector3(ORIGIN.x + ix * 16.0 * step + (x - ix) * BEYOND, _far_height[iz * step * _far_n.x + ix * step], ORIGIN.y + iz * 16.0 * step + (z - iz) * BEYOND))
	w += 2
	for z in h + 1:
		for x in w - 1:
			var i := z * w + x
			index.append_array(PackedInt32Array([i, i + 1, i + w, i + 1, i + w + 1, i + w]))
	var n := PackedVector3Array()
	n.resize(v.size())
	n.fill(Vector3.UP)
	var a := []
	a.resize(Mesh.ARRAY_MAX)
	a[Mesh.ARRAY_VERTEX] = v
	a[Mesh.ARRAY_NORMAL] = n
	a[Mesh.ARRAY_INDEX] = index
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, a)
	var image := Image.create_from_data(_far_n.x - 1, _far_n.y - 1, false, Image.FORMAT_RF, _far.bytes("canopy"))
	far_land = shader("far_land", {"loaded_tex": loaded, "canopy_tex": ImageTexture.create_from_image(image), "world_origin": ORIGIN, "world_size": SIZE})
	mesh.surface_set_material(0, far_land)
	return mesh
