## A map's fog. Each room is drawn with one of them.
@tool
class_name HolylandFog
extends Resource

@export_color_no_alpha var color := Color(0.06, 0.06, 0.08)
@export_range(0, 1000, 0.1, "or_greater", "suffix:m") var near := 10.0
## Nothing is seen past it
@export_range(0.1, 1000, 0.1, "or_greater", "suffix:m") var far := 80.0


func to_game() -> Dictionary:
	return {"color": [color.r8, color.g8, color.b8], "near": near * 100, "far": far * 100}
