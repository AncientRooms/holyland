## Text in the game's message box, which the player closes; they stand still until then
@tool
class_name HolylandShowMessage
extends HolylandAction

@export_multiline var text := ""


func write(to: Writer) -> void:
	to.line("take_player_control")
	to.line("show_message_box %s 1 1" % to.quoted(text))
	to.line("give_player_control")
