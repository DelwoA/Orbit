class_name Landmarks
## The Piliyandala clock tower, temple stupas, bo trees and fuel stations. Their places come from pipeline/landmarks.py.

enum Kind { TOWER, STUPA, BO_TREE, CANOPY }

const CREAM := Color(0.88, 0.85, 0.75, 0.55)
const ORANGE := Color(0.70, 0.24, 0.11, 0.45)
const SHADOW := Color(0.05, 0.05, 0.05, 0.0)
const PLASTER := Vector2(Buildings.PLASTER, 1.0)
const SMOOTH := Vector2(Buildings.SMOOTH, 1.0)
const CLOCK_HEIGHT := 16.0

var solid: Pen
var hard := PackedVector3Array()
var lamps := PackedVector3Array()
var tower := Transform3D()                                       # where the clock goes, when this chunk has it
var has_tower := false


## marks holds rows of 6: kind, x, y, z, angle, size.
func build(marks: PackedFloat32Array, origin: Vector3) -> void:
	for i in range(0, marks.size(), 6):
		var place := Transform3D(Basis(Vector3.UP, -marks[i + 4]), Vector3(marks[i + 1], marks[i + 2], marks[i + 3]) - origin)
		var pen := Pen.new()
		match int(marks[i]):
			Kind.TOWER:
				_tower(pen, place)
				tower = place
				has_tower = true
			Kind.STUPA:
				_stupa(pen, place, marks[i + 5])
			Kind.BO_TREE:
				_bo_tree(pen, place, marks[i + 5])
			Kind.CANOPY:
				_canopy(pen, place, marks[i + 5])
		solid.add(pen, place)


## The bo trees themselves, as rows for Flora.place.
static func trees(marks: PackedFloat32Array) -> PackedFloat32Array:
	var rows := PackedFloat32Array()
	for i in range(0, marks.size(), 6):
		if int(marks[i]) == Kind.BO_TREE:
			rows.append_array(PackedFloat32Array([marks[i + 1], marks[i + 2] + 1.1, marks[i + 3], 7.5 + marks[i + 5], marks[i + 4], Flora.Species.BANYAN]))
	return rows


func _block(place: Transform3D, x: float, z: float, y0: float, y1: float) -> void:
	var corners: Array[Vector3] = [Vector3(-x, 0, -z), Vector3(x, 0, -z), Vector3(x, 0, z), Vector3(-x, 0, z)]
	var lo := Vector3(0, y0, 0)
	var hi := Vector3(0, y1, 0)
	for k in 4:
		var a := corners[k]
		var b := corners[(k + 1) % 4]
		hard.append_array(place * PackedVector3Array([a + lo, b + lo, b + hi, a + lo, b + hi, a + hi]))
	hard.append_array(place * PackedVector3Array([corners[0] + hi, corners[1] + hi, corners[2] + hi, corners[0] + hi, corners[2] + hi, corners[3] + hi]))


## One storey of a square shaft with cut corners. h: half width at the bottom and the top.
static func _shaft(pen: Pen, y0: float, h0: float, y1: float, h1: float, cut: float, face: Color, corner: Color) -> void:
	for k in 4:
		var t := Basis(Vector3.UP, k * PI / 2)
		pen.quad(t * Vector3(-h0 + cut, y0, h0), t * Vector3(h0 - cut, y0, h0), t * Vector3(h1 - cut, y1, h1), t * Vector3(-h1 + cut, y1, h1), t * Vector3(0, 0, 1), -h0, y0, h0, y1, PLASTER, face)
		pen.quad(t * Vector3(h0 - cut, y0, h0), t * Vector3(h0, y0, h0 - cut), t * Vector3(h1, y1, h1 - cut), t * Vector3(h1 - cut, y1, h1), t * Vector3(0.707, 0, 0.707), 0, y0, cut * 1.4, y1, PLASTER, corner)


## The flat top of a shaft.
static func _lid(pen: Pen, y: float, h: float, color: Color) -> void:
	pen.quad(Vector3(-h, y, h), Vector3(h, y, h), Vector3(h, y, -h), Vector3(-h, y, -h), Vector3.UP, -h, -h, h, h, SMOOTH, color)


