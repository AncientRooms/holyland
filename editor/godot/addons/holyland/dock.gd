## The Holyland dock: which maps there are, what to add to the one open, playing it, and making the mod.
@tool
extends VBoxContainer

const Game := preload("game.gd")
const HolylandMap := preload("holyland_map.gd")
const MapChanges := preload("map_changes.gd")
const MapData := preload("map_data.gd")
const ModFiles := preload("mod_files.gd")
const Record := preload("holyland_record.gd")
const Space := preload("map_space.gd")
const SCENES := "res://maps" # (git-ignored: where everything stands is the game's data)
const REACH := 30.0          # how far ahead of the camera a new thing is put at most, and where there is no wall

var undo: EditorUndoRedoManager
var game := Game.new()

var _maps := ItemList.new()
var _map_filter := LineEdit.new()
var _map_part := VBoxContainer.new()
var _what := OptionButton.new()
var _counts := Label.new()
var _collision := CheckBox.new()
var _play := Button.new()
var _said := RichTextLabel.new()
var _all_maps := []


func _init() -> void:
	name = "Holyland"
	var tabs := TabContainer.new()
	tabs.size_flags_vertical = SIZE_EXPAND_FILL
	add_child(tabs)
	tabs.add_child(_maps_tab())
	tabs.add_child(_mod_tab())
	tabs.add_child(_setup_tab())
	_said.custom_minimum_size.y = 90
	_said.scroll_following = true
	_said.selection_enabled = true
	add_child(_said)
	game.told.connect(say, CONNECT_DEFERRED)
	game.stopped.connect(_game_stopped, CONNECT_DEFERRED)


func _ready() -> void:
	_list_maps()
	show_map(null)


func say(line: String) -> void:
	_said.append_text(line.replace("[", "[lb]") + "\n")


## The map in the editor now, null when the scene is something else
func current_map() -> HolylandMap:
	return EditorInterface.get_edited_scene_root() as HolylandMap


## (the plugin, when another scene is shown)
func show_map(map: HolylandMap) -> void:
	_map_part.visible = map != null and map.map_data().problem == ""
	_what.clear()
	if not _map_part.visible:
		return
	_collision.set_pressed_no_signal(map.show_collision)
	_list_kinds(map.map_data())
	count()


## How much of the game's room the map uses
func count() -> void:
	var map := current_map()
	if map == null or not _map_part.visible:
		return
	var data := map.map_data()
	var used := {}
	for record in map.records():
		if record.index == Record.ADDED:
			used[record.list] = used.get(record.list, 0) + 1
	var parts := PackedStringArray()
	var full := false
	for list: String in ["objects", "enemies", "items"]:
		# (one taken away still has its place in the list)
		var now: int = data.count(list) + used.get(list, 0)
		parts.append("%s %d of %d" % [HolylandMap.FOLDERS[list], now, data.room(list)])
		full = full or now > data.room(list)
	_counts.text = "\n".join(parts)
	_counts.modulate = Color.TOMATO if full else Color.WHITE


## Opens a map: taken from the disc the first time, with the mod's changes to it
func open_map(number: int) -> void:
	var path := "%s/%03d.tscn" % [SCENES, number]
	if not EditorInterface.get_open_scenes().has(path) and not _make_scene(number, path):
		return
	EditorInterface.open_scene_from_path(path)
	EditorInterface.set_main_screen_editor("3D")


## (the plugin, when the scene was saved) writes the mod's changes to the map
func save_map(map: HolylandMap) -> void:
	if map.map_data().problem != "":
		say("Map %03d's changes were not saved: %s" % [map.number, map.map_data().problem])
		return
	var notes := PackedStringArray()
	var changes := MapChanges.of_scene(map, notes)
	var file := ModFiles.map_file(map.number)
	if not MapChanges.write(file, changes):
		say("%s cannot be written: the map's changes were not saved." % file)
		return
	if not changes.is_empty() and not FileAccess.file_exists(ModFiles.folder() + "/mod.json"):
		ModFiles.set_details({})
	for note in notes:
		say(note)
	say("Map %03d is as on the disc: nothing to save." % map.number if changes.is_empty()
			else "Saved the changes to %s." % file)


# ---- Maps ------------------------------------------------------------------------------------------------------------

