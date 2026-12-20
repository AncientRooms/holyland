## The mod's side of a map: <mod>/maps/NNN.json, only what differs from the disc's (its format:
## port/map_file/map_changes.h). Made from a scene, and a scene made from it.
@tool
extends RefCounted

const Space := preload("map_space.gd")
const MapData := preload("map_data.gd")
const HolylandMap := preload("holyland_map.gd")
const Record := preload("holyland_record.gd")
const ModFiles := preload("mod_files.gd")
const NEAR := 0.00005 # what a float and a scene's file lose: 0.005 cm


## The scene of a map with a mod's changes ({}: as on the disc). Null when the map's files cannot be read.
static func scene_of(map: int, changes: Dictionary) -> HolylandMap:
	var root := HolylandMap.new()
	root.number = map
	var data := root.map_data()
	if data.problem != "":
		root.free()
		return null
	root.name = "Map %03d" % map
	for list: String in HolylandMap.FOLDERS:
		var folder := Node3D.new()
		folder.name = HolylandMap.FOLDERS[list]
		folder.set_meta("_edit_lock_", true)
		root.add_child(folder)
		folder.owner = root
		_add_records(data, changes, list, folder)
	return root


## What to save of a scene; {} when it is the disc's map unchanged. Adds to `notes` what could not be kept.
static func of_scene(root: HolylandMap, notes: PackedStringArray) -> Dictionary:
	var data := root.map_data()
	var changed := {}
	var added := {}
	var seen := {}
	for record in root.records():
		if record.source().problem != "":
			notes.append("%s is left out: %s" % [record.name, record.source().problem])
			continue
		var difference := difference_of(root, record)
		if record.index == Record.ADDED:
			if data.grows(record.list):
				difference["copy_of"] = record.copy_of if record.from_map == Record.THIS_MAP else [record.from_map, record.copy_of]
				added.get_or_add(record.list, []).append(difference)
			continue
		seen[[record.list, record.index]] = true
		if not difference.is_empty():
			changed.get_or_add(record.list, {})[str(record.index)] = difference
	var removed := _removed(data, seen, notes)
	if changed.is_empty() and added.is_empty() and removed.is_empty():
		return {}
	var out := {"format": 1, "map": root.number, "made_from": data.made_from}
	for part: Array in [["changed", changed], ["removed", removed], ["added", added]]:
		if not part[1].is_empty():
			out[part[0]] = part[1]
	return out


static func read(path: String) -> Dictionary:
	if not FileAccess.file_exists(path):
		return {}
	var changes: Variant = JSON.parse_string(FileAccess.get_file_as_string(path))
	return changes if changes is Dictionary else {}


## An unchanged map has no file. False when it cannot be written.
static func write(path: String, changes: Dictionary) -> bool:
	if changes.is_empty():
		return not FileAccess.file_exists(path) or DirAccess.remove_absolute(path) == OK
	if path.begins_with(ModFiles.folder().path_join("maps")):
		ModFiles.built("maps")
	DirAccess.make_dir_recursive_absolute(path.get_base_dir())
	return write_json(path, changes)


## As the game's side reads it. False when it cannot be written.
static func write_json(path: String, what: Dictionary) -> bool:
	var file := FileAccess.open(path, FileAccess.WRITE)
	return file != null and file.store_string(JSON.stringify(_whole(what), "  ") + "\n")


static func _add_records(data: MapData, changes: Dictionary, list: String, folder: Node3D) -> void:
	var removed: Array = changes.get("removed", {}).get(list, [])
	var changed: Dictionary = changes.get("changed", {}).get(list, {})
	for index in data.count(list):
		if removed.has(float(index)):
			continue
		var record := Record.new()
		record.set_up(data, list, index)
		record.take(data, changed.get(str(index), {}))
		_put(record, folder)
	for addition: Dictionary in changes.get("added", {}).get(list, []):
		var of: Variant = addition.get("copy_of", -1)
		var from := int(of[0]) if of is Array else Record.THIS_MAP
		var source: MapData = data if from == Record.THIS_MAP else MapData.of(from)
		var index := int(of[1] if of is Array else of)
		if source.problem == "" and index >= 0 and index < source.count(list):
			var record := Record.new()
			record.set_up_added(source, list, index, from)
			record.take(source, addition)
			_put(record, folder)


static func _put(record: Record, folder: Node3D) -> void:
	if record.list == "rooms" or record.list == "lights":
		record.set_meta("_edit_lock_", true) # (they do not move)
	folder.add_child(record, true)
	record.owner = folder.owner


