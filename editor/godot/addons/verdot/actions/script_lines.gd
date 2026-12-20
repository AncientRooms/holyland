## Lines of the game's own script language, for what the other actions cannot do. @Name or @"A Name" is a thing's number.
@tool
class_name HolylandScriptLines
extends HolylandAction

@export_multiline var lines := ""


func write(to: Writer) -> void:
	to.own_lines(lines)
