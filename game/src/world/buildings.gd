class_name Buildings
## Turns the box records of one chunk into houses, shops and offices in the style of the Kesbewa area.

enum Kind { HOUSE, SHOP, OFFICE, WAREHOUSE, SHED, TEMPLE, SUPERMARKET, SCHOOL, FUEL }
enum Roof { CLAY_HIP, CLAY_GABLE, ASBESTOS, METAL, FLAT, UNFINISHED }
enum Front { ANY, SHUTTERS, GLASS, OPEN, WALL, GATE, LOUVRES }     # the same order as in pipeline/boards.py
enum Look { PLAIN, STRIP, ARCHES, GALLERY, PANELS }               # the upper floors of a front: windows, a band of glass, arches, a deep balcony, cladding

# Texture layers, in the order of WALLS in pipeline/pack_assets.py.
const PLASTER := 0
const SMOOTH := 1
const MOSSY := 2
const GREY := 3
const BLOCK := 4
const DIRTY := 5
const TILE := 6
const TILE_PALE := 7
const ASBESTOS := 8
const IRON := 9
const IRON_WORN := 10
const SHEET := 11
const SHUTTER := 12
const GRANITE := 13
const RUST := 14
const FLOOR := 15

const STOREY := 3.2
# Painted plaster as it looks here after a few monsoons: mostly cream, off-white and pale colours, now and then something strong.
const PLASTERS := [
	Color(0.80, 0.77, 0.69), Color(0.83, 0.82, 0.79), Color(0.78, 0.72, 0.60), Color(0.80, 0.68, 0.51), Color(0.70, 0.73, 0.66),
	Color(0.79, 0.74, 0.64), Color(0.68, 0.72, 0.74), Color(0.78, 0.64, 0.55), Color(0.77, 0.76, 0.73), Color(0.80, 0.74, 0.54),
	Color(0.84, 0.83, 0.81), Color(0.63, 0.63, 0.61), Color(0.74, 0.68, 0.62), Color(0.82, 0.80, 0.74)]
const BRIGHT := [Color(0.74, 0.40, 0.22), Color(0.26, 0.42, 0.54), Color(0.55, 0.20, 0.17), Color(0.36, 0.50, 0.38), Color(0.78, 0.60, 0.24), Color(0.78, 0.50, 0.44)]
const PANELS := [Color(0.16, 0.17, 0.18), Color(0.62, 0.63, 0.64), Color(0.80, 0.80, 0.79), Color(0.45, 0.08, 0.08), Color(0.10, 0.22, 0.38), Color(0.40, 0.29, 0.19)]
const CEMENT := Color(0.60, 0.58, 0.54)
const WOOD := Color(0.36, 0.22, 0.13)
const WHITE := Color(0.82, 0.81, 0.78)
const DARK := Color(0.12, 0.12, 0.13)

var solid: Pen                                                   # the cell being filled
var glass: Pen
var signs: Pen
var hard: PackedVector3Array                                     # triangles the player and cars bump into
var fronts := PackedFloat32Array()                               # seven numbers for each shop front: middle of its foot, direction it looks (x, z), width, space up to the road
var land: Callable                                               # height of the ground at a world position (x, z)

var _s := Pen.new()                                              # one wall, in wall space: x along, y up, z outwards
var _g := Pen.new()
var _n := Pen.new()
var _rng := RandomNumberGenerator.new()
var _wall: Vector2
var _paint: Color
var _trim: Color
var _frame: Color
var _dirt := 0.5
var _look := Look.PLAIN
var _side_wall: Vector2                                          # walls that do not face the road are often left as bare cement
var _side_paint: Color
var _face: Vector2                                               # texture of the wall being built
var _dry := 1.0                                                  # less than 1 where the roof keeps the rain off
var _place: Transform3D
var _boxes: Array[Vector4] = []                                  # all rectangles of this building in its own space: x, z, half width, half depth
var _signs: PackedInt32Array
var _front := Front.ANY                                          # how the shop front looks on the photos
var _tall := 0.0                                                 # height of the walls being built
var _eaves := 0.0                                                # how far the roof sticks out over them


static func tint(c: Color, a: float) -> Color:
	return Color(c.r, c.g, c.b, a)


## Rain runs down this wall from a height of `edge` metres and leaves black streaks.
static func rained(code: Vector2, edge: float) -> Vector2:
	return Vector2(code.x + 32.0 * roundf(clampf(edge, 0.0, 60.0) * 10.0), code.y)


## b holds 19 numbers per building starting at `at`; origin is the corner of the chunk.
func build(b: PackedFloat32Array, at: int, rects: PackedFloat32Array, sign_ids: PackedInt32Array, origin: Vector3) -> void:
	var kind := int(b[at + 4])
	var roof := int(b[at + 5])
	var floors := maxi(1, int(b[at + 6]))
	var side_front := int(b[at + 7])
	var gap := b[at + 8]
	_rng.seed = int(b[at + 9]) + 1
	_place = Transform3D(Basis(Vector3.UP, -b[at + 3]), Vector3(b[at], b[at + 1], b[at + 2]) - origin)
	_signs = sign_ids.slice(int(b[at + 12]), int(b[at + 12]) + int(b[at + 13]))
	_boxes.clear()
	var back := _place.affine_inverse()
	var first := int(b[at + 10])
	for r in range(first, first + int(b[at + 11])):
		var c := back * (Vector3(rects[r * 4], 0, rects[r * 4 + 1]) - Vector3(origin.x, 0, origin.z))
		_boxes.append(Vector4(c.x, c.z, rects[r * 4 + 2], rects[r * 4 + 3]))
	_boxes.sort_custom(func(p: Vector4, q: Vector4) -> bool: return p.z * p.w > q.z * q.w)
	_style(kind, roof)
	if b[at + 16] > 0.0:                                         # seen on a photo of this street
		_paint = Color.hex((int(b[at + 16]) - 1) << 8 | 0xff).lerp(Color(0.8, 0.79, 0.76), 0.12)
		if _wall.x == BLOCK and roof != Roof.UNFINISHED:
			_wall = Vector2(PLASTER, 0.92)
		if _side_wall.x == PLASTER:
			_side_paint = _paint
	_front = int(b[at + 17]) as Front
	var sink := b[at + 14] + 0.5
	_eaves = [0.75, 0.75, 0.6, 0.6, 0.35 if kind == Kind.HOUSE else 0.12, 0.35][roof]
	var base := 0.0 if kind in [Kind.SHED, Kind.WAREHOUSE] else (0.15 if gap < 4.0 or kind == Kind.SHOP else 0.35)
	for i in _boxes.size():
		var box := _boxes[i]
		var levels := floors if i == 0 or floors == 1 or kind != Kind.HOUSE else maxi(1, floors - _rng.randi_range(0, 1))
		var tall := _height(kind, levels)
		_tall = tall
		for side in 4:
			_side(box, side, side == side_front or (i == 0 and int(b[at + 18]) & (1 << side) != 0), i, kind, levels, tall, base, sink, gap, origin)
		_roof(box, roof, kind, base + tall, i, levels)
		_block(box, base + tall, sink, _place)


func _height(kind: int, levels: int) -> float:
	match kind:
		Kind.WAREHOUSE: return 6.5
		Kind.SHED: return 2.5
		Kind.SUPERMARKET: return 5.0 if levels == 1 else levels * 3.6
	return levels * STOREY - 0.1


