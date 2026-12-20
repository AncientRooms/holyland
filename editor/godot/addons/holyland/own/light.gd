## A set of lights: what falls on everything evenly, and up to three lights from far away. Each room has one.
@tool
class_name HolylandLight
extends Resource

@export_color_no_alpha var ambient := Color(0.3, 0.3, 0.3)
@export_group("Light 1")
@export_color_no_alpha var color_1 := Color(0.45, 0.45, 0.4)
## Where it shines from: (0, 1, 0) is straight above
@export var from_1 := Vector3(0.3, 1, 0.2)
@export_group("Light 2")
@export_color_no_alpha var color_2 := Color.BLACK
@export var from_2 := Vector3(1, 0, 0)
@export_group("Light 3")
@export_color_no_alpha var color_3 := Color.BLACK
@export var from_3 := Vector3(0, 0, 1)


func to_game() -> Dictionary:
	const Space := preload("../map_space.gd")
	var from := [from_1, from_2, from_3].map(func(way: Vector3) -> Vector3: return way.normalized() * Space.AXES)
	return {"ambient": _parts(ambient), "color_1": _parts(color_1), "color_2": _parts(color_2), "color_3": _parts(color_3),
			"directions_x": from.map(func(way: Vector3) -> float: return way.x),
			"directions_y": from.map(func(way: Vector3) -> float: return way.y),
			"directions_z": from.map(func(way: Vector3) -> float: return way.z)}


static func _parts(color: Color) -> Array:
	return [color.r, color.g, color.b]