# The fields of a record that are not as it started
static func difference_of(root: Node3D, record: Record) -> Dictionary:
	var data := record.source()
	var disc := record.disc_values()
	var out := _moved(data, disc, place_in(root, record), record.list)
	for field: Dictionary in data.fields(record.list).values():
		if field.editable and not MapData.PLACED.has(field.name) and record.values.has(field.name) \
				and not _same(record.values[field.name], disc[field.name]):
			out[field.name] = record.values[field.name]
	if record.item_of_mod != null:
		out["item"] = record.item_in_files()
	if record.creature_of_mod != null:
		out["kind"] = record.kind_in_files()
	if record.behaviour_in_files() != "":
		out["behaviour"] = record.behaviour_in_files()
	elif record.behaviour != null:
		push_warning("%s: its behaviour %s is not in the mod's folder: it is left out." % [record.name, record.behaviour.resource_path])
	if record.from_map != Record.THIS_MAP: # (a copy from another map is there from the start unless this is said)
		for field: String in ["starts_off", "start"]:
			if disc.has(field):
				out[field] = record.values.get(field, disc[field])
	return out


# Numbers the game's floats cannot tell apart are the same (a scene's file rounds them)
static func _same(a: Variant, b: Variant) -> bool:
	if a is Array:
		for i in a.size():
			if not _same(a[i], b[i]):
				return false
		return true
	return is_equal_approx(a, b)


static func _moved(data: MapData, disc: Dictionary, place: Transform3D, list: String) -> Dictionary:
	var out := {}
	var fields := data.fields(list)
	if list == "map":
		if not _near(place.origin, Space.position_to_godot(disc.start_position)):
			out["start_position"] = Space.position_to_game(place.origin)
		var heading := Space.heading_to_game(place.basis.get_euler().y)
		if absf(angle_difference(heading, disc.start_heading)) > NEAR:
			out["start_heading"] = heading
		return out
	if not fields.has("position") or not fields.position.editable:
		return out
	if not _near(place.origin, Space.position_to_godot(disc.position)):
		out["position"] = Space.position_to_game(place.origin)
	var scale := Space.scale_to_godot(disc.scale)
	var turned := Basis.from_euler(Space.rotation_to_godot(disc.rotation))
	var before := turned * Basis.from_scale(scale)
	if _near(place.basis.x, before.x) and _near(place.basis.y, before.y) and _near(place.basis.z, before.z):
		return out
	# (a mirrored thing's turn and scale can be told apart in several ways: then both are said)
	var mirrored := scale.x < 0 or scale.y < 0 or scale.z < 0
	var turn := place.basis.orthonormalized()
	if mirrored or not (_near(turn.x, turned.x) and _near(turn.y, turned.y) and _near(turn.z, turned.z)):
		out["rotation"] = Space.rotation_to_game(place.basis.get_euler())
	if mirrored or not _near(place.basis.get_scale(), scale):
		out["scale"] = Space.scale_to_game(place.basis.get_scale())
	return out


static func _near(a: Vector3, b: Vector3) -> bool:
	return (a - b).abs()[(a - b).abs().max_axis_index()] <= NEAR


## Where it is in the map, through whatever it was put under
static func place_in(root: Node3D, node: Node3D) -> Transform3D:
	var place := node.transform
	var parent := node.get_parent()
	while parent != null and parent != root:
		if parent is Node3D:
			place = parent.transform * place
		parent = parent.get_parent()
	return place


static func _removed(data: MapData, seen: Dictionary, notes: PackedStringArray) -> Dictionary:
	var out := {}
	for list: String in data.lists():
		var gone := range(data.count(list)).filter(func(index: int) -> bool: return not seen.has([list, index]))
		if gone.is_empty():
			continue
		if data.grows(list):
			out[list] = gone
		else:
			notes.append("%s cannot be removed from a map: it stays as it is on the disc." % HolylandMap.FOLDERS[list])
	return out


# JSON.stringify writes 5.0 for what the game's files have as 5
static func _whole(value: Variant) -> Variant:
	if value is Dictionary:
		var out := {}
		for key: Variant in value:
			out[key] = _whole(value[key])
		return out
	if value is Array:
		return value.map(_whole)
	if value is float and is_finite(value) and value == roundf(value) and absf(value) < 1e9:
		return int(value)
	return value
