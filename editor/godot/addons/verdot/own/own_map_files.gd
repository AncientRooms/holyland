## A map of your own as the mod has it: maps/NNN/map.json and map.glb (their format: port/map_file/custom_map.h).
## Holyland makes the game's map of them and the player's disc, so nothing of the game's is in them.
@tool
extends RefCounted

const MapChanges := preload("../map_changes.gd")
const MapData := preload("../map_data.gd")
const ModFiles := preload("../mod_files.gd")
const OwnMap := preload("own_map.gd")
const Record := preload("../holyland_record.gd")
const RoomMeshes := preload("room_meshes.gd")
const ScriptWriter := preload("script_writer.gd")
const Space := preload("../map_space.gd")
const SCENES := "res://my_maps"
const SAMPLES := "res://samples"
const WALL := 0.5 # how thick a new room's are, in metres
const DRAWS := ["", "solid", "cutout", "mixed", "added"]
const COLLISIONS := ["", "none", "floor", "wall", "ceiling", "water", "hazard", "barrier"]
const MOST_IDS := 255


static func scene_path(number: int) -> String:
	return "%s/%03d.tscn" % [SCENES, number]


## The numbers of the maps there are, in order
static func numbers() -> Array[int]:
	var out: Array[int] = []
	for file in DirAccess.get_files_at(SCENES) if DirAccess.dir_exists_absolute(SCENES) else PackedStringArray():
		if file.get_extension() == "tscn" and file.get_basename().is_valid_int():
			out.append(int(file.get_basename()))
	out.sort()
	return out


## The title a map was last saved with
static func title_of(number: int) -> String:
	var json := MapChanges.read(folder(number) + "/map.json")
	return str(json.get("title", "Not Saved Yet"))


static func folder(number: int) -> String:
	return "%s/maps/%03d" % [ModFiles.folder(), number]


## A new map: a room to begin with, its light and fog, and the player's start
static func new_map(number: int, title: String) -> OwnMap:
	var map := OwnMap.new()
	map.number = number
	map.title = title
	map.name = title.validate_node_name() if title.validate_node_name() != "" else "Map"
	map.fogs = [HolylandFog.new()]
	map.lights = [HolylandLight.new()]
	for name: String in ["Rooms", "Links", "Triggers", "Objects", "Enemies", "Items"]:
		map.add_child(_named(Node3D.new(), name))
	var start := Record.new()
	start.set_up_added(map.map_data(), "map", 0)
	start.values = {"fog_color": [15.0, 15.0, 20.0], "tint_color": [0.0, 0.0, 0.0, 0.0], "draw_distance": 0.0}
	start.transform = Transform3D.IDENTITY
	map.add_child(_named(start, "Start"))
	map.get_node(^"Rooms").add_child(starting_room("Room 1"))
	_own(map, map)
	return map


## A box to be inside of, to change or to throw away. A door is one more box under "Walls", set to Subtraction.
static func starting_room(name: String) -> HolylandRoom:
	var room := HolylandRoom.new()
	room.name = name
	room.add_child(walls(Vector3(10, 4, 10), load("res://addons/verdot/own/stone.tres")))
	return room


## Walls round a space whose floor is in the middle of the room's node
static func walls(inside: Vector3, material: Material) -> CSGCombiner3D:
	var out := CSGCombiner3D.new()
	out.name = "Walls"
	out.add_child(block("Solid", Vector3(0, inside.y / 2, 0), inside + Vector3.ONE * WALL * 2, material, CSGShape3D.OPERATION_UNION))
	out.add_child(block("Inside", Vector3(0, inside.y / 2, 0), inside, material, CSGShape3D.OPERATION_SUBTRACTION))
	return out


static func block(name: String, at: Vector3, size: Vector3, material: Material, operation: CSGShape3D.Operation) -> CSGBox3D:
	var out := CSGBox3D.new()
	out.name = name
	out.position = at
	out.size = size
	out.material = material
	out.operation = operation
	return out


## Puts the sample maps among one's own; those whose number is taken are left. What was copied.
static func copy_samples() -> Array[int]:
	var out: Array[int] = []
	DirAccess.make_dir_recursive_absolute(SCENES)
	for file in DirAccess.get_files_at(SAMPLES):
		var number := int(file.get_basename())
		if file.get_extension() == "tscn" and not FileAccess.file_exists(scene_path(number)) \
				and DirAccess.copy_absolute(SAMPLES.path_join(file), scene_path(number)) == OK:
			out.append(number)
	return out


