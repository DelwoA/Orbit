class_name Street
## Garden walls, gates, power poles, wires and bus stops of one chunk.

enum Wall { NONE, PLASTER, BLOCK, GRILLE, HEDGE }

const SMOOTH := Vector2(1, 1)
const CONCRETE := Vector2(5, 0)

var solid: Pen
var wires: Pen
var hard: PackedVector3Array
var hedges := PackedFloat32Array()                               # multimesh rows, one per metre of hedge
var lamps := PackedVector3Array()
var posts := PackedVector3Array()                                # foot of every pole

var _s := Pen.new()
var _rng := RandomNumberGenerator.new()


func wall(w: PackedFloat32Array, at: int, origin: Vector3) -> void:
	var a := Vector3(w[at], w[at + 1], w[at + 2]) - origin
	var b := Vector3(w[at + 3], w[at + 4], w[at + 5]) - origin
	var style := int(w[at + 6])
	var h := w[at + 7]
	_rng.seed = int(w[at + 8]) + 77
	var run := b - a
	var flat := Vector3(run.x, 0, run.z)
	var length := flat.length()
	if length < 0.05 or style == Wall.NONE:
		return
	var dir := flat / length
	var side := Vector3(-dir.z, 0, dir.x)
	if style == Wall.HEDGE:
		var steps := maxi(1, roundi(length))
		for i in steps:
			var p := a.lerp(b, (i + 0.5) / steps)
			var x := dir * (length / steps) * 1.15
			hedges.append_array(PackedFloat32Array([x.x, 0, side.x * 0.9, p.x, 0, h * 0.62, 0, p.y - 0.1, x.z, 0, side.z * 0.9, p.z,
				0.72 + 0.2 * _rng.randf(), 1.05, 0.55, fmod(p.x * 0.37 + p.z * 0.73, 1.0)]))
	else:
		var code := Vector2(Buildings.PLASTER, 0.92)
		var c := Color(0.86, 0.84, 0.78)
		var pick := _rng.randf()
		if style == Wall.BLOCK:
			code = Vector2(Buildings.BLOCK, 0.85)
			c = Color(0.64, 0.62, 0.58)
		elif pick < 0.35:
			code = Vector2(Buildings.MOSSY, 0.3)
			c = Color(0.92, 0.90, 0.86)
		elif pick < 0.7:
			c = Buildings.PLASTERS[_rng.randi() % Buildings.PLASTERS.size()]
		c.a = _rng.randf_range(0.45, 1.0)
		var top := h if style != Wall.GRILLE else minf(h, 0.85)
		var t := 0.075
		var down := Vector3(0, -0.45, 0)
		var up := Vector3(0, top, 0)
		var s := side * t
		var u0 := a.dot(dir)
		var u1 := u0 + length
		solid.quad(a + s + down, b + s + down, b + s + up, a + s + up, side, u0, -0.45, u1, top, code, c)
		solid.quad(b - s + down, a - s + down, a - s + up, b - s + up, -side, -u1, -0.45, -u0, top, code, c)
		var lip := side * (t + 0.035)
		var cap := Vector3(0, 0.07, 0)
		var cc := Color(0.80, 0.78, 0.73, 1.0)
		solid.quad(a + lip + up + cap, b + lip + up + cap, b - lip + up + cap, a - lip + up + cap, Vector3.UP, u0, 0, u1, 0.22, CONCRETE, cc)
		solid.quad(a + lip + up, b + lip + up, b + lip + up + cap, a + lip + up + cap, side, u0, 0, u1, 0.07, CONCRETE, cc)
		solid.quad(b - lip + up, a - lip + up, a - lip + up + cap, b - lip + up + cap, -side, -u1, 0, -u0, 0.07, CONCRETE, cc)
		if style == Wall.GRILLE:
			_grille(a + up, b + up, dir, side, h - top, length)
	var lift := Vector3(0, h, 0)
	var under := Vector3(0, -0.5, 0)
	hard.append_array(PackedVector3Array([a + under, b + under, b + lift, a + under, b + lift, a + lift]))


func _grille(a: Vector3, b: Vector3, dir: Vector3, side: Vector3, h: float, length: float) -> void:
	var c := Color(0.15, 0.15, 0.15, 0.3) if _rng.randf() < 0.6 else Color(0.75, 0.75, 0.73, 0.4)
	var bars := mini(24, int(length / 0.17))
	var w := dir * 0.011
	for i in bars:
		var p := a.lerp(b, (i + 0.5) / bars)
		var up := Vector3(0, h, 0)
		solid.quad(p - w, p + w, p + w + up, p - w + up, side, 0, 0, 0.02, h, SMOOTH, c)
		solid.quad(p + w, p - w, p - w + up, p + w + up, -side, 0, 0, 0.02, h, SMOOTH, c)
	for y: float in [0.12, h - 0.1]:
		var q := Vector3(0, y, 0) + side * 0.012
		var r := Vector3(0, y, 0) - side * 0.012
		var t := Vector3(0, 0.035, 0)
		solid.quad(a + q, b + q, b + q + t, a + q + t, side, 0, 0, length, 0.035, SMOOTH, c)
		solid.quad(b + r, a + r, a + r + t, b + r + t, -side, 0, 0, length, 0.035, SMOOTH, c)


