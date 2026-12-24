extends Node3D
## Tests of what people do: walking, fighting, climbing, getting into vehicles. They run in an empty flat world, so they are quick:
##   godot --headless --fixed-fps 60 --path game res://tests/moves.tscn [-- <part of a test name>]
## Every function that starts with "test_" is a test. The exit code is the number of failed checks.
const FlatWorld = preload("res://tests/flat.gd")

var failed := 0
var checks := 0
var me: Player


func _ready() -> void:
	FlatWorld.build(self)
	me = Game.player
	await _steps(0.2)
	var only := OS.get_cmdline_user_args()
	for m in get_method_list():
		var title: String = m.name
		if not title.begins_with("test_") or (not only.is_empty() and not title.contains(only[0])):
			continue
		var before := failed
		await call(title)
		print("%s %s" % ["ok  " if failed == before else "FAIL", title.trim_prefix("test_").replace("_", " ")])
		await _clear()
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


func _clear() -> void:
	for key: String in ["forward", "back", "left", "right", "run", "jump", "block"]:
		Input.action_release(key)
	if me.car:
		me._let_go_of(me.car)
		me._back_on_foot(Vector3.ZERO, Vector3.ZERO)
	Game.streamer.set("water", -INF)
	me.put(Vector3.ZERO, 0.0)
	me.fighter = Fighter.new(me.body)
	Game.crowd.clear()
	Game.traffic.clear()
	for b in get_children().filter(func(n: Node) -> bool: return n.has_meta("block")):
		b.free()
	await _steps(0.1)


## Wait until something is true, or give up.
func _until(done: Callable, limit: float) -> float:
	var time := 0.0
	while not done.call() and time < limit:
		await get_tree().physics_frame
		time += 1.0 / 60.0
	return time


func _block(at: Vector3, extent: Vector3) -> void:
	FlatWorld.block(self, at, extent)
	get_child(-1).set_meta("block", true)


# ---- walking and running

## The legs rushed while the person hardly moved: no clip knew its own speed, so every one was played for 1.4 m/s.
func test_feet_match_the_ground() -> void:
	for clip: String in Person.GAITS + Person.GAITS_WOMAN:
		check(float(Person._pace.get(clip, 0.0)) > 0.8, "%s has no speed of its own" % clip)
	for wanted: Array in [["forward", 3.2], ["run", 6.7]]:
		Input.action_press(wanted[0])
		await _steps(2.2)
		var speed := Vector2(me.velocity.x, me.velocity.z).length()
		check(absf(speed - float(wanted[1])) < 0.15, "%s gives %.1f m/s" % wanted)
		var clip := me.body.playing()
		var steps: float = float(Person._pace[clip]) * me.body.player.speed_scale
		check(absf(steps - speed) < 0.1, "the feet run at %.1f m/s over ground that passes at %.1f" % [steps, speed])
		check(me.body.player.speed_scale < 1.35, "%s is played %.1f times too fast" % [clip, me.body.player.speed_scale])


## The hips were frozen at one height, which made every run look like a puppet's.
func test_the_hips_move_when_running() -> void:
	Input.action_press("forward")
	Input.action_press("run")
	await _steps(1.5)
	var low := INF
	var high := -INF
	for i in 40:
		await get_tree().physics_frame
		var y := me.body.hips().y
		low = minf(low, y)
		high = maxf(high, y)
	check(high - low > 0.03, "the hips move %.3f m up and down" % (high - low))


func test_jump_goes_up_and_comes_down() -> void:
	Input.action_press("jump")
	await _steps(0.05)
	Input.action_release("jump")
	var top := 0.0
	for i in 90:
		await get_tree().physics_frame
		top = maxf(top, me.global_position.y)
	check(top > 0.6 and top < 1.4, "jumped %.2f m" % top)
	check(me.is_on_floor() and me._on_foot(), "never came down again")


func test_a_long_fall_hurts_and_a_short_one_does_not() -> void:
	me.global_position.y = 2.0
	await _steps(1.5)
	check(me.fighter.health == 100.0 and not me.is_down(), "a drop of 2 m hurt")
	me.global_position.y = 9.0
	await _until(func() -> bool: return me.is_down(), 3.0)
	check(me.is_down() and me.fighter.health < 90.0, "a drop of 9 m did nothing")
	var time := await _until(func() -> bool: return me._on_foot(), 14.0)
	check(time < 13.0, "never got up")
	check(absf(me.global_position.y) < 0.1, "stands at %.2f m after getting up" % me.global_position.y)