func _style(kind: int, roof: int) -> void:
	var pick := _rng.randf()
	_dirt = clampf(_rng.randfn(0.46, 0.22), 0.08, 1.0)
	_wall = Vector2(PLASTER if pick < 0.5 else SMOOTH, 0.92)
	_paint = PLASTERS[_rng.randi() % PLASTERS.size()]
	if kind == Kind.HOUSE and pick > 0.93:
		_paint = BRIGHT[_rng.randi() % BRIGHT.size()].lerp(Color.WHITE, 0.35)
	if kind == Kind.SHOP and pick > 0.86:
		_paint = BRIGHT[_rng.randi() % BRIGHT.size()].lerp(Color.WHITE, 0.2)
	if roof == Roof.UNFINISHED or (kind == Kind.HOUSE and pick < 0.07) or (kind == Kind.SHED and pick < 0.45):
		_wall = Vector2(BLOCK, 0.85)
		_paint = Color(0.66, 0.64, 0.60).darkened(_rng.randf() * 0.15)
	elif kind == Kind.SHED:
		_wall = Vector2(IRON if pick < 0.7 else (IRON_WORN if pick < 0.85 else MOSSY), 0.0)
		_paint = Color(0.88, 0.86, 0.82)
	elif kind == Kind.WAREHOUSE:
		_wall = Vector2(SHEET, 0.95)
		_paint = [Color(0.72, 0.76, 0.78), Color(0.42, 0.56, 0.68), Color(0.80, 0.78, 0.70), Color(0.45, 0.60, 0.50)][_rng.randi() % 4]
	elif kind == Kind.HOUSE and pick < 0.20:
		_wall = Vector2(MOSSY, 0.55)
	elif kind == Kind.TEMPLE:
		_paint = Color(0.96, 0.95, 0.92)
	_trim = WHITE if _rng.randf() < 0.65 else _paint.darkened(0.35)
	_side_wall = _wall
	_side_paint = _paint
	if kind in [Kind.SHOP, Kind.OFFICE, Kind.HOUSE] and _wall.x != BLOCK and _rng.randf() < (0.12 if kind == Kind.HOUSE else 0.42):
		_side_wall = Vector2(GREY, 0.75) if _rng.randf() < 0.7 else Vector2(BLOCK, 0.85)
		_side_paint = CEMENT.darkened(_rng.randf() * 0.15)
	_dry = 0.5 if roof < Roof.FLAT else 1.0
	_look = Look.PLAIN
	if kind in [Kind.SHOP, Kind.OFFICE, Kind.SUPERMARKET]:
		var roll := _rng.randf()
		_look = Look.PLAIN if roll < 0.30 else (Look.STRIP if roll < 0.46 else (Look.ARCHES if roll < 0.58 else (Look.GALLERY if roll < 0.80 else Look.PANELS)))
	_frame = [WOOD, WOOD, Color(0.25, 0.15, 0.09), Color(0.86, 0.86, 0.84), DARK][_rng.randi() % 5]


## One outer wall. Everything is laid out in wall space and then turned into place.
func _side(box: Vector4, side: int, is_front: bool, index: int, kind: int, levels: int, tall: float, base: float, sink: float, gap: float, origin: Vector3) -> void:
	var out: Vector3 = [Vector3(0, 0, -1), Vector3(1, 0, 0), Vector3(0, 0, 1), Vector3(-1, 0, 0)][side]
	var right := Vector3(out.z, 0, -out.x)
	var half_len := box.z if side % 2 == 0 else box.w
	var half_out := box.w if side % 2 == 0 else box.z
	var centre := Vector3(box.x, base, box.y)
	var wide := half_len * 2.0
	var frame := Transform3D(Basis(right, Vector3.UP, out), centre + out * half_out - right * half_len)
	_s.clear(); _g.clear(); _n.clear()
	var paint := tint(_paint if is_front else _side_paint, _dirt)
	_face = _wall if is_front else _side_wall
	# Footing down to the lowest ground around the building.
	_s.front(-0.04, -base - sink, wide + 0.04, 0.0, 0.05, Vector2(DIRTY, 0), Color(0.85, 0.82, 0.78, 0.8))
	_s.quad(Vector3(-0.04, 0, 0.05), Vector3(wide + 0.04, 0, 0.05), Vector3(wide + 0.04, 0, 0), Vector3(-0.04, 0, 0), Vector3.UP, 0, 0, wide, 0.05, Vector2(DIRTY, 0), Color(0.85, 0.82, 0.78, 0.8))
	if is_front and index == 0 and kind in [Kind.SHOP, Kind.SUPERMARKET]:
		var foot := _place * frame * Vector3(wide * 0.5, 0, 0) + origin
		var ahead := _place.basis * out
		fronts.append_array(PackedFloat32Array([foot.x, foot.y, foot.z, ahead.x, ahead.z, wide, gap]))
	if kind == Kind.WAREHOUSE:
		_warehouse_side(wide, tall, is_front and index == 0, paint)
	elif kind == Kind.SHED:
		_shed_side(wide, tall, is_front, paint)
	else:
		var storey := tall / levels
		for level in levels:
			var y0 := storey * level
			var shop := is_front and level == 0 and kind in [Kind.SHOP, Kind.SUPERMARKET]
			if shop:
				_shop_floor(wide, storey, kind, paint, index)
				if kind == Kind.SHOP and index == 0:
					_goods(wide, gap, _place * frame, origin)
			else:
				var plain := not is_front or index > 0 or level == 0 or _look == Look.PLAIN
				if plain or wide < 3.2:
					_storey(wide, y0, y0 + storey, frame, level, is_front and index == 0, kind, paint)
				else:
					_fancy(wide, y0, y0 + storey, kind, paint)
		if is_front and index == 0:
			_front_extras(wide, tall, storey, levels, kind, gap, base)
		if levels > 1 and kind != Kind.HOUSE and (not is_front or _look != Look.PANELS):
			for level in range(1, levels):
				_s.box(0, storey * level - 0.12, 0, wide, storey * level + 0.1, 0.09, rained(Vector2(GREY, 0.8), storey * level + 0.1), tint(_trim, _dirt))
		_fittings(wide, tall, storey, levels, kind, is_front)
	var t := _place * frame
	solid.add(_s, t)
	if not _g.is_empty():
		glass.add(_g, t)
	if not _n.is_empty():
		signs.add(_n, t)


## A plain storey: windows (and the main door) spread evenly between solid piers.
func _storey(wide: float, y0: float, y1: float, frame: Transform3D, level: int, main: bool, kind: int, paint: Color) -> void:
	var spacing := 2.6 if kind in [Kind.OFFICE, Kind.SCHOOL, Kind.SUPERMARKET] else 3.3
	var count := int((wide - 0.8) / spacing)
	if wide > 1.9 and count == 0:
		count = 1
	var holes := PackedFloat32Array()                            # x0, x1, y0, y1, is door
	var step := wide / maxi(count, 1)
	var door := _rng.randi() % maxi(count, 1) if main and level == 0 else -1
	for i in count:
		if door != i and _rng.randf() < (0.22 if kind == Kind.HOUSE else (0.0 if main else (0.55 if kind == Kind.SHOP else 0.15))):
			continue
		var x := step * (i + 0.5)
		var probe := frame * Vector3(x, 1.0, 0.3)
		var hidden := false
		for b in _boxes:
			if absf(probe.x - b.x) < b.z and absf(probe.z - b.y) < b.w:
				hidden = true
		if hidden:
			continue
		if door == i:
			holes.append_array(PackedFloat32Array([x - 0.55, x + 0.55, y0, y0 + 2.15, 1.0]))
		else:
			var hw: float = minf(step * 0.40, 1.05) if kind in [Kind.OFFICE, Kind.SCHOOL] else [0.45, 0.65, 0.9][_rng.randi() % 3]
			hw = minf(hw, step * 0.42)
			var low := 1.75 if hw < 0.5 and _rng.randf() < 0.35 else 0.95
			holes.append_array(PackedFloat32Array([x - hw, x + hw, y0 + low, y0 + 2.2, 0.0]))
	var from := 0.0
	var code := rained(_face, y1 if y1 < _tall - 0.2 else _tall)
	var dry := tint(paint, paint.a * (_dry if y1 > _tall - 0.2 else 0.8))
	for h in range(0, holes.size(), 5):
		var x0 := holes[h]
		var x1 := holes[h + 1]
		var b0 := holes[h + 2]
		var b1 := holes[h + 3]
		_s.front(from, y0, x0, y1, 0, code, dry)
		if b0 > y0:
			_s.front(x0, y0, x1, b0, 0, rained(_face, b0), paint)      # streaks under the sill
		_s.front(x0, b1, x1, y1, 0, code, dry)
		_reveal(x0, b0, x1, b1, 0.13, paint)
		if holes[h + 4] > 0.5:
			_door(x0, b0, x1, b1)
		else:
			_window(x0, b0, x1, b1, y0, kind)
		from = x1
	_s.front(from, y0, wide, y1, 0, code, dry)