## Writes the map into the mod. False when it was not; `notes`: what the person should know.
static func save(map: OwnMap, notes: PackedStringArray) -> bool:
	for record in map.records():
		if record.source().problem != "":
			notes.append("The map is not in the mod: %s" % record.source().problem)
			return false
	var things := _things(map, notes)
	var writer := ScriptWriter.new(things)
	var json := _json(map, things, writer, notes)
	for problem in writer.problems:
		notes.append(problem)
	var glb := _glb(map, notes)
	if glb.is_empty():
		notes.append("The map has no room with anything in it: it is not in the mod yet.")
		return false
	ModFiles.built("maps")
	DirAccess.make_dir_recursive_absolute(folder(map.number))
	var file := FileAccess.open(folder(map.number) + "/map.glb", FileAccess.WRITE)
	if file == null or not file.store_buffer(glb) or not MapChanges.write_json(folder(map.number) + "/map.json", json):
		notes.append("%s cannot be written." % folder(map.number))
		return false
	return true


# ---- map.json --------------------------------------------------------------------------------------------------------

static func _json(map: OwnMap, things: Dictionary, writer: ScriptWriter, notes: PackedStringArray) -> Dictionary:
	var rooms := {}
	for room in map.rooms():
		if RoomMeshes.of_room(room) == null:
			continue # (said in _glb)
		rooms[String(room.name)] = _numbered(room.to_game(map.link_names()), things[String(room.name)].id)
	var out := {"format": 1, "title": map.title, "sounds_of": map.sounds_of, "settings": _settings(map),
			"fogs": _made(map.fogs), "lights": _made(map.lights), "rooms": rooms, "materials": _materials(map),
			"links": _links(map, notes), "objects": [], "enemies": [], "items": []}
	for record in map.records():
		if out.has(record.list) and record.list != "map":
			out[record.list].append(_record(map, record, things, writer))
	for trigger in map.triggers():
		var place := MapChanges.place_in(map, trigger)
		var one := Space.vector(Space.position_to_game(place * (trigger.size / 2)))
		var other := Space.vector(Space.position_to_game(place * (trigger.size / -2)))
		writer.add_trigger(one.min(other), one.max(other), trigger.only_once, trigger.when_entered)
	out["script"] = writer.finish(map.when_entered, map.script_text)
	return out


static func _settings(map: OwnMap) -> Dictionary:
	var out := {"start_position": [0, 0, 0], "start_heading": 0}
	for record in map.records():
		if record.list == "map":
			out = record.values.duplicate(true)
			var place := MapChanges.place_in(map, record)
			out["start_position"] = Space.position_to_game(place.origin)
			out["start_heading"] = Space.heading_to_game(place.basis.get_euler().y)
	for field: String in out.keys():
		if not map.map_data().fields("map").get(field, {}).get("editable", false):
			out.erase(field)
	if map.music > 0:
		out["music"] = map.music
	return out


static func _made(resources: Array) -> Array:
	return resources.filter(func(one: Variant) -> bool: return one != null).map(func(one: Resource) -> Dictionary: return one.to_game())


static func _materials(map: OwnMap) -> Dictionary:
	var out := {}
	for name: String in RoomMeshes.materials_of(map.rooms()):
		var rules := map.rules_of(name)
		var one := {}
		if DRAWS[rules.draw] != "":
			one["draw"] = DRAWS[rules.draw]
		if COLLISIONS[rules.collision] != "":
			one["collision"] = COLLISIONS[rules.collision]
		if rules.sound >= 0:
			one["sound"] = rules.sound
		if not one.is_empty():
			out[name] = one
	return out


static func _links(map: OwnMap, notes: PackedStringArray) -> Array:
	var out := []
	for link in map.links():
		var place := MapChanges.place_in(map, link).origin
		var one := {"map": link.map, "position": Space.position_to_game(place)}
		var from := map.rooms().filter(func(room: HolylandRoom) -> bool: return room.link == String(link.name))
		if from.is_empty():
			notes.append("No room leads to map %03d: choose \"%s\" as the Link of the room the way begins in." % [link.map, link.name])
		elif link.is_to_own_map():
			_check_way_back(map, link, place, notes)
		elif MapData.is_exported(link.map):
			var mesh := RoomMeshes.of_room(from[0])
			var middle: Vector3 = mesh.get_aabb().get_center() if mesh != null else Vector3.ZERO
			one["their_room"] = link.room_near(MapChanges.place_in(map, from[0]) * middle)
		out.append(one)
	return out


