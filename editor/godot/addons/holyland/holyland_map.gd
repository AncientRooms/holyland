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

static var _read := {} # map number -> MapData, shared by all its records


## The disc's map. Its `problem` says when it could not be read.
func map_data() -> MapData:
	if not _read.has(number) or _read[number].problem != "":
		_read[number] = MapData.new(number)
	return _read[number]


## (the dock, when the map was taken from the disc again)
static func forget(map: int) -> void:
	_read.erase(map)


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
