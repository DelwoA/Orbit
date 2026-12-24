extends Node3D
## Runs the game without a window and checks that it behaves:
##   godot --headless --fixed-fps 60 --path game res://tests/run.tscn [-- <part of a test name>]
## What people do (walking, fighting, climbing, getting into vehicles) is tested in moves.gd, without the map.
## Every function that starts with "test_" is a test. The exit code is the number of failed checks.

const PILIYANDALA := Vector3(-2321, 0, -545)
const KESBEWA := Vector3(-306, 0, 148)

var failed := 0
var checks := 0


func _ready() -> void:
	Game.define_controls()
	Land.prepare()
	Roads.prepare()
	Person.prepare()
	Game.atmosphere = Atmosphere.new()
	Game.streamer = Streamer.new()
	Game.player = Player.new()
	Game.traffic = Traffic.new()
	Game.crowd = Crowd.new()
	Game.traffic_amount = 0.0
	for n: Node in [Game.atmosphere, Game.streamer, Game.player]:
		add_child(n)
	await _go(PILIYANDALA)
	add_child(Game.traffic)
	add_child(Game.crowd)
	var only := OS.get_cmdline_user_args()
	for m in get_method_list():
		var title: String = m.name
		if not title.begins_with("test_") or (not only.is_empty() and not title.contains(only[0])):
			continue
		var before := failed
		var from := Time.get_ticks_msec()
		await call(title)
		print("%s %s (%d ms)" % ["ok  " if failed == before else "FAIL", title.trim_prefix("test_").replace("_", " "), Time.get_ticks_msec() - from])
	print("%d checks, %d failed" % [checks, failed])
	get_tree().quit(mini(failed, 100))


func check(good: bool, what: String) -> void:
	checks += 1
	if not good:
		failed += 1
		print("     wrong: ", what)


func _steps(seconds: float) -> void:
	for i in int(seconds * 60.0):
		await get_tree().physics_frame


## Move the player and wait for the map, as fast travel does.
func _go(p: Vector3) -> bool:
	Game.traffic.clear()
	Game.crowd.clear()
	Game.streamer.jump(p)
	var until := Time.get_ticks_msec() + 30000
	while not Game.streamer.is_settled() and Time.get_ticks_msec() < until:
		await get_tree().process_frame
	Game.player.put(p, 0.0)
	await _steps(0.1)
	return Game.streamer.is_settled()


## Wait until the player has got into or out of a vehicle.
func _boarded() -> void:
	var time := 0.0
	while Game.player.boarding and time < 12.0:
		await _steps(0.1)
		time += 0.1
	check(time < 12.0, "getting in or out never ends")


func _out() -> void:
	if Game.player.car:
		Game.player.car.linear_velocity = Vector3.ZERO
	Game.player.leave()
	await _boarded()


## A road without other vehicles, with a car standing on it.
func _car_on_road(kind: String, near: Vector3) -> Vehicle:
	var road := Roads.nearest(near, 200.0, true)
	var dir: Vector3 = road.dir
	var car := Vehicle.make(kind, RandomNumberGenerator.new())
	car.freeze = true
	Game.traffic.add_child(car)
	Game.traffic.parked.append(car)
	var p: Vector3 = road.point
	p.y = Game.streamer.height_at(p) + 0.1
	car.global_transform = Transform3D(Basis.looking_at(Vector3(dir.x, 0, dir.z).normalized()), p)
	await _steps(0.05)
	return car


## Bug caught: cars and people sink into or float above the drawn ground because the collision ground uses other triangles.
func test_collision_ground_matches_the_drawn_ground() -> void:
	var space := get_world_3d().direct_space_state
	var worst := 0.0
	var found := 0
	var rng := RandomNumberGenerator.new()
	rng.seed = 5
	for i in 400:
		var p := PILIYANDALA + Vector3(rng.randf_range(-180, 180), 0, rng.randf_range(-180, 180))
		var y := Game.streamer.height_at(p)
		var hit := space.intersect_ray(PhysicsRayQueryParameters3D.create(Vector3(p.x, y + 0.35, p.z), Vector3(p.x, y - 2.0, p.z), 1))
		if hit.is_empty() or hit.position.y > y + 0.30:           # started inside a wall or a building
			continue
		found += 1
		worst = maxf(worst, absf(hit.position.y - y))
	check(found > 200, "only %d of 400 rays found the ground" % found)
	check(worst < 0.03, "ground is off by %.3f m" % worst)


## Bug caught: a chunk file that is missing or cut short stops the game instead of leaving a gap.
func test_damaged_files_are_refused() -> void:
	var f := FileAccess.open("user://broken.bin", FileAccess.WRITE)
	f.store_buffer(PackedByteArray([200, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8]))
	f.close()
	check(BinFile.open("user://broken.bin") == null, "a damaged file was accepted")
	check(BinFile.open("user://not_there.bin") == null, "a missing file was accepted")
	DirAccess.remove_absolute("user://broken.bin")
	var chunk := Chunk.make(Vector2i(999, 999))
	check(not chunk.build_far(), "a chunk without a file was built")
	chunk.free()


