class_name RayEffect
extends CompositorEffect
## The ray tracer on the graphics chip. Runs between the depth pass and the drawing of colours, so every surface can use its results
## in the same frame. All of this runs on the render thread; Rays (the node) hands the work over under a lock.
##
## Per frame: trace (half size, two rays per pixel plus their shadow rays), settle (adds earlier frames), smooth (three times),
## spread (to full size). See scene.glslinc for the scene.

const PASSES: Array[String] = ["trace", "settle", "smooth", "spread"]
const SQUARES := 25
const NODES := 2047 * 32                                         # bytes for one square
const FACES := RaySquare.MOST * RaySquare.FACE * 4
const GROUND := (65 * 65 + 64 * 64) * 4
const MOVERS := 64
const FRAME := 656                                               # bytes of the Frame block
const STEPS: Array[float] = [2.0, 5.0, 11.0]                     # pixels, for the smoothing passes

var lock := Mutex.new()
var uploads: Array[Array] = []                                   # [slot, RaySquare]
var table := PackedInt32Array()                                  # x, z, leaves, used for each slot
var movers := PackedFloat32Array()
var sun := Vector4.ZERO
var sun_light := Vector4.ZERO
var sky_light := Vector4.ZERO
var night := 0.0
var results: Array[RID] = []                                     # light and mirror at full size, for the materials
var results_size := Vector2i.ZERO
var old: Array[Array] = []                                       # textures of an earlier size: freed once no material uses them

var skip: Array[String] = []                                     # developer tool: passes left out, to see what each costs

var _rd: RenderingDevice
var _shader := {}
var _pipe := {}
var _point: RID
var _nodes: RID
var _faces: RID
var _ground: RID
var _movers: RID
var _frame: RID
var _tex := {}
var _size := Vector2i.ZERO
var _count := 0
var _last := Projection.IDENTITY
var _last_lens := Vector4.ONE
var _failed := false


func _init() -> void:
	effect_callback_type = EFFECT_CALLBACK_TYPE_PRE_OPAQUE
	needs_normal_roughness = true
	table.resize(SQUARES * 4)


func _notification(what: int) -> void:
	if what == NOTIFICATION_PREDELETE and _rd:
		for t: RID in _tex.values() + [_nodes, _faces, _ground, _movers, _frame, _point] + _shader.values():
			if t.is_valid():
				_rd.free_rid(t)


func _prepare() -> void:
	_rd = RenderingServer.get_rendering_device()
	if _rd == null:
		_failed = true
		return
	for p in PASSES:
		var spirv: RDShaderSPIRV = load("res://src/rays/%s.glsl" % p).get_spirv()
		if spirv.compile_error_compute != "":
			push_error("Ray shader %s: %s" % [p, spirv.compile_error_compute])
			_failed = true
			return
		_shader[p] = _rd.shader_create_from_spirv(spirv, p)
		_pipe[p] = _rd.compute_pipeline_create(_shader[p])
	_point = _rd.sampler_create(RDSamplerState.new())
	_nodes = _rd.storage_buffer_create(SQUARES * NODES)
	_faces = _rd.storage_buffer_create(SQUARES * FACES)
	_ground = _rd.storage_buffer_create(SQUARES * GROUND)
	_movers = _rd.storage_buffer_create(MOVERS * 80)
	_frame = _rd.uniform_buffer_create(FRAME)


func _texture(name: String, size: Vector2i, format := RenderingDevice.DATA_FORMAT_R16G16B16A16_SFLOAT) -> void:
	var f := RDTextureFormat.new()
	f.width = size.x
	f.height = size.y
	f.format = format
	f.usage_bits = RenderingDevice.TEXTURE_USAGE_SAMPLING_BIT | RenderingDevice.TEXTURE_USAGE_STORAGE_BIT | RenderingDevice.TEXTURE_USAGE_CAN_COPY_TO_BIT
	_tex[name] = _rd.texture_create(f, RDTextureView.new())
	_rd.texture_clear(_tex[name], Color(0, 0, 0, 0), 0, 1, 0, 1)


func _resize(size: Vector2i) -> void:
	if not _tex.is_empty():
		old.append(_tex.values())
		_tex = {}
	_size = size
	var half := (size + Vector2i.ONE) / 2
	for name: String in ["light_new", "mirror_new", "surface0", "surface1", "light0", "light1", "mirror0", "mirror1", "light_a", "mirror_a", "light_b", "mirror_b"]:
		_texture(name, half)
	_texture("age0", half, RenderingDevice.DATA_FORMAT_R16_SFLOAT)
	_texture("age1", half, RenderingDevice.DATA_FORMAT_R16_SFLOAT)
	_texture("light", size)
	_texture("mirror", size)
	results = [_tex.light, _tex.mirror]
	results_size = size
	_last_lens.x = 0.0


