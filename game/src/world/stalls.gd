class_name Stalls
## What stands in front of shops here: king coconuts, gas cylinders, crates of fruit, sacks of rice, ice cream freezers, buckets and
## lottery stands. Drawn in wall space like the shop itself: x along the wall, y up from the shop floor, z towards the road.
## `low` is the height of the ground at that spot, which is below the shop floor.

const PLAIN := Vector2(Buildings.SMOOTH, 1)
const FRUIT := [Color(0.85, 0.42, 0.05), Color(0.86, 0.66, 0.10), Color(0.52, 0.12, 0.08), Color(0.30, 0.44, 0.12), Color(0.42, 0.20, 0.34), Color(0.74, 0.60, 0.42)]
const TOYS := [Color(0.80, 0.10, 0.10), Color(0.08, 0.28, 0.66), Color(0.10, 0.50, 0.24), Color(0.90, 0.62, 0.06), Color(0.78, 0.26, 0.50)]

enum Thing { COCONUTS, GAS, CRATES, FREEZER, SACKS, BUCKETS }


## Something for sale around x. Returns the space to block as (x, z, half width, half depth), or no size when nothing blocks.
static func before_shop(pen: Pen, rng: RandomNumberGenerator, x: float, low: float) -> Vector4:
	match rng.randi() % Thing.size():
		Thing.COCONUTS: return _coconuts(pen, rng, x, low)
		Thing.GAS: return _gas(pen, rng, x, low)
		Thing.CRATES: return _crates(pen, rng, x, low)
		Thing.FREEZER: return _freezer(pen, rng, x, low)
		Thing.SACKS: return _sacks(pen, rng, x, low)
	return _buckets(pen, rng, x, low)


static func _ball(pen: Pen, at: Vector3, r: float, tall: float, color: Color) -> void:
	pen.lathe(at, PackedVector2Array([Vector2(0.01, 0), Vector2(r * 0.72, tall * 0.14), Vector2(r, tall * 0.45), Vector2(r * 0.80, tall * 0.80), Vector2(0.01, tall)]), 8, PLAIN, color)


static func _coconuts(pen: Pen, rng: RandomNumberGenerator, x: float, low: float) -> Vector4:
	for i in 13:
		var under := i < 9
		var p := Vector3(x + (i % 3 - 1) * 0.21, low, 0.75 + (i / 3) * 0.20) if under else Vector3(x + ((i - 9) % 2 - 0.5) * 0.21, low + 0.19, 0.85 + ((i - 9) / 2) * 0.20)
		_ball(pen, p + Vector3(rng.randf_range(-0.02, 0.02), 0, rng.randf_range(-0.02, 0.02)), 0.12, 0.25, Color(0.62, 0.30, 0.06, 0.25).darkened(rng.randf() * 0.45))
	return Vector4(x, 0.95, 0.35, 0.32)


static func _gas(pen: Pen, rng: RandomNumberGenerator, x: float, low: float) -> Vector4:
	var color := Color(0.05, 0.22, 0.52, 0.35) if rng.randf() < 0.6 else Color(0.86, 0.62, 0.04, 0.35)
	var count := rng.randi_range(3, 6)
	for i in count:
		var p := Vector3(x + (i % 3 - 1) * 0.34, low, 0.78 + (i / 3) * 0.34)
		pen.lathe(p, PackedVector2Array([Vector2(0.12, 0), Vector2(0.155, 0.06), Vector2(0.155, 0.40), Vector2(0.09, 0.50), Vector2(0.05, 0.52)]), 8, PLAIN, color)
		pen.tube(p + Vector3(0, 0.50, 0), 0.10, 0.10, 0.11, 8, PLAIN, color.darkened(0.2))
	return Vector4(x, 0.95, 0.52, 0.34)


static func _crates(pen: Pen, rng: RandomNumberGenerator, x: float, low: float) -> Vector4:
	var wood := Color(0.52, 0.38, 0.22, 0.4)
	for i in 3:
		var left := x + (i - 1.0) * 0.52 - 0.24
		var high := rng.randi_range(1, 3) * 0.26
		pen.box(left, low, 0.62, left + 0.48, low + high, 1.0, PLAIN, wood.darkened(rng.randf() * 0.3), true, false, true)
		var color := FRUIT[rng.randi() % FRUIT.size()] as Color
		for k in 8:
			_ball(pen, Vector3(left + 0.08 + (k % 4) * 0.107, low + high - 0.03, 0.72 + (k / 4) * 0.16), 0.062, 0.12, Buildings.tint(color.darkened(rng.randf() * 0.25), 0.1))
	return Vector4(x, 0.81, 0.78, 0.2)


