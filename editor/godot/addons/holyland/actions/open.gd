## Opens, closes or turns a door, a chest, a switch or a trap. A door that only this is to open: turn on its
## "Only Opened By Actions".
@tool
class_name HolylandOpen
extends HolylandAction

@export var target := ""
@export_enum("Open", "Close", "Open or Close") var what := 0


func _validate_property(property: Dictionary) -> void:
	if property.name == "target":
		property.hint = PROPERTY_HINT_ENUM_SUGGESTION
		property.hint_string = things(["objects"])


func write(to: Writer) -> void:
	var id := to.id_of(target)
	to.release(target)
	if what < 2:
		to.line("signal_map_object %d %d" % [id, 1 - what])
		return
	var close := to.label()
	var done := to.label()
	to.line("is_map_object_open %d >local.s32[0]" % id)
	to.line("if local.s32[0] == 0 else %s" % close)
	to.line("signal_map_object %d 1" % id)
	to.line("jump %s" % done)
	to.line("%s:" % close)
	to.line("signal_map_object %d 0" % id)
	to.line("%s:" % done)
