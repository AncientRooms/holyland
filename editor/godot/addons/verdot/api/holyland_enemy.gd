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


# ---- For one of a kind whose script thinks (HolylandCreatureBehavior.on_think): its orders ----

## An attack, a guard, a dodge or an action of its own is running: orders wait for it
var busy: bool:
	get:
		return GameLink.ask("enemy_busy", [handle]) == true
## How far the player is, in metres, along the ground
var player_distance: float:
	get:
		var far: Variant = GameLink.ask("enemy_player_distance", [handle])
		return far if far is float else 0.0
## It notices the player now: sees or hears it, or was hit (the game's senses, looked at every 10 frames)
var sees_player: bool:
	get:
		return GameLink.ask("enemy_sees_player", [handle]) == true


## Walks to a place (metres), turning on the way, then stands; `run`: at twice the speed
func walk_to(place: Vector3, run := false) -> void:
	GameLink.ask("enemy_order", [handle, "run" if run else "walk", place])


## Walks to the player (where it is each frame), then stands beside it
func walk_to_player(run := false) -> void:
	GameLink.ask("enemy_order", [handle, "run" if run else "walk", "player"])


## Turns where it stands to face a place, then stands
func turn_to(place: Vector3) -> void:
	GameLink.ask("enemy_order", [handle, "turn", place])


func face_player() -> void:
	GameLink.ask("enemy_order", [handle, "turn", "player"])


func stand() -> void:
	GameLink.ask("enemy_order", [handle, "stand"])


## Its kind's melee attack `which` (0 to 2: the kind's chr.prm records, action 20 + which), hits and all
func attack(which := 0) -> void:
	GameLink.ask("enemy_order", [handle, "melee", which])


## Its kind's ranged attack `which` (0 to 2: action 23 + which), its shots and all
func shoot(which := 0) -> void:
	GameLink.ask("enemy_order", [handle, "ranged", which])


func guard() -> void:
	GameLink.ask("enemy_order", [handle, "guard"])


func dodge() -> void:
	GameLink.ask("enemy_order", [handle, "dodge"])


## Plays one of its actions (0 to 31: which motion the kind's "actions" give it) once, where it stands
func act(action: int) -> void:
	GameLink.ask("enemy_order", [handle, "act", action])


func _number(name: String) -> int:
	var number: Variant = GameLink.ask(name, [handle])
	return number if number is int else 0
