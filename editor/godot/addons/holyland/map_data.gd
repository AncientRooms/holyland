## A map as kf4 --map-export wrote it (map.json and map.glb in the cache folder): its lists as the disc has them, what
## their fields are, names, and the models. Read only; the edited map is the scene.
@tool
extends RefCounted

const Space := preload("map_space.gd")
const CACHE := "res://.holyland" # (Godot leaves a folder with a dot alone)
const PLACED: Array[String] = ["position", "rotation", "scale", "start_position", "start_heading"] # the node's transform

const FIRST_MAP := 99 # where the game starts: its lists stand for any map's (fields, room, items' names)

static var _read := {}  # map number -> MapData, shared by all that show it
static var _tried := {} # map number -> true: taking it from the disc was tried

var number := 0
var title := ""
var made_from := ""
var problem := "" # why nothing was read, "" when it was

var _json := {}
var _models := {}    # node name in map.glb -> Mesh
var _fields := {}    # list -> its fields, by name


static func folder_of(map: int) -> String:
	return "%s/%03d" % [CACHE, map]


## A map of the disc, taken from it first if need be. Its `problem` says when it could not be read.
static func of(map: int) -> RefCounted:
	if not is_exported(map) and not _tried.has(map):
		_tried[map] = true
		load("res://addons/holyland/game.gd").export_map(map, PackedStringArray()) # (that script loads this one)
	if not _read.has(map) or _read[map].problem != "":
		_read[map] = new(map)
	return _read[map]


## (when a map was taken from the disc again)
static func forget(map: int) -> void:
	_read.erase(map)
	_tried.erase(map)


static func forget_all() -> void:
	_read.clear()
	_tried.clear()


static func is_exported(map: int) -> bool:
	return FileAccess.file_exists(folder_of(map) + "/map.json") and FileAccess.file_exists(folder_of(map) + "/map.glb")


func _init(map: int) -> void:
	number = map
	if not is_exported(map):
		problem = "Map %03d could not be taken from your disc. Choose Holyland and the disc in the Holyland dock, then open this map again." % map
		return
	var text := FileAccess.get_file_as_string(folder_of(map) + "/map.json")
	var read: Variant = JSON.parse_string(text)
	if not read is Dictionary or read.get("format") != 1.0:
		problem = "Map %03d's files in %s are not this plugin's. Open it again from the Holyland dock." % [map, CACHE]
		return
	_json = read
	title = _json.title
	made_from = _json.made_from
	for list: String in _json.lists:
		_fields[list] = {}
		for field: Dictionary in _json.lists[list].fields:
			_fields[list][field.name] = field
	_read_models()


func lists() -> Array:
	return _json.lists.keys()


func count(list: String) -> int:
	return _json.lists[list].records.size()


## A record as the disc has it: field name -> number, or an array of them
func record(list: String, index: int) -> Dictionary:
	return _json.lists[list].records[index]


## Field name -> {name, type, count, editable, width for bits}
func fields(list: String) -> Dictionary:
	return _fields[list]


## The most records the game has room for
func room(list: String) -> int:
	return int(_json.lists[list].room)


## Whether records can be added to the list and taken away
func grows(list: String) -> bool:
	return _json.lists[list].grows


## What a record is, for its node and label: "Living Dead", "Chest", "Object 246"
func name_of(list: String, values: Dictionary) -> String:
	match list:
		"objects", "enemies":
			var kind := str(int(values.kind))
			var known: String = _json.names[list].get(kind, "")
			return known if known != "" else "%s %s" % [type_of(values) if list == "objects" else "Creature", kind]
		"items":
			return item_name(int(values.item))
		"lights":
			return "Light"
		"rooms":
			return "Room"
	return "Map"


## What an object does: "Door", "Chest", and "Object" for what only stands there
func type_of(object: Dictionary) -> String:
	return _json.names.get("object_types", {}).get(str(int(object.kind)), "Object")


func item_name(item: int) -> String:
	return _json.names.items.get(str(item), "Item %d" % item)


## Item numbers with a name, every one or only those whose model the map has (which can lie in it)
func items(lying: bool) -> Array:
	if lying:
		return _json.lying_items.map(func(item: float) -> int: return int(item))
	return _json.names.items.keys().map(func(item: String) -> int: return int(item))


## null when the map has no such model
func model(node_name: String) -> Mesh:
	return _models.get(node_name)


## How far along a ray (Godot's space) the rooms' walls and floors are first met; INF when they are not
func distance_along(from: Vector3, direction: Vector3) -> float:
	var nearest := INF
	for room_record: Dictionary in _json.lists.rooms.records:
		var mesh := model(room_record.collision_node)
		if mesh == null:
			continue
		var place := Transform3D(Basis.from_euler(Space.rotation_to_godot(room_record.rotation)),
				Space.position_to_godot(room_record.position)).affine_inverse()
		var hit := mesh.generate_triangle_mesh().intersect_ray(place * from, place.basis * direction)
		if not hit.is_empty():
			nearest = minf(nearest, (place * from).distance_to(hit.position))
	return nearest


func _read_models() -> void:
	var state := GLTFState.new()
	state.handle_binary_image = GLTFState.HANDLE_BINARY_EMBED_AS_UNCOMPRESSED # (never written into the project)
	var document := GLTFDocument.new()
	var error := document.append_from_file(folder_of(number) + "/map.glb", state)
	if error != OK:
		problem = "Map %03d's models cannot be read: %s" % [number, error_string(error)]
		return
	var scene := document.generate_scene(state)
	for node in scene.find_children("*", "", true, false):
		if node is ImporterMeshInstance3D:
			_models[str(node.name)] = node.mesh.get_mesh()
		elif node is MeshInstance3D:
			_models[str(node.name)] = node.mesh
	for mesh: Mesh in _models.values():
		for surface in mesh.get_surface_count():
			_finish_material(mesh.surface_get_material(surface))
	scene.free()


# What glTF cannot say is in the material's name (port/map_file/map_export.cpp)
func _finish_material(material: BaseMaterial3D) -> void:
	const COLLISION := {"wall": Color(0.9, 0.5, 0.1, 0.35), "second_wall": Color(0.9, 0.8, 0.1, 0.35),
			"floor": Color(0.2, 0.8, 0.3, 0.35), "barrier": Color(0.8, 0.2, 0.8, 0.35),
			"hazard": Color(1.0, 0.1, 0.1, 0.5), "water": Color(0.1, 0.4, 1.0, 0.4)}
	var look := material.resource_name
	if look.begins_with("added"):
		material.blend_mode = BaseMaterial3D.BLEND_MODE_ADD
	elif look.begins_with("collision_"):
		material.albedo_color = COLLISION.get(look.trim_prefix("collision_"), Color(1, 1, 1, 0.3))
