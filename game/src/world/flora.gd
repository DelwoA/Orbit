class_name Flora
## The tree models and the rows that place them.

const NAMES := ["coconut", "coconut_b", "broad_a", "broad_b", "broad_c", "banana", "shrub_a", "shrub_b", "banyan"]
enum Species { COCONUT, ARECA, BROAD_A, BROAD_B, BROAD_C, BANANA, SHRUB_A, SHRUB_B, BANYAN }
const NEAR := 46.0                                               # metres: full model up to here
const MID := 150.0                                               # light model up to here, flat picture beyond
# Height, radius and picture size of each model in metres (from pipeline/blender/trees.py).
const SIZE := [Vector3(7.65, 2.145, 7.956), Vector3(4.601, 3.499, 7.278), Vector3(5.027, 2.461, 5.229), Vector3(3.407, 3.003, 6.246),
	Vector3(19.469, 12.001, 24.962), Vector3(2.16, 0.914, 2.247), Vector3(2.615, 2.104, 4.377), Vector3(1.689, 0.87, 1.811), Vector3(20.276, 9.349, 21.088)]

static var near_mesh: Array[ArrayMesh] = []
static var mid_mesh: Array[ArrayMesh] = []
static var far_mesh: Array[ArrayMesh] = []                       # one flat picture per model
static var hedge_mesh: ArrayMesh


static func prepare(near: Material, mid: Material, far: Material, hedge: Material) -> void:
	var f := BinFile.open("res://world/trees.bin")
	for i in NAMES.size():
		var cards: bool = NAMES[i] in ["broad_a", "broad_b", "broad_c", "shrub_a", "banyan"]
		near_mesh.append(_mesh(f, NAMES[i] + "/lod0", near, cards))
		mid_mesh.append(_mesh(f, NAMES[i] + "/lod1", mid, cards))
		var s: float = SIZE[i].z
		var p := Pen.new()
		p.quad(Vector3(-s / 2, 0, 0), Vector3(s / 2, 0, 0), Vector3(s / 2, s, 0), Vector3(-s / 2, s, 0), Vector3(0, 0, 1), 0, 1, 1, 0, Vector2.ZERO, Color(i / 255.0, 0, 0))
		far_mesh.append(p.to_mesh(far))
	hedge_mesh = _hedge(f, hedge)


## Models with cards keep their twig pictures in the first layer; UV2.y marks those faces for the shader.
static func _mesh(f: BinFile, name: String, material: Material, cards: bool) -> ArrayMesh:
	var a := []
	a.resize(Mesh.ARRAY_MAX)
	a[Mesh.ARRAY_VERTEX] = f.vec3s(name + "/v")
	a[Mesh.ARRAY_NORMAL] = f.vec3s(name + "/n")
	var raw := f.floats(name + "/uv")
	var tint := f.floats(name + "/c")
	var count := raw.size() / 3
	var uv := PackedVector2Array(); uv.resize(count)
	var uv2 := PackedVector2Array(); uv2.resize(count)
	var col := PackedColorArray(); col.resize(count)
	for i in count:
		uv[i] = Vector2(raw[i * 3], raw[i * 3 + 1])
		uv2[i] = Vector2(raw[i * 3 + 2], 1.0 if cards and raw[i * 3 + 2] == raw[2] else 0.0)
		col[i] = Color(tint[i * 3], tint[i * 3 + 1], tint[i * 3 + 2])
	a[Mesh.ARRAY_TEX_UV] = uv
	a[Mesh.ARRAY_TEX_UV2] = uv2
	a[Mesh.ARRAY_COLOR] = col
	var index := f.ints(name + "/i")
	for i in range(0, index.size(), 3):                          # glTF winds the other way round
		var k := index[i + 1]
		index[i + 1] = index[i + 2]
		index[i + 2] = k
	a[Mesh.ARRAY_INDEX] = index
	var tool := SurfaceTool.new()
	tool.create_from_arrays(a)
	tool.generate_tangents()
	tool.set_material(material)
	return tool.commit()


## One metre of clipped hedge made from twig cards of the bush model.
static func _hedge(f: BinFile, material: Material) -> ArrayMesh:
	var layer := f.floats("shrub_a/lod0/uv")[2]
	var rng := RandomNumberGenerator.new()
	rng.seed = 4
	var p := Pen.new()
	for i in 64:
		var at := Vector3(rng.randf_range(-0.5, 0.5), rng.randf_range(0.02, 1.45), rng.randf_range(-0.32, 0.32))
		var n := Vector3(rng.randfn(0, 0.8), rng.randfn(0.25, 0.6), 1.0 if i % 2 == 0 else -1.0).normalized()
		if at.y > 1.25:
			n = Vector3(rng.randfn(0, 0.4), 1, rng.randfn(0, 0.4)).normalized()
		var size := rng.randf_range(0.20, 0.32)
		var x := n.cross(Vector3(rng.randfn(0, 0.8), 1, 0.1)).normalized() * size
		var y := n.cross(x).normalized() * size
		var u := 0.5 * (rng.randi() % 2)
		var t := 0.5 * (rng.randi() % 2)
		var c := Color(0.35 + 0.65 * clampf(at.y / 1.4, 0, 1), 0.25 * at.y, rng.randf())
		p.quad(at - x - y, at + x - y, at + x + y, at - x + y, (n + Vector3.UP * 0.5).normalized(), u, t, u + 0.5, t + 0.5, Vector2(layer, 1), c)
	var mesh := p.to_mesh(material)
	var tool := SurfaceTool.new()
	tool.create_from(mesh, 0)
	tool.generate_tangents()
	tool.set_material(material)
	return tool.commit()


