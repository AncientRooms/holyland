## A map of King's Field IV in the editor: the scene's root. Its records (holyland_record.gd) are nodes under it, a
## folder node for each list; the models are drawn from the files made from the player's disc and are not in the scene.
@tool
extends Node3D

const MapData := preload("map_data.gd")
const Record := preload("holyland_record.gd")
const FOLDERS := {"map": "Map", "objects": "Objects", "enemies": "Enemies", "items": "Items", "rooms": "Rooms",
		"lights": "Lights"}

@export_storage var number := -1

var show_collision := false:
	set(shown):
		show_collision = shown
		for record in records():
			record.set_collision_shown(shown)


## What the map is on the disc. Its `problem` says when it could not be read.
func map_data() -> MapData:
	return MapData.of(number)


## How far along a ray (Godot's space) the rooms are first met; INF when they are not
func distance_along(from: Vector3, direction: Vector3) -> float:
	return map_data().distance_along(from, direction)


## Every record's node, wherever in the scene it was put
func records() -> Array[Record]:
	var out: Array[Record] = []
	_gather(self, out)
	return out


## Where a list's new records go
func folder(list: String) -> Node:
	var found := get_node_or_null(NodePath(FOLDERS[list]))
	return found if found != null else self


func _gather(node: Node, out: Array[Record]) -> void:
	for child in node.get_children():
		if child is Record:
			out.append(child)
		_gather(child, out)


func _get_configuration_warnings() -> PackedStringArray:
	var problem := map_data().problem if number >= 0 else ""
	return [] if problem == "" else [problem]
