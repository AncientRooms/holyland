## Plays one of the sounds of the map whose sounds this one has ("Sounds Of")
@tool
class_name HolylandPlaySound
extends HolylandAction

@export_range(0, 255) var sound := 46
@export_range(1, 500, 1, "suffix:m") var heard_from := 30.0


func write(to: Writer) -> void:
	var at := to.owner_place
	to.line("play_sound_at_point %d 0 %s %s %s %s" % [sound, to.number(heard_from * 100), to.number(at[0]),
			to.number(at[1]), to.number(at[2])])
