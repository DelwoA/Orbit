class_name RaySquare
## What the ray tracer knows about one square of the map: walls, roofs, garden walls and tree crowns in a search tree, and the ground.
## Made on the thread that loads the square; Rays copies it to the graphics chip.
##
## The tree is a plain binary heap: node i has the children 2i+1 and 2i+2, and the last row are leaves of LEAF faces each.
## Faces are sorted along a curve that keeps neighbours together (Morton order), which makes the tree good enough and quick to build.

const LEAF := 4
const MOST := 4096                                               # faces kept per square, the largest ones
const FACE := 12                                                 # floats per face: corner + colour, edge + kind, edge + spare
const NODE := 8                                                  # floats per node: lower corner, upper corner

const BOTH_SIDES := 8                                            # added to the kind of a face that can be hit from behind

enum Kind { QUAD, TRIANGLE, CROWN, WINDOWS }

var leaves := 0
var faces := PackedFloat32Array()
var nodes := PackedFloat32Array()
var ground := PackedFloat32Array()                               # 65 x 65 heights, then 64 x 64 colours

var _raw := PackedFloat32Array()
static var _average: Array[Color] = []                           # usual colour of each wall texture, linear


## Eight bits each of red, green and blue in one number. A float holds whole numbers of 24 bits exactly.
static func packed(c: Color) -> float:
	return float(int(sqrt(clampf(c.r, 0, 1)) * 255.0) * 65536 + int(sqrt(clampf(c.g, 0, 1)) * 255.0) * 256 + int(sqrt(clampf(c.b, 0, 1)) * 255.0))


## Has to run before the first square is built. The threads that build squares only read the colours, so none of them may fill the list.
static func prepare(layers: Array) -> void:
	_average.clear()
	for l: Array in layers:
		_average.append(Color(l[0], l[1], l[2]))


## `code` and `tint` as the building shader reads them.
static func colour_of(code: Vector2, tint: Color) -> Color:
	var own := clampf(fmod(code.y, 2.0), 0.0, 1.0)
	var c := tint.srgb_to_linear()
	var tex := _average[int(fmod(code.x + 0.25, 32.0))]
	return (c * tex).lerp(c, own)


func add(corner: Vector3, u: Vector3, v: Vector3, colour: float, kind: int) -> void:
	_raw.append_array(PackedFloat32Array([corner.x, corner.y, corner.z, colour, u.x, u.y, u.z, kind, v.x, v.y, v.z, 0.0]))


## Take over the faces of a pen, which are all made of four corners.
func add_pen(pen: Pen) -> void:
	for i in range(0, pen.v.size(), 4):
		var a := pen.v[i]
		var b := pen.v[i + 1]
		var c := pen.v[i + 2]
		var d := pen.v[i + 3]
		var colour := packed(colour_of(pen.uv2[i], pen.col[i]))
		if (a + c).distance_squared_to(b + d) < 0.01:
			add(a, b - a, d - a, colour, Kind.WINDOWS if pen.uv2[i].y > 1.5 else Kind.QUAD)
			continue
		add(a, b - a, c - a, colour, Kind.TRIANGLE)
		if c.distance_squared_to(d) > 0.01:
			add(a, c - a, d - a, colour, Kind.TRIANGLE)


## An egg-shaped crown of leaves. Rays pass through some of it, as light does.
func add_crown(middle: Vector3, radius: Vector3, colour: Color) -> void:
	add(middle, radius, Vector3.ZERO, packed(colour), Kind.CROWN)


## Garden walls, nine numbers each (see Street.wall).
func add_walls(rows: PackedFloat32Array, origin: Vector3) -> void:
	var plaster := packed(Color(0.46, 0.43, 0.37))
	var block := packed(Color(0.22, 0.21, 0.19))
	var hedge := packed(Color(0.05, 0.10, 0.03))
	var sheet := packed(Color(0.30, 0.30, 0.29))
	for i in range(0, rows.size(), 9):
		var style := int(rows[i + 6])
		if style == Street.Wall.NONE or style == Street.Wall.WIRE:           # nothing that would stop light
			continue
		var a := Vector3(rows[i], rows[i + 1], rows[i + 2]) - origin
		var b := Vector3(rows[i + 3], rows[i + 4], rows[i + 5]) - origin
		if a.distance_squared_to(b) < 0.04:
			continue
		var h := rows[i + 7] if style != Street.Wall.GRILLE else minf(rows[i + 7], 0.85)
		add(a - Vector3(0, 0.4, 0), b - a, Vector3(0, h + 0.4, 0), {Street.Wall.HEDGE: hedge, Street.Wall.BLOCK: block, Street.Wall.SHEET: sheet}.get(style, plaster), Kind.QUAD + BOTH_SIDES)


