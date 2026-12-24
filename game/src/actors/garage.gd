class_name Garage
## The facts about each kind of vehicle, and its paint.

# force: strongest push in newtons, top: km/h, share: how often it appears in traffic, side: how far from the middle the driver gets out
# (Sri Lanka drives on the left, so the driver sits on the right). seat: driver's hips in metres, for models that do not mark it themselves.
# back: how far the driver leans back, rider: size of the driver, back_seat: hips of passengers,
# legs: how far in front of the hips the feet are, bars and pegs: where the right hand and foot are on handlebars and footrests.
const TYPES := {
	"tuktuk": {"name": "Three-wheeler", "mass": 420.0, "force": 1900.0, "top": 62.0, "share": 34, "sound": "tuk", "seat": Vector3(0, 0.50, -0.33), "rider": 0.92, "back": -0.10, "side": 1.15, "open": true, "steer": 0.62, "bars": Vector3(0.31, 1.00, -0.80), "pegs": Vector3(0.18, 0.36, -0.72), "back_seat": [Vector3(-0.27, 0.62, 0.62), Vector3(0.27, 0.62, 0.62)]},
	"pulsar": {"name": "Pulsar motorbike", "mass": 230.0, "force": 1900.0, "top": 118.0, "share": 36, "sound": "bike", "seat": Vector3(0, 0.76, 0.40), "lean": 0.24, "side": 0.85, "open": true, "steer": 0.55, "bars": Vector3(0.35, 0.99, -0.34), "pegs": Vector3(0.16, 0.42, 0.22)},
	"bus": {"name": "Bus", "mass": 7200.0, "force": 26000.0, "top": 84.0, "share": 6, "sound": "diesel", "side": 1.9, "open": false, "steer": 0.72, "back": 0.05, "rider": 1.0},
	"lorry": {"name": "Lorry", "mass": 4200.0, "force": 17000.0, "top": 86.0, "share": 4, "sound": "diesel", "side": 2.2, "open": false, "steer": 0.62, "back": 0.06, "rider": 1.0},
	"van": {"name": "Buddy van", "mass": 900.0, "force": 4200.0, "top": 112.0, "share": 8, "sound": "car", "side": 1.5, "open": false, "steer": 0.62, "back": 0.1, "rider": 0.95},
	"corolla_e80": {"name": "Corolla KE80", "mass": 960.0, "force": 5200.0, "top": 158.0, "share": 6, "sound": "car", "side": 1.5, "open": false, "steer": 0.60, "back": 0.3, "rider": 0.93},
	"corolla_e70": {"name": "Corolla DX", "mass": 940.0, "force": 5000.0, "top": 152.0, "share": 5, "sound": "car", "side": 1.55, "open": false, "steer": 0.60, "back": 0.28, "rider": 0.94},
	"micra": {"name": "Micra", "mass": 1000.0, "force": 5600.0, "top": 168.0, "share": 8, "sound": "car", "side": 1.55, "open": false, "steer": 0.62, "back": 0.24, "rider": 0.95},
	"tucson": {"name": "Tucson", "mass": 1520.0, "force": 9000.0, "top": 182.0, "share": 4, "sound": "car", "side": 1.65, "open": false, "steer": 0.58, "back": 0.24, "rider": 0.97},
	"sportage": {"name": "Sportage", "mass": 1540.0, "force": 9200.0, "top": 184.0, "share": 4, "sound": "car", "side": 1.65, "open": false, "steer": 0.58, "back": 0.24, "rider": 0.97},
	"chr": {"name": "C-HR", "mass": 1420.0, "force": 8800.0, "top": 188.0, "share": 6, "sound": "car", "side": 1.62, "open": false, "steer": 0.58, "back": 0.24, "rider": 0.97},
	"sedan": {"name": "Mazda 3", "mass": 1300.0, "force": 9400.0, "top": 202.0, "share": 7, "sound": "car", "side": 1.55, "open": false, "steer": 0.58, "back": 0.34, "rider": 0.93},
}
const PAINTS := [Color(0.86, 0.87, 0.87), Color(0.86, 0.87, 0.87), Color(0.70, 0.71, 0.73), Color(0.42, 0.43, 0.45), Color(0.05, 0.05, 0.06), Color(0.06, 0.06, 0.07),
	Color(0.45, 0.04, 0.04), Color(0.05, 0.13, 0.33), Color(0.20, 0.27, 0.30), Color(0.52, 0.46, 0.36), Color(0.32, 0.10, 0.08), Color(0.08, 0.20, 0.16)]
const TUK_PAINTS := [Color(0.62, 0.03, 0.03), Color(0.62, 0.03, 0.03), Color(0.02, 0.10, 0.42), Color(0.02, 0.26, 0.10), Color(0.85, 0.52, 0.02), Color(0.03, 0.03, 0.035)]

const OWN_PAINT := {"lorry": Color(0.035, 0.085, 0.33), "bus": Color(0.75, 0.74, 0.70), "corolla_e70": Color(0.22, 0.05, 0.03)}   # the colour is in the texture

static var _scenes := {}
static var _shared := {}


static func scene(type: String) -> PackedScene:
	if not _scenes.has(type):
		_scenes[type] = load("res://assets/vehicles/%s.glb" % type)
	return _scenes[type]


static func pick(rng: RandomNumberGenerator, small_road: bool) -> String:
	var total := 0
	for t: String in TYPES:
		total += 0 if small_road and t in ["bus", "lorry"] else int(TYPES[t].share)
	var at := rng.randi() % total
	for t: String in TYPES:
		at -= 0 if small_road and t in ["bus", "lorry"] else int(TYPES[t].share)
		if at < 0:
			return t
	return "tuktuk"