## The leaves of every tree as an egg: middle, half its size and colour. For the ray tracer.
static func crowns(t: PackedFloat32Array, origin: Vector3) -> Array[Array]:
	var out: Array[Array] = []
	for at in range(0, t.size(), 6):
		var species := int(t[at + 5])
		var tall := t[at + 3]
		if tall < 1.2:
			continue
		var foot := Vector3(t[at] - origin.x, t[at + 1], t[at + 2] - origin.z)
		var size := Vector3(0.36, 0.30, 0.36) * tall              # broad crowns begin a third of the way up
		var middle := 0.66
		if species in [Species.COCONUT, Species.ARECA]:
			size = Vector3(0.26, 0.13, 0.26) * tall
			middle = 0.86
		elif species in [Species.BANANA, Species.SHRUB_A, Species.SHRUB_B]:
			size = Vector3(0.40, 0.42, 0.40) * tall
			middle = 0.55
		out.append([foot + Vector3(0, tall * middle, 0), size, Color(0.055, 0.095, 0.022)])
	return out


## Splits the trees of a chunk into rows of 16 numbers per model and per 64 m cell.
## Returns { "cells": {Vector3i(cell x, cell z, model): rows}, "far": {model: rows}, "trunks": [foot, radius] }.
static func place(t: PackedFloat32Array, origin: Vector3) -> Dictionary:
	var cells := {}
	var far := {}
	var trunks: Array[Vector4] = []
	for at in range(0, t.size(), 6):
		var species := int(t[at + 5])
		var x := t[at] - origin.x
		var y := t[at + 1]
		var z := t[at + 2] - origin.z
		var tall := t[at + 3]
		var seed_ := absf(fmod(t[at] * 12.9898 + t[at + 2] * 78.233, 1.0))
		var model := species
		var slim := 1.0
		var tint := Color(0.92, 1.10, 0.62)
		match species:
			Species.COCONUT:
				model = 1 if seed_ < 0.22 else 0
				tall *= 0.72 if model == 1 else 1.0
				slim = 0.92
				tint = Color(1.0, 1.05, 0.70)
			Species.ARECA:
				model = 0
				slim = 0.52
				tint = Color(0.80, 1.0, 0.62)
			Species.BROAD_A:
				tint = Color(0.80, 1.10, 0.55)
				slim = 1.25
			Species.BROAD_B:
				tint = Color(0.80, 1.12, 0.55)
				slim = 1.05
			Species.BROAD_C:
				tint = Color(0.78, 1.05, 0.58)
				slim = 1.15
			Species.BANANA: tint = Color(1.12, 1.12, 0.72)
			Species.SHRUB_A: tint = Color(0.75, 1.05, 0.55)
			Species.SHRUB_B: tint = Color(0.95, 1.25, 0.6)
			Species.BANYAN: tint = Color(0.95, 1.05, 0.72)
		var light := 0.82 + 0.36 * absf(fmod(seed_ * 7.31, 1.0))
		var warm := 0.92 + 0.18 * absf(fmod(seed_ * 13.7, 1.0))
		if species in [Species.BROAD_A, Species.BROAD_B, Species.BROAD_C]:
			tall *= 1.18                                          # the canopy map reads the crowns a little low
		var s: float = tall / SIZE[model].x
		var w := s * slim
		var ca := cos(t[at + 4]) * w
		var sa := sin(t[at + 4]) * w
		var row := PackedFloat32Array([ca, 0, sa, x, 0, s, 0, y - 0.06, -sa, 0, ca, z, tint.r * light * warm, tint.g * light, tint.b * light, seed_])
		var key := Vector3i(clampi(int(x / 64.0), 0, 3), clampi(int(z / 64.0), 0, 3), model)
		if not cells.has(key):
			cells[key] = PackedFloat32Array()
		cells[key].append_array(row)
		if tall > 1.4:
			if not far.has(model):
				far[model] = PackedFloat32Array()
			far[model].append_array(row)
		if tall > 4.0 and species != Species.BANANA:
			trunks.append(Vector4(x, y, z, clampf(tall * 0.013, 0.09, 0.9)))
	return {"cells": cells, "far": far, "trunks": trunks}


static func multimesh(mesh: Mesh, rows: PackedFloat32Array) -> MultiMesh:
	var m := MultiMesh.new()
	m.transform_format = MultiMesh.TRANSFORM_3D
	m.use_custom_data = true
	m.mesh = mesh
	m.instance_count = rows.size() / 16
	m.buffer = rows
	return m
