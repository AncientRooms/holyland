## Makes a thing or a creature appear, or go. One that is not there from the start: turn on "Starts Off" (a thing), or
## choose "When a script starts it" for "Start" (a creature).
@tool
class_name HolylandAppear
extends HolylandAction

@export var target := ""
@export_enum("Appear", "Go Away") var what := 0


func _validate_property(property: Dictionary) -> void:
	if property.name == "target":
		property.hint = PROPERTY_HINT_ENUM_SUGGESTION
		property.hint_string = things(["objects", "enemies"])


func write(to: Writer) -> void:
	var id := to.id_of(target)
	if to.list_of(target) == "enemies":
		to.line("set_entity_flags %d %d 17" % [id, 17 if what == 0 else 0])
	else:
		to.line("%s %d" % ["activate_map_object" if what == 0 else "deactivate_map_object", id])