static func _freezer(pen: Pen, rng: RandomNumberGenerator, x: float, low: float) -> Vector4:
	var stripe := TOYS[rng.randi() % TOYS.size()] as Color
	pen.box(x - 0.58, low + 0.05, 0.60, x + 0.58, low + 0.87, 1.18, PLAIN, Color(0.90, 0.91, 0.92, 0.2), true, false, true)
	pen.front(x - 0.58, low + 0.33, x + 0.58, low + 0.70, 1.184, PLAIN, Buildings.tint(stripe, 0.1))
	pen.box(x - 0.53, low + 0.87, 0.65, x + 0.53, low + 0.90, 1.13, PLAIN, Color(0.16, 0.22, 0.26, 0.0), true, false, true)
	return Vector4(x, 0.89, 0.58, 0.29)


static func _sacks(pen: Pen, rng: RandomNumberGenerator, x: float, low: float) -> Vector4:
	for i in 3:
		var p := Vector3(x + (i - 1) * 0.42, low, 0.82 + rng.randf_range(-0.05, 0.05))
		var cloth := Color(0.80, 0.78, 0.70, 0.35).darkened(rng.randf() * 0.2)
		pen.lathe(p, PackedVector2Array([Vector2(0.17, 0), Vector2(0.21, 0.12), Vector2(0.20, 0.42), Vector2(0.23, 0.50), Vector2(0.17, 0.48), Vector2(0.01, 0.46)]), 8, PLAIN, cloth)
		pen.lathe(p, PackedVector2Array([Vector2(0.175, 0.475), Vector2(0.09, 0.53), Vector2(0.01, 0.55)]), 8, PLAIN, [Color(0.86, 0.82, 0.70, 0.1), Color(0.62, 0.34, 0.12, 0.1), Color(0.70, 0.14, 0.05, 0.1)][i])
	return Vector4(x, 0.82, 0.62, 0.22)


static func _buckets(pen: Pen, rng: RandomNumberGenerator, x: float, low: float) -> Vector4:
	for i in 3:
		var color := Buildings.tint(TOYS[rng.randi() % TOYS.size()], 0.05)
		for k in rng.randi_range(2, 5):
			pen.tube(Vector3(x + (i - 1) * 0.38, low + k * 0.09, 0.80), 0.12, 0.165, 0.27, 9, PLAIN, color.darkened(0.08 * (k % 2)))
	return Vector4.ZERO


## A lottery seller's desk under an umbrella, facing the road, standing on the ground at (x, z).
static func lottery(pen: Pen, rng: RandomNumberGenerator, x: float, z: float, low: float) -> Vector4:
	var paint := Buildings.tint((TOYS[rng.randi() % TOYS.size()] as Color).darkened(0.35), 0.5)
	pen.box(x - 0.55, low, z - 0.30, x + 0.55, low + 0.78, z + 0.18, PLAIN, paint, true, false, true)
	var desk := low + 0.80
	pen.slope(Vector3(x - 0.55, desk, z + 0.18), Vector3(x + 0.55, desk, z + 0.18), Vector3(x + 0.55, desk + 0.44, z - 0.10), Vector3(x - 0.55, desk + 0.44, z - 0.10), PLAIN, Color(0.92, 0.92, 0.90, 0.1))
	var up := Vector3(0, 0.44, -0.28)
	for row in 4:                                                 # strips of tickets
		for i in 8:
			var a := Vector3(x - 0.52 + i * 0.13, desk + 0.006, z + 0.186) + up * (0.03 + row * 0.24)
			pen.slope(a, a + Vector3(0.115, 0, 0), a + Vector3(0.115, 0, 0) + up * 0.20, a + up * 0.20, PLAIN, Buildings.tint((TOYS[(row * 3 + i / 2) % TOYS.size()] as Color).lightened(0.25), 0.0))
	pen.tube(Vector3(x, low, z - 0.38), 0.022, 0.022, 2.25, 5, PLAIN, Color(0.7, 0.7, 0.7, 0.2))
	var top := Vector3(x, low + 2.28, z - 0.20)
	for k in 8:
		var a := TAU * k / 8.0
		var b := TAU * (k + 1) / 8.0
		var pa := top + Vector3(cos(a) * 1.05, -0.34, sin(a) * 1.05)
		var pb := top + Vector3(cos(b) * 1.05, -0.34, sin(b) * 1.05)
		var color := paint if k % 2 == 0 else Color(0.90, 0.88, 0.82, 0.2)
		var out := Vector3(cos((a + b) * 0.5) * 0.3, 0.95, sin((a + b) * 0.5) * 0.3).normalized()
		pen.quad(pb, pa, top, top, out, 0, 0, 1, 1, PLAIN, color)
		pen.quad(pa, pb, top, top, -out, 0, 0, 1, 1, PLAIN, color.darkened(0.35))
	return Vector4(x, z - 0.06, 0.55, 0.24)
