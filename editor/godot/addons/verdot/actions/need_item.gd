## Goes on with the actions after it only when the player has an item
@tool
class_name HolylandNeedItem
extends HolylandAction

@export var item := 6
## Take it from the player
@export var take := false
## Shown when the player does not have it
@export var otherwise := "Something is missing."


func _validate_property(property: Dictionary) -> void:
	if property.name == "item":
		property.hint = PROPERTY_HINT_ENUM
		property.hint_string = items()


func write(to: Writer) -> void:
	var has := to.label()
	to.line("get_item_count %d >local.s32[0]" % item)
	to.line("if local.s32[0] == 0 else %s" % has)
	to.notice(otherwise, 2.0)
	to.line("end")
	to.line("%s:" % has)
	if take:
		to.line("add_item %d -1" % item)