## An upper floor of a shop or office in one of the styles seen along the main roads.
func _fancy(wide: float, y0: float, y1: float, kind: int, paint: Color) -> void:
	var top := y1 if y1 < _tall - 0.2 else _tall
	var code := rained(_face, top)
	match _look:
		Look.STRIP:                                               # one band of glass in aluminium
			var a := 0.45
			var b := wide - 0.45
			var low := y0 + 0.95
			var high := y1 - 0.62
			_s.front(0, y0, a, y1, 0, code, paint)
			_s.front(b, y0, wide, y1, 0, code, paint)
			_s.front(a, y0, b, low, 0, rained(_face, low), paint)
			_s.front(a, high, b, y1, 0, code, paint)
			_reveal(a, low, b, high, 0.12, paint)
			_glazing(a, low, b, high, y0, 1.15, true)
			_s.box(a - 0.1, high + 0.06, 0, b + 0.1, high + 0.15, 0.55, rained(Vector2(GREY, 0.85), high + 0.15), tint(_trim, 0.9))
		Look.ARCHES:
			var count := maxi(1, int(wide / 2.5))
			var step := wide / count
			var half := minf(0.62, step * 0.32)
			var low := y0 + 0.85
			var spring := y1 - 0.75 - half                          # where the arch starts
			for i in count:
				var mid := step * (i + 0.5)
				_s.front(step * i, y0, mid - half, y1, 0, code, paint)
				_s.front(mid + half, y0, step * (i + 1), y1, 0, code, paint)
				_s.front(mid - half, y0, mid + half, low, 0, rained(_face, low), paint)
				_arch(mid, half, spring, y1, code, paint)
				_reveal(mid - half, low, mid + half, spring, 0.14, paint, false)
				_pane(mid - half, low, mid + half, spring + half, -0.13, 0.0, y0, _rng.randf())
				var f := tint(_frame, 0.0)
				for x: float in [mid - half, mid - 0.03, mid + half - 0.06]:
					_s.box(x, low, -0.12, x + 0.06, spring + (half if absf(x + 0.03 - mid) < 0.1 else 0.1), -0.07, Vector2(SMOOTH, 1.0), f, false, false)
				_s.box(mid - half, spring - 0.03, -0.12, mid + half, spring + 0.03, -0.065, Vector2(SMOOTH, 1.0), f)
				_s.box(mid - half - 0.08, low - 0.08, 0, mid + half + 0.08, low, 0.08, Vector2(GREY, 0.8), tint(_trim, _dirt))
		Look.GALLERY:                                             # the rooms stand back behind a balcony with pillars
			var deep := 1.25
			_s.quad(Vector3(0, y0 + 0.1, 0), Vector3(wide, y0 + 0.1, 0), Vector3(wide, y0 + 0.1, -deep), Vector3(0, y0 + 0.1, -deep), Vector3.UP, 0, 0, wide, deep, Vector2(FLOOR, 0.4), Color(0.62, 0.36, 0.28, 0.3))
			_s.quad(Vector3(0, y1 - 0.12, -deep), Vector3(wide, y1 - 0.12, -deep), Vector3(wide, y1 - 0.12, 0), Vector3(0, y1 - 0.12, 0), Vector3.DOWN, 0, 0, wide, deep, _face, tint(WHITE, 0.2))
			_s.quad(Vector3(0, y0, 0), Vector3(0, y0, -deep), Vector3(0, y1, -deep), Vector3(0, y1, 0), Vector3.RIGHT, 0, y0, deep, y1, _face, tint(paint, 0.15))
			_s.quad(Vector3(wide, y0, -deep), Vector3(wide, y0, 0), Vector3(wide, y1, 0), Vector3(wide, y1, -deep), Vector3.LEFT, 0, y0, deep, y1, _face, tint(paint, 0.15))
			var rooms := maxi(1, int(wide / 3.0))
			var step := wide / rooms
			var inner := tint(paint, 0.12)
			for i in rooms:
				var l := step * i
				var r := step * (i + 1)
				var door := l + 0.35
				var a := minf(door + 1.15, r - 0.3)
				var b := r - 0.3
				_s.front(l, y0, door, y1, -deep, _face, inner)
				_s.front(b, y0, r, y1, -deep, _face, inner)
				_s.front(door, y0 + 2.2, b, y1, -deep, _face, inner)
				_s.front(door + 0.85, y0, a, y0 + 2.2, -deep, _face, inner)
				_s.front(a, y0, b, y0 + 0.95, -deep, _face, inner)
				_s.front(door, y0 + 0.1, door + 0.85, y0 + 2.2, -deep - 0.06, Vector2(SMOOTH, 1.0), tint(_frame if _frame.v < 0.6 else WOOD, 0.05))
				if b - a > 0.4:
					_s.box(a - 0.05, y0 + 0.9, -deep, b + 0.05, y0 + 0.95, -deep + 0.05, Vector2(GREY, 0.8), tint(_trim, 0.1))
					_pane(a, y0 + 0.95, b, y0 + 2.2, -deep - 0.02, 0.0, y0, _rng.randf())
					for x: float in [a, lerpf(a, b, 0.5) - 0.03, b - 0.06]:
						_s.box(x, y0 + 0.95, -deep - 0.02, x + 0.06, y0 + 2.2, -deep + 0.03, Vector2(SMOOTH, 1.0), tint(_frame, 0.0), false, false)
			var pillars := maxi(2, roundi(wide / 3.0) + 1)
			for i in pillars:
				var x := lerpf(0.0, wide - 0.26, float(i) / (pillars - 1))
				_s.box(x, y0, -0.26, x + 0.26, y1, 0.0, code, paint, false, false, true)
			_s.front(0, y1 - 0.42, wide, y1, 0, code, paint)
			_s.quad(Vector3(0, y1 - 0.42, -0.2), Vector3(wide, y1 - 0.42, -0.2), Vector3(wide, y1 - 0.42, 0), Vector3(0, y1 - 0.42, 0), Vector3.DOWN, 0, 0, wide, 0.2, _face, tint(paint, 0.3))
			_balusters(0.0, wide, y0 + 0.1, -0.13)
		Look.PANELS:                                              # aluminium panels with open joints, and big panes
			var c := tint(PANELS[int(_paint.g * 97.0) % PANELS.size()], 0.10)
			var skin := Vector2(SMOOTH, 1.0)
			var a := wide * 0.12
			var b := wide * 0.88
			var low := y0 + 0.75
			var high := y1 - 0.55
			_s.front(0, y0, a, y1, 0.06, skin, c)
			_s.front(b, y0, wide, y1, 0.06, skin, c)
			_s.front(a, y0, b, low, 0.06, skin, c)
			_s.front(a, high, b, y1, 0.06, skin, c)
			_reveal(a, low, b, high, 0.10, c, true, 0.06)
			_glazing(a, low, b, high, y0, 1.7, false)
			var joint := Color(0.03, 0.03, 0.03, 0.0)
			for x_: int in int(wide / 1.2) + 1:
				var x := x_ * 1.2
				if x > a and x < b:
					_s.front(x, y0, x + 0.014, low, 0.063, skin, joint)
					_s.front(x, high, x + 0.014, y1, 0.063, skin, joint)
				else:
					_s.front(x, y0, x + 0.014, y1, 0.063, skin, joint)
			for y: float in [y0 + 0.02, low - 0.014, high]:
				_s.front(0, y, wide, y + 0.014, 0.0635, skin, joint)


## Panes in metal frames, side by side.
func _glazing(x0: float, y0: float, x1: float, y1: float, floor_y: float, pitch: float, split: bool) -> void:
	var metal := Color(0.52, 0.53, 0.54, 0.0) if _frame.v > 0.3 else Color(0.09, 0.09, 0.10, 0.0)
	var parts := maxi(1, roundi((x1 - x0) / pitch))
	var step := (x1 - x0) / parts
	for i in parts:
		_pane(x0 + step * i, y0, x0 + step * (i + 1), y1, -0.115, 0.0, floor_y, _rng.randf())
	for i in parts + 1:
		var x := clampf(x0 + step * i - 0.03, x0, x1 - 0.06)
		_s.box(x, y0, -0.11, x + 0.06, y1, -0.06, Vector2(SMOOTH, 1), metal, false, false)
	for y: float in [y0, y1 - 0.06] + ([y0 + (y1 - y0) * 0.68] if split else []):
		_s.box(x0, y, -0.11, x1, y + 0.05, -0.062, Vector2(SMOOTH, 1), metal)


