## Goes on with the actions after it only the first time in a game
@tool
class_name HolylandOnce
extends HolylandAction


func write(to: Writer) -> void:
	var first := to.label()
	var done := to.flag()
	to.line("if %s != 0 else %s" % [done, first])
	to.line("end")
	to.line("%s:" % first)
	to.line("%s = 1" % done)