## Bug caught: a landmark that fast travel offers does not load, or drops the player through the ground.
func test_fast_travel_reaches_every_town() -> void:
	for l: Dictionary in Land.info.landmarks:
		if l.group != "town" and l.group != "water" and l.group != "road":
			continue
		var ok := await _go(Vector3(l.x, 0, l.z))
		check(ok, "%s did not load" % l.name)
		check(Game.streamer.ready_at(Game.player.global_position), "%s has no ground" % l.name)
		await _steps(1.0)
		var above := Game.player.global_position.y - Game.streamer.height_at(Game.player.global_position)
		check(above > -0.2 and above < 3.0, "%s: the player stands %.1f m above the ground" % [l.name, above])


## Bug caught: fast travel leaves somebody on foot in the middle of the road, where the next car runs into them.
func test_travellers_arrive_beside_the_road() -> void:
	var moved := 0
	for l: Dictionary in Land.info.landmarks:
		if l.group != "town":
			continue
		var there := Vector3(l.x, 0, l.z)
		await _go(there)
		var spot := Game.player.beside_the_road(there)
		check(Roads.in_lane(there, 0.0), "%s is no longer in the road, so this test shows nothing" % l.name)
		check(not Roads.in_lane(spot, 0.2), "%s: arrives in the road" % l.name)
		check(there.distance_to(spot * Vector3(1, 0, 1)) < 15.0, "%s: arrives %.0f m away" % [l.name, there.distance_to(spot)])
		moved += 1
	check(moved == 4, "%d towns" % moved)
	Game.player.global_position = KESBEWA + Vector3(0, 60, 0)     # where the player waits while the map loads
	check(not Game.traffic._free(KESBEWA + Vector3(3, 0, 0), 1.0), "a vehicle can appear where the player is about to arrive")
	Game.player.put(KESBEWA, 0.0)


## Bug caught: a vehicle that tips over, sinks, jumps about or will not move, turn or stop.
func test_every_vehicle_drives_and_stops() -> void:
	await _go(KESBEWA)
	for kind: String in Garage.TYPES:
		var car := await _car_on_road(kind, KESBEWA)
		Game.player.sit_in(car)
		Game.player.locked = true                                 # the test holds the wheel
		await _steps(1.5)
		check(car.global_basis.y.y > 0.97, "%s does not stand level (%.2f)" % [kind, car.global_basis.y.y])
		var sag := car.global_position.y - Game.streamer.height_at(car.global_position)
		check(absf(sag) < 0.15, "%s rests %.2f m from the ground" % [kind, sag])
		var from := car.global_position
		Game.player.set_physics_process(false)
		car.handbrake = false
		car.throttle = 1.0
		await _steps(3.0)
		var gone := car.global_position.distance_to(from)
		check(gone > 6.0, "%s only moved %.1f m in 3 s" % [kind, gone])
		check(car.speed * 3.6 < car.spec.top * 1.1, "%s went %.0f km/h, above its top speed" % [kind, car.speed * 3.6])
		check(car.global_basis.y.y > 0.85, "%s tipped over" % kind)
		car.throttle = -1.0
		var time := 0.0
		while car.speed > 0.8 and time < 6.0:
			await _steps(0.1)
			time += 0.1
		check(time < 6.0, "%s did not stop" % kind)
		car.throttle = 0.0
		Game.player.set_physics_process(true)
		await _out()
		Game.player.locked = false
		await _steps(0.1)
		Game.traffic.clear()
		await _steps(0.05)


## Bug caught: the player is left inside the car, under the road, or still "driving" after getting out.
func test_getting_in_and_out() -> void:
	await _go(KESBEWA)
	var car := await _car_on_road("sedan", KESBEWA)
	Game.player.put(car.door() + car.global_basis.x * 0.6)
	await _steps(0.3)
	check(Game.player.target == car, "a car right beside the player is not offered")
	Game.player.enter(car)
	await _steps(0.1)
	check(Game.player.target == null, "the screen still offers the car the player gets into")
	await _boarded()
	check(Game.player.car == car and car.driver == Game.player, "the player did not get in")
	check(not car.freeze, "the car is still fixed in place")
	await _out()
	await _steps(0.5)
	check(Game.player.car == null and car.driver == null, "the player did not get out")
	var local := car.global_transform.affine_inverse() * Game.player.global_position
	check(absf(local.x) > car.size.size.x * 0.5, "the player stands inside the car")
	check(absf(Game.player.global_position.y - Game.streamer.height_at(Game.player.global_position)) < 0.6, "the player is not on the ground")
	Game.player.leave()                                           # already on foot
	check(Game.player.car == null and Game.player.boarding == null, "leaving twice broke something")


## Bug caught: walking keys do nothing, or the player walks through walls of houses.
func test_walking() -> void:
	await _go(KESBEWA)
	var from := Game.player.global_position
	Input.action_press("forward")
	await _steps(2.0)
	Input.action_release("forward")
	var gone := Game.player.global_position.distance_to(from)
	check(gone > 4.0 and gone < 7.0, "went %.1f m in 2 s" % gone)