## 23.8 m tall and 4.9 m wide like the real one, built in 1953: cream walls, orange corners, belfry and an eight-sided crown.
func _tower(pen: Pen, place: Transform3D) -> void:
	_shaft(pen, -1.0, 3.0, 0.28, 3.0, 0.3, Color(0.70, 0.68, 0.64, 0.9), Color(0.70, 0.68, 0.64, 0.9))
	_lid(pen, 0.28, 3.0, Color(0.70, 0.68, 0.64, 0.9))
	_shaft(pen, 0.28, 2.45, 3.95, 2.40, 0.32, CREAM, CREAM)
	_shaft(pen, 3.95, 2.52, 4.10, 2.74, 0.36, ORANGE, ORANGE)
	_shaft(pen, 4.10, 2.74, 4.36, 2.74, 0.36, ORANGE, ORANGE)
	_shaft(pen, 4.36, 2.74, 4.62, 2.16, 0.36, ORANGE, ORANGE)
	_shaft(pen, 4.62, 2.14, 17.55, 1.90, 0.34, CREAM, ORANGE)
	_shaft(pen, 17.55, 1.90, 17.62, 1.80, 0.34, CREAM, ORANGE)
	_shaft(pen, 17.62, 1.80, 21.30, 1.77, 0.34, CREAM, ORANGE)
	_shaft(pen, 21.30, 1.86, 21.50, 1.86, 0.40, CREAM, CREAM)
	_lid(pen, 21.50, 1.80, CREAM)
	for ring: Array in [[21.50, 23.55, 1.72, 1.66], [23.55, 23.80, 1.78, 1.78]]:
		pen.tube(Vector3(0, ring[0], 0), ring[2], ring[3], ring[1] - ring[0], 8, PLASTER, CREAM, true)
	pen.tube(Vector3(0, 23.8, 0), 0.035, 0.015, 3.4, 5, SMOOTH, Color(0.2, 0.2, 0.2, 0))
	for k in 24:                                                  # small blocks round the crown
		var a := TAU * (k + 0.5) / 24.0
		var side := Basis(Vector3.UP, a)
		var one := Pen.new()
		one.box(-0.09, 22.55, 1.50, 0.09, 22.95, 1.66, SMOOTH, Color(0.72, 0.50, 0.38, 0.4), true, true)
		pen.add(one, Transform3D(side, Vector3.ZERO))
	var face := Pen.new()
	# Arched panel at the foot.
	for x: float in [-0.62, 0.48]:
		face.box(x, 0.28, 2.36, x + 0.14, 2.35, 2.52, SMOOTH, ORANGE, true, false)
	_arch(face, Vector3(0, 2.35, 2.52), 0.48, 0.62, ORANGE)
	face.front(-0.48, 0.28, 0.48, 2.35, 2.455, PLASTER, Color(0.72, 0.69, 0.60, 0.8))
	# Slot windows, following the slope of the shaft.
	for y: float in [7.6, 11.3]:
		var z := lerpf(2.14, 1.90, (y - 4.62) / 12.93) + 0.02
		face.front(-0.13, y, 0.13, y + 1.55, z, SMOOTH, SHADOW)
		face.box(-0.19, y - 0.10, z - 0.1, 0.19, y, z + 0.05, SMOOTH, ORANGE)
	# Belfry opening between two columns, with a stepped hood.
	face.front(-0.55, 18.0, 0.55, 20.1, 1.81, SMOOTH, SHADOW)
	for i in 9:
		face.box(-0.40, 18.15 + i * 0.21, 1.80, 0.40, 18.19 + i * 0.21, 1.85, SMOOTH, Color(0.25, 0.20, 0.17, 0))
	for x: float in [-0.66, 0.44]:
		face.box(x, 17.9, 1.74, x + 0.22, 20.1, 1.98, SMOOTH, ORANGE)
	face.box(-0.78, 20.1, 1.72, 0.78, 20.27, 2.03, SMOOTH, CREAM)
	face.box(-0.78, 17.76, 1.72, 0.78, 17.9, 2.03, SMOOTH, CREAM)
	for step: Array in [[0.50, 20.27, 20.62], [0.34, 20.62, 20.86], [0.17, 20.86, 21.02]]:
		face.box(-step[0], step[1], 1.72, step[0], step[2], 1.84, SMOOTH, ORANGE)
	# Ring round the clock.
	var z0 := lerpf(2.14, 1.90, (CLOCK_HEIGHT - 4.62) / 12.93)
	for k in 28:
		var a := TAU * k / 28.0
		var b := TAU * (k + 1) / 28.0
		var da := Vector3(cos(a), sin(a), 0)
		var db := Vector3(cos(b), sin(b), 0)
		var c := Vector3(0, CLOCK_HEIGHT, z0 + 0.09)
		face.quad(c + da * 0.80, c + da * 1.02, c + db * 1.02, c + db * 0.80, Vector3(0, 0, 1), 0, 0, 0.2, 0.2, SMOOTH, ORANGE)
		var deep := Vector3(0, 0, -0.14)
		face.quad(c + da * 1.02 + deep, c + db * 1.02 + deep, c + db * 1.02, c + da * 1.02, (da + db).normalized(), 0, 0, 0.2, 0.2, SMOOTH, ORANGE)
	for k in 4:
		pen.add(face, Transform3D(Basis(Vector3.UP, k * PI / 2), Vector3.ZERO))
	# Railing round the foot.
	for k in 4:
		var rail := Pen.new()
		for i in 21:
			rail.box(-2.95 + i * 0.29, 0.28, 2.88, -2.92 + i * 0.29, 1.18, 2.91, SMOOTH, SHADOW, false, false, true)
		rail.box(-2.95, 1.12, 2.87, 2.95, 1.16, 2.92, SMOOTH, SHADOW, true, true, true)
		pen.add(rail, Transform3D(Basis(Vector3.UP, k * PI / 2), Vector3.ZERO))
	_block(place, 3.0, 3.0, -1.0, 1.2)
	_block(place, 2.45, 2.45, 1.0, 23.8)


