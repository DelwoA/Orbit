class_name Street
## Garden walls, gates, power poles, wires, traffic lights and bus stops of one chunk.

enum Wall { NONE, PLASTER, BLOCK, GRILLE, HEDGE, SHEET, WIRE }        # the same order as in pipeline/street.py

const SMOOTH := Vector2(1, 1)
const CONCRETE := Vector2(5, 0)
const WALLS := [Color(0.82, 0.81, 0.78), Color(0.80, 0.74, 0.60), Color(0.36, 0.25, 0.18), Color(0.13, 0.24, 0.17), Color(0.74, 0.70, 0.63)]      # garden walls on the photos

enum Stands { ON_WALL, HANGING, POSTS, POLE, STANDEE, TOTEM }     # the same order as in pipeline/boards.py

var solid: Pen
var wires: Pen
var signs: Pen
var lenses := Pen.new()                                          # the lenses of traffic lights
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
			var chance := fposmod(sin(p.x * 12.9898 + p.z * 78.233) * 43758.5453, 1.0)
			var turned := 1.0 if chance < 0.5 else -1.0           # every other metre stands the other way round, which hides that all are the same
			var x := dir * (length / steps) * 1.15 * turned
			var z := side * (0.85 + 0.2 * chance) * turned
			hedges.append_array(PackedFloat32Array([x.x, 0, z.x, p.x, 0, h * (0.58 + 0.08 * chance), 0, p.y - 0.1, x.z, 0, z.z, p.z,
				0.50 + 0.14 * chance, 0.80 + 0.1 * chance, 0.42, chance]))
	elif style == Wall.SHEET:
		h += 0.25
		_sheets(a, b, dir, side, h, length)
	elif style == Wall.WIRE:
		h = 1.25
		_barbed(a, b, dir, side, length)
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
		elif pick < 0.8:
			c = WALLS[_rng.randi() % WALLS.size()]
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
	if style == Wall.HEDGE:                                       # nobody can stand on leaves
		var lift := Vector3(0, h, 0)
		var under := Vector3(0, -0.5, 0)
		hard.append_array(PackedVector3Array([a + under, b + under, b + lift, a + under, b + lift, a + lift]))
	else:
		_barrier(a, b, -0.5, h + (0.07 if style == Wall.PLASTER or style == Wall.BLOCK else 0.0), 0.075)


## Something upright to bump into and to climb over: two sides and a top to hold on to, `half` as thick to each side.
func _barrier(a: Vector3, b: Vector3, low: float, high: float, half: float) -> void:
	var side := Vector3(a.z - b.z, 0, b.x - a.x).normalized() * half
	var lo := Vector3(0, low, 0)
	var hi := Vector3(0, high, 0)
	for s: Vector3 in [side, -side]:
		hard.append_array(PackedVector3Array([a + s + lo, b + s + lo, b + s + hi, a + s + lo, b + s + hi, a + s + hi]))
	hard.append_array(PackedVector3Array([a + side + hi, b + side + hi, b - side + hi, a + side + hi, b - side + hi, a - side + hi]))


## A fence of galvanised sheets nailed to posts. Every sheet weathers in its own way and none ends at quite the same height.
func _sheets(a: Vector3, b: Vector3, dir: Vector3, side: Vector3, h: float, length: float) -> void:
	var count := maxi(1, roundi(length / 0.8))
	var worn := _rng.randf() < 0.35
	for i in count:
		var p := a.lerp(b, float(i) / count)
		var q := a.lerp(b, float(i + 1) / count + 0.02 / length)
		var chance := fposmod(sin(p.x * 12.9898 + p.z * 78.233) * 43758.5453, 1.0)      # the same for both sides and every time
		var code := Vector2(Buildings.IRON_WORN if worn != (chance > 0.88) else Buildings.IRON, 0.0)
		var c := Color(0.92, 0.92, 0.90, 0.3 + 0.5 * chance).darkened(0.22 * chance)
		var s := side * (0.012 + 0.008 * (i % 2))
		var low := Vector3(0, -0.2, 0)
		var up := Vector3(0, h - 0.09 * chance, 0)
		var u := a.dot(dir) + length * i / count
		solid.quad(p + s + low, q + s + low, q + s + up, p + s + up, side, u, -0.2, u + length / count, up.y, code, c)
		solid.quad(q - s + low, p - s + low, p - s + up, q - s + up, -side, -u - length / count, -0.2, -u, up.y, code, c)
	_post(a - side * 0.06, dir, side, 0.045, h - 0.1, Color(0.42, 0.33, 0.24, 0.5))


## Barbed wire on concrete posts, painted green at the foot and white at the top.
func _barbed(a: Vector3, b: Vector3, dir: Vector3, side: Vector3, length: float) -> void:
	for i in maxi(1, roundi(length / 2.4)):
		var p := a.lerp(b, i * 2.4 / maxf(length, 2.4))
		_post(p, dir, side, 0.05, 1.25, Color(0.80, 0.80, 0.77, 0.7))
		_post(p, dir, side, 0.054, 0.55, Color(0.10, 0.27, 0.17, 0.6))
	for i in 5:
		var up := Vector3(0, 0.2 + 0.24 * i, 0) + side * 0.05
		_hang(a + up, b + up, 0.012, 0.004, 1)