## The wall above a round window: from the curve up to y1.
func _arch(mid: float, half: float, spring: float, y1: float, code: Vector2, paint: Color) -> void:
	const PARTS := 8
	for i in PARTS:
		var a := PI - PI * i / PARTS
		var b := PI - PI * (i + 1) / PARTS
		var p := Vector3(mid + cos(a) * half, spring + sin(a) * half, 0)
		var q := Vector3(mid + cos(b) * half, spring + sin(b) * half, 0)
		_s.quad4(p, q, Vector3(q.x, y1, 0), Vector3(p.x, y1, 0), Vector3(0, 0, 1), code, paint)
		var back := Vector3(0, 0, -0.14)
		var n := Vector3(-cos((a + b) * 0.5), -sin((a + b) * 0.5), 0)
		_s.quad4(p + back, q + back, q, p, n, _face, tint(paint, 0.0))


## A balustrade of cast concrete, painted.
func _balusters(x0: float, x1: float, y: float, z: float) -> void:
	var c := tint(WHITE if _rng.randf() < 0.6 else _trim, _dirt)
	var code := Vector2(GREY, 0.85)
	_s.box(x0, y + 0.80, z - 0.08, x1, y + 0.90, z + 0.08, rained(code, y + 0.9), c, true, true, true)
	_s.box(x0, y, z - 0.07, x1, y + 0.10, z + 0.07, code, c, true, false, true)
	var count := mini(90, int((x1 - x0) / 0.17))
	for i in count:
		var x := lerpf(x0 + 0.09, x1 - 0.09, (i + 0.5) / count)
		_s.lathe(Vector3(x, y + 0.10, z), PackedVector2Array([Vector2(0.034, 0), Vector2(0.056, 0.22), Vector2(0.026, 0.52), Vector2(0.040, 0.70)]), 5, code, c)


func _reveal(x0: float, y0: float, x1: float, y1: float, deep: float, paint: Color, lid := true, out := 0.0) -> void:
	var c := tint(paint, 0.0)
	deep += out
	var first := _s.v.size()
	_s.quad(Vector3(x0, y0, 0), Vector3(x0, y0, -deep), Vector3(x0, y1, -deep), Vector3(x0, y1, 0), Vector3.RIGHT, 0, y0, deep, y1, _face, c)
	_s.quad(Vector3(x1, y0, -deep), Vector3(x1, y0, 0), Vector3(x1, y1, 0), Vector3(x1, y1, -deep), Vector3.LEFT, 0, y0, deep, y1, _face, c)
	_s.quad(Vector3(x0, y0, 0), Vector3(x1, y0, 0), Vector3(x1, y0, -deep), Vector3(x0, y0, -deep), Vector3.UP, x0, 0, x1, deep, _face, c)
	if lid:
		_s.quad(Vector3(x0, y1, -deep), Vector3(x1, y1, -deep), Vector3(x1, y1, 0), Vector3(x0, y1, 0), Vector3.DOWN, x0, 0, x1, deep, _face, c)
	if out != 0.0:
		for i in range(first, _s.v.size()):
			_s.v[i].z += out


func _pane(x0: float, y0: float, x1: float, y1: float, z: float, shape: float, floor_y: float, seed_: float) -> void:
	_g.quad(Vector3(x0, y0, z), Vector3(x1, y0, z), Vector3(x1, y1, z), Vector3(x0, y1, z), Vector3(0, 0, 1),
			0, 0, x1 - x0, y1 - y0, Vector2(x1 - x0, y1 - y0), Color(seed_, shape, clampf((y0 - floor_y) / 4.0, 0, 1), 1))


## The front of a shop, open or behind glass. What stands inside comes from the pictures of furnished rooms.
func _shop_pane(x0: float, x1: float, top: float, z: float, glazed: bool, room: int) -> void:
	_g.quad(Vector3(x0, 0, z), Vector3(x1, 0, z), Vector3(x1, top, z), Vector3(x0, top, z), Vector3(0, 0, 1),
			0, 0, x1 - x0, top, Vector2(x1 - x0, top), Color(_rng.randf(), 1.0 if glazed else 0.5, (room + 0.5) / 16.0, 1))


## The room behind a bay goes with the board above it.
func _room(bay: int, bays: int, kind: int) -> int:
	if kind == Kind.SUPERMARKET:
		return Land.SUPERMARKET_ROOM
	if _signs.is_empty():
		return _rng.randi() % 16
	return Land.rooms[_signs[int((bay + 0.5) / bays * _signs.size())]]


func _window(x0: float, y0: float, x1: float, y1: float, floor_y: float, kind: int) -> void:
	var z := -0.10
	var wood := Vector2(SMOOTH, 1.0)
	var f := tint(_frame, 0.0)
	var e := 0.055
	_pane(x0, y0, x1, y1, -0.125, 0.0, floor_y, _rng.randf())
	_s.front(x0, y0, x1, y0 + e, z, wood, f)
	_s.front(x0, y1 - e, x1, y1, z, wood, f)
	_s.front(x0, y0, x0 + e, y1, z, wood, f)
	_s.front(x1 - e, y0, x1, y1, z, wood, f)
	var parts := maxi(1, roundi((x1 - x0) / 0.62))
	for i in range(1, parts):
		var x := lerpf(x0, x1, float(i) / parts)
		_s.box(x - 0.03, y0, -0.125, x + 0.03, y1, -0.08, wood, f, false, false)
	if y1 - y0 > 1.0:
		_s.front(x0, y1 - 0.38, x1, y1 - 0.33, z + 0.005, wood, f)
	if kind == Kind.HOUSE and _rng.randf() < 0.55:               # security bars
		var y := y0 + 0.16
		while y < y1 - 0.1:
			_s.front(x0, y, x1, y + 0.016, -0.055, wood, Color(0.80, 0.80, 0.78, 0))
			y += 0.16
	_s.box(x0 - 0.07, y0 - 0.07, 0, x1 + 0.07, y0, 0.07, Vector2(GREY, 0.8), tint(_trim, _dirt))
	if _wall.x != BLOCK and _rng.randf() < 0.6:                   # concrete sunshade
		_s.box(x0 - 0.18, y1 + 0.10, 0, x1 + 0.18, y1 + 0.18, 0.48, Vector2(GREY, 0.85), tint(_trim, 0.9))
	if _rng.randf() < (0.30 if kind == Kind.OFFICE else 0.07):
		_aircon(x1 + 0.15, y0 - 0.2)


func _aircon(x: float, y: float) -> void:
	_s.box(x, y, 0.06, x + 0.78, y + 0.54, 0.34, Vector2(SMOOTH, 1.0), Color(0.84, 0.84, 0.81, 0.35))
	_s.front(x + 0.08, y + 0.06, x + 0.52, y + 0.48, 0.345, Vector2(SHUTTER, 1.0), Color(0.22, 0.22, 0.22, 0))


func _door(x0: float, y0: float, x1: float, y1: float) -> void:
	var wood := Vector2(SMOOTH, 1.0)
	var c := tint(_frame if _frame.v < 0.6 else WOOD, 0.1)
	_s.front(x0, y0, x1, y1, -0.11, wood, c)
	for i in 2:
		var x := lerpf(x0, x1, 0.5 * i)
		_s.box(x + 0.09, y0 + 0.15, -0.11, x + 0.47, y0 + 0.9, -0.09, wood, c.darkened(0.2), true, false)
		_s.box(x + 0.09, y0 + 1.05, -0.11, x + 0.47, y1 - 0.15, -0.09, wood, c.darkened(0.2), true, false)
	_s.box(x0 - 0.25, y0 - 0.16, 0, x1 + 0.25, y0, 0.75, Vector2(FLOOR, 0.3), Color(0.72, 0.42, 0.34, 0.3))


