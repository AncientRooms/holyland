## The mod the project makes: one folder in res://mods, as Holyland reads it, and the .hlmod to share.
@tool
extends RefCounted

const MODS := "res://mods"
const DETAILS: Array[String] = ["name", "version", "author", "description"]


## The mod's folder: the only one there is, or "my-mod" until there is one
static func folder() -> String:
	for name in DirAccess.get_directories_at(MODS):
		if not name.begins_with("."):
			return MODS.path_join(name)
	return MODS.path_join("my-mod")


static func map_file(map: int) -> String:
	return "%s/maps/%03d.json" % [folder(), map]


static func details() -> Dictionary:
	var out := {"name": "My Mod", "version": "1.0", "author": "", "description": ""}
	var file := folder() + "/mod.json"
	var read: Variant = JSON.parse_string(FileAccess.get_file_as_string(file)) if FileAccess.file_exists(file) else null
	if read is Dictionary:
		out.merge(read, true)
	return out


## Writes mod.json, whatever else it holds kept
static func set_details(to: Dictionary) -> bool:
	var all := details()
	all.merge(to, true)
	for detail: String in to:
		if to[detail] == null:
			all.erase(detail)
	DirAccess.make_dir_recursive_absolute(folder())
	var file := FileAccess.open(folder() + "/mod.json", FileAccess.WRITE)
	return file != null and file.store_string(JSON.stringify(all, "  ") + "\n")


## The map a new game starts on, -1: the game's own start
static func start_map() -> int:
	var start: Variant = details().get("start")
	return int(start.get("map", -1)) if start is Dictionary else -1


static func set_start_map(map: int) -> bool:
	return set_details({"start": {"map": map}} if map >= 0 else {"start": null})


## Zips the mod's folder as a .hlmod. What went wrong, "" when nothing did.
static func make_package(to: String) -> String:
	var files := _files_in(folder())
	if not Array(files).any(func(file: String) -> bool: return file.begins_with("maps/") or file == "content.json"):
		return "There is nothing in the mod yet: change a map and save it, or make an item."
	var zip := ZIPPacker.new()
	var error := zip.open(to)
	for file in files:
		if error != OK:
			break
		error = zip.start_file(folder().get_file().path_join(file))
		if error == OK:
			error = zip.write_file(FileAccess.get_file_as_bytes(folder().path_join(file)))
		if error == OK:
			error = zip.close_file()
	if error == OK:
		error = zip.close()
	return "" if error == OK else "%s cannot be written: %s" % [to, error_string(error)]


static func _files_in(at: String, inside := "") -> PackedStringArray:
	var out := PackedStringArray()
	for file in DirAccess.get_files_at(at.path_join(inside)):
		if not file.begins_with("."):
			out.append(inside.path_join(file))
	for name in DirAccess.get_directories_at(at.path_join(inside)):
		if not name.begins_with("."):
			out.append_array(_files_in(at, inside.path_join(name)))
	return out
