## The player: `player` in each behaviour. HP and MP are the game's own numbers.
class_name HolylandPlayer
extends RefCounted

const GameLink := preload("game_link.gd")

var hp: int:
	get:
		return _number("player_hp")
	set(to):
		GameLink.ask("player_set_hp", [to])
var max_hp: int:
	get:
		return _number("player_max_hp")
var mp: int:
	get:
		return _number("player_mp")
	set(to):
		GameLink.ask("player_set_mp", [to])
var max_mp: int:
	get:
		return _number("player_max_mp")
## Where the player stands, in metres (Y up, as in Verdot's maps)
var position: Vector3:
	get:
		var at: Variant = GameLink.ask("player_position")
		return at if at is Vector3 else Vector3()


## HP back, to max_hp at most
func heal(amount: int) -> void:
	hp = mini(hp + maxi(amount, 0), max_hp)


## HP taken, as a hit is (to 0 at least; the game decides what 0 means)
func hurt(amount: int) -> void:
	GameLink.ask("player_hurt", [maxi(amount, 0)])


## MP back, to max_mp at most
func restore_mp(amount: int) -> void:
	mp = mini(mp + maxi(amount, 0), max_mp)


## The items worn now, by name
func worn() -> PackedStringArray:
	var names: Variant = GameLink.ask("player_worn")
	return PackedStringArray(str(names).split(",", false)) if names is String else PackedStringArray()


## The weapon in hand, by name; "" none
func weapon() -> String:
	var name: Variant = GameLink.ask("player_weapon")
	return name if name is String else ""


func _number(name: String) -> int:
	var number: Variant = GameLink.ask(name)
	return number if number is int else 0
