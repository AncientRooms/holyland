## The mod's items (<mod>/items/*.tres, HolylandItem) as Holyland reads them: <mod>/content.json, and each model copied
## to <mod>/models/<id>.glb. The .tres files go with the mod, for its scripts (port/include/port/verdot.h); the game
## reads only content.json.
@tool
extends RefCounted

const ModFiles := preload("../mod_files.gd")
const CreatureFiles := preload("creature_files.gd")
const MagicFiles := preload("magic_files.gd")
const MOST_NAME := 48 # (port/content/content.cpp: an item's name)


## Every item of the mod's, by file
static func all() -> Array[HolylandItem]:
	var out: Array[HolylandItem] = []
	for file in _files(folder()):
		var item := ResourceLoader.load(file, "", ResourceLoader.CACHE_MODE_REUSE) as HolylandItem
		if item != null:
			out.append(item)
	return out


## Where the mod's items are
static func folder() -> String:
	return ModFiles.folder().path_join("items")


## Its name in the mod's files: the file's
static func id_of(item: HolylandItem) -> String:
	return item.resource_path.get_file().get_basename()


## Its name in the game and in maps' and scripts' items: "<mod>/<id>"
static func name_of(item: HolylandItem) -> String:
	return "%s/%s" % [ModFiles.folder().get_file(), id_of(item)]


## A name the game takes from what a person typed: "Iron Key" -> "iron_key"; "" when nothing is left
static func id_from(typed: String) -> String:
	var out := ""
	for c in typed.strip_edges().to_lower().replace(" ", "_"):
		if (c >= "a" and c <= "z") or (c >= "0" and c <= "9") or c == "_":
			out += c
	return "" if out.is_valid_int() else out.left(MOST_NAME)


## A new item of a kind (HolylandItem, HolylandWeapon or HolylandWorn), saved: its path, "" with a note when it cannot be
static func make(kind: GDScript, typed_name: String, notes: PackedStringArray) -> String:
	var id := id_from(typed_name)
	var path := "%s/%s.tres" % [folder(), id]
	if id == "":
		notes.append("An item's name needs a letter: \"%s\" has none." % typed_name)
		return ""
	if FileAccess.file_exists(path):
		notes.append("There is an item called %s already." % id)
		return ""
	var item: HolylandItem = kind.new()
	item.shown_name = typed_name.strip_edges()
	DirAccess.make_dir_recursive_absolute(folder())
	var error := ResourceSaver.save(item, path)
	if error != OK:
		notes.append("%s cannot be written: %s" % [path, error_string(error)])
		return ""
	return path


## A change to one of the game's items: its path
static func make_change(game_s: int, notes: PackedStringArray) -> String:
	var kind: GDScript = HolylandWorn if game_s >= 220 else HolylandWeapon if game_s >= 150 else HolylandItem
	var path := "%s/change_%03d.tres" % [folder(), game_s]
	if FileAccess.file_exists(path):
		return path
	var item: HolylandItem = kind.new()
	item.like = game_s
	item.changes_the_game_s = true
	DirAccess.make_dir_recursive_absolute(folder())
	var error := ResourceSaver.save(item, path)
	if error != OK:
		notes.append("%s cannot be written: %s" % [path, error_string(error)])
		return ""
	return path