## An upright square post in the open air, `half` as thick to each side.
func _post(foot: Vector3, dir: Vector3, side: Vector3, half: float, h: float, c: Color) -> void:
	var low := Vector3(0, -0.4, 0)
	var up := Vector3(0, h, 0)
	for k in 4:
		var n: Vector3 = [side, dir, -side, -dir][k]
		var t := Vector3.UP.cross(n) * half
		var m := foot + n * half
		solid.quad(m - t + low, m + t + low, m + t + up, m - t + up, n, 0, -0.4, half * 2.0, h, Vector2(Buildings.GREY, 0.8), c)
	solid.quad(foot + (side - dir) * half + up, foot + (side + dir) * half + up, foot + (dir - side) * half + up, foot + (-side - dir) * half + up, Vector3.UP,
			0, 0, half * 2.0, half * 2.0, Vector2(Buildings.GREY, 0.8), c)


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
		_barrier(place * Vector3(-w * 0.5, 0, 0), place * Vector3(w * 0.5, 0, 0), -0.4, h - 0.1, 0.05)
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
	_rng.seed = int(absf(p[at]) * 10.0) * 31 + int(absf(p[at + 2]) * 10.0)
	if h > 8.5:
		if _rng.randf() < 0.75:                                   # black and white bands on the foot, so that drivers see it at night
			for band in 4:
				var y0 := 0.12 + 0.30 * band
				var out := lerpf(a, b, y0 / h) + 0.004
				_s.box(-out, y0, -out, out, y0 + 0.30, out, Vector2(Buildings.PLASTER, 0.9), Color(0.05, 0.05, 0.05, 0.6) if band % 2 == 0 else Color(0.82, 0.81, 0.77, 0.9), false, false, true)
		if _rng.randf() < 0.10:
			_transformer(h)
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


## The transformer that feeds a few streets: a tank with cooling fins on a bracket, insulators on its lid and fuses above.
func _transformer(h: float) -> void:
	var y := h - 3.6
	var paint := Color(0.42, 0.46, 0.44, 0.8)
	var steel := Color(0.34, 0.34, 0.34, 0.7)
	_s.box(-0.62, y - 0.12, 0.10, 0.62, y, 1.02, SMOOTH, steel, true, true, true)
	_s.box(-0.42, y, 0.22, 0.42, y + 0.95, 0.86, Vector2(Buildings.PLASTER, 1.0), paint, true, true, true)
	for i in 7:
		var x := -0.36 + i * 0.12
		_s.box(x - 0.012, y + 0.10, 0.86, x + 0.012, y + 0.82, 0.98, SMOOTH, paint, true, true, true)
	for x: float in [-0.25, 0.0, 0.25]:
		_s.tube(Vector3(x, y + 0.95, 0.54), 0.05, 0.03, 0.30, 6, SMOOTH, Color(0.36, 0.17, 0.10, 0.1), true)
	_s.box(-0.80, h - 1.9, 0.10, 0.80, h - 1.8, 0.18, SMOOTH, steel, true, true, true)
	for x: float in [-0.6, 0.0, 0.6]:
		_s.tube(Vector3(x, h - 1.8, 0.14), 0.035, 0.035, 0.34, 5, SMOOTH, Color(0.75, 0.73, 0.68, 0.2), true)
	_s.box(-0.17, 1.4, 0.13, 0.17, 1.95, 0.36, SMOOTH, Color(0.50, 0.52, 0.50, 0.7), true, true, true)      # the box with the switch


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


