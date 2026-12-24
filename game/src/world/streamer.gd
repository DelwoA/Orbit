class_name Streamer
extends Node3D
## Keeps the map around the eye loaded: plain chunks far out, full detail and collision close by.
##
## Chunks are built on threads of their own, not in the WorkerThreadPool. The engine compiles shaders in that pool, and a pool thread
## that waits for a shader picks up the next job while it still holds a lock. When that job was a chunk, the whole game locked up.

signal settled                                                   # everything near the eye is in place

const FAR := 1500.0
const NEAR := 215.0                                              # must be larger than Flora.MID
const JOBS := 4

var chunks: Dictionary[Vector2i, Chunk] = {}
var focus := Vector3.ZERO
var _jobs: Dictionary[Thread, Array] = {}                        # [chunk, is near, result]
var _loaded: Image
var _loaded_tex: ImageTexture
var _grass: Array[MultiMeshInstance3D] = []
var _was_settled := false
var _all_loaded := false                                         # nothing was left to load at _looked_from
var _looked_from := Vector3.INF
var _dense: MultiMesh
var _thin: MultiMesh
var _grass_at := Vector2i(99999, 0)
var _grass_dirty := true                                         # a chunk came or went since the grass was placed

const PATCH := 16.0
const PATCHES := 3                                               # patches of grass on each side of the eye


func _ready() -> void:
	# The map never moves. With interpolation on, every tree cell that arrives is read back from the graphics chip, which costs a whole frame.
	physics_interpolation_mode = Node.PHYSICS_INTERPOLATION_MODE_OFF
	_loaded = Image.create(int(Land.info.x1) - int(Land.info.x0), int(Land.info.z1) - int(Land.info.z0), false, Image.FORMAT_R8)
	_loaded_tex = ImageTexture.create_from_image(_loaded)
	var land := MeshInstance3D.new()
	land.mesh = Land.far_mesh(_loaded_tex)
	land.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	add_child(land)
	_make_grass()
	_make_fence()


func _exit_tree() -> void:
	for t in _jobs:                                              # a running job still uses its chunk
		finish(t)
		if not (_jobs[t][0] as Chunk).is_inside_tree():
			(_jobs[t][0] as Chunk).free()
	_jobs.clear()


## Wait on the main thread for a thread to end. It may itself be waiting for the main thread to handle a drawing command.
static func finish(t: Thread) -> void:
	while t.is_alive():
		RenderingServer.force_sync()
		OS.delay_msec(1)
	t.wait_to_finish()


## Walls nobody sees, 3 m inside the edge of the map. Without them people and vehicles drive off the last square and fall.
func _make_fence() -> void:
	var body := StaticBody3D.new()
	var middle := Land.ORIGIN + Land.SIZE * 0.5
	for side: Vector2 in [Vector2.LEFT, Vector2.RIGHT, Vector2.UP, Vector2.DOWN]:
		var box := BoxShape3D.new()
		box.size = Vector3(10.0 if side.x else Land.SIZE.x, 600.0, 10.0 if side.y else Land.SIZE.y)
		var wall := CollisionShape3D.new()
		wall.shape = box
		var at := middle + side * (Land.SIZE * 0.5 + Vector2(2.0, 2.0))
		wall.position = Vector3(at.x, 0, at.y)
		body.add_child(wall)
	add_child(body)


static func _distance(c: Vector2i, p: Vector3) -> float:
	var lo := Vector2(c) * Land.CHUNK
	var q := Vector2(p.x, p.z)
	return q.distance_to(q.clamp(lo, lo + Vector2(Land.CHUNK, Land.CHUNK)))


func _process(_dt: float) -> void:
	_collect()
	if _jobs.size() < JOBS and (not _all_loaded or focus.distance_to(_looked_from) > 8.0):
		_looked_from = focus
		_order()
	_place_grass()


## Take in finished work, at most one chunk per frame so the frame time stays even.
func _collect() -> void:
	for t: Thread in _jobs.keys():
		if t.is_alive():
			continue
		t.wait_to_finish()
		var job := _jobs[t]
		_jobs.erase(t)
		var c: Chunk = job[0]
		c.busy = false
		if job[1]:
			c.attach_near()
			_grass_dirty = true
		elif job[2]:
			add_child(c)
			_mark(c.at, true)
		else:
			chunks.erase(c.at)
			c.free()
		return


func _order() -> void:
	for c: Vector2i in chunks.keys():
		var chunk := chunks[c]
		if chunk.busy:
			continue
		var d := _distance(c, focus)
		if d > FAR + 200.0:
			chunks.erase(c)
			_mark(c, false)
			chunk.queue_free()
		elif chunk.near_ready and d > NEAR + 90.0:
			chunk.drop_near()
			_grass_dirty = true
	_all_loaded = false
	var middle := Land.chunk_of(focus)
	var reach := ceili(FAR / Land.CHUNK)
	while _jobs.size() < JOBS:
		var best := INF
		var pick := Vector2i.ZERO
		var near := false
		for z in range(middle.y - reach, middle.y + reach + 1):
			for x in range(middle.x - reach, middle.x + reach + 1):
				var c := Vector2i(x, z)
				if not Land.inside(c):
					continue
				var d := _distance(c, focus)
				var known: Chunk = chunks.get(c)
				if known == null and d < FAR and d + 1.0 < best:
					best = d + 1.0
					pick = c
					near = false
				elif known != null and not known.busy and not known.near_ready and d < NEAR and d < best:
					best = d
					pick = c
					near = true
		if best > NEAR and not _was_settled and _near_done():
			_was_settled = true
			settled.emit()
		if best == INF:
			_all_loaded = _jobs.is_empty()
			return
		_start(pick, near)