## Shop front: bays with open shops, roller shutters or glass, and the name boards above.
func _shop_floor(wide: float, storey: float, kind: int, paint: Color, index: int) -> void:
	var top := storey - (1.35 if kind == Kind.SUPERMARKET else 0.75)
	var bays := maxi(1, roundi(wide / (4.4 if kind == Kind.SUPERMARKET else 3.4)))
	var pier := 0.16
	var step := wide / bays
	_s.front(0, top, wide, storey, 0, rained(_face, storey), paint)
	for i in bays:
		var x0 := step * i + pier
		var x1 := step * (i + 1) - pier
		_s.front(step * i, 0, x0, top, 0, _face, paint)
		_s.front(x1, 0, step * (i + 1), top, 0, _face, paint)
		var pick := _rng.randf()
		match _front:
			Front.SHUTTERS: pick = 0.5 + pick * 0.5
			Front.GLASS: pick *= 0.3
			Front.OPEN: pick = 0.2 + pick * 0.5
		if kind == Kind.SUPERMARKET or pick < 0.22:
			_reveal(x0, 0, x1, top, 0.10, paint)
			_shop_pane(x0, x1, top, -0.09, true, _room(i, bays, kind))
			var metal := Color(0.70, 0.71, 0.72, 0) if kind != Kind.SUPERMARKET else Color(0.16, 0.17, 0.18, 0)
			var parts := maxi(2, roundi((x1 - x0) / 1.15))
			for k in parts + 1:
				var x := lerpf(x0, x1 - 0.06, float(k) / parts)
				_s.box(x, 0, -0.09, x + 0.06, top, -0.04, Vector2(SMOOTH, 1), metal, false, false)
			_s.front(x0, 2.25, x1, 2.33, -0.045, Vector2(SMOOTH, 1), metal)
			_s.front(x0, 0, x1, 0.12, -0.045, Vector2(SMOOTH, 1), metal)
		elif pick < 0.66:
			_reveal(x0, 0, x1, top, 0.18, paint)
			_shop_pane(x0, x1, top, -0.17, false, _room(i, bays, kind))
			_s.box(x0, top - 0.24, -0.17, x1, top, -0.02, Vector2(SHUTTER, 0.9), _shutter_paint())
		else:
			_reveal(x0, 0, x1, top, 0.12, paint)
			_s.front(x0, 0, x1, top, -0.11, Vector2(SHUTTER, 0.9), _shutter_paint())
	# A step along the whole front.
	_s.box(-0.02, -0.16, 0, wide + 0.02, 0, 0.55, Vector2(FLOOR, 0.0), Color(0.95, 0.9, 0.86, 0.4))
	_name_boards(wide, top, storey, kind, index)
	if kind == Kind.SHOP and _rng.randf() < 0.55:                # sheet metal awning on brackets
		var y := top - 0.02
		var c := tint([Color(0.45, 0.60, 0.72), Color(0.66, 0.68, 0.68), Color(0.55, 0.28, 0.22), Color(0.34, 0.52, 0.40)][_rng.randi() % 4], 0.6)
		_s.slope(Vector3(0, y - 0.42, 1.5), Vector3(wide, y - 0.42, 1.5), Vector3(wide, y, 0), Vector3(0, y, 0), Vector2(IRON, 0.7), c)
		_s.slope(Vector3(wide, y - 0.44, 1.5), Vector3(0, y - 0.44, 1.5), Vector3(0, y - 0.02, 0), Vector3(wide, y - 0.02, 0), Vector2(IRON, 0.7), c.darkened(0.3))
		for i in bays + 1:
			var x := clampf(step * i, 0.05, wide - 0.05)
			_s.box(x - 0.02, y - 0.46, 0, x + 0.02, y - 0.42, 1.45, Vector2(SMOOTH, 1), Color(0.3, 0.3, 0.3, 0.3))


## Things for sale in front of the bays, and now and then a lottery seller by the road. `gap` is the space up to the edge of the road.
func _goods(wide: float, gap: float, place: Transform3D, origin: Vector3) -> void:
	var ground := func(x: float, z: float) -> float:
		var p := place * Vector3(x, 0, z)
		return land.call(p.x + origin.x, p.z + origin.z) - p.y
	var put := func(box: Vector4, low: float) -> void:
		if box.z > 0.0:
			_block(box, low + 0.75, 0.3 - low, place)
	var bays := maxi(1, roundi(wide / 3.4))
	var step := wide / bays
	if gap > 1.7:
		for i in bays:
			if _rng.randf() < 0.45:
				var x := step * i + _rng.randf_range(0.3, 0.7) * step
				var low: float = ground.call(x, 0.9)
				put.call(Stalls.before_shop(_s, _rng, x, low), low)
	if gap > 3.2 and _rng.randf() < 0.3:
		var x := _rng.randf_range(0.2, 0.8) * wide
		var z := minf(gap - 1.2, 4.0)
		var low: float = ground.call(x, z)
		put.call(Stalls.lottery(_s, _rng, x, z, low), low)


func _shutter_paint() -> Color:
	return tint([Color(0.62, 0.64, 0.66), Color(0.35, 0.48, 0.62), Color(0.72, 0.70, 0.64), Color(0.32, 0.46, 0.38), Color(0.52, 0.24, 0.20)][_rng.randi() % 5], 0.45)


func _name_boards(wide: float, top: float, storey: float, kind: int, index: int) -> void:
	if _signs.is_empty() or index > 0:
		return
	var step := wide / _signs.size()
	for i in _signs.size():
		var id := _signs[i]
		var size := Land.sign_size(id) * (1.3 if kind == Kind.SUPERMARKET else 1.0)
		var w := minf(step - 0.12, size.x * 1.2)
		var h := minf(size.y, w * size.y / size.x * 1.2)
		if w < 0.8:
			continue
		var y := top + maxf(0.04, (storey - top - h) * 0.5 + 0.1)
		var x0 := step * (i + 0.5) - w * 0.5
		var out := 0.17 if y + h < _tall - 0.35 else _eaves + 0.16    # boards at roof height hang in front of the eaves
		_s.box(x0 - 0.04, y - 0.04, out - 0.17, x0 + w + 0.04, y + h + 0.04, out, Vector2(SMOOTH, 1), Color(0.75, 0.75, 0.74, 0.2), true, true, out > 0.2)
		Land.sign_face(_n, id, Vector3(x0, y, out + 0.006), Vector3(w, 0, 0), Vector3(0, h, 0))