## The speed of a fall was kept through fast travel and through water, and hurt or killed at the next step on firm ground.
func test_an_old_fall_does_not_hurt_later() -> void:
	me.global_position.y = 40.0
	await _steps(2.0)
	me.put(Vector3.ZERO, 0.0)
	await _steps(0.6)
	check(me.fighter.health == 100.0 and me._on_foot(), "health is %.0f after travelling in the middle of a fall" % me.fighter.health)
	me.global_position.y = 9.0
	await _steps(0.8)
	me.enter(FlatWorld.car("micra", Transform3D(Basis.IDENTITY, Vector3(-3, 0, 0)), false))
	check(me.boarding == null, "gets into a vehicle while falling")
	me.put(Vector3.ZERO, 0.0)
	Game.streamer.set("water", 3.0)
	me.global_position.y = 12.0
	await _steps(3.0)
	check(me.swimming, "does not swim in 3 m of water")
	Game.streamer.set("water", -INF)                              # out of the water: 1.6 m down to the ground
	await _steps(1.0)
	check(me.fighter.health == 100.0 and me._on_foot(), "health is %.0f after a jump into water" % me.fighter.health)


# ---- fighting

func test_a_blow_lands_once_and_hurts() -> void:
	var w := FlatWorld.person("male_adult_04", Vector3(0, 0, -1.4))
	w.fighter.health = 100.0
	me.body.rotation.y = PI
	me.attack("cross")
	check(w.fighter.health == 100.0, "it hurts before the fist arrives")
	await _steps(1.0)
	check(is_equal_approx(w.fighter.health, 87.0), "health is %.0f after one cross" % w.fighter.health)


func test_blows_miss_when_nobody_is_there() -> void:
	var w := FlatWorld.person("male_adult_04", Vector3(0, 0, -6.0))
	var behind := FlatWorld.person("male_adult_02", Vector3(0, 0, 1.2))
	me.body.rotation.y = PI
	for kind: String in ["jab", "roundhouse"]:
		me.attack(kind)
		await _steps(1.2)
	check(w.fighter.health == behind.fighter.health or w.mood == Crowd.Mood.STANDS, "somebody 6 m away was hit")
	check(behind.mood != Crowd.Mood.LIES and behind.fighter.stunned == 0.0, "somebody behind the back was hit")


func test_enough_blows_knock_somebody_down_and_they_get_up() -> void:
	var w := FlatWorld.person("male_adult_04", Vector3(0, 0, -1.4))
	w.fighter.health = 30.0
	me.body.rotation.y = PI
	for i in 6:
		me.attack("cross")
		await _steps(0.7)
		if w.mood == Crowd.Mood.LIES:
			break
	check(w.mood == Crowd.Mood.LIES and w.person.ragdoll != null, "still standing without any strength")
	check(Game.crowd.struck(w, "jab", Vector3.FORWARD) == "", "blows still count on somebody who lies on the ground")
	w.left = 1.0
	await _until(func() -> bool: return w.mood not in [Crowd.Mood.LIES, Crowd.Mood.RISES], 16.0)
	check(w.person.ragdoll == null and w.mood not in [Crowd.Mood.LIES, Crowd.Mood.RISES], "never got up")
	check(absf(w.body.global_position.y) < 0.1 and w.body.global_basis.y.y > 0.99, "does not stand on the ground")


func test_people_fight_back() -> void:
	var w := FlatWorld.person("male_adult_04", Vector3(0, 0, -3.0))
	Game.crowd._take_up(w, Crowd.Mood.FIGHTS)
	var time := await _until(func() -> bool: return me.fighter.health < 100.0, 12.0)
	check(time < 12.0, "nobody struck in 12 s")
	check(w.body.global_position.distance_to(me.global_position) > 0.5, "they stand inside the player")


