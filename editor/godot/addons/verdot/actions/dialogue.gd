## What someone says: the first page the first time, the next one the next time, and the last from then on
@tool
class_name HolylandDialogue
extends HolylandAction

@export_multiline var pages: Array[String] = [""]


func write(to: Writer) -> void:
	var speaker := to.owner_id if to.owner_list == "enemies" else 0
	if speaker != 0: # (they turn to the player and wait, as the game's own people do)
		to.line("together")
		to.line("take_player_control")
		to.line("turn_entity_to_player %d 0" % speaker)
		to.line("set_entity_flags %d 32 32" % speaker)
		to.line("start")
	var said := to.flag() if pages.size() > 1 else ""
	var done := to.label()
	for page in pages.size():
		var last := page == pages.size() - 1
		var next := to.label()
		if not last:
			to.line("if %s == %d else %s" % [said, page, next])
		to.line("show_message_box %s 1 1" % to.quoted(pages[page]))
		if not last:
			to.line("%s = %d" % [said, page + 1])
			to.line("jump %s" % done)
			to.line("%s:" % next)
	to.line("%s:" % done)
	if speaker != 0:
		to.line("set_entity_flags %d 0 32" % speaker)
		to.line("give_player_control")