func _start(c: Vector2i, near: bool) -> void:
	var chunk: Chunk = chunks.get(c)
	if chunk == null:
		chunk = Chunk.make(c)
		chunks[c] = chunk
	chunk.busy = true
	var job := [chunk, near, true]
	var work := func() -> void:
		if near:
			chunk.build_near()
		else:
			job[2] = chunk.build_far()
	var t := Thread.new()
	_jobs[t] = job
	t.start(work)


func _near_done() -> bool:
	for t in _jobs:
		if _jobs[t][1] or _distance((_jobs[t][0] as Chunk).at, focus) < NEAR:
			return false
	return true


## After a jump to another place: true once the ground there can be stood on.
func ready_at(p: Vector3) -> bool:
	var c := Land.chunk_of(p)
	return chunks.has(c) and chunks[c].near_ready


func is_settled() -> bool:
	return _was_settled


func jump(p: Vector3) -> void:
	focus = p
	_was_settled = false
	_all_loaded = false


func _mark(c: Vector2i, on: bool) -> void:
	_loaded.set_pixel(c.x - int(Land.info.x0), c.y - int(Land.info.z0), Color(1, 0, 0) if on else Color(0, 0, 0))
	_loaded_tex.update(_loaded)


func height_at(p: Vector3) -> float:
	var chunk: Chunk = chunks.get(Land.chunk_of(p))
	return chunk.ground_height(p.x, p.z) if chunk and chunk.is_inside_tree() else Land.rough_height(p.x, p.z)


## Level of the water at this place, -INF where there is none.
## Shop fronts in reach, each as [foot of the middle, direction it looks, width, space up to the road].
func fronts_near(p: Vector3, reach: float) -> Array[Array]:
	var out: Array[Array] = []
	var lo := Land.chunk_of(p - Vector3(reach, 0, reach))
	var hi := Land.chunk_of(p + Vector3(reach, 0, reach))
	for x in range(lo.x, hi.x + 1):
		for z in range(lo.y, hi.y + 1):
			var c: Chunk = chunks.get(Vector2i(x, z))
			if c == null or not c.near_ready:
				continue
			for i in range(0, c.fronts.size(), 7):
				var at := Vector3(c.fronts[i], c.fronts[i + 1], c.fronts[i + 2])
				if at.distance_squared_to(p) < reach * reach:
					out.append([at, Vector3(c.fronts[i + 3], 0, c.fronts[i + 4]), c.fronts[i + 5], c.fronts[i + 6]])
	return out


func water_at(p: Vector3) -> float:
	var chunk: Chunk = chunks.get(Land.chunk_of(p))
	return chunk.water_height(p.x, p.z) if chunk and chunk.is_inside_tree() else -INF


# ---- grass ----

func _make_grass() -> void:
	_dense = _patch(1500, 7)
	_thin = _patch(800, 4)
	for i in (PATCHES * 2 + 1) ** 2:
		var m := MultiMeshInstance3D.new()
		m.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		m.visible = false
		add_child(m)
		_grass.append(m)


## A square of grass that is reused all over the map.
static func _patch(tufts: int, blades: int) -> MultiMesh:
	var tuft := Pen.new()
	var rng := RandomNumberGenerator.new()
	rng.seed = 9
	var wide := 1.0 if blades > 5 else 1.7                        # fewer blades, so each covers more
	for i in blades:
		var a := rng.randf() * TAU
		var root := Vector3(rng.randfn(0, 0.13), 0, rng.randfn(0, 0.13))
		var side := Vector3(cos(a), 0, sin(a)) * rng.randf_range(0.005, 0.010) * wide
		var lean := Vector3(-sin(a), 0, cos(a)) * rng.randf_range(0.02, 0.15)
		var h := rng.randf_range(0.08, 0.24)
		var top := root + lean + Vector3(0, h, 0)
		tuft.quad(root - side, root + side, top + side * 0.12, top - side * 0.12, lean.normalized(), 0, 0, 1, 1, Vector2.ZERO, Color.WHITE)
	var rows := PackedFloat32Array()
	for i in tufts:
		var a := rng.randf() * TAU
		var s := rng.randf_range(0.8, 1.5)
		rows.append_array(PackedFloat32Array([cos(a) * s, 0, sin(a) * s, rng.randf() * PATCH, 0, s, 0, 0, -sin(a) * s, 0, cos(a) * s, rng.randf() * PATCH,
			rng.randf(), rng.randf(), rng.randf(), 1]))
	var out := Flora.multimesh(tuft.to_mesh(null), rows)
	out.custom_aabb = AABB(Vector3(0, -30, 0), Vector3(PATCH, 100, PATCH))
	return out


func _place_grass() -> void:
	var n := PATCHES * 2 + 1
	var mx := floori(focus.x / PATCH)
	var mz := floori(focus.z / PATCH)
	if Vector2i(mx, mz) == _grass_at and not _grass_dirty:
		return
	_grass_at = Vector2i(mx, mz)
	_grass_dirty = false
	for i in _grass.size():
		# Each patch keeps its place until it falls out of range, then moves to the other side.
		var x := mx - PATCHES + posmod(i % n - (mx - PATCHES), n)
		var z := mz - PATCHES + posmod(i / n - (mz - PATCHES), n)
		var p := Vector3(x * PATCH, 0, z * PATCH)
		var chunk: Chunk = chunks.get(Land.chunk_of(p + Vector3(1, 0, 1)))
		var g := _grass[i]
		g.visible = chunk != null and chunk.near_ready
		if g.visible:
			g.multimesh = _dense if maxi(absi(x - mx), absi(z - mz)) <= 1 else _thin
			g.position = p
			g.material_override = chunk.grass_material
