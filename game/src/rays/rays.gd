class_name Rays
extends Node
## Light that bounces between walls, streets, trees and vehicles, and what shiny surfaces mirror, found by tracing rays.
## This node gives the ray tracer the squares of the map round the eye, the vehicles and people near it, and the light of the hour.
##
## The engine's own ray tracing needs Vulkan, which Macs do not have. This one is a compute shader and runs on Metal.

const REACH := 2                                                 # squares on each side of the one the eye is in
const SIDE := REACH * 2 + 1
const VEHICLES := 26
const PEOPLE := 12

const CHANNELS: Array[Vector4] = [Vector4(1, 0, 0, 0), Vector4(0, 1, 0, 0), Vector4(0, 0, 1, 0), Vector4(0, 0, 0, 1), Vector4(0.333, 0.333, 0.333, 0)]

static var _solid: Shader
static var _solid_both: Shader

var effect: RayEffect
var on := false
var _holds: Array[RaySquare] = []                                # what each slot has now
var _light := Texture2DRD.new()
var _mirror := Texture2DRD.new()
var _shown := Vector2i.ZERO


func _ready() -> void:
	process_mode = Node.PROCESS_MODE_ALWAYS
	process_priority = 100                                       # after the vehicles and the camera have moved
	_holds.resize(SIDE * SIDE)
	RenderingServer.global_shader_parameter_set("rays", 0.0)


func _exit_tree() -> void:
	turn(false)


## Switch the ray tracer on or off.
func turn(to: bool) -> void:
	if to == on:
		return
	on = to
	var world := Game.atmosphere
	if to:
		effect = RayEffect.new()
		var list := Compositor.new()
		list.compositor_effects = [effect]
		world.holder.compositor = list
		_holds.fill(null)
		_shown = Vector2i.ZERO
	else:
		RenderingServer.global_shader_parameter_set("rays", 0.0)
		RenderingServer.global_shader_parameter_set("ray_light", null)
		RenderingServer.global_shader_parameter_set("ray_mirror", null)
		_light = Texture2DRD.new()
		_mirror = Texture2DRD.new()
		if world and is_instance_valid(world):
			world.holder.compositor = null
		effect = null


static func slot_of(c: Vector2i) -> int:
	return posmod(c.y, SIDE) * SIDE + posmod(c.x, SIDE)


func _process(_dt: float) -> void:
	if not on:
		return
	var eye := get_viewport().get_camera_3d()
	if eye == null:
		return
	effect.lock.lock()
	_give_squares(eye.global_position)
	_give_movers(eye.global_position)
	var a := Game.atmosphere
	effect.sun = a.light_from()
	effect.sun_light = a.light_colour()
	effect.sky_light = a.sky_colour()
	effect.night = a.darkness
	var size := effect.results_size
	var results := effect.results
	effect.lock.unlock()
	if size != _shown:                                           # new textures: point the materials at them
		_shown = size
		_light = Texture2DRD.new()
		_mirror = Texture2DRD.new()
		_light.texture_rd_rid = results[0]
		_mirror.texture_rd_rid = results[1]
		RenderingServer.global_shader_parameter_set("ray_light", _light)
		RenderingServer.global_shader_parameter_set("ray_mirror", _mirror)
		RenderingServer.global_shader_parameter_set("rays", 1.0)
		RenderingServer.call_on_render_thread(effect.forget_old)


func _give_squares(eye: Vector3) -> void:
	var middle := Land.chunk_of(eye)
	for dz in range(-REACH, REACH + 1):
		for dx in range(-REACH, REACH + 1):
			var c := middle + Vector2i(dx, dz)
			var slot := slot_of(c)
			var chunk: Chunk = Game.streamer.chunks.get(c)
			var square := chunk.rays if chunk and chunk.is_inside_tree() else null
			if _holds[slot] == square:
				continue
			_holds[slot] = square
			effect.uploads = effect.uploads.filter(func(u: Array) -> bool: return u[0] != slot)
			if square:
				effect.uploads.append([slot, square])
			for k in 4:
				effect.table[slot * 4 + k] = [c.x, c.y, square.leaves, 1][k] if square else 0


