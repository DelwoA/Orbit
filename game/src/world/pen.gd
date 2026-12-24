class_name Pen
## Collects flat four-sided faces and turns them into one mesh. Every shape is made of quads so they can share one index list.

const FULL := 1 << 17                                           # most quads in one mesh

static var _order := PackedInt32Array()

var v := PackedVector3Array()
var n := PackedVector3Array()
var uv := PackedVector2Array()
var uv2 := PackedVector2Array()
var col := PackedColorArray()


## Call once before any thread builds meshes.
static func prepare() -> void:
	if not _order.is_empty():
		return
	_order.resize(FULL * 6)
	for q in FULL:
		var at := q * 6
		var k := q * 4
		_order[at] = k
		_order[at + 1] = k + 2
		_order[at + 2] = k + 1
		_order[at + 3] = k
		_order[at + 4] = k + 3
		_order[at + 5] = k + 2


## Corners run lower left, lower right, upper right, upper left as seen from the front.
func quad(a: Vector3, b: Vector3, c: Vector3, d: Vector3, normal: Vector3, u0: float, v0: float, u1: float, v1: float, code: Vector2, color: Color) -> void:
	v.append(a); v.append(b); v.append(c); v.append(d)
	n.append(normal); n.append(normal); n.append(normal); n.append(normal)
	uv.append(Vector2(u0, v0)); uv.append(Vector2(u1, v0)); uv.append(Vector2(u1, v1)); uv.append(Vector2(u0, v1))
	uv2.append(code); uv2.append(code); uv2.append(code); uv2.append(code)
	col.append(color); col.append(color); col.append(color); col.append(color)


## Any flat face standing up along x and y, textured by its own coordinates.
func quad4(a: Vector3, b: Vector3, c: Vector3, d: Vector3, normal: Vector3, code: Vector2, color: Color) -> void:
	v.append(a); v.append(b); v.append(c); v.append(d)
	n.append(normal); n.append(normal); n.append(normal); n.append(normal)
	uv.append(Vector2(a.x, a.y)); uv.append(Vector2(b.x, b.y)); uv.append(Vector2(c.x, c.y)); uv.append(Vector2(d.x, d.y))
	uv2.append(code); uv2.append(code); uv2.append(code); uv2.append(code)
	col.append(color); col.append(color); col.append(color); col.append(color)


## A face looking along +z.
func front(x0: float, y0: float, x1: float, y1: float, z: float, code: Vector2, color: Color) -> void:
	quad(Vector3(x0, y0, z), Vector3(x1, y0, z), Vector3(x1, y1, z), Vector3(x0, y1, z), Vector3(0, 0, 1), x0, y0, x1, y1, code, color)


## A box without its back (z0) face; the lid and floor can be left out too.
func box(x0: float, y0: float, z0: float, x1: float, y1: float, z1: float, code: Vector2, color: Color, lid := true, under := true, back := false) -> void:
	quad(Vector3(x0, y0, z1), Vector3(x1, y0, z1), Vector3(x1, y1, z1), Vector3(x0, y1, z1), Vector3(0, 0, 1), x0, y0, x1, y1, code, color)
	quad(Vector3(x1, y0, z1), Vector3(x1, y0, z0), Vector3(x1, y1, z0), Vector3(x1, y1, z1), Vector3(1, 0, 0), z1, y0, z0, y1, code, color)
	quad(Vector3(x0, y0, z0), Vector3(x0, y0, z1), Vector3(x0, y1, z1), Vector3(x0, y1, z0), Vector3(-1, 0, 0), z0, y0, z1, y1, code, color)
	if lid:
		quad(Vector3(x0, y1, z1), Vector3(x1, y1, z1), Vector3(x1, y1, z0), Vector3(x0, y1, z0), Vector3(0, 1, 0), x0, -z1, x1, -z0, code, color)
	if under:
		quad(Vector3(x0, y0, z0), Vector3(x1, y0, z0), Vector3(x1, y0, z1), Vector3(x0, y0, z1), Vector3(0, -1, 0), x0, z0, x1, z1, code, color)
	if back:
		quad(Vector3(x1, y0, z0), Vector3(x0, y0, z0), Vector3(x0, y1, z0), Vector3(x1, y1, z0), Vector3(0, 0, -1), -x1, y0, -x0, y1, code, color)


