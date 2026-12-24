class_name Fighter
extends RefCounted
## What one person needs in a fight: strength left, the blow on its way, the guard, and what a blow from somebody else does to them.
## The player and the people in the street use the same one.

const BLOWS := {
	"jab": {"harm": 8.0, "push": 1.2, "pace": 1.15, "blend": 0.07},
	"cross": {"harm": 13.0, "push": 1.9, "pace": 1.05, "blend": 0.08},
	"uppercut": {"harm": 17.0, "push": 1.5, "pace": 1.0, "blend": 0.09},
	"push_kick": {"harm": 14.0, "push": 4.2, "pace": 1.1, "blend": 0.10},
	"roundhouse": {"harm": 24.0, "push": 3.0, "pace": 1.0, "blend": 0.10},
}
const AFTER := 0.24                                                # seconds from landing a blow to the next one
const HIGH := ["jab", "cross", "uppercut", "roundhouse"]           # to the head; the others to the chest

var person: Person
var health := 100.0
var blow := ""                                                     # on its way or just landed
var guarding := false
var push := Vector3.ZERO                                           # pushed back by a blow, in metres per second. The owner moves the body.
var stunned := 0.0                                                 # seconds until this person can act again
var alert := 0.0                                                   # seconds the fists stay up
var _time := 0.0
var _landed := false


func _init(who: Person, strength := 100.0) -> void:
	person = who
	health = strength


## A blow is on its way and the body has no time for anything else.
func busy() -> bool:
	return blow != "" or stunned > 0.0


func throw_blow(kind: String) -> bool:
	if stunned > 0.0 or (blow != "" and not _landed):
		return false
	blow = kind
	guarding = false
	_time = 0.0
	_landed = false
	alert = 3.5
	person.poser.fists = 1.0
	person.play(kind, BLOWS[kind].blend, BLOWS[kind].pace, 0.0)
	return true


## Something else begins: no blow, no guard, no reeling from a hit.
func stop() -> void:
	blow = ""
	guarding = false
	stunned = 0.0
	push = Vector3.ZERO


## Seconds until the blow on its way lands.
func lands_in() -> float:
	return INF if blow == "" or _landed else Person.strikes[blow].time / BLOWS[blow].pace - _time


## Returns true at the moment a blow lands. The owner then looks who is there.
func tick(dt: float) -> bool:
	push = push.move_toward(Vector3.ZERO, dt * 9.0)
	stunned = maxf(stunned - dt, 0.0)
	alert = maxf(alert - dt, 0.0)
	if alert == 0.0 and not guarding:
		person.poser.fists = 0.0
	if blow == "":
		return false
	_time += dt
	if not _landed and lands_in() <= 0.0:
		_landed = true
		return true
	if _landed and _time > Person.strikes[blow].time / BLOWS[blow].pace + AFTER:
		blow = ""
	return false


## Is `at` where the blow of this person arrives?
func reaches(at: Vector3) -> bool:
	var to := at - person.global_position
	var ahead := person.global_basis.z.normalized()
	var flat := Vector3(to.x, 0, to.z)
	return absf(to.y) < 1.2 and flat.length() < float(Person.strikes[blow].reach) + 0.38 and ahead.dot(flat.normalized()) > 0.6


## Somebody else's blow arrives. `dir` is the way it goes. Returns true when this person goes down.
func take(kind: String, dir: Vector3, share := 1.0) -> bool:
	var harm: float = BLOWS[kind].harm * share
	alert = 5.0
	if guarding and person.global_basis.z.normalized().dot(dir) < -0.2:
		harm *= 0.15
		person.play("block", 0.05, 1.3, 0.0)
		person.poser.hit(dir, 0.25, false)
		push = dir * float(BLOWS[kind].push) * 0.5
		stunned = 0.12
	else:
		blow = ""
		var high := kind in HIGH
		person.play("hit_head" if high else "hit_chest", 0.05, 1.0, 0.0)
		person.poser.hit(dir, 0.5 + harm * 0.045, high)
		push = dir * float(BLOWS[kind].push)
		stunned = 0.32 + harm * 0.012
	health = maxf(health - harm, 0.0)
	return health <= 0.0


## Drop to the ground from the last blow.
func drop(kind: String, dir: Vector3) -> void:
	stop()
	person.poser.fists = 0.0
	var r := person.fall(dir * (1.0 + float(BLOWS[kind].push) * 0.35))
	r.shove("Bip01 Head" if kind in HIGH else "Bip01 Spine1", (dir + Vector3(0, 0.35, 0)) * (13.0 if kind in HIGH else 60.0))