## Vehicles as two boxes each, people as one: five rows of four numbers. The nearest come first, in case there are too many.
func _give_movers(eye: Vector3) -> void:
	var out := PackedFloat32Array()
	var cars := _nearest(Game.traffic.all() if Game.traffic else [], eye, 110.0, VEHICLES)
	for v: Vehicle in cars:
		var b := v.size
		var t := v.global_transform
		var tall := b.size.y
		var colour := RaySquare.packed(v.colour.srgb_to_linear())
		if b.size.x < 1.0:                                        # two wheels
			_mover(out, t, b.position + b.size * Vector3(0.5, 0.45, 0.5), b.size * Vector3(0.20, 0.30, 0.42), colour)
			continue
		_mover(out, t, b.position + Vector3(b.size.x * 0.5, tall * 0.38, b.size.z * 0.5), Vector3(b.size.x * 0.48, tall * 0.23, b.size.z * 0.49), colour)
		_mover(out, t, b.position + Vector3(b.size.x * 0.5, tall * 0.79, b.size.z * 0.56), Vector3(b.size.x * 0.40, tall * 0.19, b.size.z * 0.30), RaySquare.packed(Color(0.06, 0.065, 0.07)))
	var people: Array = []
	if Game.crowd:
		for w in Game.crowd.walkers:
			people.append(w.body)
	if Game.player and Game.player.body and Game.player.body.visible:
		people.append(Game.player.body)
	for p: Node3D in _nearest(people, eye, 30.0, PEOPLE):
		_mover(out, p.global_transform.orthonormalized(), Vector3(0, 0.90, 0), Vector3(0.19, 0.84, 0.13), RaySquare.packed(Color(0.16, 0.13, 0.11)))
	effect.movers = out


static func _nearest(all: Array, eye: Vector3, reach: float, most: int) -> Array:
	var near := all.filter(func(n: Variant) -> bool: return is_instance_valid(n) and n.is_inside_tree() and n.global_position.distance_squared_to(eye) < reach * reach)
	near.sort_custom(func(a: Node3D, b: Node3D) -> bool: return a.global_position.distance_squared_to(eye) < b.global_position.distance_squared_to(eye))
	return near.slice(0, most)


static func _mover(out: PackedFloat32Array, t: Transform3D, middle: Vector3, half: Vector3, colour: float) -> void:
	var at := t * middle
	var b := t.basis
	out.append_array(PackedFloat32Array([at.x, at.y, at.z, half.length(), b.x.x, b.x.y, b.x.z, half.x, b.y.x, b.y.y, b.y.z, half.y,
			b.z.x, b.z.y, b.z.z, half.z, colour, 0, 0, 0]))


## Give every standard material below `node` the traced light.
static func connect_materials(node: Node) -> void:
	for m: MeshInstance3D in node.find_children("*", "MeshInstance3D", true, false):
		if m.material_override is BaseMaterial3D:
			m.material_override = with_rays(m.material_override)
		for i in m.get_surface_override_material_count():
			var used := m.get_surface_override_material(i)
			if used == null and m.mesh:
				used = m.mesh.surface_get_material(i)
			if used is BaseMaterial3D:
				m.set_surface_override_material(i, with_rays(used))


## The same material drawn by solid.gdshader. A standard material has no place to put traced light.
static func with_rays(m: BaseMaterial3D) -> Material:
	if m.shading_mode == BaseMaterial3D.SHADING_MODE_UNSHADED or m.transparency not in [BaseMaterial3D.TRANSPARENCY_DISABLED, BaseMaterial3D.TRANSPARENCY_ALPHA_SCISSOR]:
		return m                                                  # drawn after the traced surfaces, which it does not belong to
	if m.has_meta("rays"):                                       # its copy, kept on the material so that both go together
		return m.get_meta("rays")
	if _solid == null:
		_solid = load("res://src/shaders/solid.gdshader")
		_solid_both = Shader.new()                                # for leaves, canvas and so on, seen from both sides
		_solid_both.code = _solid.code.replace("cull_back", "cull_disabled").replace("#include \"", "#include \"res://src/shaders/")
	var out := ShaderMaterial.new()
	out.shader = _solid if m.cull_mode == BaseMaterial3D.CULL_BACK else _solid_both
	out.resource_name = m.resource_name
	var values := {"albedo": m.albedo_color, "albedo_tex": m.albedo_texture, "metallic": m.metallic, "metallic_tex": m.metallic_texture,
		"roughness": m.roughness, "roughness_tex": m.roughness_texture, "specular": m.metallic_specular,
		"metallic_from": CHANNELS[m.metallic_texture_channel], "roughness_from": CHANNELS[m.roughness_texture_channel],
		"cut": m.alpha_scissor_threshold if m.transparency == BaseMaterial3D.TRANSPARENCY_ALPHA_SCISSOR else 0.0,
		"painted": 1.0 if m.vertex_color_use_as_albedo else 0.0, "repeat": m.uv1_scale, "shift": m.uv1_offset}
	if m.normal_enabled:
		values.merge({"normal_tex": m.normal_texture, "bumps": m.normal_scale})
	if m.clearcoat_enabled:
		values.merge({"coat": m.clearcoat, "coat_roughness": m.clearcoat_roughness})
	if m.emission_enabled:
		values.merge({"emission": m.emission * m.emission_energy_multiplier, "emission_tex": m.emission_texture})
	for name: String in values:
		if values[name] != null:
			out.set_shader_parameter(name, values[name])
	m.set_meta("rays", out)
	return out
