## Scripts of the mod's (port/include/port/verdot.h): an item's behaviour and the mod's own, made from a template of
## their kind in <mod>/scripts/. The game runs them; a mod with scripts starts off until the player turns it on.
@tool
extends RefCounted

const ModFiles := preload("../mod_files.gd")
const ContentFiles := preload("content_files.gd")
const MAIN := "scripts/main.gd"

const TEMPLATES := {
	"HolylandItemBehavior": "\n## What %s does when used\nfunc on_use() -> void:\n\tgame.notice(\"Used.\")\n",
	"HolylandWeaponBehavior": "\n## %s hurt an enemy (hit.target)\nfunc on_hit(hit: HolylandHit) -> void:\n\tpass\n",
	"HolylandWornBehavior": "\n## The player was hurt while wearing %s\nfunc on_player_hit(hit: HolylandHit) -> void:\n\tpass\n",
	"HolylandCreatureBehavior": "\n## One of the kind %s came into play: `enemy` is it\nfunc on_spawn() -> void:\n\tpass\n\n\nfunc on_hurt(hit: HolylandHit) -> void:\n\tpass\n\n\nfunc on_death() -> void:\n\tpass\n",
	"HolylandModBehavior": "\n## A game was begun or a save loaded: `save` is that game's%s\nfunc on_loaded() -> void:\n\tpass\n\n\nfunc on_frame(seconds: float) -> void:\n\tpass\n",
}


## An item's or a creature's behaviour: made when it has none, and given to it. Its path, "" with a note when it cannot be.
static func make_for(thing: Resource, notes: PackedStringArray) -> String:
	if thing.behaviour != null:
		return thing.behaviour.resource_path
	var kind := "HolylandCreatureBehavior" if thing is HolylandCreature else "HolylandWeaponBehavior" if thing is HolylandWeapon \
			else "HolylandWornBehavior" if thing is HolylandWorn else "HolylandItemBehavior"
	var id := thing.resource_path.get_file().get_basename()
	var path := ModFiles.folder().path_join("scripts/%s.gd" % id)
	if not _write(path, kind, id, notes):
		return ""
	thing.behaviour = load(path)
	var error := ResourceSaver.save(thing)
	if error != OK:
		notes.append("%s cannot be saved: %s" % [thing.resource_path, error_string(error)])
		return ""
	return path


## The mod's own script (mod.json's "script"): made when it has none. Its path, "" with a note when it cannot be.
static func make_main(notes: PackedStringArray) -> String:
	var named: Variant = ModFiles.details().get("script")
	if named is String and named != "" and FileAccess.file_exists(ModFiles.folder().path_join(named)):
		return ModFiles.folder().path_join(named)
	var path := ModFiles.folder().path_join(MAIN)
	if not FileAccess.file_exists(path) and not _write(path, "HolylandModBehavior", "", notes):
		return ""
	if not ModFiles.set_details({"script": MAIN}):
		notes.append("%s/mod.json cannot be written." % ModFiles.folder())
		return ""
	return path


## What is wrong with the mod's scripts as the game will take them; notes for each
static func check(notes: PackedStringArray) -> void:
	for path in _scripts(ModFiles.folder()):
		var text := FileAccess.get_file_as_string(path)
		if text.begins_with("class_name ") or text.contains("\nclass_name "):
			notes.append("%s says class_name, which the game refuses: the names are one list for every mod (preload instead)." % path)
		var script := GDScript.new()
		script.source_code = text
		if script.reload() != OK:
			notes.append("%s has a mistake: Godot's output says where." % path)


static func _write(path: String, kind: String, what: String, notes: PackedStringArray) -> bool:
	DirAccess.make_dir_recursive_absolute(path.get_base_dir())
	var out := FileAccess.open(path, FileAccess.WRITE)
	if out == null:
		notes.append("%s cannot be written." % path)
		return false
	out.store_string("extends %s\n" % kind + TEMPLATES[kind] % what)
	out.close()
	EditorInterface.get_resource_filesystem().update_file(path)
	return true


static func _scripts(at: String) -> PackedStringArray:
	var out := PackedStringArray()
	for file in DirAccess.get_files_at(at) if DirAccess.dir_exists_absolute(at) else PackedStringArray():
		if file.ends_with(".gd"):
			out.append(at.path_join(file))
	for name in DirAccess.get_directories_at(at) if DirAccess.dir_exists_absolute(at) else PackedStringArray():
		if not name.begins_with(".") and not FileAccess.file_exists(at.path_join(name).path_join(".gdignore")):
			out.append_array(_scripts(at.path_join(name)))
	return out