## Bug caught: the red line on the map ends in the wrong place, or freezes the game when no road leads there.
func test_routes() -> void:
	var goal := Vector3(3479, 0, 1341)
	var line := Roads.route(PILIYANDALA, goal)
	check(line.size() > 20, "no route from Piliyandala to Polgasowita")
	if line.size() > 1:
		check(line[-1].distance_to(Vector3(goal.x, line[-1].y, goal.z)) < 60.0, "the route ends %.0f m away" % line[-1].distance_to(goal))
		var astray := 0
		var total := 0.0
		for i in range(1, line.size()):
			total += line[i].distance_to(line[i - 1])
			astray += 1 if Roads.nearest((line[i] + line[i - 1]) * 0.5, 12.0).is_empty() else 0
		check(astray == 0, "%d pieces of the route do not follow a road" % astray)
		check(total < 12000.0, "the route is %.0f m long for 6.1 km" % total)
	# Two places on one road: along that road, not to a junction and back.
	var tried := 0
	for e in Roads.length.size():
		if Roads.length[e] < 200.0 or Roads.edges[e * 8 + 7] == 1:
			continue
		var a := Roads.along(e * 2, Roads.length[e] * 0.4)[0]
		var b := Roads.along(e * 2, Roads.length[e] * 0.6)[0]
		if Roads.nearest(a).edge != e or Roads.nearest(b).edge != e:
			continue                                              # another road runs right beside it
		tried += 1
		var long := _length(Roads.route(a, b))
		check(absf(long - Roads.length[e] * 0.2) < 2.0, "%.0f m by road for two places %.0f m apart on it" % [long, Roads.length[e] * 0.2])
		if tried == 40:
			break
	check(tried == 40, "only %d roads to try" % tried)
	# The first and last pieces follow their road as well.
	var astray := 0
	for i in 60:
		var from: Dictionary = Land.info.places[i * 31]
		var to: Dictionary = Land.info.places[i * 17 + 900]
		line = Roads.route(Vector3(from.x, 0, from.z), Vector3(to.x, 0, to.z))
		check(line.size() > 1, "no route from %s to %s" % [from.name, to.name])
		for k in line.size() - 1:
			for part: float in [0.25, 0.5, 0.75]:
				astray += 1 if Roads.nearest(line[k].lerp(line[k + 1], part), 3.0).is_empty() else 0
	check(astray == 0, "%d points on 60 routes are not on a road" % astray)
	# At the start of a one-way road that leads away from the goal: not down the whole one-way first.
	var longer := 0
	for e in Roads.length.size():
		var at := Roads.nodes[Roads.edges[e * 8]]
		if Roads.edges[e * 8 + 5] == 0 or Roads.length[e] < 150.0 or Roads.nearest(at).edge != e:
			continue
		var back := -Roads.along(e * 2, 0.0)[1]
		line = Roads.route(at, at + back * 400.0)
		if line.size() > 1 and _length(line) > Roads.length[e]:
			var far := Roads.along(e * 2, Roads.length[e])[0]
			longer += 1 if Array(line).any(func(q: Vector3) -> bool: return q.distance_to(far) < 0.5) and _length(Roads.route(at + back * 8.0, at + back * 400.0)) < _length(line) - 100.0 else 0
	check(longer == 0, "%d routes run down a one-way road first" % longer)
	Roads.route(PILIYANDALA, PILIYANDALA)
	Roads.route(PILIYANDALA, Vector3(99999, 0, 99999))


func _length(line: PackedVector3Array) -> float:
	var total := 0.0
	for i in line.size() - 1:
		total += line[i].distance_to(line[i + 1])
	return total


## Bug caught: traffic that jams for good, leaves the road, or sinks.
func test_traffic_keeps_moving() -> void:
	await _go(KESBEWA)
	Game.player.global_position.y += 40.0                         # out of the way
	Game.player.set_physics_process(false)
	Game.traffic_amount = 1.0
	await _steps(4.0)
	check(Game.traffic.rides.size() > 15, "only %d vehicles on the road" % Game.traffic.rides.size())
	var start := {}
	for r in Game.traffic.rides:
		start[r.car] = r.car.global_position
	await _steps(20.0)
	var moved := 0
	var known := 0
	var off_road := 0
	for r in Game.traffic.rides:
		if start.has(r.car):
			known += 1
			moved += 1 if r.car.global_position.distance_to(start[r.car]) > 25.0 else 0
		var road := Roads.nearest(r.car.global_position, 60.0, false)
		if road.is_empty() or Vector2(road.point.x - r.car.global_position.x, road.point.z - r.car.global_position.z).length() > 8.0:
			off_road += 1
	check(known > 5 and moved > known * 0.55, "only %d of %d vehicles got anywhere in 20 s" % [moved, known])
	check(off_road <= 1, "%d vehicles left the road" % off_road)
	Game.traffic_amount = 0.0
	Game.player.set_physics_process(true)


