## The mod's kinds of creature (<mod>/creatures/*.tres, HolylandCreature) as content.json's "creatures" and
## "creature_changes" have them (content_files.gd writes the file).
@tool
extends RefCounted

const ModFiles := preload("../mod_files.gd")
const ContentFiles := preload("content_files.gd")
const Game := preload("../game.gd")


static func folder() -> String:
	return ModFiles.folder().path_join("creatures")


static func all() -> Array[HolylandCreature]:
	var out: Array[HolylandCreature] = []
	for file in DirAccess.get_files_at(folder()) if DirAccess.dir_exists_absolute(folder()) else PackedStringArray():
		if file.ends_with(".tres"):
			var creature := ResourceLoader.load(folder().path_join(file), "", ResourceLoader.CACHE_MODE_REUSE) as HolylandCreature
			if creature != null:
				out.append(creature)
	return out


static func id_of(creature: HolylandCreature) -> String:
	return creature.resource_path.get_file().get_basename()


## Its name in maps and scripts: "<mod>/<id>"
static func name_of(creature: HolylandCreature) -> String:
	return "%s/%s" % [ModFiles.folder().get_file(), id_of(creature)]


## A new kind, saved: its path, "" with a note when it cannot be
static func make(typed_name: String, notes: PackedStringArray) -> String:
	var id := ContentFiles.id_from(typed_name)
	var path := "%s/%s.tres" % [folder(), id]
	if id == "":
		notes.append("A creature's name needs a letter: \"%s\" has none." % typed_name)
		return ""
	if FileAccess.file_exists(path):
		notes.append("There is a creature called %s already." % id)
		return ""
	return _save(HolylandCreature.new(), path, notes)


## A change to one of the game's kinds: its path
static func make_change(game_s: int, notes: PackedStringArray) -> String:
	var path := "%s/change_%03d.tres" % [folder(), game_s]
	if FileAccess.file_exists(path):
		return path
	var creature := HolylandCreature.new()
	creature.like = game_s
	creature.changes_the_game_s = true
	return _save(creature, path, notes)


## A new kind with the body of one of the game's (`game_s`, 0 to 255) as a glTF file of the mod's, to change in Blender,
## and the actions that play its animations: its path, "" with a note when it cannot be
static func copy_game_s(typed_name: String, game_s: int, notes: PackedStringArray) -> String:
	var path := make(typed_name, notes)
	if path == "":
		return ""
	var stem := "creature_%03d" % game_s
	var to := folder().path_join(id_of(load(path)))
	if not Game.export_creature(game_s, to, notes):
		DirAccess.remove_absolute(path)
		return ""
	var read: Variant = JSON.parse_string(FileAccess.get_file_as_string(to.path_join(stem + ".json")))
	var creature := load(path) as HolylandCreature
	creature.like = game_s
	creature.model = to.path_join(stem + ".glb")
	var actions: Dictionary = read.get("actions", {}) if read is Dictionary else {}
	for action: String in actions:
		creature.actions[int(action)] = actions[action]
	DirAccess.remove_absolute(to.path_join(stem + ".json"))
	return _save(creature, path, notes)


## Into `content` ("creatures", "creature_changes"), each model copied to <mod>/bodies/<id>.glb; what is wrong goes in
## `notes`
static func put_in(content: Dictionary, notes: PackedStringArray) -> void:
	var creatures := {}
	var changes := {}
	var bodies := PackedStringArray()
	for creature in all():
		var fields := creature.fields(ContentFiles.name_of)
		if creature.model != "" and creature.changes_the_game_s:
			notes.append("%s: a change to the game's creature keeps its body: its model is left out." % id_of(creature))
		elif creature.model != "":
			var to := "bodies/%s.glb" % id_of(creature)
			ModFiles.built("bodies")
			if ContentFiles.copy_file(creature.model, ModFiles.folder().path_join(to)):
				fields["model"] = to
				bodies.append(to.get_file())
			else:
				notes.append("%s: its model %s cannot be read." % [id_of(creature), creature.model])
		if creature.behaviour != null:
			var path := creature.behaviour.resource_path
			if path.begins_with(ModFiles.folder() + "/"):
				fields["behaviour"] = path.trim_prefix(ModFiles.folder() + "/")
			else:
				notes.append("%s: its behaviour %s is not in the mod's folder: it is left out." % [id_of(creature), path])
		if creature.drop != null and not creature.drop.resource_path.begins_with(ContentFiles.folder()):
			notes.append("%s: it drops an item that is not one of the mod's (in %s)." % [id_of(creature), ContentFiles.folder()])
		if not creature.resistances.is_empty() and creature.resistances.size() != 9:
			notes.append("%s: resistances are nine numbers, or none: they are left out." % id_of(creature))
		if ContentFiles.id_from(id_of(creature)) != id_of(creature):
			notes.append("%s: the game takes only small letters, digits and _ in a creature's file name." % id_of(creature))
		if creature.changes_the_game_s:
			changes[str(creature.like)] = fields
		else:
			creatures[id_of(creature)] = fields
	ContentFiles.remove_old_files("bodies", bodies)
	if not creatures.is_empty():
		content["creatures"] = creatures
	if not changes.is_empty():
		content["creature_changes"] = changes


static func _save(creature: HolylandCreature, path: String, notes: PackedStringArray) -> String:
	DirAccess.make_dir_recursive_absolute(folder())
	var error := ResourceSaver.save(creature, path)
	if error != OK:
		notes.append("%s cannot be written: %s" % [path, error_string(error)])
		return ""
	return path
