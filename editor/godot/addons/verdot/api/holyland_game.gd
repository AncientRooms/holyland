## The game, as a mod's scripts see it: `game` in each behaviour.
class_name HolylandGame
extends RefCounted

const GameLink := preload("game_link.gd")


## A line shown over the game for `seconds`
func notice(text: String, seconds := 4.0) -> void:
	GameLink.ask("notice", [text, seconds])


## Gives the player `count` of an item (one of a weapon or worn item): a HolylandItem of the mod's, a name
## ("my-mod/blood_gem"), or the number of one of the game's own. False when there is no such item now.
func give(item: Variant, count := 1) -> bool:
	return GameLink.ask("give", [item_name(item), count]) == true


## How many of an item the player carries
func count_of(item: Variant) -> int:
	var count: Variant = GameLink.ask("count_of", [item_name(item)])
	return count if count is int else 0


## The map the player is in, by its number now
func map() -> int:
	var number: Variant = GameLink.ask("map")
	return number if number is int else -1


## A signal after `seconds` of game time (await game.wait(2.0)). A wait ends without it when the player leaves the
## map, a save is loaded or the scripts are reloaded: carry on from `save` in on_loaded.
func wait(seconds: float) -> Signal:
	var scripts := GameLink.scripts()
	if scripts == null:
		return Signal()
	return scripts.wait(seconds)


## The game's name of an item: "my-mod/blood_gem", or "23" for one of the game's own
static func item_name(item: Variant) -> String:
	if item is HolylandItem:
		if item.changes_the_game_s:
			return str(item.like)
		var path: String = item.resource_path # res://mods/<mod>/items/<id>.tres
		return "%s/%s" % [path.trim_prefix("res://mods/").get_slice("/", 0), path.get_file().get_basename()]
	return str(item)