## Bug caught: a crash that leaves traffic frozen in place or throws vehicles into the sky.
func test_hitting_a_parked_car_moves_it() -> void:
	await _go(KESBEWA)
	var other := await _car_on_road("micra", KESBEWA)
	var car := Vehicle.make("sedan", RandomNumberGenerator.new())
	car.freeze = true
	Game.traffic.add_child(car)
	Game.traffic.parked.append(car)
	car.global_transform = other.global_transform.translated(other.global_basis.z * 9.0)
	car.global_position.y = Game.streamer.height_at(car.global_position) + 0.1
	await _steps(0.05)
	Game.player.sit_in(car)
	car.linear_velocity = -car.global_basis.z * 14.0
	var from := other.global_position
	var highest := 0.0
	for i in 120:
		await get_tree().physics_frame
		highest = maxf(highest, other.global_position.y - Game.streamer.height_at(other.global_position))
	check(not other.freeze and other.global_position.distance_to(from) > 0.8, "the parked car moved %.2f m" % other.global_position.distance_to(from))
	check(car.global_position.distance_to(other.global_position) > 2.5, "the two cars are inside each other")
	check(highest < 2.5, "the parked car flew %.1f m up" % highest)
	await _out()


## Triangles wound the wrong way are not drawn. The lines on every road were missing because of that.
func test_road_paint_and_bridges_face_up() -> void:
	var seen := 0
	for file in DirAccess.get_files_at("res://world/chunks"):
		var data := BinFile.open("res://world/chunks/" + file)
		for name: String in ["line", "deck"]:
			if not data.has(name + "_v"):
				continue
			var v := data.floats(name + "_v")
			var index := data.ints(name + "_i")
			var wrong := 0
			for i in range(0, index.size(), 3):
				var a := Vector2(v[index[i] * 5], v[index[i] * 5 + 2])
				var b := Vector2(v[index[i + 1] * 5], v[index[i + 1] * 5 + 2])
				var c := Vector2(v[index[i + 2] * 5], v[index[i + 2] * 5 + 2])
				if (b - a).cross(c - a) < -0.0001:                   # x right, z down: clockwise on screen is positive
					wrong += 1
			seen += 1
			check(wrong <= index.size() / 300, "%d of %d %s triangles in %s face down" % [wrong, index.size() / 3, name, file])   # a line may fold in a hairpin
	check(seen > 100, "only %d chunks have painted lines" % seen)


## Quitting while the map loads must not leave nodes behind.
func test_leaving_while_the_map_loads() -> void:
	while not Game.streamer._all_loaded:                          # chunks being built are not in the scene yet, so they count as left behind
		await get_tree().process_frame
	var before := Performance.get_monitor(Performance.OBJECT_ORPHAN_NODE_COUNT)
	for wait in [3, 25, 60]:
		var other := Streamer.new()
		add_child(other)
		other.jump(KESBEWA)
		for i in wait:
			await get_tree().process_frame
		other.free()
	await get_tree().process_frame
	var left := Performance.get_monitor(Performance.OBJECT_ORPHAN_NODE_COUNT) - before
	check(left <= 0, "%d nodes were left behind" % left)


## Search on the map, then choose the first answer and travel.
func test_map_search() -> void:
	var map := MapScreen.new()
	add_child(map)
	var rows := func(text: String) -> Array[Button]:
		map._fill(text)
		await get_tree().process_frame                           # old rows are removed at the end of the frame
		var out: Array[Button] = []
		for c in map._list.get_children():
			if c is Button:
				out.append(c)
		return out
	check((await rows.call("")).size() == Land.info.landmarks.size(), "an empty search does not list the landmarks")
	check((await rows.call("zzqx")).is_empty() and map._list.get_child_count() == 1, "a search without answers does not say so")
	check((await rows.call("  CLOCK tow ")).size() > 0, "capitals or spaces around the words break the search")
	for name: String in ["Mavittara", Land.info.places[0].name]:
		var found: Array[Button] = await rows.call(name)
		check(not found.is_empty() and found[0].text.begins_with(name), "%s is not the first answer to its own name" % name)
	check((await rows.call("temple")).size() > 20, "temples are not found by what they are")
	var went: Array = []
	map.travel.connect(func(p: Vector3, title: String, _heading: float) -> void: went.append_array([p, title]))
	var answer: Array[Button] = await rows.call("Mavittara")
	map.open()
	answer[0].pressed.emit()
	map._go()
	check(went.size() == 2 and went[1] == "Mavittara" and (went[0] as Vector3).distance_to(Vector3(-259, went[0].y, -885)) < 5.0, "travelling went to %s" % [went])
	check(not map.visible, "the map stays open after travelling")
	map.free()


## Goods in front of a shop stand on the ground, not at the height of the shop floor.
func test_goods_stand_on_the_ground() -> void:
	var rng := RandomNumberGenerator.new()
	for i in 60:
		rng.seed = i
		var pen := Pen.new()
		Stalls.before_shop(pen, rng, 2.0, -0.9)
		if i % 6 == 0:
			Stalls.lottery(pen, rng, 2.0, 3.0, -0.9)
		var low := INF
		for p in pen.v:
			low = minf(low, p.y)
		check(absf(low + 0.9) < 0.06, "thing %d starts at %.2f instead of -0.90" % [i, low])