## A sloped face through four points (lower edge first); the texture runs from the eaves up.
func slope(a: Vector3, b: Vector3, c: Vector3, d: Vector3, code: Vector2, color: Color) -> void:
	var normal := (d - a).cross(b - a)
	if normal.length_squared() < 1e-8:
		normal = (c - a).cross(b - a)
	normal = -normal.normalized()
	var t := Vector3(normal.z, 0, -normal.x)
	t = Vector3.RIGHT if t.length_squared() < 1e-6 else t.normalized()
	var up := normal.cross(t)
	v.append(a); v.append(b); v.append(c); v.append(d)
	n.append(normal); n.append(normal); n.append(normal); n.append(normal)
	uv.append(Vector2(a.dot(t), a.dot(up))); uv.append(Vector2(b.dot(t), b.dot(up)))
	uv.append(Vector2(c.dot(t), c.dot(up))); uv.append(Vector2(d.dot(t), d.dot(up)))
	uv2.append(code); uv2.append(code); uv2.append(code); uv2.append(code)
	col.append(color); col.append(color); col.append(color); col.append(color)


## An upright tube with the given number of sides, wider at the bottom when r1 < r0.
func tube(at: Vector3, r0: float, r1: float, height: float, sides: int, code: Vector2, color: Color, lid := false) -> void:
	for k in sides:
		var a := TAU * k / sides
		var b := TAU * (k + 1) / sides
		var da := Vector3(cos(a), 0, sin(a))
		var db := Vector3(cos(b), 0, sin(b))
		var m := (da + db).normalized()
		quad(at + db * r0, at + da * r0, at + da * r1 + Vector3(0, height, 0), at + db * r1 + Vector3(0, height, 0), m, 0, 0, r0 * TAU / sides, height, code, color)
		if lid:
			var top := at + Vector3(0, height, 0)
			quad(top + db * r1, top + da * r1, top, top, Vector3.UP, 0, 0, r1, r1, code, color)


## A round shape: the profile (radius, height) from bottom to top, turned about the upright axis, with smooth shading.
func lathe(at: Vector3, profile: PackedVector2Array, sides: int, code: Vector2, color: Color) -> void:
	var normals := PackedVector2Array()
	for i in profile.size():
		var along := profile[mini(i + 1, profile.size() - 1)] - profile[maxi(i - 1, 0)]
		normals.append(Vector2(along.y, -along.x).normalized())
	for i in profile.size() - 1:
		for k in sides:
			for corner: Vector2i in [Vector2i(k + 1, i), Vector2i(k, i), Vector2i(k, i + 1), Vector2i(k + 1, i + 1)]:
				var a := TAU * corner.x / sides
				var q := profile[corner.y]
				var m := normals[corner.y]
				v.append(at + Vector3(cos(a) * q.x, q.y, sin(a) * q.x))
				n.append(Vector3(cos(a) * m.x, m.y, sin(a) * m.x))
				uv.append(Vector2(a * profile[0].x, q.y))
				uv2.append(code)
				col.append(color)


func add(other: Pen, t: Transform3D) -> void:
	v.append_array(t * other.v)
	n.append_array(Transform3D(t.basis, Vector3.ZERO) * other.n)
	uv.append_array(other.uv)
	uv2.append_array(other.uv2)
	col.append_array(other.col)


func clear() -> void:
	v.clear(); n.clear(); uv.clear(); uv2.clear(); col.clear()


func is_empty() -> bool:
	return v.is_empty()


func to_mesh(material: Material) -> ArrayMesh:
	var quads := v.size() / 4
	if quads > FULL:
		push_error("Mesh too large: %d faces, cut to %d" % [quads, FULL])
		quads = FULL
	var a := []
	a.resize(Mesh.ARRAY_MAX)
	a[Mesh.ARRAY_VERTEX] = v
	a[Mesh.ARRAY_NORMAL] = n
	a[Mesh.ARRAY_TEX_UV] = uv
	a[Mesh.ARRAY_TEX_UV2] = uv2
	a[Mesh.ARRAY_COLOR] = col
	a[Mesh.ARRAY_INDEX] = _order.slice(0, quads * 6)
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, a)
	mesh.surface_set_material(0, material)
	return mesh