## The small things that collect on a wall here: rain pipes, sagging cables, a meter box, air conditioners, banners and boards that stick out.
func _fittings(wide: float, tall: float, storey: float, levels: int, kind: int, is_front: bool) -> void:
	var plastic := Vector2(SMOOTH, 1.0)
	if wide > 3.0 and _rng.randf() < 0.55:
		var x := 0.18 if _rng.randf() < 0.5 else wide - 0.28
		var c: Color = [Color(0.62, 0.62, 0.60, 0.7), Color(0.74, 0.73, 0.69, 0.6), Color(0.30, 0.20, 0.15, 0.5)][_rng.randi() % 3]
		_s.box(x, 0.1, 0.03, x + 0.10, tall - 0.02, 0.13, plastic, c, false, true, true)
		for y_: int in int(tall / 1.6):
			_s.box(x - 0.03, 0.8 + y_ * 1.6, 0.0, x + 0.13, 0.84 + y_ * 1.6, 0.14, plastic, Color(0.35, 0.35, 0.35, 0.4), true, true)
	if not is_front or kind not in [Kind.SHOP, Kind.OFFICE, Kind.SUPERMARKET]:
		if kind != Kind.HOUSE and _rng.randf() < 0.25:
			_aircon(_rng.randf_range(0.6, maxf(0.7, wide - 1.6)), minf(tall - 1.0, 2.5 + storey * _rng.randi_range(0, levels - 1)))
		return
	var black := Color(0.03, 0.03, 0.03, 0.0)
	for k in _rng.randi_range(1, 4):                              # cables along the front, never quite straight
		var y := storey * _rng.randi_range(1, levels) - _rng.randf_range(0.16, 0.5)
		var spans := maxi(1, roundi(wide / 2.2))
		for i in spans:
			var a := Vector3(wide * i / spans, y - (0.0 if i % 2 == 0 else 0.05), 0.012 + k * 0.004)
			var b := Vector3(wide * (i + 1) / spans, y - (0.05 if i % 2 == 0 else 0.0), a.z)
			_s.quad4(a, b, b + Vector3(0, 0.016, 0), a + Vector3(0, 0.016, 0), Vector3(0, 0, 1), plastic, black)
	if _rng.randf() < 0.6:
		var x := 0.02 if _rng.randf() < 0.5 else wide - 0.34
		_s.box(x, 1.45, 0, x + 0.28, 1.85, 0.12, plastic, Color(0.42, 0.43, 0.42, 0.6))
		_s.box(x + 0.10, 1.85, 0.01, x + 0.13, storey, 0.04, plastic, Color(0.50, 0.50, 0.48, 0.4), false, false)
	if levels < 2:
		return
	if kind == Kind.SHOP and _look != Look.GALLERY and _rng.randf() < 0.6:
		var w := clampf(wide * _rng.randf_range(0.5, 0.95), 2.0, 7.0)      # large printed boards hide the windows of the first floor
		var h := minf(w * 0.25, storey - 0.9)
		var x0 := _rng.randf_range(0.05, maxf(0.06, wide - w - 0.05))
		var y0 := storey + _rng.randf_range(0.55, 0.9)
		_s.box(x0 - 0.03, y0 - 0.03, 0.0, x0 + w + 0.03, y0 + h + 0.03, 0.20, plastic, Color(0.62, 0.62, 0.60, 0.4), true, true)
		_ad(Vector3(x0, y0, 0.206), Vector3(w, 0, 0), h, _rng.randi() % 16, false)
	for level in range(1, levels):
		if _rng.randf() < 0.5:
			_aircon(_rng.randf_range(0.3, maxf(0.4, wide - 1.3)), storey * level + 0.18)
	if _look != Look.GALLERY and _look != Look.PANELS and _rng.randf() < 0.45 or _look == Look.GALLERY and _rng.randf() < 0.55:
		var w := clampf(wide * _rng.randf_range(0.45, 0.9), 1.6, 5.2)     # a printed banner tied to the balcony or the wall
		var x0 := _rng.randf_range(0.05, maxf(0.06, wide - w - 0.05))
		var y0 := storey + (0.16 if _look == Look.GALLERY else 0.05)
		_ad(Vector3(x0, y0, 0.10), Vector3(w, 0, 0), minf(w * 0.25, 0.95), _rng.randi() % 16, false)
	if _rng.randf() < 0.5:                                        # a narrow lit board that sticks out over the pavement
		var x := 0.35 if _rng.randf() < 0.5 else wide - 0.35
		var h := minf(2.4, tall - storey - 0.3)
		if h > 1.2:
			var w := h * 0.25
			var y := storey + 0.35
			var out := 0.22
			_s.box(x - 0.09, y - 0.03, out - 0.02, x + 0.09, y + h + 0.03, out + w + 0.02, plastic, Color(0.70, 0.70, 0.69, 0.2), true, true, true)
			for y1: float in [y + h * 0.2, y + h * 0.8]:
				_s.box(x - 0.02, y1, 0.0, x + 0.02, y1 + 0.04, out, plastic, Color(0.25, 0.25, 0.25, 0.4))
			var art := _rng.randi() % 16
			_ad(Vector3(x - 0.096, y, out), Vector3(0, 0, w), h, art, true)
			_ad(Vector3(x + 0.096, y, out + w), Vector3(0, 0, -w), h, art, true)


## A printed picture from the pages of advertisements: 16 wide ones and 16 tall ones, eight of each on a page.
func _ad(at: Vector3, along: Vector3, h: float, art: int, tall: bool) -> void:
	var k := art % 8
	var u := k * 0.125 if tall else (k % 2) * 0.5
	var t := 0.5 if tall else (k / 2) * 0.125
	var size := Vector2(0.125, 0.5) if tall else Vector2(0.5, 0.125)
	var normal := along.normalized().cross(Vector3.UP)
	_n.quad(at, at + along, at + along + Vector3(0, h, 0), at + Vector3(0, h, 0), normal, u + 0.001, t + size.y - 0.001, u + size.x - 0.001, t + 0.001,
			Vector2(Land.ad_page + art / 8, 1.1 if tall else 0.12), Color.WHITE)


## Porch, balcony, boards on upper floors.
func _front_extras(wide: float, tall: float, storey: float, levels: int, kind: int, gap: float, base: float) -> void:
	var concrete := Vector2(GREY, 0.85)
	var c := tint(_trim, _dirt)
	if kind == Kind.HOUSE and gap > 4.5 and wide > 4.0 and _rng.randf() < 0.75:
		var w := clampf(wide * _rng.randf_range(0.45, 1.0), 3.2, 9.0)
		var x0 := 0.0 if _rng.randf() < 0.5 else wide - w
		var deep := minf(_rng.randf_range(1.8, 3.4), gap - 2.0)
		var y := 2.75
		_s.box(x0, -base - 0.4, 0, x0 + w, 0.0, deep, Vector2(FLOOR, 0.35), Color(0.70, 0.40, 0.32, 0.3), true, false)
		var posts := maxi(2, roundi(w / 2.8) + 1)
		var round_ := _rng.randf() < 0.4
		for i in posts:
			var x := x0 + 0.18 + (w - 0.36) * i / (posts - 1)
			if round_:
				_s.tube(Vector3(x, 0, deep - 0.2), 0.13, 0.11, y, 8, Vector2(SMOOTH, 1), c)
			else:
				_s.box(x - 0.12, 0, deep - 0.32, x + 0.12, y, deep - 0.08, Vector2(PLASTER, 0.95), c, false, false, true)
		if levels > 1 or _rng.randf() < 0.45:                     # concrete slab, a balcony when there is a floor above
			_s.box(x0 - 0.15, y, 0, x0 + w + 0.15, y + 0.18, deep + 0.15, concrete, c)
			if levels > 1:
				_railing(x0 - 0.1, x0 + w + 0.1, y + 0.18, deep + 0.08)
		else:
			var tile := Vector2(TILE if _rng.randf() < 0.6 else ASBESTOS, 0.0)
			var rc := Color(1, 1, 1, 0.6)
			_s.slope(Vector3(x0 - 0.3, y - 0.05, deep + 0.45), Vector3(x0 + w + 0.3, y - 0.05, deep + 0.45), Vector3(x0 + w + 0.3, y + 0.42, 0), Vector3(x0 - 0.3, y + 0.42, 0), tile, rc)
			_s.slope(Vector3(x0 + w + 0.3, y - 0.08, deep + 0.45), Vector3(x0 - 0.3, y - 0.08, deep + 0.45), Vector3(x0 - 0.3, y + 0.39, 0), Vector3(x0 + w + 0.3, y + 0.39, 0), Vector2(SMOOTH, 1), Color(0.75, 0.72, 0.66, 0))
			_s.box(x0 - 0.3, y - 0.2, deep + 0.40, x0 + w + 0.3, y - 0.04, deep + 0.46, Vector2(SMOOTH, 1), tint(WHITE, 0.6))
	elif kind in [Kind.SHOP, Kind.OFFICE] and levels > 1 and _look in [Look.PLAIN, Look.ARCHES] and _rng.randf() < 0.45:
		_s.box(0, storey - 0.05, 0, wide, storey + 0.1, 1.1, concrete, c)
		_railing(0.05, wide - 0.05, storey + 0.1, 1.05)
	if kind == Kind.OFFICE and not _signs.is_empty():
		_name_boards(wide, tall - 1.3, tall, Kind.SUPERMARKET, 0)
	elif kind == Kind.SCHOOL and not _signs.is_empty():
		_name_boards(wide, tall - 1.0, tall, kind, 0)