# (the other map is saved on its own: it cannot be changed from here)
static func _check_way_back(map: OwnMap, link: HolylandLink, place: Vector3, notes: PackedStringArray) -> void:
	for back: Dictionary in MapChanges.read(folder(link.map) + "/map.json").get("links", []):
		if int(back.map) == map.number:
			if (Space.position_to_godot(back.position) + place).length() > 0.02:
				notes.append("Map %03d's link back does not stand where this map is: they do not fit together." % link.map)
			return
	notes.append("Map %03d has no link back to this one: add it there." % link.map)


static func _record(map: OwnMap, record: Record, things: Dictionary, writer: ScriptWriter) -> Dictionary:
	var place := MapChanges.place_in(map, record)
	var out := MapChanges.difference_of(map, record)
	out["position"] = Space.position_to_game(place.origin)
	var id: int = things[String(record.name)].id
	_numbered(out, id)
	if record.list == "items":
		out["item"] = record.item_in_files()
	else:
		out["copy_of"] = [record.from_map if record.from_map != Record.THIS_MAP else MapData.FIRST_MAP, record.copy_of]
	var events: Dictionary = Record.EVENTS[record.list]
	for event: String in events:
		var script := writer.add_event(record.list, id, out.position, record.actions.get(event, []))
		if script != 0:
			out[events[event]] = script
	return out


# (0: a script cannot name it)
static func _numbered(thing: Dictionary, id: int) -> Dictionary:
	if id != 0:
		thing["id"] = id
	return thing


# Every thing a script can name, numbered: names are the nodes'. Rooms, objects, enemies and items are counted apart.
static func _things(map: OwnMap, notes: PackedStringArray) -> Dictionary:
	var out := {}
	var counts := {}
	var add := func(name: String, list: String, only_by_actions: bool) -> void:
		counts[list] = counts.get(list, 0) + 1
		if counts[list] == MOST_IDS + 1:
			notes.append("Only the first %d %s can have actions or be named by them." % [MOST_IDS, list])
		if out.has(name):
			notes.append("Two things are named \"%s\": actions about it are about the first." % name)
			return
		out[name] = {"list": list, "id": counts[list] if counts[list] <= MOST_IDS else 0, "only_by_actions": only_by_actions}
	for record in map.records():
		if record.list != "map":
			add.call(String(record.name), record.list, record.only_by_actions)
	for room in map.rooms():
		add.call(String(room.name), "rooms", false)
	return out


# ---- map.glb ---------------------------------------------------------------------------------------------------------

static func _glb(map: OwnMap, notes: PackedStringArray) -> PackedByteArray:
	var root := Node3D.new()
	var materials := {}
	for room in map.rooms():
		var mesh := RoomMeshes.of_room(room, false, materials)
		if mesh == null:
			notes.append("%s is empty." % room.name)
			continue
		var place := MapChanges.place_in(map, room)
		_add_mesh(root, String(room.name), mesh, place)
		var collision := RoomMeshes.of_room(room, true, materials)
		if collision != null:
			_add_mesh(root, String(room.name) + "_collision", collision, place)
	var out := PackedByteArray()
	if root.get_child_count() > 0:
		var document := GLTFDocument.new()
		var state := GLTFState.new()
		document.image_format = "PNG"
		if document.append_from_scene(root, state) == OK:
			out = document.generate_buffer(state)
	root.free()
	return out


static func _add_mesh(root: Node3D, name: String, mesh: Mesh, place: Transform3D) -> void:
	var node := MeshInstance3D.new()
	node.name = name
	node.mesh = mesh
	node.transform = place
	root.add_child(node)
	node.owner = root # (in the editor, Godot leaves out what has no owner)


static func _named(node: Node, name: String) -> Node:
	node.name = name
	return node


static func _own(map: Node, node: Node) -> void:
	for child in node.get_children():
		child.owner = map
		_own(map, child)
