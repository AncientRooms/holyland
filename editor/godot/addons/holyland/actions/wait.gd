## Waits before the next action
@tool
class_name HolylandWait
extends HolylandAction

@export_range(0.1, 60, 0.1, "suffix:s") var seconds := 1.0


func write(to: Writer) -> void:
	to.line("wait %d" % to.frames(seconds))
