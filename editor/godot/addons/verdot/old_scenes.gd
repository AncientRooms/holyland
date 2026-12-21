## Scenes made before the plugin was called Verdot name its scripts by the old folder: they are written again with
## the new one. Nothing else in a file changes, and one that names no old script is not touched.
@tool
extends RefCounted

const OLD := "res://addons/holyland/"
const NEW := "res://addons/verdot/"
const PASSED_OVER := ["res://addons", "res://mods"]


## The files changed
static func rename_in(folder := "res://") -> PackedStringArray:
	var changed := PackedStringArray()
	for name in DirAccess.get_directories_at(folder): # (without those whose name starts with a dot)
		var path := folder.path_join(name)
		if not path in PASSED_OVER:
			changed.append_array(rename_in(path))
	for name in DirAccess.get_files_at(folder):
		if name.get_extension() in ["tscn", "tres"] and _rename(folder.path_join(name)):
			changed.append(folder.path_join(name))
	return changed


static func _rename(path: String) -> bool:
	var text := FileAccess.get_file_as_string(path)
	if not text.contains(OLD):
		return false
	var file := FileAccess.open(path + ".new", FileAccess.WRITE)
	if file == null or not file.store_string(text.replace(OLD, NEW)):
		push_error("%s still names the plugin's old folder: it could not be written" % path)
		return false
	file.close()
	return DirAccess.rename_absolute(path + ".new", path) == OK