func test_the_guard_takes_most_of_a_blow() -> void:
	me.body.rotation.y = PI
	me.struck("cross", Vector3.BACK)
	var open := 100.0 - me.fighter.health
	await _steps(1.0)
	me.fighter.health = 100.0
	Input.action_press("block")
	await _steps(0.2)
	me.body.rotation.y = PI
	me.struck("cross", Vector3.BACK)
	var guarded := 100.0 - me.fighter.health
	check(guarded > 0.0 and guarded < open * 0.3, "%.1f lost with the guard up, %.1f without" % [guarded, open])
	await _steps(0.6)
	me.fighter.health = 100.0
	me.body.rotation.y = 0.0
	me.fighter.guarding = true
	me.struck("cross", Vector3.BACK)
	check(100.0 - me.fighter.health > open * 0.9, "the guard also covers the back")


## Somebody who cowered stayed bent forward for good when a blow or a scare ended it, and an old guard kept stopping blows.
func test_a_new_mood_starts_afresh() -> void:
	var w := FlatWorld.person("male_adult_04", Vector3(0, 0, -3.0))
	for ended: Callable in [func() -> void: Game.crowd._take_up(w, Crowd.Mood.FIGHTS), func() -> void: Game.crowd._scare(w, Vector3.FORWARD, 3.0)]:
		Game.crowd._take_up(w, Crowd.Mood.COWERS)
		await _steps(0.4)
		check(w.person.poser.lean.y > 0.1, "does not cower")
		w.fighter.guarding = true
		ended.call()
		check(w.person.poser.lean == Vector2.ZERO, "still bent forward")
		check(not w.fighter.guarding, "still has the guard up")


## Without strength the player falls, and somebody has to be told so that the game can go on.
func test_losing_a_fight_is_reported_once() -> void:
	var told := [0]
	var count := func() -> void: told[0] += 1
	me.passed_out.connect(count)
	me.fighter.health = 5.0
	me.struck("cross", Vector3.BACK)
	me.struck("cross", Vector3.BACK)
	await _steps(4.0)
	me.passed_out.disconnect(count)
	check(told[0] == 1, "reported %d times" % told[0])
	check(me.is_down(), "gets up without any strength")


func test_strength_comes_back() -> void:
	me.struck("cross", Vector3.BACK)
	var after := me.fighter.health
	await _steps(4.0)
	check(me.fighter.health == after, "strength comes back during a fight")
	await _steps(4.0)
	check(me.fighter.health > after + 4.0, "strength does not come back")


## Walking through people like air was one of the first things that looked wrong.
func test_people_are_solid() -> void:
	var w := FlatWorld.person("male_adult_04", Vector3(0, 0, -1.5))
	Input.action_press("forward")
	Input.action_press("stroll")
	var least := INF
	for i in 150:
		await get_tree().physics_frame
		least = minf(least, Vector2(w.body.global_position.x - me.global_position.x, w.body.global_position.z - me.global_position.z).length())
	Input.action_release("stroll")
	check(least > 0.33, "came as close as %.2f m" % least)
	check(w.mood != Crowd.Mood.LIES, "a walking pace knocked somebody over")


func test_running_into_somebody_knocks_them_over() -> void:
	var w := FlatWorld.person("male_adult_04", Vector3(0, 0, -8.0))
	Input.action_press("forward")
	Input.action_press("run")
	await _steps(2.0)
	check(w.mood in [Crowd.Mood.LIES, Crowd.Mood.RISES], "still stands after a run into them")


func test_a_car_knocks_people_over() -> void:
	var w := FlatWorld.person("female_adult_03", Vector3(0, 0, -5.5))    # too close to jump aside
	var car := FlatWorld.car("sedan", Transform3D.IDENTITY, false)
	me.put(Vector3(20, 0, 0))
	me.sit_in(car)
	await _steps(0.3)
	car.linear_velocity = Vector3(0, 0, -13)
	await _until(func() -> bool: return w.mood == Crowd.Mood.LIES, 2.0)
	check(w.mood == Crowd.Mood.LIES, "somebody in front of a car at 47 km/h still stands")
	await _steps(1.5)
	check(w.person.hips().y < 1.0 and w.person.hips().y > -0.2, "the body is at %.1f m" % w.person.hips().y)


# ---- climbing

