## The mod's magic (<mod>/magic/*.tres, HolylandMagic) as content.json's "magic" and "magic_changes" have them
## (content_files.gd writes the file).
@tool
extends RefCounted

const ModFiles := preload("../mod_files.gd")
const ContentFiles := preload("content_files.gd")
const ROOM := 31 # (Magics::free_rows in port/content/magics.cpp)


static func folder() -> String:
	return ModFiles.folder().path_join("magic")


static func all() -> Array[HolylandMagic]:
	var out: Array[HolylandMagic] = []
	for file in DirAccess.get_files_at(folder()) if DirAccess.dir_exists_absolute(folder()) else PackedStringArray():
		if file.ends_with(".tres"):
			var magic := ResourceLoader.load(folder().path_join(file), "", ResourceLoader.CACHE_MODE_REUSE) as HolylandMagic
			if magic != null:
				out.append(magic)
	return out


static func id_of(magic: HolylandMagic) -> String:
	return magic.resource_path.get_file().get_basename()


## A new magic, saved: its path, "" with a note when it cannot be
static func make(typed_name: String, notes: PackedStringArray) -> String:
	var id := ContentFiles.id_from(typed_name)
	var path := "%s/%s.tres" % [folder(), id]
	if id == "":
		notes.append("A magic's name needs a letter: \"%s\" has none." % typed_name)
		return ""
	if FileAccess.file_exists(path):
		notes.append("There is a magic called %s already." % id)
		return ""
	var magic := HolylandMagic.new()
	magic.shown_name = typed_name.strip_edges()
	return _save(magic, path, notes)


## A change to one of the game's magic: its path
static func make_change(game_s: int, notes: PackedStringArray) -> String:
	var path := "%s/change_%03d.tres" % [folder(), game_s]
	if FileAccess.file_exists(path):
		return path
	var magic := HolylandMagic.new()
	magic.like = game_s
	magic.changes_the_game_s = true
	return _save(magic, path, notes)


## Into `content` ("magic", "magic_changes"); what is wrong goes in `notes`
static func put_in(content: Dictionary, notes: PackedStringArray) -> void:
	var magic := {}
	var changes := {}
	for one in all():
		var fields := one.fields()
		if one.behaviour != null:
			var path := one.behaviour.resource_path
			if path.begins_with(ModFiles.folder() + "/"):
				fields["behaviour"] = path.trim_prefix(ModFiles.folder() + "/")
			else:
				notes.append("%s: its behaviour %s is not in the mod's folder: it is left out." % [id_of(one), path])
		for list: Array in [["attack", 9], ["cures", 6], ["strength_bonus", 9], ["defence_bonus", 9]]:
			var size: int = one.get(list[0]).size()
			if size != 0 and size != list[1]:
				notes.append("%s: %s is %d numbers, or none: it is left out." % [id_of(one), list[0], list[1]])
		if ContentFiles.id_from(id_of(one)) != id_of(one):
			notes.append("%s: the game takes only small letters, digits and _ in a magic's file name." % id_of(one))
		if one.changes_the_game_s:
			changes[str(one.like)] = fields
		else:
			magic[id_of(one)] = fields
	if magic.size() > ROOM:
		notes.append("The game has room for %d of a mod's magic, and this mod has %d: those after the first %d by name are left out." % [ROOM, magic.size(), ROOM])
	if not magic.is_empty():
		content["magic"] = magic
	if not changes.is_empty():
		content["magic_changes"] = changes


static func _save(magic: HolylandMagic, path: String, notes: PackedStringArray) -> String:
	DirAccess.make_dir_recursive_absolute(folder())
	var error := ResourceSaver.save(magic, path)
	if error != OK:
		notes.append("%s cannot be written: %s" % [path, error_string(error)])
		return ""
	return path
