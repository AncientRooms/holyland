## Makes a thing or a creature appear, or go. One that is not there from the start: turn on "Starts Off" (a thing), or
## choose "When a script starts it" for "Start" (a creature). It stays so when the player leaves and comes back.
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
	to.set_presence(target, Writer.Presence.HERE if what == 0 else Writer.Presence.GONE)