func _render_callback(_type: int, data: RenderData) -> void:
	if _failed:
		return
	if _rd == null:
		_prepare()
		if _failed:
			return
	var buffers := data.get_render_scene_buffers() as RenderSceneBuffersRD
	var scene := data.get_render_scene_data()
	var size := buffers.get_internal_size() if buffers else Vector2i.ZERO
	if size.x < 16 or size.y < 16 or not buffers.has_texture("forward_clustered", "normal_roughness"):
		return
	lock.lock()
	if size != _size:
		_resize(size)
	var room := 3                                                # squares copied per frame, so that arriving squares do not cost a frame
	while room > 0 and not uploads.is_empty():
		var u: Array = uploads.pop_front()
		_upload(u[0], u[1])
		room -= 1
	var p := scene.get_cam_projection()
	var eye := scene.get_cam_transform()
	var lens := Vector4(p.x.x, absf(p.y.y), p.z.x, p.z.y)
	var half := (size + Vector2i.ONE) / 2
	var out := StreamPeerBuffer.new()
	out.resize(FRAME)
	_put_matrix(out, Projection(eye))
	_put_matrix(out, _last)
	for v: Vector4 in [lens, _last_lens, Vector4(p.get_z_near(), p.get_z_far(), _count % 4096, night), sun, sun_light, sky_light]:
		_put(out, v)
	for i: int in [size.x, size.y, half.x, half.y, mini(movers.size() / 20, MOVERS), 0, 0, 0]:
		out.put_32(i)
	for i in table:
		out.put_32(i)
	_rd.buffer_update(_frame, 0, FRAME, out.data_array)
	if not movers.is_empty():
		_rd.buffer_update(_movers, 0, mini(movers.size() * 4, MOVERS * 80), movers.to_byte_array())
	lock.unlock()
	_last = Projection(eye.affine_inverse())
	_last_lens = lens

	var depth := buffers.get_depth_layer(0)
	var normal := buffers.get_texture("forward_clustered", "normal_roughness")
	var now := str(_count % 2)
	var before := str((_count + 1) % 2)
	_count += 1
	_rd.draw_command_begin_label("Rays", Color.ORANGE)
	_run("trace", [depth, normal], ["light_new", "mirror_new", "surface" + now], half)
	_run("settle", [_tex.light_new, _tex.mirror_new, _tex["surface" + now], _tex["light" + before], _tex["mirror" + before], _tex["surface" + before],
			_tex["age" + before]], ["light" + now, "mirror" + now, "age" + now], half)
	var from := now
	for i in STEPS.size():
		var to := "_a" if i % 2 == 0 else "_b"
		_run("smooth", [_tex["light" + from], _tex["mirror" + from], _tex["surface" + now]], ["light" + to, "mirror" + to], half, STEPS[i])
		from = to
	_run("spread", [depth, normal, _tex["light" + from], _tex["mirror" + from], _tex["surface" + now]], ["light", "mirror"], size)
	_rd.draw_command_end_label()


func _run(name: String, reads: Array, writes: Array, size: Vector2i, wide := 0.0) -> void:
	var uniforms: Array[RDUniform] = []
	for i in reads.size() + writes.size():
		var u := RDUniform.new()
		u.binding = i
		if i < reads.size():
			u.uniform_type = RenderingDevice.UNIFORM_TYPE_SAMPLER_WITH_TEXTURE
			u.add_id(_point)
			u.add_id(reads[i])
		else:
			u.uniform_type = RenderingDevice.UNIFORM_TYPE_IMAGE
			u.add_id(_tex[writes[i - reads.size()]])
		uniforms.append(u)
	var scene: Array[RDUniform] = []
	for i in 5:
		var u := RDUniform.new()
		u.binding = i
		u.uniform_type = RenderingDevice.UNIFORM_TYPE_UNIFORM_BUFFER if i == 4 else RenderingDevice.UNIFORM_TYPE_STORAGE_BUFFER
		u.add_id([_nodes, _faces, _ground, _movers, _frame][i])
		scene.append(u)
	if name in skip:
		return
	var list := _rd.compute_list_begin()
	_rd.compute_list_bind_compute_pipeline(list, _pipe[name])
	_rd.compute_list_bind_uniform_set(list, UniformSetCacheRD.get_cache(_shader[name], 0, uniforms), 0)
	_rd.compute_list_bind_uniform_set(list, UniformSetCacheRD.get_cache(_shader[name], 1, scene), 1)
	if wide > 0.0:
		_rd.compute_list_set_push_constant(list, PackedFloat32Array([wide, 0, 0, 0]).to_byte_array(), 16)
	_rd.compute_list_dispatch(list, (size.x + 7) / 8, (size.y + 7) / 8, 1)
	_rd.compute_list_end()


func _upload(slot: int, square: RaySquare) -> void:
	var n := square.nodes.to_byte_array()
	var f := square.faces.to_byte_array()
	var g := square.ground.to_byte_array()
	_rd.buffer_update(_nodes, slot * NODES, mini(n.size(), NODES), n)
	_rd.buffer_update(_faces, slot * FACES, mini(f.size(), FACES), f)
	_rd.buffer_update(_ground, slot * GROUND, mini(g.size(), GROUND), g)


## Throw away the textures of an earlier size. Called when the materials have the new ones.
func forget_old() -> void:
	for set_: Array in old:
		for t: RID in set_:
			_rd.free_rid(t)
	old.clear()


static func _put(out: StreamPeerBuffer, v: Vector4) -> void:
	out.put_float(v.x)
	out.put_float(v.y)
	out.put_float(v.z)
	out.put_float(v.w)


static func _put_matrix(out: StreamPeerBuffer, m: Projection) -> void:
	_put(out, m.x)
	_put(out, m.y)
	_put(out, m.z)
	_put(out, m.w)