static func _arch(pen: Pen, c: Vector3, inner: float, outer: float, color: Color) -> void:
	for k in 10:
		var a := PI * k / 10.0
		var b := PI * (k + 1) / 10.0
		var da := Vector3(cos(a), sin(a), 0)
		var db := Vector3(cos(b), sin(b), 0)
		pen.quad(c + da * inner, c + da * outer, c + db * outer, c + db * inner, Vector3(0, 0, 1), 0, 0, 0.2, 0.2, SMOOTH, color)
		pen.quad(c + da * outer + Vector3(0, 0, -0.1), c + db * outer + Vector3(0, 0, -0.1), c + db * outer, c + da * outer, (da + db).normalized(), 0, 0, 0.2, 0.2, SMOOTH, color)


## A white dagoba: three terraces, a bell-shaped dome, a square chamber and a ringed spire with a gilded top.
func _stupa(pen: Pen, place: Transform3D, r: float) -> void:
	var white := Color(0.95, 0.95, 0.93, 0.35)
	pen.tube(Vector3(0, -1.2, 0), r, r, 1.35, 40, Vector2(Buildings.GRANITE, 0.2), Color(0.8, 0.78, 0.74, 0.4), false)
	pen.lathe(Vector3.ZERO, PackedVector2Array([Vector2(r, 0.15), Vector2(r * 0.88, 0.15)]), 40, Vector2(Buildings.FLOOR, 0.0), Color(0.9, 0.88, 0.84, 0.3))
	var y := 0.15
	for k in 3:
		var a := r * (0.88 - 0.055 * k)
		var step := r * 0.055
		pen.lathe(Vector3.ZERO, PackedVector2Array([Vector2(a, y), Vector2(a, y + step * 0.8)]), 40, SMOOTH, white)
		pen.lathe(Vector3.ZERO, PackedVector2Array([Vector2(a, y + step * 0.8), Vector2(a - r * 0.055, y + step)]), 40, SMOOTH, white)
		y += step
	var dome := PackedVector2Array()
	var wide := r * 0.70
	for k in 15:
		var a := lerpf(-0.16, 1.42, k / 14.0)
		dome.append(Vector2(wide * cos(a), y + wide * (sin(a) + sin(0.16)) * 1.02))
	pen.lathe(Vector3.ZERO, dome, 48, SMOOTH, white)
	y = dome[14].y - 0.02
	var s := r * 0.150
	pen.box(-s, y - r * 0.05, -s, s, y + r * 0.16, s, SMOOTH, white, true, false, true)
	pen.box(-s * 1.14, y + r * 0.16, -s * 1.14, s * 1.14, y + r * 0.19, s * 1.14, SMOOTH, white, true, true, true)
	y += r * 0.19
	var spire := PackedVector2Array()
	for k in 17:                                                  # rings that get smaller towards the top
		var t := k / 16.0
		spire.append(Vector2(r * lerpf(0.105, 0.030, t) * (1.0 if k % 2 == 0 else 0.86), y + r * 0.62 * t))
	pen.lathe(Vector3.ZERO, spire, 20, SMOOTH, white)
	y += r * 0.62
	var gold := Color(0.95, 0.66, 0.16, 0.0)
	pen.lathe(Vector3.ZERO, PackedVector2Array([Vector2(r * 0.030, y), Vector2(r * 0.046, y + r * 0.03), Vector2(r * 0.016, y + r * 0.08), Vector2(r * 0.026, y + r * 0.11), Vector2(0.004, y + r * 0.20)]), 14, SMOOTH, gold)
	_block(place, r * 0.62, r * 0.62, -1.0, r * 0.75)
	_block(place, r * 0.80, r * 0.30, -1.0, 0.8)
	_block(place, r * 0.30, r * 0.80, -1.0, 0.8)


