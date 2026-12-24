extends Streamer
## An empty flat world for tests and drawings of single movements, so that the map does not have to load.
## FlatWorld.build(owner) puts it in place of the real one, with a player, a crowd and traffic that stay empty.


var water := -INF                                                 # height of the water everywhere


class NoCrowd extends Crowd:
	func _spot(_eye: Vector3, _first: bool) -> Dictionary:
		return {}


class NoTraffic extends Traffic:
	func _fill(_eye: Vector3) -> void:
		pass


static func build(owner_: Node3D) -> void:
	Game.define_controls()
	Land.prepare()
	Person.prepare()
	var world: Streamer = load("res://tests/flat.gd").new()
	Game.streamer = world
	owner_.add_child(world)
	var ground := StaticBody3D.new()
	var shape := CollisionShape3D.new()
	shape.shape = WorldBoundaryShape3D.new()
	ground.add_child(shape)
	owner_.add_child(ground)
	Game.player = Player.new()
	Game.traffic = NoTraffic.new()
	Game.crowd = NoCrowd.new()
	for n: Node in [Game.player, Game.traffic, Game.crowd]:
		owner_.add_child(n)


## A block to climb on: `at` is the middle of its foot.
static func block(owner_: Node3D, at: Vector3, extent: Vector3) -> void:
	var b := StaticBody3D.new()
	var shape := CollisionShape3D.new()
	var box := BoxShape3D.new()
	box.size = extent
	shape.shape = box
	b.add_child(shape)
	var m := MeshInstance3D.new()
	var mesh := BoxMesh.new()
	mesh.size = extent
	var look := StandardMaterial3D.new()
	look.albedo_color = Color(0.66, 0.55, 0.42)
	mesh.material = look
	m.mesh = mesh
	b.add_child(m)
	b.position = at + Vector3(0, extent.y * 0.5, 0)
	owner_.add_child(b)


static func car(kind: String, at: Transform3D, driver := true) -> Vehicle:
	var rng := RandomNumberGenerator.new()
	rng.seed = 4
	var v := Vehicle.make(kind, rng)
	v.freeze = true
	Game.traffic.add_child(v)
	Game.traffic.parked.append(v)
	v.global_transform = at
	if driver:
		Traffic.seat_driver(v, rng)
		v.engine_on = true
	return v


## Somebody standing in the street.
static func person(who: String, at: Vector3) -> Crowd.Walker:
	var p := Person.make(who)
	Game.crowd.add_child(p)
	p.global_position = at
	p.idle()
	var w := Game.crowd.adopt(p)
	w.mood = Crowd.Mood.STANDS
	w.left = 99.0
	return w


func _ready() -> void:
	pass


func _process(_dt: float) -> void:
	pass


func _exit_tree() -> void:
	pass


func ready_at(_p: Vector3) -> bool:
	return true


func is_settled() -> bool:
	return true


func height_at(_p: Vector3) -> float:
	return 0.0


func water_at(_p: Vector3) -> float:
	return water
