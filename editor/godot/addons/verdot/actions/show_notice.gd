## A line of text on the screen for a moment; the game goes on
@tool
class_name HolylandShowNotice
extends HolylandAction

@export var text := ""
@export_range(0.5, 10, 0.5, "suffix:s") var seconds := 2.0


func write(to: Writer) -> void:
	to.notice(text, seconds)