func test_climbing() -> void:
	for case: Array in [[1.0, 2.0, Climbing.Way.VAULT], [1.8, 2.0, Climbing.Way.PULL], [2.9, 2.0, Climbing.Way.JUMP]]:
		var high: float = case[0]
		_block(Vector3(0, 0, -1.7), Vector3(6, high, case[1]))
		me.put(Vector3(0, 0, -0.2), 0.0)
		await _steps(0.1)
		Input.action_press("forward")
		await _steps(0.1)
		Input.action_press("jump")
		await _steps(0.04)
		check(me.climbing != null and me.climbing.way == case[2], "a wall of %.1f m is not climbed the right way" % high)
		Input.action_release("jump")
		Input.action_release("forward")
		await _until(func() -> bool: return me.climbing == null, 6.0)
		await _steps(0.4)
		check(absf(me.global_position.y - high) < 0.08 and me._on_foot(), "stands at %.2f m after climbing %.1f m" % [me.global_position.y, high])
		for b in get_children().filter(func(n: Node) -> bool: return n.has_meta("block")):
			b.free()


## A garden wall has nothing to stand on behind it: over it and down on the other side.
func test_over_a_garden_wall() -> void:
	_block(Vector3(0, 0, -1.0), Vector3(6, 1.9, 0.2))
	me.put(Vector3(0, 0, -0.3), 0.0)
	Input.action_press("forward")
	await _steps(0.1)
	Input.action_press("jump")
	await _steps(0.05)
	Input.action_release("jump")
	Input.action_release("forward")
	await _until(func() -> bool: return me.climbing == null, 6.0)
	await _steps(1.2)
	check(me.global_position.z < -1.2 and absf(me.global_position.y) < 0.1, "ended at %s" % me.global_position)


## Who ran at a wall and pressed Space a little early jumped against it and fell back.
func test_a_run_and_a_jump_end_on_the_wall() -> void:
	for early: float in [1.3, 1.9, 2.5]:
		for high: float in [1.7, 2.6]:
			_block(Vector3(0, 0, -7.0), Vector3(6, high, 2.0))
			me.put(Vector3(0, 0, 0), 0.0)
			Input.action_press("forward")
			await _until(func() -> bool: return me.global_position.z < -6.0 + early, 5.0)
			Input.action_press("jump")
			await _steps(0.05)
			Input.action_release("jump")
			await _until(func() -> bool: return me.climbing != null, 1.2)
			check(me.climbing != null, "jumped %.1f m before a wall of %.1f m and did not get hold of it" % [early, high])
			Input.action_release("forward")
			await _until(func() -> bool: return me.climbing == null, 6.0)
			await _steps(0.4)
			check(absf(me.global_position.y - high) < 0.08, "ends at %.2f m on a wall of %.1f m" % [me.global_position.y, high])
			for b in get_children().filter(func(n: Node) -> bool: return n.has_meta("block")):
				b.free()


func test_up_the_side_of_a_house() -> void:
	_block(Vector3(0, 0, -4.0), Vector3(12, 7.0, 6.0))
	me.put(Vector3(0, 0, -0.6), 0.0)
	Input.action_press("forward")
	await _steps(0.1)
	Input.action_press("jump")
	await _steps(0.05)
	Input.action_release("jump")
	check(me.climbing != null and me.climbing.way == Climbing.Way.WALL, "a house wall cannot be climbed")
	await _steps(2.0)
	Input.action_release("forward")
	var here := me.global_position
	await _steps(0.5)
	check(me.global_position.distance_to(here) < 0.05 and here.y > 1.2, "does not hold on at %s" % here)
	Input.action_press("forward")
	await _until(func() -> bool: return me.climbing == null, 14.0)
	Input.action_release("forward")
	await _steps(0.5)
	check(absf(me.global_position.y - 7.0) < 0.1, "stands at %.2f m on a roof of 7 m" % me.global_position.y)
	me.put(Vector3(0, 0, -0.6), 0.0)
	Input.action_press("forward")
	await _steps(0.1)
	Input.action_press("jump")
	await _steps(0.05)
	Input.action_release("jump")
	await _steps(1.5)
	Input.action_press("jump")                                    # let go
	await _steps(0.05)
	Input.action_release("jump")
	Input.action_release("forward")
	check(me.climbing == null, "cannot let go of the wall")


