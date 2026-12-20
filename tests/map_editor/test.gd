## Run in the editor by tools/map_editor_test.py, in a copy of the project: opens each map it is given, checks an
## unchanged one saves nothing, changes it as a person would, saves, opens it again and compares.
@tool
extends EditorPlugin

const Dock := preload("res://addons/holyland/dock.gd")
const Game := preload("res://addons/holyland/game.gd")
const HolylandMap := preload("res://addons/holyland/holyland_map.gd")
const MapChanges := preload("res://addons/holyland/map_changes.gd")
const ModFiles := preload("res://addons/holyland/mod_files.gd")
const Record := preload("res://addons/holyland/holyland_record.gd")

var _failed := 0
var _checked := 0


func _ready() -> void:
	_run.call_deferred()


func _run() -> void:
	await _frames(20)
	Game.choose_path(Game.PROGRAM, OS.get_environment("TEST_KF4"))
	Game.choose_path(Game.DISC, OS.get_environment("TEST_DISC"))
	var dock: Dock = EditorInterface.get_base_control().find_children("Holyland", "VBoxContainer", true, false)[0]
	dock._list_maps()
	_check("the maps are listed", dock._all_maps.size() > 50)
	for number in OS.get_environment("TEST_MAPS").split(","):
		await _map(dock, int(number))
	if OS.get_environment("TEST_PLAY") != "":
		await _play(dock)
	var package := ProjectSettings.globalize_path("res://test.hlmod")
	var problem := ModFiles.make_package(package)
	var zip := ZIPReader.new()
	_check("the mod is packed", problem == "" and zip.open(package) == OK
			and zip.get_files().has("my-mod/mod.json") and zip.get_files().size() >= 2)
	print("%d of %d failed" % [_failed, _checked])
	get_tree().quit(1 if _failed > 0 else 0)


# The game itself, in a window, with the mod on
func _play(dock: Dock) -> void:
	var lines := PackedStringArray()
	var listen := func(line: String) -> void: lines.append(line)
	dock.game.told.connect(listen, CONNECT_DEFERRED)
	var start: Dictionary = dock.current_map().map_data().record("map", 0)
	_check("the game starts", dock.game.play(dock.current_map().number, start.start_position, start.start_heading, ModFiles.MODS))
	for wait in 100:
		await get_tree().create_timer(0.1).timeout
		if "\n".join(lines).contains("changed by"):
			break
	_check("  with the changes", "\n".join(lines).contains("changed by my-mod"))
	await get_tree().create_timer(2.0).timeout
	_check("  and goes on running", dock.game.is_running())
	var first := dock.game._process
	dock.game.play(dock.current_map().number, start.start_position, start.start_heading, ModFiles.MODS)
	await get_tree().create_timer(2.0).timeout
	_check("  started again, the first is closed", dock.game.is_running() and dock.game._process != first
			and not OS.is_process_running(first))
	dock.game.stop()


func _map(dock: Dock, number: int) -> void:
	var file := ModFiles.map_file(number)
	dock.open_map(number)
	await _frames(5)
	var map := dock.current_map()
	_check("map %03d opens" % number, map != null and map.number == number and map.map_data().problem == "")
	if map == null:
		return
	var data := map.map_data()
	var drawn := map.records().filter(func(record: Record) -> bool: return record.list == "rooms" and record._visual != null)
	_check("  its rooms are drawn", drawn.size() > 0)
	EditorInterface.save_scene()
	_check("  unchanged, nothing is saved", not FileAccess.file_exists(file))
	if FileAccess.file_exists(file):
		print(FileAccess.get_file_as_string(file).left(1500))
	if data.count("objects") < 4 or data.count("enemies") < 1 or data.count("items") < 1:
		return

	# as the Inspector and the 3D view do it
	var object := _record(map, "objects", 2)
	object.position += Vector3(1, 2, 3)
	object.set("use_script", 77)
	object.set("starts_off", true)
	_record(map, "objects", 1).rotation.y += 0.5
	_record(map, "map", 0).set("fog_color", Color8(10, 20, 30))
	_record(map, "lights", 0).set("ambient", Color(0.5, 0.25, 0.125))
	var copied := _record(map, "enemies", 0)
	var copy: Record = copied.duplicate()
	copied.get_parent().add_child(copy, true)
	copy.owner = map
	copy.position.x += 1
	_check("  a copy is a new one", copy.index == Record.ADDED and copy.copy_of == 0 and copied.index == 0)
	var gone := _record(map, "items", 0)
	gone.get_parent().remove_child(gone)
	gone.queue_free()
	var added := dock.add_record(map, {"list": "objects", "of": 3, "values": {}}, Vector3(1, 2, 3))
	var history := dock.undo.get_history_undo_redo(dock.undo.get_object_history_id(map))
	history.undo()
	_check("  adding is undone", added.get_parent() == null)
	history.redo()
	_check("  and done again", added.get_parent() != null)
	EditorInterface.save_scene()
	await _frames(2)

	var saved := MapChanges.read(file)
	var start: Array = data.record("objects", 2).position
	_check("  the changes are saved", saved.get("map") == float(number) and saved.get("made_from") == data.made_from)
	_check("  only what changed", saved.changed.keys().size() == 3 and saved.changed.objects.size() == 2
			and saved.changed.objects["2"].keys().size() == 3 and saved.changed.objects["1"].keys() == ["rotation"])
	var moved: Array = saved.changed.objects["2"].position
	_check("  in the game's space", absf(moved[0] - start[0] - 100) < 0.02 and absf(moved[1] - start[1] + 200) < 0.02
			and absf(moved[2] - start[2] + 300) < 0.02)
	_check("  colours as the game has them", saved.changed.map["0"].fog_color == [10.0, 20.0, 30.0]
			and saved.changed.lights["0"].ambient == [0.5, 0.25, 0.125])
	_check("  what was removed", saved.removed == {"items": [0.0]})
	_check("  and added", saved.added.enemies.size() == 1 and saved.added.enemies[0].copy_of == 0.0
			and saved.added.objects[0].position == [100.0, -200.0, -300.0])
	var path := map.scene_file_path

	# the scene's own file, then one made anew from the mod's changes
	EditorInterface.reload_scene_from_path(path)
	await _frames(5)
	_check("  the scene opened again is the same", _same(MapChanges.of_scene(dock.current_map(), []), saved))
	var rebuilt := MapChanges.scene_of(number, saved)
	EditorInterface.get_base_control().add_child(rebuilt)
	_check("  and one made from the changes", _same(MapChanges.of_scene(rebuilt, []), saved))
	rebuilt.queue_free()
	EditorInterface.save_scene()
	_check("  saved again, the same file", _same(MapChanges.read(file), saved))


# The same changes, but for a step of rounding (0.01 cm, 0.00001 radians)
func _same(a: Variant, b: Variant) -> bool:
	if a is Dictionary and b is Dictionary:
		return a.size() == b.size() and a.keys().all(func(key: String) -> bool: return b.has(key) and _same(a[key], b[key]))
	if a is Array and b is Array:
		return a.size() == b.size() and range(a.size()).all(func(i: int) -> bool: return _same(a[i], b[i]))
	if a is String or b is String:
		return a is String and b is String and a == b
	return absf(a - b) < 0.011


func _record(map: HolylandMap, list: String, index: int) -> Record:
	for record in map.records():
		if record.list == list and record.index == index:
			return record
	return null


func _check(what: String, ok: bool) -> void:
	_checked += 1
	if not ok:
		_failed += 1
	print("%s %s" % ["ok  " if ok else "FAIL", what])


func _frames(count: int) -> void:
	for i in count:
		await get_tree().process_frame