func _railing(x0: float, x1: float, y: float, z: float) -> void:
	var metal := Vector2(SMOOTH, 1)
	var c := Color(0.82, 0.82, 0.80, 0.4) if _rng.randf() < 0.5 else Color(0.16, 0.15, 0.15, 0.3)
	_s.box(x0, y + 0.92, z - 0.05, x1, y + 0.98, z, metal, c, true, true, true)
	_s.box(x0, y + 0.10, z - 0.04, x1, y + 0.13, z - 0.01, metal, c, true, true, true)
	var bars := mini(60, int((x1 - x0) / 0.16))
	for i in bars + 1:
		var x := lerpf(x0, x1 - 0.02, float(i) / maxi(1, bars))
		_s.box(x, y + 0.1, z - 0.035, x + 0.02, y + 0.94, z - 0.015, metal, c, false, false)
	for x: float in [x0, x1]:
		_s.quad(Vector3(x, y + 0.92, 0), Vector3(x, y + 0.92, z), Vector3(x, y + 0.98, z), Vector3(x, y + 0.98, 0), Vector3.LEFT, 0, 0, z, 0.06, metal, c)
		_s.quad(Vector3(x, y + 0.92, z), Vector3(x, y + 0.92, 0), Vector3(x, y + 0.98, 0), Vector3(x, y + 0.98, z), Vector3.RIGHT, 0, 0, z, 0.06, metal, c)


func _warehouse_side(wide: float, tall: float, main: bool, paint: Color) -> void:
	_s.front(0, 0, wide, 1.1, 0.02, Vector2(GREY, 0.7), Color(0.75, 0.73, 0.70, 0.9))
	_s.front(0, 1.1, wide, tall, 0, rained(_face, tall), paint)
	if main:
		var doors := maxi(1, int(wide / 9.0))
		for i in doors:
			var x := wide * (i + 0.5) / doors
			var w := minf(2.1, wide / doors * 0.4)
			_s.box(x - w - 0.12, 0, 0, x + w + 0.12, 4.32, 0.08, Vector2(SMOOTH, 1), Color(0.3, 0.32, 0.34, 0.3), true, false)
			_s.front(x - w, 0, x + w, 4.2, 0.085, Vector2(SHUTTER, 0.9), _shutter_paint())
		if not _signs.is_empty():
			_name_boards(wide, 4.4, tall, Kind.SUPERMARKET, 0)
	else:
		for i in int(wide / 4.0):
			_pane(4.0 * i + 1.2, tall - 1.5, 4.0 * i + 2.8, tall - 0.8, 0.03, 0.0, 0.0, 0.31)


func _shed_side(wide: float, tall: float, main: bool, paint: Color) -> void:
	_s.front(0, 0, wide, tall, 0, rained(_face, tall), paint)
	if main:
		var w := minf(0.9, wide * 0.7)
		_s.box(wide * 0.5 - w * 0.5, 0, 0, wide * 0.5 + w * 0.5, minf(2.0, tall - 0.2), 0.03, Vector2(IRON_WORN, 0.3), Color(0.55, 0.50, 0.45, 0.6), true, false)


func _roof(box: Vector4, roof: int, kind: int, y: float, index: int, levels: int) -> void:
	_s.clear()
	var hx := box.z
	var hz := box.w
	var turn := Basis.IDENTITY
	if hz > hx:                                                  # the ridge runs along the longer side
		turn = Basis(Vector3.UP, PI / 2)
		hx = box.w
		hz = box.z
	match roof:
		Roof.CLAY_HIP, Roof.CLAY_GABLE:
			var pale := _rng.randf() < 0.3
			var c := Color(1, 1, 1, 0.65).darkened(_rng.randf() * 0.3)
			c.a = 0.7
			_pitched(hx, hz, 0.75, tan(deg_to_rad(25.0)), roof == Roof.CLAY_HIP, Vector2(TILE_PALE if pale else TILE, 0), c, true)
		Roof.ASBESTOS:
			_pitched(hx, hz, 0.6, tan(deg_to_rad(15.0)), false, Vector2(ASBESTOS, 0), Color(0.86, 0.85, 0.82, 1.0), false)
		Roof.METAL:
			var c: Color = [Color(0.50, 0.24, 0.18), Color(0.30, 0.42, 0.55), Color(0.62, 0.64, 0.64), Color(0.28, 0.42, 0.33)][_rng.randi() % 4]
			var plain := kind == Kind.SHED
			_pitched(hx, hz, 0.45 if plain else 0.6, tan(deg_to_rad(11.0)), false, Vector2(IRON_WORN if plain else SHEET, 0.0 if plain else 0.95), Color(0.85, 0.83, 0.8, 0.5) if plain else tint(c, 0.4), false)
		_:
			_flat(hx, hz, roof == Roof.UNFINISHED, kind, index, levels)
	solid.add(_s, _place * Transform3D(turn, Vector3(box.x, y, box.y)))


func _pitched(hx: float, hz: float, over: float, rise: float, hip: bool, tile: Vector2, c: Color, ridge: bool) -> void:
	var ex := hx + over * (1.0 if hip else 0.7)
	var ez := hz + over
	var low := -over * rise
	var top := hz * rise
	var rx := maxf(0.0, hx - hz) if hip else ex
	var a := Vector3(-ex, low, ez); var b := Vector3(ex, low, ez)
	var c2 := Vector3(ex, low, -ez); var d := Vector3(-ex, low, -ez)
	var p := Vector3(-rx, top, 0); var q := Vector3(rx, top, 0)
	_s.slope(a, b, q, p, tile, c)
	_s.slope(c2, d, p, q, tile, c)
	var under := Vector2(SMOOTH, 1)
	var soffit := Color(0.62, 0.58, 0.52, 0.2)
	var fascia := tint(_trim if ridge else Color(0.5, 0.48, 0.45), 0.6)
	if hip:
		_s.slope(b, c2, q, q, tile, c)
		_s.slope(d, a, p, p, tile, c)
	else:
		# Gable walls up to the ridge.
		for s: float in [-1.0, 1.0]:
			var g0 := Vector3(s * hx, 0, s * hz); var g1 := Vector3(s * hx, 0, -s * hz); var g2 := Vector3(s * hx, top, 0)
			_s.quad(g0, g1, g2, g2, Vector3(s, 0, 0), 0, 2.5, hz * 2, 2.5 + top, _side_wall, tint(_side_paint, _dirt * 0.7))
	# Underside, so the eaves are not see-through, and a board along the edge.
	var drop := Vector3(0, -0.05, 0)
	_s.slope(b + drop, a + drop, p + drop, q + drop, under, soffit)
	_s.slope(d + drop, c2 + drop, q + drop, p + drop, under, soffit)
	if hip:
		_s.slope(c2 + drop, b + drop, q + drop, q + drop, under, soffit)
		_s.slope(a + drop, d + drop, p + drop, p + drop, under, soffit)
	var h := Vector3(0, -0.17, 0)
	_s.quad(a + h, b + h, b, a, Vector3(0, 0, 1), 0, 0, ex * 2, 0.17, under, fascia)
	_s.quad(c2 + h, d + h, d, c2, Vector3(0, 0, -1), 0, 0, ex * 2, 0.17, under, fascia)
	if hip:
		_s.quad(b + h, c2 + h, c2, b, Vector3(1, 0, 0), 0, 0, ez * 2, 0.17, under, fascia)
		_s.quad(d + h, a + h, a, d, Vector3(-1, 0, 0), 0, 0, ez * 2, 0.17, under, fascia)
	if ridge:
		var rc := Color(0.80, 0.62, 0.52, 0.9)
		_cap(p, q, tile, rc)
		if hip:
			_cap(a, p, tile, rc); _cap(d, p, tile, rc); _cap(b, q, tile, rc); _cap(c2, q, tile, rc)


## Half round tiles along a ridge.
func _cap(a: Vector3, b: Vector3, tile: Vector2, c: Color) -> void:
	var run := b - a
	if run.length() < 0.2:
		return
	var side := run.cross(Vector3.UP).normalized() * 0.13
	var lift := Vector3(0, 0.10, 0)
	var n0 := (Vector3.UP + side * 5.0).normalized()
	var n1 := (Vector3.UP - side * 5.0).normalized()
	_s.quad(a + side, b + side, b + lift, a + lift, n0, 0, 0, run.length(), 0.16, Vector2(tile.x, 0.7), c)
	_s.quad(b - side, a - side, a + lift, b + lift, n1, 0, 0, run.length(), 0.16, Vector2(tile.x, 0.7), c)