## Climbing down ended only at the ground, so from a lower roof the way led through it into the house.
func test_down_to_a_lower_roof() -> void:
	_block(Vector3(0, 0, 0), Vector3(6, 3.0, 4.0))
	_block(Vector3(0, 0, -4.0), Vector3(6, 12.0, 4.0))
	me.put(Vector3(0, 0, -1.5), 0.0)
	me.global_position.y = 3.05
	await _steps(0.2)
	Input.action_press("forward")
	Input.action_press("jump")
	await _steps(0.05)
	Input.action_release("jump")
	await _steps(2.0)
	Input.action_release("forward")
	check(me.climbing != null and me.global_position.y > 3.5, "did not climb the higher wall")
	Input.action_press("back")
	await _until(func() -> bool: return me.climbing == null, 8.0)
	Input.action_release("back")
	await _steps(0.4)
	check(me.climbing == null and absf(me.global_position.y - 3.0) < 0.1, "ends at %.2f m instead of on the roof at 3 m" % me.global_position.y)


func test_nothing_to_climb() -> void:
	for p: Vector3 in [Vector3(0, 0, 0), Vector3(3, 0, 0)]:
		if p.x > 0.0:                                             # a post is not a wall
			_block(Vector3(3, 0, -0.6), Vector3(0.12, 5.0, 0.12))
		me.put(p, 0.0)
		await _steps(0.1)
		check(Climbing.find(me, Vector3.FORWARD) == null, "climbs %s" % ("a post" if p.x > 0.0 else "nothing"))


# ---- vehicles

func _riders(car: Vehicle) -> int:
	return car.get_children().filter(func(c: Node) -> bool: return c is Person).size()


## Taking a vehicle from its driver: the driver has to come out, and only then the player sits at the wheel.
func test_taking_every_kind_of_vehicle() -> void:
	for kind: String in Garage.TYPES:
		var car := FlatWorld.car(kind, Transform3D.IDENTITY)
		me.put(Vector3(2.6, 0, 1.0), 0.0)
		await _steps(0.1)
		var before := car.occupant()
		check(before != null, "nobody drives the %s" % kind)
		me.enter(car)
		check(me.car == null and car.occupant() == before, "the %s changed hands at once" % kind)
		var widest := 0.0
		var time := 0.0
		while me.boarding and time < 12.0:
			await get_tree().physics_frame
			time += 1.0 / 60.0
			widest = maxf(widest, car.door_at)
		check(me.car == car and car.driver == me, "did not get into the %s" % kind)
		check(time > 2.0 and time < 8.0, "taking the %s lasts %.1f s" % [kind, time])
		check(car.door_node == null or widest > 0.9, "the door of the %s opened %.0f percent" % [kind, widest * 100.0])
		check(_riders(car) == 1 and car.occupant() == me.body, "%d people sit in the %s" % [_riders(car), kind])
		check(Game.crowd.walkers.size() == 1 and Game.crowd.walkers[0].person == before, "the driver of the %s is gone" % kind)
		await _steps(0.8)
		check(car.door_node == null or car.door_at == 0.0, "the door of the %s stays open" % kind)
		check(absf(me.body.position.x - car.hips.x) < 0.12, "the player sits %.2f m beside the seat of the %s" % [me.body.position.x - car.hips.x, kind])
		me.leave()
		time = await _until(func() -> bool: return me._on_foot(), 5.0)
		check(time < 4.0 and me.car == null and car.driver == null, "did not get out of the %s" % kind)
		var local := car.global_transform.affine_inverse() * me.global_position
		check(local.x > car.size.size.x * 0.4 and absf(me.global_position.y) < 0.1, "stands at %s beside the %s" % [local, kind])
		check(me.body.scale.is_equal_approx(Vector3.ONE) and me.body.position.length() < 0.01, "the body is not where the player is")
		await _clear()


func test_walking_round_to_the_drivers_door() -> void:
	var car := FlatWorld.car("micra", Transform3D.IDENTITY, false)
	for from: Vector3 in [Vector3(-2.2, 0, 0.5), Vector3(-1.5, 0, 3.0), Vector3(0, 0, -3.5)]:
		me.put(from, 0.0)
		me.enter(car)
		await _until(func() -> bool: return me.boarding == null, 12.0)
		check(me.car == car, "did not get in from %s" % from)
		if me.car:
			me._let_go_of(car)
			me._back_on_foot(from, Vector3.ZERO)
		await _steps(0.2)


