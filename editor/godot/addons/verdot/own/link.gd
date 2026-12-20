## A way to another map. Where this node stands is where that map's middle is: move it until the two maps meet, and
## choose the link in the room that leads there. The other map is shown as it will stand.
@tool
class_name HolylandLink
extends Node3D

const MapData := preload("../map_data.gd")
const Space := preload("../map_space.gd")
const NEAREST := -1

@export_range(0, 127) var map := 0:
	set(to):
		map = to
		refresh.call_deferred()
## A map of the disc: the number of the room the way leads to, which then leads back here. -1: the nearest.
@export var their_room := NEAREST

var _ghost: Node3D


func _enter_tree() -> void:
	refresh.call_deferred()


static func scene_path(number: int) -> String:
	return "res://my_maps/%03d.tscn" % number


func is_to_own_map() -> bool:
	return FileAccess.file_exists(scene_path(map))


func refresh() -> void:
	if not is_inside_tree():
		return
	if _ghost != null:
		_ghost.queue_free()
	_ghost = Node3D.new()
	add_child(_ghost, false, INTERNAL_MODE_BACK)
	if is_to_own_map():
		_show_own()
	elif MapData.is_exported(map):
		_show_disc(MapData.of(map))
	var label := Label3D.new()
	label.text = "Map %03d" % map
	label.billboard = BaseMaterial3D.BILLBOARD_ENABLED
	label.pixel_size = 0.01
	label.no_depth_test = true
	_ghost.add_child(label)
	update_configuration_warnings()


## The disc's room a way from `point` (this map's space) leads to: the nearest one that has no way out yet
func room_near(point: Vector3) -> int:
	if their_room != NEAREST:
		return their_room
	var rooms: Array = MapData.of(map)._json.lists.rooms.records
	var at := Space.vector(Space.position_to_game(point - position))
	var best := NEAREST
	var best_distance := INF
	for index in rooms.size():
		var room: Dictionary = rooms[index]
		if room.collision_node == "" or int(room.link) != 0xFF:
			continue
		var low := Space.vector(room.box_low)
		var high := Space.vector(room.box_high)
		var distance := at.distance_to(at.clamp(low.min(high), low.max(high)))
		if distance < best_distance:
			best_distance = distance
			best = index
	return best


func _get_configuration_warnings() -> PackedStringArray:
	if is_to_own_map() or MapData.is_exported(map):
		return []
	return ["Map %03d is not here yet. Open it once from the Holyland dock to see where it is." % map]


func _show_own() -> void:
	var scene := (load(scene_path(map)) as PackedScene).instantiate()
	var rooms := scene.get_node_or_null(^"Rooms")
	if rooms != null:
		rooms.owner = null
		scene.remove_child(rooms)
		_ghost.add_child(rooms)
	scene.free()


func _show_disc(data: MapData) -> void:
	if data.problem != "":
		return
	for room: Dictionary in data._json.lists.rooms.records:
		var mesh := data.model(room.model_node)
		if mesh == null or int(room.flags) & 0x80000000 != 0:
			continue
		var node := MeshInstance3D.new()
		node.mesh = mesh
		node.transform = Transform3D(Basis.from_euler(Space.rotation_to_godot(room.rotation)), Space.position_to_godot(room.position))
		_ghost.add_child(node)