static func _solid(name: String, color: Color, rough: float, metal := 0.0) -> StandardMaterial3D:
	if not _shared.has(name):
		var m := StandardMaterial3D.new()
		m.albedo_color = color
		m.roughness = rough
		m.metallic = metal
		_shared[name] = m
	return _shared[name]


## Gives every surface of a vehicle its final look. Returns the lamp materials and the colour of the body: {"front", "rear", "colour"}.
static func dress(model: Node3D, type: String, rng: RandomNumberGenerator) -> Dictionary:
	var paint := StandardMaterial3D.new()
	paint.albedo_color = PAINTS[rng.randi() % PAINTS.size()]
	paint.metallic = 0.25
	paint.metallic_specular = 0.6
	paint.roughness = 0.34
	paint.clearcoat_enabled = true
	paint.clearcoat = 0.9
	paint.clearcoat_roughness = 0.06
	var front := StandardMaterial3D.new()
	front.albedo_color = Color(0.46, 0.48, 0.50)
	front.metallic = 0.55
	front.roughness = 0.14
	front.emission_enabled = true
	front.emission = Color(1.0, 0.93, 0.80)
	front.emission_energy_multiplier = 0.0
	var colour := paint.albedo_color
	var rear := StandardMaterial3D.new()
	rear.albedo_color = Color(0.42, 0.02, 0.02)
	rear.roughness = 0.2
	rear.emission_enabled = true
	rear.emission = Color(1.0, 0.05, 0.02)
	rear.emission_energy_multiplier = 0.0
	for part: MeshInstance3D in model.find_children("*", "MeshInstance3D", true, false):
		for i in part.mesh.get_surface_count():
			var old := part.mesh.surface_get_material(i)
			var role := old.resource_name if old else ""
			var use: Material = null
			if role.begins_with("ROLE_PAINT"): use = _solid(type + "paint", OWN_PAINT[type], 0.45) if OWN_PAINT.has(type) else paint
			elif role.begins_with("ROLE_GLASS"): use = _glass()
			elif role.begins_with("ROLE_RUBBER"): use = _solid("rubber", Color(0.022, 0.022, 0.023), 0.88)
			elif role.begins_with("ROLE_RIM"): use = _solid("rim", Color(0.55, 0.56, 0.58), 0.32, 0.85)
			elif role.begins_with("ROLE_CHROME"): use = _solid("chrome", Color(0.72, 0.73, 0.74), 0.16, 1.0)
			elif role.begins_with("ROLE_BLACK"): use = _solid("black", Color(0.025, 0.025, 0.027), 0.6)
			elif role.begins_with("ROLE_TRIM"): use = _solid("trim", Color(0.13, 0.11, 0.09), 0.85)
			elif role.begins_with("KIT_INTERIOR"): use = _grey_interior(old)
			elif role.begins_with("ROLE_SEAT"): use = _solid("seat", Color(0.10, 0.09, 0.09), 0.8)
			elif role.begins_with("ROLE_LIGHT_F"): use = front
			elif role.begins_with("ROLE_LIGHT_R"): use = rear
			elif role.begins_with("ROLE_LIGHT_A"): use = _solid("amber", Color(0.75, 0.30, 0.03), 0.25)
			elif role.begins_with("ROLE_LIGHT_GLASS"): use = _lens()
			elif role.begins_with("CANVAS"): use = _solid("canvas", Color(0.055, 0.055, 0.058), 0.82)
			elif role == "Tuk_Bdy_02":
				var m := ShaderMaterial.new()
				m.shader = load("res://src/shaders/tuk.gdshader")
				m.set_shader_parameter("albedo_tex", (old as BaseMaterial3D).albedo_texture)
				m.set_shader_parameter("normal_tex", (old as BaseMaterial3D).normal_texture)
				colour = TUK_PAINTS[rng.randi() % TUK_PAINTS.size()]
				m.set_shader_parameter("paint", colour)
				use = m
			if use == null:
				use = old
			if use is BaseMaterial3D and use != front and use != rear:       # the lamps are switched on and off later, so they stay as they are
				use = Rays.with_rays(use)
			if use != old:
				part.set_surface_override_material(i, use)
	if OWN_PAINT.has(type):
		colour = OWN_PAINT[type]
	return {"front": front, "rear": rear, "colour": colour}


## The dashboard borrowed from another car, without its orange trim.
static func _grey_interior(old: Material) -> Material:
	if not _shared.has("kit"):
		var m := old.duplicate() as BaseMaterial3D
		var picture := m.albedo_texture.get_image()
		picture.decompress()
		picture.adjust_bcs(1.0, 1.0, 0.0)
		picture.generate_mipmaps()
		m.albedo_texture = ImageTexture.create_from_image(picture)
		_shared["kit"] = m
	return _shared["kit"]


static func _glass() -> Material:
	if not _shared.has("glass"):
		var m := StandardMaterial3D.new()
		m.albedo_color = Color(0.03, 0.045, 0.045, 0.34)
		m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
		m.roughness = 0.04
		m.metallic_specular = 0.8
		_shared["glass"] = m
	return _shared["glass"]


static func _lens() -> Material:
	if not _shared.has("lens"):
		var m := StandardMaterial3D.new()
		m.albedo_color = Color(0.85, 0.88, 0.9, 0.25)
		m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
		m.roughness = 0.05
		_shared["lens"] = m
	return _shared["lens"]