func _maps_tab() -> Control:
	var tab := VBoxContainer.new()
	tab.name = "Maps"
	_map_filter.placeholder_text = "Filter Maps"
	_map_filter.clear_button_enabled = true
	_map_filter.text_changed.connect(func(_text: String) -> void: _fill_maps())
	tab.add_child(_map_filter)
	_maps.size_flags_vertical = SIZE_EXPAND_FILL
	_maps.item_activated.connect(func(item: int) -> void: open_map(_maps.get_item_metadata(item)))
	tab.add_child(_maps)
	tab.add_child(_button("Open", _open_chosen))
	tab.add_child(_map_part)
	_map_part.add_child(HSeparator.new())
	_collision.text = "Show Collision"
	_collision.toggled.connect(_show_collision)
	_map_part.add_child(_collision)
	var add := HBoxContainer.new()
	_what.size_flags_horizontal = SIZE_EXPAND_FILL
	_what.clip_text = true
	add.add_child(_what)
	add.add_child(_button("Add", _add_chosen))
	_map_part.add_child(add)
	_map_part.add_child(_counts)
	_play = _button("Play Here", _play_here)
	_play.tooltip_text = "Saves the map and starts Holyland where the view is"
	_map_part.add_child(_play)
	return tab


func _list_maps() -> void:
	var problems := PackedStringArray()
	_all_maps = Game.maps(problems)
	for problem in problems:
		say(problem)
	_fill_maps()


func _fill_maps() -> void:
	_maps.clear()
	for map: Dictionary in _all_maps:
		var line := "%03d  %s" % [map.map, map.title]
		if _map_filter.text == "" or line.containsn(_map_filter.text):
			_maps.set_item_metadata(_maps.add_item(line), int(map.map))


func _open_chosen() -> void:
	var chosen := _maps.get_selected_items()
	if not chosen.is_empty():
		open_map(_maps.get_item_metadata(chosen[0]))


func _make_scene(number: int, path: String) -> bool:
	var problems := PackedStringArray()
	if not Game.export_map(number, problems):
		say(problems[0])
		return false
	HolylandMap.forget(number)
	var changes := MapChanges.read(ModFiles.map_file(number))
	var root := MapChanges.scene_of(number, changes)
	if root == null:
		say(MapData.new(number).problem)
		return false
	if not changes.is_empty() and changes.get("made_from") != root.map_data().made_from:
		say("The mod's changes to map %03d were made from another disc's map: the game leaves them out until the "
				% number + "map is saved again.")
	var scene := PackedScene.new()
	var error := scene.pack(root)
	root.free()
	DirAccess.make_dir_recursive_absolute(SCENES)
	if error == OK:
		error = ResourceSaver.save(scene, path)
	if error != OK:
		say("%s cannot be written: %s" % [path, error_string(error)])
	return error == OK


func _show_collision(shown: bool) -> void:
	if current_map() != null:
		current_map().show_collision = shown


# ---- Adding things ---------------------------------------------------------------------------------------------------

func _list_kinds(data: MapData) -> void:
	for list: String in ["objects", "enemies"]:
		var kinds := {}
		for index in data.count(list):
			kinds.get_or_add(int(data.record(list, index).kind), index)
		for kind: int in kinds:
			var values := data.record(list, kinds[kind])
			_add_choice("%s: %s" % ["Object" if list == "objects" else "Enemy", data.name_of(list, values)],
					{"list": list, "of": kinds[kind], "values": {}})
	if data.count("items") > 0:
		for item: int in data.items(true):
			_add_choice("Item: %s" % data.item_name(item), {"list": "items", "of": 0, "values": {"item": float(item),
					"chance": 100.0, "times": 1.0}})


func _add_choice(text: String, choice: Dictionary) -> void:
	_what.add_item(text)
	_what.set_item_metadata(_what.item_count - 1, choice)


func _add_chosen() -> void:
	var map := current_map()
	if map != null and _what.selected >= 0:
		add_record(map, _what.get_item_metadata(_what.selected), _ahead(map.map_data()))


## Adds a copy of a thing of the map's at a place in Godot's space, with undo
func add_record(map: HolylandMap, choice: Dictionary, at: Vector3) -> Record:
	var record := Record.new()
	record.set_up_added(map.map_data(), choice.list, choice.of)
	record.take(map.map_data(), choice.values)
	record.position = at
	var folder := map.folder(choice.list)
	undo.create_action("Add %s" % record.name.trim_prefix("New "), UndoRedo.MERGE_DISABLE, map)
	undo.add_do_method(folder, "add_child", record, true)
	undo.add_do_property(record, "owner", map)
	undo.add_do_reference(record)
	undo.add_undo_method(folder, "remove_child", record)
	undo.commit_action()
	EditorInterface.get_selection().clear()
	EditorInterface.get_selection().add_node(record)
	return record