func gate(g: PackedFloat32Array, at: int, origin: Vector3) -> void:
	_rng.seed = int(g[at + 5]) + 5
	var w := g[at + 4]
	var h := clampf(g[at + 6], 1.2, 2.3)
	var place := Transform3D(Basis(Vector3.UP, -g[at + 3]), Vector3(g[at], g[at + 1], g[at + 2]) - origin)
	_s.clear()
	var post := Buildings.tint(Buildings.PLASTERS[_rng.randi() % Buildings.PLASTERS.size()], 0.9)
	for x: float in [-w * 0.5 - 0.17, w * 0.5 + 0.17]:
		_s.box(x - 0.17, -0.5, -0.17, x + 0.17, h + 0.12, 0.17, Vector2(Buildings.PLASTER, 0.92), post, true, false, true)
		_s.box(x - 0.22, h + 0.12, -0.22, x + 0.22, h + 0.2, 0.22, CONCRETE, Color(0.85, 0.83, 0.79, 1), true, true, true)
	var kind := _rng.randf()
	if kind < 0.72:                                               # closed gate, sheet metal or bars; the others stand open
		var c: Color = [Color(0.14, 0.14, 0.15), Color(0.30, 0.18, 0.12), Color(0.18, 0.30, 0.42), Color(0.55, 0.56, 0.56), Color(0.16, 0.30, 0.22)][_rng.randi() % 5]
		c.a = 0.4
		for s: float in [-1.0, 1.0]:
			var x0 := minf(s * 0.02, s * w * 0.5)
			var x1 := maxf(s * 0.02, s * w * 0.5)
			if kind < 0.5:
				_s.box(x0, 0.08, -0.02, x1, h - 0.1, 0.02, Vector2(Buildings.SHEET, 1.0), c, true, true, true)
			else:
				for i in int((x1 - x0) / 0.14):
					_s.box(x0 + i * 0.14, 0.08, -0.01, x0 + i * 0.14 + 0.022, h - 0.1, 0.01, SMOOTH, c, false, false, true)
			for y: float in [0.08, h * 0.5, h - 0.15]:
				_s.box(x0, y, -0.03, x1, y + 0.06, 0.03, SMOOTH, c, true, true, true)
		var p0 := place * Vector3(-w * 0.5, -0.4, 0)
		var p1 := place * Vector3(w * 0.5, -0.4, 0)
		var up := Vector3(0, h + 0.3, 0)
		hard.append_array(PackedVector3Array([p0, p1, p1 + up, p0, p1 + up, p0 + up]))
	solid.add(_s, place)


func pole(p: PackedFloat32Array, at: int, origin: Vector3) -> void:
	var h := p[at + 4]
	var foot := Vector3(p[at], p[at + 1], p[at + 2]) - origin
	var place := Transform3D(Basis(Vector3.UP, -p[at + 3]), foot)
	posts.append(foot)
	_s.clear()
	var c := Color(0.86, 0.84, 0.80, 0.5)
	# Tapered square concrete pole with the usual recess.
	var a := 0.15
	var b := 0.09
	for k in 4:
		var q := Basis(Vector3.UP, k * PI / 2)
		_s.quad(q * Vector3(-a, -0.5, a), q * Vector3(a, -0.5, a), q * Vector3(b, h, b), q * Vector3(-b, h, b), q * Vector3(0, 0, 1), 0, -0.5, 0.3, h, CONCRETE, c)
	_s.box(-0.09, h, -0.09, 0.09, h + 0.01, 0.09, CONCRETE, c, true, false)
	var steel := Color(0.42, 0.42, 0.42, 0.5)
	if h > 8.5:
		_s.box(-0.85, h - 0.35, 0.09, 0.85, h - 0.26, 0.17, SMOOTH, steel, true, true, true)
		for x: float in [-0.75, 0.0, 0.75]:
			_s.tube(Vector3(x, h - 0.26, 0.13), 0.05, 0.03, 0.17, 5, SMOOTH, Color(0.38, 0.20, 0.13, 0.1), true)
	for i in 4:
		_s.box(-0.05, h - 0.9 - i * 0.28, 0.08, 0.05, h - 0.8 - i * 0.28, 0.2, SMOOTH, Color(0.75, 0.74, 0.70, 0.2), true, true)
	if p[at + 5] > 0.5:
		var s := p[at + 6]
		var y := h - 1.9
		var out := 1.7 * s
		_s.box(minf(0.0, out), y, -0.025, maxf(0.0, out), y + 0.05, 0.025, SMOOTH, steel, true, true, true)
		var x0 := minf(out, out + 0.55 * s)
		var x1 := maxf(out, out + 0.55 * s)
		_s.box(x0, y - 0.01, -0.12, x1, y + 0.08, 0.12, SMOOTH, Color(0.72, 0.73, 0.74, 0.2), true, true, true)
		_s.box(x0 + 0.05, y - 0.02, -0.08, x1 - 0.05, y - 0.01, 0.08, SMOOTH, Color(1, 1, 0.95, 0), false, true, true)
		lamps.append(place * Vector3(out + 0.28 * s, y - 0.05, 0))
	solid.add(_s, place)