## Writes content.json and the models; what is wrong goes in `notes` (left out, the rest written). False: not written.
static func write(notes: PackedStringArray) -> bool:
	var items := {}
	var changes := {}
	var models := PackedStringArray()
	for item in all():
		var fields := item.fields(name_of)
		_check(item, notes)
		if item.behaviour != null:
			_behaviour(item, fields, notes)
		if item.model != "":
			var to := "models/%s.glb" % id_of(item)
			ModFiles.built("models")
			if copy_file(item.model, ModFiles.folder().path_join(to)):
				fields["model"] = to
				models.append(to.get_file())
			else:
				notes.append("%s: its model %s cannot be read." % [id_of(item), item.model])
		if item.changes_the_game_s:
			if changes.has(str(item.like)):
				notes.append("%s: the game's item %d is changed by another of the mod's items too: it is left out." % [id_of(item), item.like])
				continue
			changes[str(item.like)] = fields
		elif items.has(id_of(item)):
			notes.append("%s: two of the mod's items have this name, in two folders: the second is left out." % item.resource_path)
		else:
			items[id_of(item)] = fields
	remove_old_files("models", models)
	var file := ModFiles.folder().path_join("content.json")
	var content := {"format": 1}
	if not items.is_empty():
		content["items"] = items
	if not changes.is_empty():
		content["changes"] = changes
	CreatureFiles.put_in(content, notes)
	MagicFiles.put_in(content, notes)
	if content.size() == 1:
		DirAccess.remove_absolute(file)
		return true
	DirAccess.make_dir_recursive_absolute(ModFiles.folder())
	var out := FileAccess.open(file, FileAccess.WRITE)
	return out != null and out.store_string(JSON.stringify(content, "  ", false) + "\n")


static func _check(item: HolylandItem, notes: PackedStringArray) -> void:
	var kind := item.like_range()
	if item.like < kind.x or item.like > kind.y:
		notes.append("%s: it is like item %d, which is not of its kind (%d to %d)." % [id_of(item), item.like, kind.x, kind.y])
	if item.changes_the_game_s and item.text != "":
		notes.append("%s: the text of the game's own items is in text.json: its text is left out." % id_of(item))
	if id_from(id_of(item)) != id_of(item):
		notes.append("%s: the game takes only small letters, digits and _ in an item's file name." % id_of(item))
	if item.turns_into != null and not item.turns_into.resource_path.begins_with(folder()):
		notes.append("%s: it turns into an item that is not one of the mod's (in %s)." % [id_of(item), folder()])


# Its script, by its path in the mod's folder: one outside it does not go with the mod
static func _behaviour(item: HolylandItem, fields: Dictionary, notes: PackedStringArray) -> void:
	var path := item.behaviour.resource_path
	if not path.begins_with(ModFiles.folder() + "/"):
		notes.append("%s: its behaviour %s is not in the mod's folder (%s): it is left out." % [id_of(item), path, ModFiles.folder()])
	elif item.behaviour.source_code.contains("\nclass_name ") or item.behaviour.source_code.begins_with("class_name "):
		notes.append("%s: its behaviour %s says class_name, which the game refuses (the names are one list for every mod: preload instead)." % [id_of(item), path])
	else:
		fields["behaviour"] = path.trim_prefix(ModFiles.folder() + "/")


## Copies a file into the mod; false when it cannot be read or written
static func copy_file(from: String, to: String) -> bool:
	var bytes := FileAccess.get_file_as_bytes(from)
	if bytes.is_empty():
		return false
	if FileAccess.file_exists(to) and FileAccess.get_file_as_bytes(to) == bytes:
		return true
	DirAccess.make_dir_recursive_absolute(to.get_base_dir())
	var out := FileAccess.open(to, FileAccess.WRITE)
	return out != null and out.store_buffer(bytes)


## Models in a folder of the mod's (models/, bodies/) of items or creatures that are no more
static func remove_old_files(of: String, kept: PackedStringArray) -> void:
	var folder := ModFiles.folder().path_join(of)
	for file in DirAccess.get_files_at(folder) if DirAccess.dir_exists_absolute(folder) else PackedStringArray():
		if file.ends_with(".glb") and not kept.has(file):
			DirAccess.remove_absolute(folder.path_join(file))


static func _files(at: String) -> PackedStringArray:
	var out := PackedStringArray()
	if not DirAccess.dir_exists_absolute(at):
		return out
	for file in DirAccess.get_files_at(at):
		if file.ends_with(".tres"):
			out.append(at.path_join(file))
	for name in DirAccess.get_directories_at(at):
		out.append_array(_files(at.path_join(name)))
	return out
