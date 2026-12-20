## An enemy of the map's. A handle, not the enemy: once it is gone (dead and cleared, or its map left) `alive` is
## false and asking anything else of it is an error in the log, not a crash.
class_name HolylandEnemy
extends RefCounted

const GameLink := preload("game_link.gd")

## The game's handle: its place in the game's table and which life of that place
var handle: int

var alive: bool:
	get:
		return GameLink.ask("enemy_alive", [handle]) == true
var hp: int:
	get:
		return _number("enemy_hp")
	set(to):
		GameLink.ask("enemy_set_hp", [handle, to])
var max_hp: int:
	get:
		return _number("enemy_max_hp")
## The kind of enemy, the game's number for it
var kind: int:
	get:
		return _number("enemy_kind")
## Where it stands, in metres
var position: Vector3:
	get:
		var at: Variant = GameLink.ask("enemy_position", [handle])
		return at if at is Vector3 else Vector3()


func _init(of := 0) -> void:
	handle = of


## HP taken (to 0 at least: it dies as from a blow)
func hurt(amount: int) -> void:
	hp = maxi(hp - maxi(amount, 0), 0)


func _number(name: String) -> int:
	var number: Variant = GameLink.ask(name, [handle])
	return number if number is int else 0