## A board beside the road or on a wall, where it stands in the real street. Ten numbers: the place, the height of the lower edge over
## the ground, the compass direction it faces, width, height, its picture, how it stands, and the side of the wall for one on a bracket.
func board(p: PackedFloat32Array, at: int, origin: Vector3) -> void:
	var front := Vector3(sin(p[at + 4]), 0, -cos(p[at + 4]))
	var place := Transform3D(Basis(Vector3.UP.cross(front), Vector3.UP, front), Vector3(p[at], p[at + 1], p[at + 2]) - origin)
	var low := p[at + 3]
	var w := p[at + 5] * 0.5
	var h := p[at + 6]
	var id := int(p[at + 7])
	var steel := Color(0.36, 0.36, 0.36, 0.6)
	var edge := Color(0.62, 0.62, 0.60, 0.4)
	var face := Pen.new()
	_s.clear()
	var deep := 0.03
	var both := false
	match int(p[at + 8]) as Stands:
		Stands.HANGING:
			deep = 0.07
			both = true
			var wall := p[at + 9]
			for y: float in [low + h * 0.18, low + h * 0.82]:
				_s.box(minf(wall * w, wall * (w + 0.3)), y - 0.02, -0.02, maxf(wall * w, wall * (w + 0.3)), y + 0.02, 0.02, SMOOTH, steel, true, true, true)
		Stands.POSTS:
			deep = 0.05
			var posts_ := 2 if w < 2.4 else 3
			var r := 0.045 if h < 2.0 else 0.08
			for i in posts_:
				var x := lerpf(-w * 0.8, w * 0.8, float(i) / (posts_ - 1))
				_s.box(x - r, -0.5, -deep - r * 2.0, x + r, low + h * 0.95, -deep, SMOOTH, steel, true, false, true)
			for y: float in [low + h * 0.15, low + h * 0.85]:
				_s.box(-w, y - 0.03, -deep - 0.05, w, y + 0.03, -deep, SMOOTH, steel, true, true, true)
		Stands.POLE:
			_s.box(-0.03, -0.4, -0.09, 0.03, low + h * 0.9, -deep, SMOOTH, steel, true, false, true)
		Stands.STANDEE:
			for x: float in [-w + 0.02, w - 0.02]:
				_s.box(x - 0.015, 0, -0.03, x + 0.015, low + h, 0.0, SMOOTH, steel, true, false, true)
				_s.slope(Vector3(x - 0.015, 0, -0.42), Vector3(x + 0.015, 0, -0.42), Vector3(x + 0.015, low + h * 0.9, -0.03), Vector3(x - 0.015, low + h * 0.9, -0.03), SMOOTH, steel)
		Stands.TOTEM:
			deep = 0.16
			both = true
			_s.box(-w * 0.75, -0.5, -0.12, w * 0.75, low, 0.12, CONCRETE, Color(0.8, 0.79, 0.76, 0.5), false, false, true)
	_s.box(-w - 0.02, low - 0.02, -deep, w + 0.02, low + h + 0.02, deep, SMOOTH, edge, true, true, true)
	Land.sign_face(face, id, Vector3(-w, low, deep + 0.005), Vector3(w * 2, 0, 0), Vector3(0, h, 0))
	if both:
		Land.sign_face(face, id, Vector3(w, low, -deep - 0.005), Vector3(-w * 2, 0, 0), Vector3(0, h, 0))
	solid.add(_s, place)
	signs.add(face, place)


## A traffic light on the left at its stop line, with a second head on an arm over the lane. Seven numbers: the place, the direction of
## travel, the width of the road, which turn it has and how many seconds the junction is ahead.
func light(p: PackedFloat32Array, at: int, origin: Vector3) -> void:
	var travel := Vector3(cos(p[at + 3]), 0, sin(p[at + 3]))
	var right := Vector3(-travel.z, 0, travel.x)
	var half := p[at + 4] * 0.5
	var foot := Vector3(p[at], p[at + 1], p[at + 2]) - origin - right * (half + 0.7)
	var place := Transform3D(Basis(right, Vector3.UP, -travel), foot)       # z towards the drivers who wait
	posts.append(foot)
	_s.clear()
	var paint := Color(0.74, 0.75, 0.75, 0.4)
	_s.tube(Vector3(0, -0.4, 0), 0.10, 0.07, 6.2, 8, SMOOTH, paint, true)
	var out := minf(half + 0.4, 5.0)                             # the arm reaches over the lane, which is to the right of the pole
	_s.box(0.0, 5.45, -0.05, out, 5.55, 0.05, SMOOTH, paint, true, true, true)
	for z: float in [-0.02, 0.02]:
		_s.quad4(Vector3(0, 5.0, z), Vector3(out * 0.35, 5.45, z), Vector3(out * 0.35, 5.50, z), Vector3(0, 5.08, z), Vector3(0, 0, signf(z)), SMOOTH, paint)
	var tone := Color(0, p[at + 5], p[at + 6] / 60.0)
	for head: Vector3 in [Vector3(0, 2.5, 0.16), Vector3(out - 0.3, 4.9, 0.12)]:
		_s.box(head.x - 0.17, head.y, head.z - 0.09, head.x + 0.17, head.y + 1.0, head.z + 0.09, SMOOTH, Color(0.03, 0.03, 0.03, 0.2), true, true, true)
		for i in 3:
			var c := head + Vector3(0, 0.83 - 0.33 * i, 0.095)
			var face := Pen.new()
			face.quad(c + Vector3(-0.13, -0.13, 0), c + Vector3(0.13, -0.13, 0), c + Vector3(0.13, 0.13, 0), c + Vector3(-0.13, 0.13, 0), Vector3(0, 0, 1),
					0, 0, 1, 1, Vector2.ZERO, Color(i * 0.5, tone.g, tone.b))
			lenses.add(face, place)
			for k in 5:                                           # the hood over the lens
				var a := PI * k / 5.0
				var b := PI * (k + 1) / 5.0
				var q := c + Vector3(cos(a), sin(a), 0) * 0.15
				var r := c + Vector3(cos(b), sin(b), 0) * 0.15
				var deep := Vector3(0, 0, 0.16)
				_s.slope(q, r, r + deep, q + deep, SMOOTH, Color(0.03, 0.03, 0.03, 0.2))
				_s.slope(r, q, q + deep, r + deep, SMOOTH, Color(0.03, 0.03, 0.03, 0.2))
	solid.add(_s, place)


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