func finish(height: PackedFloat32Array, colours: PackedFloat32Array) -> void:
	ground = height.duplicate()
	ground.append_array(colours)
	var count := _raw.size() / FACE
	if count > MOST:
		_keep_largest()
		count = MOST
	leaves = 1
	while leaves * LEAF < count:
		leaves *= 2
	# Order along the curve. Sorting pairs of (place on the curve, number) is done by the engine, which is fast.
	var order := PackedVector2Array()
	order.resize(count)
	for i in count:
		var at := i * FACE
		var mid := Vector3(_raw[at], _raw[at + 1], _raw[at + 2])
		if _raw[at + 7] != Kind.CROWN:
			mid += Vector3(_raw[at + 4] + _raw[at + 8], 0, _raw[at + 6] + _raw[at + 10]) * 0.5
		order[i] = Vector2(_curve(int(clampf(mid.x + 128.0, 0.0, 511.0)), int(clampf(mid.z + 128.0, 0.0, 511.0))), i)
	order.sort()
	faces.resize(leaves * LEAF * FACE)
	nodes.resize((leaves * 2 - 1) * NODE)
	const FAR := 1e9
	for l in leaves:
		var lo := Vector3(FAR, FAR, FAR)
		var hi := -lo
		for k in LEAF:
			var i := l * LEAF + k
			if i >= count:
				break                                             # the empty faces stay zero, which nothing can hit
			var from := int(order[i].y) * FACE
			var to := i * FACE
			for j in FACE:
				faces[to + j] = _raw[from + j]
			var p := Vector3(_raw[from], _raw[from + 1], _raw[from + 2])
			var u := Vector3(_raw[from + 4], _raw[from + 5], _raw[from + 6])
			var v := Vector3(_raw[from + 8], _raw[from + 9], _raw[from + 10])
			if _raw[from + 7] == Kind.CROWN:
				lo = lo.min(p - u)
				hi = hi.max(p + u)
			else:
				for q: Vector3 in [p, p + u, p + v, p + u + v]:
					lo = lo.min(q)
					hi = hi.max(q)
		_box(leaves - 1 + l, lo - Vector3.ONE * 0.02, hi + Vector3.ONE * 0.02)
	for i in range(leaves - 2, -1, -1):
		var a := (i * 2 + 1) * NODE
		var b := (i * 2 + 2) * NODE
		_box(i, Vector3(nodes[a], nodes[a + 1], nodes[a + 2]).min(Vector3(nodes[b], nodes[b + 1], nodes[b + 2])),
				Vector3(nodes[a + 4], nodes[a + 5], nodes[a + 6]).max(Vector3(nodes[b + 4], nodes[b + 5], nodes[b + 6])))
	for i in leaves * 2 - 1:                                     # boxes with nothing in them: out of reach of every ray
		if nodes[i * NODE] > nodes[i * NODE + 4]:
			_box(i, Vector3.UP * FAR, Vector3.UP * FAR)
	_raw = PackedFloat32Array()


func _box(i: int, lo: Vector3, hi: Vector3) -> void:
	var at := i * NODE
	nodes[at] = lo.x; nodes[at + 1] = lo.y; nodes[at + 2] = lo.z
	nodes[at + 4] = hi.x; nodes[at + 5] = hi.y; nodes[at + 6] = hi.z


func _keep_largest() -> void:
	var sizes := PackedVector2Array()
	for i in _raw.size() / FACE:
		var at := i * FACE
		var u := Vector3(_raw[at + 4], _raw[at + 5], _raw[at + 6])
		var v := Vector3(_raw[at + 8], _raw[at + 9], _raw[at + 10])
		sizes.append(Vector2(-(u.length_squared() * 3.0 if _raw[at + 7] == Kind.CROWN else u.cross(v).length()), i))
	sizes.sort()
	var kept := PackedFloat32Array()
	for i in MOST:
		var at := int(sizes[i].y) * FACE
		kept.append_array(_raw.slice(at, at + FACE))
	_raw = kept


## Mixes the bits of x and z (9 each), so that numbers close to each other are places close to each other.
static func _curve(x: int, z: int) -> int:
	var out := 0
	for b in 9:
		out |= ((x >> b) & 1) << (b * 2) | ((z >> b) & 1) << (b * 2 + 1)
	return out