## The player's body counts as infinitely heavy: a three-wheeler that touched it was thrown across the road at 60 km/h.
func test_touching_a_vehicle_does_not_throw_it() -> void:
	var car := FlatWorld.car("tuktuk", Transform3D(Basis.IDENTITY, Vector3(0, 0.05, 0)), false)
	car.wake(Vector3.ZERO)
	me.put(Vector3(0.5, 0, 0.8), 0.0)                             # half inside it
	var fastest := 0.0
	for i in 60:
		await get_tree().physics_frame
		fastest = maxf(fastest, car.linear_velocity.length())
	check(fastest < 1.5 and car.global_position.length() < 0.4, "the three-wheeler went off at %.1f m/s" % fastest)
	me.put(Vector3(1.6, 0, 0), PI / 2)
	Input.action_press("forward")
	Input.action_press("run")
	await _steps(1.0)
	check(car.linear_velocity.length() < 1.5 and car.global_basis.y.y > 0.98, "running against it moves it at %.1f m/s" % car.linear_velocity.length())


## Who pressed the key in the middle of a punch glided to the door in the pose of that punch.
func test_boarding_ends_a_blow() -> void:
	var car := FlatWorld.car("micra", Transform3D.IDENTITY, false)
	me.put(Vector3(5.0, 0, 1.0), 0.0)
	me.attack("jab")
	await _steps(0.05)
	me.enter(car)
	await _steps(0.5)
	check(me.boarding != null and me.body.playing() in Person.GAITS, "walks to the door in the pose %s" % me.body.playing())


func test_changing_your_mind_on_the_way() -> void:
	var car := FlatWorld.car("micra", Transform3D.IDENTITY)
	me.put(Vector3(-2.2, 0, 1.0), 0.0)
	me.enter(car)
	await _steps(0.7)
	Input.action_press("left")
	await _steps(0.3)
	Input.action_release("left")
	check(me.boarding == null and me.car == null, "cannot turn back on the way to a vehicle")
	check(car.occupant() != null and not car.braked, "the driver was disturbed anyway")
	me.enter(car)
	me.enter(car)                                                 # pressing the key twice must not matter
	await _until(func() -> bool: return me.boarding == null, 10.0)
	check(me.car == car and _riders(car) == 1, "the second try did not work")


## The vehicle disappears while somebody is on the way to it, or fast travel comes in between.
func test_boarding_is_broken_off() -> void:
	var car := FlatWorld.car("micra", Transform3D.IDENTITY)
	me.put(Vector3(2.4, 0, 1.0), 0.0)
	me.enter(car)
	await _steps(0.1)
	Game.traffic.parked.erase(car)
	car.free()
	await _steps(0.2)
	check(me._on_foot() and me.body.get_parent() == me, "still waits for a vehicle that is gone")
	car = FlatWorld.car("micra", Transform3D.IDENTITY)
	me.put(Vector3(2.0, 0, 0.6), 0.0)
	me.enter(car)
	await _until(func() -> bool: return me.boarding and me.boarding.step == Boarding.Step.PULL, 5.0)
	var victim := me.boarding.victim
	me.put(Vector3(30, 0, 30), 0.0)
	await _steps(0.3)
	check(victim != null and victim.get_parent() == Game.crowd and car.occupant() == null, "the driver is stuck half way out of the door")
	check(me._on_foot() and me.body.get_parent() == me and me.global_position.distance_to(Vector3(30, 0, 30)) < 1.0, "travelling away left the player behind")
	Input.action_press("forward")
	await _steps(1.0)
	check(me.global_position.distance_to(Vector3(30, 0, 30)) > 1.5, "cannot walk after that")


## Out of a moving vehicle people do not step, they roll.
func test_jumping_out_of_a_moving_car() -> void:
	var car := FlatWorld.car("sedan", Transform3D.IDENTITY, false)
	me.sit_in(car)
	await _steps(0.3)
	car.linear_velocity = Vector3(0, 0, -12)
	await _steps(0.1)
	me.leave()
	check(me.is_down() and me.car == null, "stepped out at 43 km/h")
	check(me.fighter.health < 95.0 and me.fighter.health > 40.0, "health is %.0f" % me.fighter.health)
	var time := await _until(func() -> bool: return me._on_foot(), 14.0)
	check(time < 13.0 and me.body.get_parent() == me, "never got up")