func _flat(hx: float, hz: float, unfinished: bool, kind: int, index: int, levels: int) -> void:
	var concrete := Vector2(DIRTY if unfinished else GREY, 0.3 if unfinished else 0.8)
	var c := Color(0.85, 0.82, 0.78, 1.0) if unfinished else tint(_trim, 0.95)
	var o := 0.35 if unfinished or kind == Kind.HOUSE else 0.12
	_s.box(-hx - o, 0, -hz - o, hx + o, 0.16, hz + o, concrete, c, true, true, true)
	if unfinished:                                               # columns waiting for the next floor
		for ix in range(0, maxi(2, int(hx / 1.9) + 1)):
			for iz in range(0, maxi(2, int(hz / 1.9) + 1)):
				var x := lerpf(-hx + 0.15, hx - 0.15, float(ix) / maxi(1, maxi(2, int(hx / 1.9) + 1) - 1))
				var z := lerpf(-hz + 0.15, hz - 0.15, float(iz) / maxi(1, maxi(2, int(hz / 1.9) + 1) - 1))
				var h := _rng.randf_range(0.2, 0.9)
				_s.box(x - 0.12, 0.16, z - 0.12, x + 0.12, 0.16 + h, z + 0.12, concrete, c, true, false, true)
				for k in 3:
					var dx := -0.08 + 0.08 * k
					_s.box(x + dx, 0.16 + h, z - 0.07 + 0.05 * k, x + dx + 0.016, 0.9 + h, z - 0.054 + 0.05 * k, Vector2(RUST, 0), Color(0.6, 0.45, 0.4, 0), false, false, true)
	else:                                                        # parapet
		var h := _rng.randf_range(0.5, 1.1) if kind != Kind.HOUSE else 0.35
		var w := 0.14
		var pc := tint(_paint, 0.9)
		var x := hx + o
		var z := hz + o
		var wall := rained(_wall, 0.16 + h)
		_s.box(-x, 0.16, z - w, x, 0.16 + h, z, wall, pc, true, false, true)
		_s.box(-x, 0.16, -z, x, 0.16 + h, -z + w, wall, pc, true, false, true)
		_s.box(x - w, 0.16, -z + w, x, 0.16 + h, z - w, wall, pc, true, false, true)
		_s.box(-x, 0.16, -z + w, -x + w, 0.16 + h, z - w, wall, pc, true, false, true)
	if index == 0 and (levels > 1 or _rng.randf() < 0.5):         # plastic water tank on a stand
		var x := _rng.randf_range(-0.6, 0.6) * hx
		var z := _rng.randf_range(-0.6, 0.6) * hz
		var c2 := Color(0.05, 0.05, 0.055, 0.4) if _rng.randf() < 0.6 else Color(0.10, 0.22, 0.42, 0.3)
		_s.box(x - 0.6, 0.16, z - 0.6, x + 0.6, 0.75, z + 0.6, concrete, c, true, false, true)
		_s.tube(Vector3(x, 0.75, z), 0.55, 0.55, 1.05, 10, Vector2(SMOOTH, 1), c2)
		_s.tube(Vector3(x, 1.80, z), 0.55, 0.20, 0.20, 10, Vector2(SMOOTH, 1), c2, true)


## Solid box for physics.
func _block(box: Vector4, top: float, sink: float, place: Transform3D) -> void:
	var p := PackedVector3Array([
		Vector3(box.x - box.z, -sink, box.y - box.w), Vector3(box.x + box.z, -sink, box.y - box.w), Vector3(box.x + box.z, -sink, box.y + box.w), Vector3(box.x - box.z, -sink, box.y + box.w),
		Vector3(box.x - box.z, top, box.y - box.w), Vector3(box.x + box.z, top, box.y - box.w), Vector3(box.x + box.z, top, box.y + box.w), Vector3(box.x - box.z, top, box.y + box.w)])
	p = place * p
	for f: Array in [[0, 1, 5, 4], [1, 2, 6, 5], [2, 3, 7, 6], [3, 0, 4, 7], [4, 5, 6, 7]]:
		hard.append(p[f[0]]); hard.append(p[f[1]]); hard.append(p[f[2]])
		hard.append(p[f[0]]); hard.append(p[f[2]]); hard.append(p[f[3]])


## The cheap version for the distance: plain walls with painted windows and the right roof shape.
func build_far(pen: Pen, b: PackedFloat32Array, at: int, rects: PackedFloat32Array, origin: Vector3) -> void:
	var kind := int(b[at + 4])
	var roof := int(b[at + 5])
	var floors := maxi(1, int(b[at + 6]))
	_rng.seed = int(b[at + 9]) + 1
	_style(kind, roof)
	var basis := Basis(Vector3.UP, -b[at + 3])
	var tall := _height(kind, floors) + 0.3
	var code := rained(_wall, tall) + Vector2(0, 2.0 if kind != Kind.WAREHOUSE and kind != Kind.SHED else 0.0)
	var plain := Vector2(rained(_side_wall, tall).x, _side_wall.y + (code.y - _wall.y))
	var paint := tint(_paint, _dirt)
	var side_paint := tint(_side_paint, _dirt)
	var first := int(b[at + 10])
	for r in range(first, first + int(b[at + 11])):
		var hx := rects[r * 4 + 2]
		var hz := rects[r * 4 + 3]
		var t := Transform3D(basis, Vector3(rects[r * 4], b[at + 1], rects[r * 4 + 1]) - origin)
		var sink := -b[at + 14] - 0.4
		_s.clear()
		var front := int(b[at + 7])
		for side in 4:                                            # the same order as in _side: north, east, south, west
			var out: Vector3 = [Vector3(0, 0, -1), Vector3(1, 0, 0), Vector3(0, 0, 1), Vector3(-1, 0, 0)][side]
			var right := Vector3(out.z, 0, -out.x)
			var wide := hx if side % 2 == 0 else hz
			var mid := out * (hz if side % 2 == 0 else hx)
			var l := mid - right * wide
			var e := mid + right * wide
			_s.quad(l + Vector3(0, sink, 0), e + Vector3(0, sink, 0), e + Vector3(0, tall, 0), l + Vector3(0, tall, 0), out, 0, sink, wide * 2, tall,
					code if side == front else plain, paint if side == front else side_paint)
		pen.add(_s, t)
		_s.clear()
		var turn := Basis.IDENTITY
		if hz > hx:
			turn = Basis(Vector3.UP, PI / 2)
			var keep := hx
			hx = hz
			hz = keep
		if roof >= Roof.FLAT:
			_s.quad(Vector3(-hx, 0.1, hz), Vector3(hx, 0.1, hz), Vector3(hx, 0.1, -hz), Vector3(-hx, 0.1, -hz), Vector3.UP, 0, 0, hx * 2, hz * 2, Vector2(DIRTY, 0), Color(0.8, 0.78, 0.74, 1))
		else:
			var tile: Vector2 = [Vector2(TILE, 0), Vector2(TILE, 0), Vector2(ASBESTOS, 0), Vector2(IRON_WORN, 0)][roof]
			var rise := 0.46 if roof < Roof.ASBESTOS else 0.24
			var hip := roof == Roof.CLAY_HIP
			var over := 0.6
			var ex := hx + over; var ez := hz + over; var low := -over * rise; var top := hz * rise
			var rx := maxf(0.0, hx - hz) if hip else ex
			var a := Vector3(-ex, low, ez); var e := Vector3(ex, low, ez); var f := Vector3(ex, low, -ez); var d := Vector3(-ex, low, -ez)
			var p := Vector3(-rx, top, 0); var q := Vector3(rx, top, 0)
			var c := Color(0.92, 0.90, 0.88, 0.6)
			_s.slope(a, e, q, p, tile, c)
			_s.slope(f, d, p, q, tile, c)
			_s.slope(e, f, q, q, tile if hip else code, c if hip else paint)
			_s.slope(d, a, p, p, tile if hip else code, c if hip else paint)
		pen.add(_s, t * Transform3D(turn, Vector3(0, tall, 0)))