## Lakes are up to 3 m deep: people swim, engines flood, and it is always possible to get out again.
func test_water() -> void:
	await _go(Vector3(-613, 0, 199))
	var lake := Vector3.INF
	for i in 900:                                                 # look for the nearest deep place
		var p := Vector3(-613, 0, 199) + Vector3(cos(i * 0.7), 0, sin(i * 0.7)) * i * 0.25
		if Game.streamer.ready_at(p) and Game.streamer.water_at(p) - Game.streamer.height_at(p) > 2.5:
			lake = p
			break
	check(lake != Vector3.INF, "no deep water at Kesbewa Lake")
	check(Game.streamer.water_at(PILIYANDALA) == -INF, "there is water where the map has none")
	var level := Game.streamer.water_at(lake)
	Game.player.global_position = Vector3(lake.x, Game.streamer.height_at(lake) + 0.1, lake.z)
	await _steps(3.0)
	check(Game.player.swimming and absf(level - Game.player.global_position.y - Player.SWIM) < 0.15, "the swimmer floats at %.2f below the water" % (level - Game.player.global_position.y))
	var from := Game.player.global_position
	Input.action_press("forward")
	Input.action_press("run")
	await _steps(2.0)
	Input.action_release("forward")
	Input.action_release("run")
	var way := from.distance_to(Game.player.global_position)
	check(way > 1.5 and way < 4.5, "swam %.1f m in two seconds" % way)

	var car := Vehicle.make("sedan", RandomNumberGenerator.new())
	Game.traffic.add_child(car)
	Game.traffic.parked.append(car)
	car.global_position = Vector3(lake.x, level + 0.5, lake.z)
	Game.player.sit_in(car)
	await _steps(5.0)
	check(car.flooded and not car.engine_on, "the engine still runs under water")
	await _out()
	await _steps(4.0)
	check(Game.player.car == null and Game.player.swimming, "the driver does not come up again")
	Game.player.sit_in(car)
	Game.player.put(KESBEWA, 0.0)
	check(not car.flooded, "the engine stays flooded after travelling to dry land")
	await _out()


## A grey or green evening sky, and headlights that light up haze that should have gone with the sun.
func test_evening_sky() -> void:
	var was := Game.atmosphere.hour
	for up: float in [0.9, 0.3, 0.05, 0.0]:
		var c := Atmosphere.zenith(up)
		check(c.z > c.y * 1.1 and c.z > c.x * 1.1, "the sky above is not blue when the sun is at %.2f: %s" % [up, c])
	check(Atmosphere.zenith(-0.3).length() < Atmosphere.zenith(0.5).length() * 0.02, "the night sky is lit by the sun")
	var haze: Array[float] = []
	for h: float in [12.0, 17.6, 18.2]:
		Game.atmosphere.hour = h
		Game.atmosphere._apply(true)
		haze.append(Game.atmosphere.environment.volumetric_fog_density)
	check(haze[1] > haze[0] * 1.3, "no evening haze before sunset")
	check(haze[2] < haze[0] * 1.1, "the evening haze is still there when the headlights are on")
	Game.atmosphere.hour = was


## One engine at full throttle must leave room for everything else, and still be heard.
func test_engines_are_not_too_loud() -> void:
	for type: String in Garage.TYPES:
		var kind: String = Garage.TYPES[type].sound
		var data := AudioStreamWAV.load_from_file("res://assets/sounds/%s.wav" % kind).data
		var sum := 0.0
		for i in range(0, data.size() - 1, 2):
			sum += (data.decode_s16(i) / 32768.0) ** 2
		var loud := linear_to_db(sqrt(sum / (data.size() / 2.0)) * Sound.engine_level(kind, 1.0, 1.0))
		check(loud < -16.0 and loud > -26.0, "the %s plays at %.1f dB at full throttle" % [type, loud])


## Walking or driving over the edge dropped the player 25 m, again and again.
func test_edge_of_the_map() -> void:
	var road := Vector3(2414, 0, Land.ORIGIN.y + 30.0)
	await _go(road)
	Input.action_press("forward")                                 # north, towards the edge
	Input.action_press("run")
	await _steps(8.0)
	Input.action_release("run")
	check(Game.player.global_position.z > Land.ORIGIN.y, "walked over the edge to %s" % Game.player.global_position)
	var car := Vehicle.make("sedan", RandomNumberGenerator.new())
	Game.traffic.add_child(car)
	Game.traffic.parked.append(car)
	car.global_position = Game.streamer.height_at(road) * Vector3.UP + road + Vector3(0, 0.4, 0)
	Game.player.sit_in(car)
	await _steps(6.0)
	Input.action_release("forward")
	check(car.global_position.z > Land.ORIGIN.y and car.global_position.y > Game.streamer.height_at(car.global_position) - 1.0, "drove over the edge to %s" % car.global_position)
	check(car.global_position.z < road.z - 5.0, "the car did not get near the edge")
	await _out()
	Game.traffic_amount = 1.0
	await _steps(6.0)
	Game.traffic_amount = 0.0
	var outside := 0
	for v in Game.traffic.all():
		outside += 0 if Land.inside(Land.chunk_of(v.global_position)) else 1
	for w in Game.crowd.walkers:
		outside += 0 if Land.inside(Land.chunk_of(w.body.global_position)) else 1
	check(Game.traffic.all().size() > 5 and outside == 0, "%d vehicles and people float outside the map, of %d vehicles" % [outside, Game.traffic.all().size()])
	for p: Dictionary in Land.info.places:
		if not Rect2(Land.ORIGIN, Land.SIZE).has_point(Vector2(p.x, p.z)):
			check(false, "%s can be searched but is outside the map" % p.name)