## Four stacked street wires plus a thick phone cable, or a single drop to a house.
func wire(w: PackedFloat32Array, at: int, origin: Vector3) -> void:
	var a := Vector3(w[at], w[at + 1], w[at + 2]) - origin
	var b := Vector3(w[at + 3], w[at + 4], w[at + 5]) - origin
	var length := a.distance_to(b)
	if length < 0.5 or length > 120.0:
		return
	if w[at + 8] > 0.5:
		_hang(a, b, 0.25 + length * 0.012, 0.007, 5)
		return
	var da := Vector3(0, 0, 0.2).rotated(Vector3.UP, -w[at + 6])
	var db := Vector3(0, 0, 0.2).rotated(Vector3.UP, -w[at + 7])
	for i in 4:
		var drop := Vector3(0, -0.28 * i, 0)
		_hang(a + drop + da, b + drop + db, 0.10 + length * length * 0.00028, 0.008, 6)
	_hang(a + Vector3(0, -1.7, 0), b + Vector3(0, -1.75, 0), 0.25 + length * length * 0.00045, 0.018, 6)


func _hang(a: Vector3, b: Vector3, sag: float, r: float, parts: int) -> void:
	var last := a
	for i in range(1, parts + 1):
		var u := float(i) / parts
		var p := a.lerp(b, u) - Vector3(0, 4.0 * sag * u * (1.0 - u), 0)
		var d := (p - last).normalized()
		wires.v.append(last); wires.v.append(p); wires.v.append(p); wires.v.append(last)
		for k in 4:
			wires.n.append(d)
			wires.uv2.append(Vector2.ZERO)
			wires.col.append(Color.WHITE)
		wires.uv.append(Vector2(-1, r)); wires.uv.append(Vector2(-1, r)); wires.uv.append(Vector2(1, r)); wires.uv.append(Vector2(1, r))
		last = p


func stop(p: PackedFloat32Array, at: int, origin: Vector3) -> void:
	var place := Transform3D(Basis(Vector3.UP, -p[at + 3]), Vector3(p[at], p[at + 1], p[at + 2]) - origin)
	_s.clear()
	var steel := Color(0.25, 0.32, 0.45, 0.4)
	for x: float in [-1.7, 1.7]:
		for z: float in [-0.7, 0.6]:
			_s.box(x - 0.04, 0, z - 0.04, x + 0.04, 2.45, z + 0.04, SMOOTH, steel, false, false, true)
	_s.box(-2.0, 2.45, -1.0, 2.0, 2.55, 1.0, Vector2(Buildings.SHEET, 0.95), Color(0.30, 0.42, 0.55, 0.6), true, true, true)
	_s.box(-1.7, 0.85, -0.72, 1.7, 2.1, -0.68, SMOOTH, Color(0.80, 0.80, 0.76, 0.5), true, true, true)
	_s.box(-1.6, 0.42, -0.6, 1.6, 0.48, -0.18, Vector2(Buildings.FLOOR, 0.0), Color(0.95, 0.92, 0.88, 0.2), true, true, true)
	for x: float in [-1.3, 1.3]:
		_s.box(x - 0.1, 0, -0.55, x + 0.1, 0.42, -0.22, CONCRETE, Color(0.85, 0.83, 0.8, 0.4), false, false, true)
	_s.box(-2.0, -0.4, -1.0, 2.0, 0.05, 1.0, CONCRETE, Color(0.9, 0.88, 0.84, 0.6), true, false, true)
	solid.add(_s, place)
	var top := place * Vector3(0, 2.3, 0)
	var lo := place * Vector3(-1.7, 0, -0.7)
	var hi := place * Vector3(1.7, 0, -0.7)
	var up := Vector3(0, top.y - lo.y, 0)
	hard.append_array(PackedVector3Array([lo, hi, hi + up, lo, hi + up, lo + up]))