# Where the view's middle meets the map, or some way ahead
func _ahead(data: MapData) -> Vector3:
	var camera := EditorInterface.get_editor_viewport_3d().get_camera_3d().global_transform
	var direction := -camera.basis.z.normalized()
	var distance := data.distance_along(camera.origin, direction)
	return camera.origin + direction * (distance if distance < REACH else 3.0)


# ---- Playing ---------------------------------------------------------------------------------------------------------

func _play_here() -> void:
	var map := current_map()
	if map == null:
		return
	if game.is_running():
		say("Holyland is running already: close it first.")
		return
	EditorInterface.save_scene()
	var camera := EditorInterface.get_editor_viewport_3d().get_camera_3d().global_transform
	var missing := Game.missing()
	if missing != "":
		say(missing)
	elif game.play(map.number, Space.position_to_game(camera.origin),
			Space.heading_to_game(camera.basis.get_euler().y), ModFiles.MODS):
		_play.disabled = true
		say("Starting Holyland in map %03d." % map.number)
	else:
		say("%s did not start." % Game.path(Game.PROGRAM))


func _game_stopped() -> void:
	_play.disabled = false
	say("Holyland was closed.")


# ---- The mod ---------------------------------------------------------------------------------------------------------

func _mod_tab() -> Control:
	var tab := VBoxContainer.new()
	tab.name = "Mod"
	var boxes := {}
	var now := ModFiles.details()
	for detail in ModFiles.DETAILS:
		tab.add_child(_label(detail.capitalize()))
		boxes[detail] = LineEdit.new()
		boxes[detail].text = str(now[detail])
		tab.add_child(boxes[detail])
	tab.add_child(_button("Make Mod...", func() -> void:
		var typed := {}
		for detail: String in boxes:
			typed[detail] = boxes[detail].text
		if not ModFiles.set_details(typed):
			say("%s/mod.json cannot be written." % ModFiles.folder())
			return
		_choose_file(EditorFileDialog.FILE_MODE_SAVE_FILE, ["*.hlmod ; Holyland mod"], _make_package)))
	return tab


func _make_package(to: String) -> void:
	if EditorInterface.get_edited_scene_root() is HolylandMap:
		EditorInterface.save_scene()
	var problem := ModFiles.make_package(to)
	say(problem if problem != "" else "Made %s. Drop it on Holyland's window to install it." % to)


# ---- Setup -----------------------------------------------------------------------------------------------------------

func _setup_tab() -> Control:
	var tab := VBoxContainer.new()
	tab.name = "Setup"
	_add_path(tab, "Holyland program (kf4)", Game.PROGRAM, [])
	_add_path(tab, "King's Field IV disc image", Game.DISC, ["*.iso, *.chd ; Disc images"])
	return tab


func _add_path(tab: Control, text: String, setting: String, filters: Array) -> void:
	tab.add_child(_label(text))
	var row := HBoxContainer.new()
	var box := LineEdit.new()
	box.size_flags_horizontal = SIZE_EXPAND_FILL
	box.text = Game.path(setting)
	var change := func(to: String) -> void:
		box.text = to
		Game.choose_path(setting, to)
		Game.forget_exports()
		_list_maps()
	box.text_submitted.connect(change)
	row.add_child(box)
	row.add_child(_button("Browse...", func() -> void:
		_choose_file(EditorFileDialog.FILE_MODE_OPEN_FILE, filters, change)))
	tab.add_child(row)


# ---- Small parts -----------------------------------------------------------------------------------------------------

func _choose_file(mode: EditorFileDialog.FileMode, filters: Array, chosen: Callable) -> void:
	var dialog := EditorFileDialog.new()
	dialog.access = EditorFileDialog.ACCESS_FILESYSTEM
	dialog.file_mode = mode
	dialog.filters = PackedStringArray(filters)
	dialog.file_selected.connect(chosen)
	dialog.visibility_changed.connect(func() -> void:
		if not dialog.visible:
			dialog.queue_free.call_deferred())
	add_child(dialog)
	dialog.popup_file_dialog()


static func _label(text: String) -> Label:
	var label := Label.new()
	label.text = text
	return label


static func _button(text: String, pressed: Callable) -> Button:
	var button := Button.new()
	button.text = text
	button.pressed.connect(pressed)
	return button