## Every dog and cow walked straight towards the middle of the map.
func test_animals_stay_near_home() -> void:
	await _go(PILIYANDALA)
	for i in 40:
		if Game.crowd.animals.size() < 3:
			Game.crowd._add_animal(Game.streamer.focus)
	check(Game.crowd.animals.size() >= 3, "no animals to watch")
	await _steps(30.0)
	for a in Game.crowd.animals:
		check(a.global_position.distance_to(a.home) < 16.0, "an animal is %.0f m from home" % a.global_position.distance_to(a.home))


## The driver of a knocked three-wheeler stayed in it when the player took it, and a second one appeared on the road.
func test_taking_a_knocked_three_wheeler() -> void:
	await _go(KESBEWA)
	for flooded: bool in [false, true]:                           # knocked into a lake: the engine is off, the driver still sits there
		var car := await _car_on_road("tuktuk", KESBEWA)
		Traffic.seat_driver(car, RandomNumberGenerator.new())
		car.engine_on = not flooded
		car.flooded = flooded
		car.wake(Vector3.ZERO)
		Game.traffic.release(car)                                 # as traffic does after a knock
		Game.crowd.set_physics_process(false)                     # nobody else comes along meanwhile
		Game.crowd.clear()
		Game.player.put(car.door() + car.global_basis.x * 0.6)
		await _steps(0.1)
		Game.player.enter(car)
		await _boarded()
		Game.crowd.set_physics_process(true)
		check(_riders(car) == 1, "%d people sit in the three-wheeler" % _riders(car))
		check(Game.crowd.walkers.size() == 1, "%d drivers got out (engine off: %s)" % [Game.crowd.walkers.size(), flooded])
		await _out()
		Game.traffic.clear()


## Travelling again while the last cover still faded away showed the new place before it was there.
func test_cover_while_travelling() -> void:
	var hud := Hud.new()
	add_child(hud)
	await hud.cover("One", "")
	hud.uncover()
	await get_tree().create_timer(0.1).timeout
	await hud.cover("Two", "")
	await get_tree().create_timer(1.0).timeout
	check(hud._fade.modulate.a > 0.99, "the cover is at %.2f while the map loads" % hud._fade.modulate.a)
	hud.free()


func _riders(car: Vehicle) -> int:
	return car.get_children().filter(func(c: Node) -> bool: return c is Person).size()


## Vehicles appeared inside each other at the start and after every fast travel, and knocked ones blocked their lane for good.
func test_new_traffic_has_room() -> void:
	Game.traffic_amount = 1.0
	Game.traffic.set_physics_process(false)
	for place in [PILIYANDALA, KESBEWA]:
		await _go(place)
		Game.traffic._fill(place)
		var all := Game.traffic.parked.duplicate()
		for r in Game.traffic.rides:
			all.append(r.car)
		check(all.size() > 15, "only %d vehicles" % all.size())
		var close := 0
		for i in all.size():
			for k in i:
				close += 1 if all[i].global_position.distance_to(all[k].global_position) < 6.0 else 0
		check(close == 0, "%d pairs of vehicles are inside each other" % close)
	Game.traffic.clear()
	var left: Array[Vehicle] = []
	for i in 2:
		var car := Vehicle.make("micra", RandomNumberGenerator.new())
		Game.traffic.add_child(car)
		car.global_position = KESBEWA + Vector3(0, 0, 200 + i * 10)
		car.still = 60.0
		Game.traffic.loose.append(car)
		left.append(car)
	left[1].set_meta("driverless", true)
	Game.traffic._tidy(KESBEWA)
	check(Game.traffic.loose == [left[1]], "a knocked vehicle out of sight stays, or the player's own is taken away")
	Game.traffic_amount = 0.0
	Game.traffic.set_physics_process(true)


