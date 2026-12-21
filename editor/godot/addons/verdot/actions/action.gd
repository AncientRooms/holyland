## Something that happens in a map of your own: a step of "When Used", "When Killed" and the rest. Each kind writes its
## part of the map's script (port/map_file/script_text.hpp). A new kind is a new file beside this one.
@tool
class_name HolylandAction
extends Resource

## What the map's script is written with (own/script_writer.gd)
const Writer := preload("../own/script_writer.gd")


## Its lines of the script
func write(_to: Writer) -> void:
	pass


## The names of the map's things an action can be about
static func things(lists: Array) -> String:
	var root := EditorInterface.get_edited_scene_root()
	var names := PackedStringArray()
	if root != null and root.has_method("thing_names"):
		names = root.thing_names(lists)
	return ",".join(names)


## How the script names an item: the game's by number, the mod's by name
static func item_word(game_s: int, mod_s: HolylandItem) -> String:
	const ContentFiles := preload("../content/content_files.gd")
	return ContentFiles.name_of(mod_s) if mod_s != null else str(game_s)


static func items() -> String:
	const MapData := preload("../map_data.gd")
	var data := MapData.of(MapData.FIRST_MAP)
	if data.problem != "":
		return ""
	return ",".join(data.items(false).map(func(item: int) -> String:
		return "%s:%d" % [data.item_name(item).replace(",", " ").replace(":", " "), item]))
