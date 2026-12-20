## Gives the player an item
@tool
class_name HolylandGiveItem
extends HolylandAction

@export var item := 6
## One of the mod's own items instead (drag it here from the mod's items/)
@export var mod_item: HolylandItem
@export_range(1, 99) var count := 1
## Shown on the screen; nothing when it is empty
@export var notice := ""


func _validate_property(property: Dictionary) -> void:
	if property.name == "item":
		property.hint = PROPERTY_HINT_ENUM
		property.hint_string = items()


func write(to: Writer) -> void:
	to.line("add_item %s %d" % [item_word(item, mod_item), count])
	to.notice(notice, 2.0)