## Vehicles in front of shops stood inside each other, because the physics space does not know the ones added in the same step.
## In the first version one also stood across the road.
func test_shops_have_customers_and_parked_vehicles() -> void:
	await _go(PILIYANDALA)
	Game.traffic_amount = 1.0
	Game.traffic.set_physics_process(false)
	for i in 6:
		Game.traffic._fill_shops(PILIYANDALA)
	var all := Game.traffic.at_shops
	check(all.size() > 10, "only %d vehicles at the shops in the middle of the town" % all.size())
	var inside := 0
	var in_lane := 0
	for i in all.size():
		var nose := -all[i].global_basis.z
		var own := Traffic._outline(all[i].size.size, all[i].global_position, Vector3(nose.x, 0, nose.z).normalized())
		for k in i:
			nose = -all[k].global_basis.z
			var other := Traffic._outline(all[k].size.size, all[k].global_position, Vector3(nose.x, 0, nose.z).normalized())
			for piece in Geometry2D.intersect_polygons(own, other):
				inside += 1 if absf(_area(piece)) > 0.4 else 0      # the margins of two outlines may touch
		var road := Roads.nearest(all[i].global_position, 40.0, true)
		if not road.is_empty() and road.distance < Roads.shape[road.edge * 2] * 0.5 - 0.6:
			in_lane += 1
	check(inside == 0, "%d pairs of vehicles at shops are inside each other" % inside)
	check(in_lane == 0, "%d vehicles at shops stand in the road" % in_lane)
	await _steps(1.0)
	Game.crowd._add_customers(PILIYANDALA, true)
	check(Game.crowd.walkers.size() > 8, "only %d people in the middle of the town" % Game.crowd.walkers.size())
	Game.traffic.clear()
	Game.traffic_amount = 0.0
	Game.traffic.set_physics_process(true)


func _area(p: PackedVector2Array) -> float:
	var sum := 0.0
	for i in p.size():
		sum += p[i].cross(p[(i + 1) % p.size()])
	return sum * 0.5


## Traffic has to wait at its stop line while the light is red and to drive on when it turns green.
func test_traffic_stops_at_a_red_light() -> void:
	await _go(PILIYANDALA)
	Game.player.global_position.y += 40.0                         # out of the way
	Game.player.set_physics_process(false)
	var way := -1
	for e in Roads.edges_near(PILIYANDALA, 200.0):
		for w: int in [e * 2, e * 2 + 1]:
			if Roads.stop_line(w) >= 0.0 and Roads.length[e] - Roads.stop_line(w) > 45.0:
				way = w
	check(way >= 0, "no traffic light near the junction in Piliyandala")
	if way < 0:
		return
	Game.traffic.clock = 0.0
	while not (Roads.is_red(way, Game.traffic.clock) and Roads.is_red(way, Game.traffic.clock + 16.0)):
		Game.traffic.clock += 1.0
	var line := Roads.length[way >> 1] - Roads.stop_line(way)
	Game.traffic._add_ride(way, line - 38.0, 5)
	var ride := Game.traffic.rides[-1]
	await _steps(14.0)
	var short := line - ride.at - ride.car.size.size.z * 0.5
	check(ride.way == way and short > -0.5 and short < 6.0, "it stands %.1f m before the line on way %d instead of %d" % [short, ride.way, way])
	check(ride.speed < 0.4, "it drives at %.1f m/s through a red light" % ride.speed)
	while Roads.is_red(way, Game.traffic.clock):
		Game.traffic.clock += 1.0
	await _steps(5.0)
	check(ride.way != way or ride.at > line, "it still waits after the light turned green")
	Game.player.set_physics_process(true)


## Boards on posts stood in the middle of the lanes where the photo was placed a little beside the street.
func test_boards_stand_beside_the_road() -> void:
	await _go(PILIYANDALA)
	var seen := 0
	var wrong := 0
	for c: Chunk in Game.streamer.chunks.values():
		var rows := c.data.floats("boards")
		for i in range(0, rows.size(), 10):
			if int(rows[i + 8]) < Street.Stands.POSTS:
				continue
			seen += 1
			var road := Roads.nearest(Vector3(rows[i], 0, rows[i + 2]), 30.0, true)
			if not road.is_empty() and road.distance < Roads.shape[road.edge * 2] * 0.5 - 0.4:
				wrong += 1
	check(seen > 20, "only %d boards on posts around Piliyandala" % seen)
	check(wrong == 0, "%d boards stand in the road" % wrong)


## Changed options were lost when the game was closed from the menu.
func test_options_are_kept_after_quitting() -> void:
	var before := FileAccess.get_file_as_bytes(Menu.SAVE)         # the player's own, put back below
	var updates := Updates.new()
	var menu := Menu.new()
	menu.updates = updates
	add_child(menu)
	menu.options.volume = 0.35
	menu.free()
	var again := Menu.new()
	again.updates = updates
	add_child(again)
	check(is_equal_approx(again.options.volume, 0.35), "the volume is %.2f after closing the game" % again.options.volume)
	again.free()
	updates.free()
	if before.is_empty():
		DirAccess.remove_absolute(Menu.SAVE)
	else:
		FileAccess.open(Menu.SAVE, FileAccess.WRITE).store_buffer(before)


