## Moves a room with everything that belongs to it: a wall that slides away, a lift, a bridge. It stays where it went,
## also when the player comes back; started again, it does nothing.
@tool
class_name HolylandMoveRoom
extends HolylandAction

@export var room := ""
## How far, in the map's directions
@export_custom(PROPERTY_HINT_NONE, "suffix:m") var by := Vector3(0, 3, 0)
@export_range(0.1, 60, 0.1, "suffix:s") var seconds := 2.0


func _validate_property(property: Dictionary) -> void:
	if property.name == "room":
		property.hint = PROPERTY_HINT_ENUM_SUGGESTION
		property.hint_string = things(["rooms"])


func write(to: Writer) -> void:
	to.move_room(room, by, seconds)