## No vehicle got past half its top speed, because the resistance of the project was added to that of the vehicle. A three-wheeler
## with 62 km/h on paper crawled at 33.
func test_vehicles_reach_their_speed() -> void:
	var kinds := Garage.TYPES.keys()
	var cars: Array[Vehicle] = []
	for i in kinds.size():
		var car := FlatWorld.car(kinds[i], Transform3D(Basis.IDENTITY, Vector3(i * 8, 0, 0)), false)
		Game.traffic.parked.erase(car)                            # or it would be taken away once it is far from the player
		car.freeze = false
		car.engine_on = true
		car.throttle = 1.0
		cars.append(car)
	await _steps(10.0)
	var early := cars.map(func(c: Vehicle) -> float: return c.speed * 3.6)
	for c in cars:                                                # the flat world ends after a kilometre, so give them a push
		c.linear_velocity = -c.global_basis.z * c.spec.top / 3.6 * 0.8
	await _steps(11.0)
	for i in cars.size():
		var top: float = cars[i].spec.top
		var fast := cars[i].speed * 3.6
		check(early[i] > minf(top * 0.6, 48.0), "%s does %.0f km/h after 10 s" % [kinds[i], early[i]])
		check(fast > top * 0.80 and fast < top * 1.02, "%s ends at %.0f km/h instead of %.0f" % [kinds[i], fast, top])
		cars[i].queue_free()


## The van is short in front of its driver, and the shoes came out through the bumper.
func test_the_drivers_feet_stay_inside() -> void:
	for kind: String in Garage.TYPES:
		if Garage.TYPES[kind].open:
			continue
		var car := FlatWorld.car(kind, Transform3D(Basis.IDENTITY, Vector3(0, 0, -20)), false)
		me.sit_in(car)
		await _steps(0.5)
		for limb: Poser.Limb in [Poser.Limb.LEFT_FOOT, Poser.Limb.RIGHT_FOOT]:
			var goal := me.body.poser.goals[limb]
			check(goal.on == car, "%s: a foot has no place" % kind)
			check(goal.point.z - 0.20 > car.size.position.z + 0.06, "%s: a shoe sticks out in front" % kind)     # 20 cm from ankle to toe
		me.leave()
		await _until(func() -> bool: return me.boarding == null, 6.0)


## People walked past a car theft as if nothing had happened.
func test_people_notice_a_car_theft() -> void:
	var car := FlatWorld.car("micra", Transform3D(Basis.IDENTITY, Vector3(0, 0, -4)))
	var near: Array[Crowd.Walker] = []
	for i in 4:
		near.append(FlatWorld.person(Person.MEN[i % Person.MEN.size()], Vector3(6, 0, i * 2.0 - 6.0)))
	var far := FlatWorld.person(Person.MEN[0], Vector3(40, 0, 0))
	me.put(Vector3(2.4, 0, -4), 0.0)
	await _steps(0.2)
	me.enter(car)
	await _until(func() -> bool: return me.boarding == null, 14.0)
	check(me.car == car, "the theft did not work")
	check(near.all(func(w: Crowd.Walker) -> bool: return w.mood == Crowd.Mood.FLEES or w.person.poser.look_at_point != Vector3.INF), "somebody 6 m away did not notice")
	check(far.mood != Crowd.Mood.FLEES and far.person.poser.look_at_point == Vector3.INF, "somebody 40 m away noticed")


## The driver sits on the side of the road with an opinion about it.
func test_the_driver_reacts() -> void:
	var moods := {}
	for i in 12:
		var car := FlatWorld.car("tuktuk", Transform3D(Basis.IDENTITY, Vector3(i * 6, 0, 40)))
		var p := car.occupant()
		var w := Game.crowd.adopt(p, Vector3(2, 0.5, 2), car)
		moods[w.next] = true
	check(moods.size() >= 2, "all drivers do the same")
	await _until(func() -> bool: return Game.crowd.walkers.all(func(w: Crowd.Walker) -> bool: return w.person.ragdoll == null), 14.0)
	check(Game.crowd.walkers.all(func(w: Crowd.Walker) -> bool: return w.person.ragdoll == null), "somebody never gets up")