## Bug caught: the solid version of garden walls, gates and fences is a sheet without a top, so on the map nobody can climb them, although a test with a block passes.
func test_walls_and_gates_can_be_climbed() -> void:
	var me := Game.player
	for town: Vector3 in [PILIYANDALA, KESBEWA]:
		await _go(town)
		var tried := {}
		var failures := {}
		for chunk: Chunk in Game.streamer.chunks.values():
			if not chunk.near_ready:
				continue
			var walls := chunk.data.floats("walls")
			for i in range(0, walls.size(), 9):
				var a := Vector3(walls[i], walls[i + 1], walls[i + 2])
				var b := Vector3(walls[i + 3], walls[i + 4], walls[i + 5])
				var style := int(walls[i + 6])
				if style != Street.Wall.NONE and style != Street.Wall.HEDGE and Vector2(a.x, a.z).distance_to(Vector2(b.x, b.z)) > 2.0:
					_try_wall((a + b) * 0.5, b - a, Street.Wall.keys()[style], tried, failures)
			var gates := chunk.data.floats("gates")
			for i in range(0, gates.size(), 7):
				var at := Vector3(gates[i], gates[i + 1], gates[i + 2])
				var run := Basis(Vector3.UP, -gates[i + 3]).x
				var hit := PhysicsRayQueryParameters3D.create(at + run * 0.4 + run.cross(Vector3.UP) * 0.5 + Vector3(0, 0.8, 0), at + run * 0.4 - run.cross(Vector3.UP) * 0.5 + Vector3(0, 0.8, 0), 1)
				if not get_world_3d().direct_space_state.intersect_ray(hit).is_empty():      # some stand open
					_try_wall(at + run * 0.4, run, "GATE", tried, failures)
		var total := 0
		for style: String in tried:
			total += tried[style]
			check(failures.get(style, 0) <= tried[style] * 0.05, "%d of %d walls of the kind %s cannot be climbed" % [failures.get(style, 0), tried[style], style])
		check(total > 40, "only %d walls tried" % total)
	# One of them from start to end, with the keys: run, jump, hold on, and down on the other side.
	await _go(Vector3(-277.9, 0, -883.4))
	me.put(me.global_position, deg_to_rad(-168.5))
	await _steps(0.3)
	Input.action_press("forward")
	await _steps(0.8)
	Input.action_press("jump")
	await _steps(0.05)
	Input.action_release("jump")
	var held := false
	for i in 20:
		held = held or me.climbing != null
		await _steps(0.05)
	check(held, "ran and jumped at a garden wall and did not get hold of it")
	Input.action_release("forward")
	await _steps(4.0)
	check(me.climbing == null and me.global_position.z > -878.7, "did not get over the garden wall: at %s" % me.global_position)


func _try_wall(middle: Vector3, run: Vector3, style: String, tried: Dictionary, failures: Dictionary) -> void:
	var me := Game.player
	var side := Vector3(-run.z, 0, run.x).normalized()
	var p := middle + side * 0.6
	p.y = Game.streamer.height_at(p) + 0.02
	var space := get_world_3d().direct_space_state
	var room := PhysicsShapeQueryParameters3D.new()
	var man := CapsuleShape3D.new()
	man.radius = 0.25
	man.height = 1.6
	room.shape = man
	room.transform.origin = p + Vector3(0, 1.1, 0)
	room.collision_mask = 3
	room.exclude = [me.get_rid()]
	if absf(p.y - middle.y) > 0.5 or not space.intersect_shape(room, 1).is_empty():
		return                                                    # a bank, a post, a tree or a house in the way
	me.global_position = p
	tried[style] = tried.get(style, 0) + 1
	if Climbing.find(me, -side) == null:
		failures[style] = failures.get(style, 0) + 1
	else:
		me.body.idle()
		me.body.poser.let_go_all(6.0)


## Bug caught: the page of the adverts is counted from the end of the picture sheet, which has empty layers unless the number of pages divides by four.
func test_adverts_follow_the_last_page_of_boards() -> void:
	var last := 0
	for r: Array in JSON.parse_string(FileAccess.get_file_as_string("res://world/signs.json")).rects:
		last = maxi(last, int(r[0]))
	check(Land.ad_page == last + 1, "the adverts start at page %d, the boards end at %d" % [Land.ad_page, last])
	var pages: TextureLayered = load("res://assets/arrays/signs.png")
	check(pages.get_layers() >= Land.ad_page + 3, "only %d pages for boards and adverts" % pages.get_layers())


## Bug caught: the app and the game name different versions, so the note about a slow first start stays away after an update.
func test_one_version() -> void:
	var preset := ConfigFile.new()
	preset.load("res://export_presets.cfg")
	var version: String = ProjectSettings.get_setting("application/config/version")
	check(preset.get_value("preset.0.options", "application/short_version") == version and preset.get_value("preset.0.options", "application/version") == version, "the app has another version than %s" % version)


## Bug caught: a driver who lost their vehicle argues, then stands in the road for good, and everybody behind waits.
func test_nobody_stays_in_the_road() -> void:
	await _go(KESBEWA)
	var road := Roads.nearest(KESBEWA, 200.0, true)
	for mood: Crowd.Mood in [Crowd.Mood.ARGUES, Crowd.Mood.FLEES]:
		var p := Person.make(Person.MEN[0])
		Game.crowd.add_child(p)
		p.global_position = road.point
		var w := Game.crowd.adopt(p)
		w.mood = mood
		w.left = 0.02
		await _steps(6.0)
		check(is_instance_valid(p) and not Roads.in_lane(p.global_position, 0.0), "still in the road 6 s after %s" % Crowd.Mood.keys()[mood])