## A sacred fig inside a white walled terrace with a gilded railing.
func _bo_tree(pen: Pen, place: Transform3D, size: float) -> void:
	var white := Color(0.95, 0.94, 0.91, 0.55)
	var h := size * 0.78
	pen.box(-h, -0.9, -h, h, 1.10, h, PLASTER, white, false, false, true)
	pen.box(-h - 0.08, 1.10, -h - 0.08, h + 0.08, 1.22, h + 0.08, SMOOTH, white, false, true, true)
	pen.quad(Vector3(-h, 1.12, h), Vector3(h, 1.12, h), Vector3(h, 1.12, -h), Vector3(-h, 1.12, -h), Vector3.UP, 0, 0, h * 2, h * 2, Vector2(Buildings.DIRTY, 0.8), Color(0.42, 0.33, 0.24, 0.6))
	var gold := Color(0.86, 0.60, 0.16, 0.1)
	for k in 4:
		var rail := Pen.new()
		var count := int(h * 2.0 / 0.22)
		for i in count + 1:
			var x := -h + i * (h * 2.0 / count)
			rail.box(x - 0.018, 1.22, h - 0.02, x + 0.018, 2.05, h + 0.02, SMOOTH, gold, true, false, true)
		rail.box(-h, 1.92, h - 0.025, h, 1.97, h + 0.025, SMOOTH, gold, true, true, true)
		rail.box(-0.55, 0.0, h + 0.10, 0.55, 0.82, h + 0.65, SMOOTH, white, true, false)              # table for flowers
		pen.add(rail, Transform3D(Basis(Vector3.UP, k * PI / 2), Vector3.ZERO))
	_block(place, h, h, -0.9, 2.0)


## Fuel station forecourt: a flat canopy on four columns over two islands of pumps.
func _canopy(pen: Pen, place: Transform3D, room: float) -> void:
	var x := room * 0.80
	var z := room * 0.52
	var white := Color(0.92, 0.92, 0.90, 0.04)
	var blue := Color(0.04, 0.12, 0.42, 0.15)
	pen.box(-x, 4.7, -z, x, 5.45, z, SMOOTH, white, true, true, true)
	pen.box(-x - 0.04, 4.85, -z - 0.04, x + 0.04, 5.36, z + 0.04, SMOOTH, blue, false, false, true)
	pen.box(-x - 0.06, 4.85, -z - 0.06, x + 0.06, 4.97, z + 0.06, SMOOTH, Color(0.85, 0.08, 0.05, 0.1), false, false, true)
	pen.box(-x - 0.06, 4.99, -z - 0.06, x + 0.06, 5.05, z + 0.06, SMOOTH, Color(0.95, 0.72, 0.05, 0.1), false, false, true)
	for sx: float in [-x * 0.55, x * 0.55]:
		var island := Pen.new()
		island.box(-0.65, -0.8, -z * 0.78, 0.65, 0.17, z * 0.78, Vector2(Buildings.GREY, 0.8), Color(0.72, 0.71, 0.68, 0.7), true, false, true)
		for sz: float in [-z * 0.62, z * 0.62]:
			island.box(-0.17, 0.1, sz - 0.17, 0.17, 4.75, sz + 0.17, SMOOTH, white, false, false, true)
		for sz: float in [-z * 0.24, z * 0.24]:
			island.box(-0.27, 0.17, sz - 0.46, 0.27, 1.75, sz + 0.46, SMOOTH, white, true, false, true)
			island.box(-0.29, 1.42, sz - 0.47, 0.29, 1.80, sz + 0.47, SMOOTH, blue, true, true, true)
			for side: float in [-0.285, 0.275]:
				island.box(side, 1.02, sz - 0.30, side + 0.01, 1.34, sz + 0.30, SMOOTH, Color(0.03, 0.05, 0.04, 0), true, true, true)
			island.box(-0.06, 0.55, sz + 0.46, 0.06, 1.30, sz + 0.56, SMOOTH, Color(0.05, 0.05, 0.05, 0), true, true)
		pen.add(island, Transform3D(Basis.IDENTITY, Vector3(sx, 0, 0)))
		_block(place * Transform3D(Basis.IDENTITY, Vector3(sx, 0, 0)), 0.65, z * 0.78, -0.8, 1.7)
		lamps.append(place * Vector3(sx, 4.66, 0))
