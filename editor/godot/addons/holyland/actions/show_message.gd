## Text in the game's message box, which the player closes
@tool
class_name HolylandShowMessage
extends HolylandAction

@export_multiline var text := ""


func write(to: Writer) -> void:
	to.line("show_message_box %s 1 1" % to.quoted(text))
