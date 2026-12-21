## An item of the mod's: a new one, made like one of the game's, or a change to one of the game's. The fields are the
## game's (port/include/port/content.h says what each does); one left at -1, or empty, stays that of the item it is like.
## Kept as a .tres in the mod's items/: Holyland reads content.json, made from these (content_files.gd), and a mod's
## scripts may preload them. A carried item; HolylandWeapon and HolylandWorn are the others.
@tool
class_name HolylandItem
extends Resource

## The game's item this one is like: all that is not given here is that one's
@export var like := 6:
	set(to):
		like = to
		emit_changed()
## A change to the game's item `like`, not a new item: only what is given here changes
@export var changes_the_game_s := false
## The name the game shows; empty: the file's name
@export var shown_name := ""
## What the item menu says of it (for a new item only: the game's own items' text is in text.json)
@export_multiline var text := ""
## A glTF file (.glb) of its look, made as port/map_file/item_model.hpp says; empty: the look of the item it is like
@export_file("*.glb") var model := ""
## What it does in the game: a script in the mod's folder that extends HolylandItemBehavior (a weapon's
## HolylandWeaponBehavior, a worn item's HolylandWornBehavior)
@export var behaviour: Script
@export_range(-1, 25.5, 0.1, "suffix:kg") var weight := -1.0

@export_group("When Used")
@export_range(-1, 65535) var hp_heal := -1
@export_range(-1, 65535) var mp_heal := -1
## The ailments it cures, a bit for each; -1: as the item it is like
@export_range(-1, 63) var cures := -1
@export_enum("As It Is Like:-1", "Used Up:0", "Kept:1", "Turns Into Another:2") var after_use := -1
## What it turns into: one of the mod's items...
@export var turns_into: HolylandItem
## ...or one of the game's; -1: as the item it is like
@export_range(-1, 379) var turns_into_the_game_s := -1
@export_enum("As It Is Like:-1", "No:0", "Yes:1") var only_one := -1


## The game's items it can be like: its kind's
func like_range() -> Vector2i:
	return Vector2i(0, 149)


## `--give`'s word for it: in hand or worn when it is a weapon or worn
func given_in_use() -> bool:
	return false


func _validate_property(property: Dictionary) -> void:
	if property.name == "like":
		if not Engine.is_editor_hint():
			return
		var MapData: GDScript = load("res://addons/verdot/map_data.gd") # (the game's scripts have no maps)
		var data = MapData.of(MapData.FIRST_MAP)
		if data.problem == "":
			var choices := PackedStringArray()
			for item in range(like_range().x, like_range().y + 1):
				choices.append("%s:%d" % [data.item_name(item).replace(",", " ").replace(":", " "), item])
			property.hint = PROPERTY_HINT_ENUM
			property.hint_string = ",".join(choices)


## Its part of content.json; names: the mod's items' names in the game ("mod/id")
func fields(names: Callable) -> Dictionary:
	var out := {}
	if not changes_the_game_s:
		out["like"] = like
		if text != "":
			out["text"] = text
	if shown_name != "":
		out["name"] = shown_name
	if weight >= 0:
		out["weight"] = snappedf(weight, 0.1)
	for field: String in ["hp_heal", "mp_heal", "cures", "after_use", "only_one"]:
		if get(field) >= 0:
			out[field] = get(field)
	if turns_into != null:
		out["turns_into"] = names.call(turns_into)
	elif turns_into_the_game_s >= 0:
		out["turns_into"] = turns_into_the_game_s
	_more_fields(out)
	return out


## (the other kinds) their own fields
func _more_fields(_out: Dictionary) -> void:
	pass


## Lists of numbers that are given whole or not at all
static func put_list(out: Dictionary, field: String, numbers: PackedInt32Array, count: int) -> void:
	if numbers.size() == count:
		out[field] = Array(numbers)
