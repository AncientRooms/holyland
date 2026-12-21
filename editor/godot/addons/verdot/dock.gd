## The Verdot dock: which maps there are, what to add to the one open, playing it, and making the mod.
@tool
extends VBoxContainer

const Game := preload("game.gd")
const HolylandMap := preload("holyland_map.gd")
const MapChanges := preload("map_changes.gd")
const MapData := preload("map_data.gd")
const ContentFiles := preload("content/content_files.gd")
const BehaviourFiles := preload("content/behaviour_files.gd")
const CreatureFiles := preload("content/creature_files.gd")
const MagicFiles := preload("content/magic_files.gd")
const ModFiles := preload("mod_files.gd")
const OwnMap := preload("own/own_map.gd")
const OwnMapFiles := preload("own/own_map_files.gd")
const Record := preload("holyland_record.gd")
const Space := preload("map_space.gd")
const SCENES := "res://maps" # (git-ignored: where everything stands is the game's data)
const REACH := 30.0          # how far ahead of the camera a new thing is put at most, and where there is no wall

var undo: EditorUndoRedoManager
var game := Game.new()

var _maps := ItemList.new()
var _map_filter := LineEdit.new()
var _map_part := VBoxContainer.new()
var _from_map := OptionButton.new()
var _what := OptionButton.new()
var _own_part := HBoxContainer.new()
var _start := OptionButton.new()
var _counts := Label.new()
var _collision := CheckBox.new()
var _play := Button.new()
var _said := RichTextLabel.new()
var _items := ItemList.new()
var _item_filter := LineEdit.new()
var _all_maps := []


func _init() -> void:
	name = "Verdot"
	var tabs := TabContainer.new()
	tabs.size_flags_vertical = SIZE_EXPAND_FILL
	add_child(tabs)
	tabs.add_child(_maps_tab())
	tabs.add_child(_content_tab())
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
	_own_part.visible = map is OwnMap
	_collision.visible = not map is OwnMap
	_collision.set_pressed_no_signal(map.show_collision)
	_choose_from_map(MapData.FIRST_MAP if map is OwnMap else map.number)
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
		var now: int = (0 if map is OwnMap else data.count(list)) + used.get(list, 0)
		parts.append("%s %d of %d" % [HolylandMap.FOLDERS[list], now, data.room(list)])
		full = full or now > data.room(list)
	_counts.text = "\n".join(parts)
	_counts.modulate = Color.TOMATO if full else Color.WHITE


## Opens a map: taken from the disc the first time, with the mod's changes to it
func open_map(number: int) -> void:
	var path := "%s/%03d.tscn" % [SCENES, number]
	if OwnMapFiles.numbers().has(number):
		path = OwnMapFiles.scene_path(number)
		if not _take_first_map():
			return
	elif not EditorInterface.get_open_scenes().has(path) and not _make_scene(number, path):
		return
	EditorInterface.open_scene_from_path(path)
	EditorInterface.set_main_screen_editor("3D")


## Makes a map of one's own and opens it. False when it cannot be.
func new_map(number: int, title: String) -> bool:
	if not _take_first_map():
		return false
	var path := OwnMapFiles.scene_path(number)
	if FileAccess.file_exists(path):
		say("There is a map %03d already." % number)
		return false
	if _all_maps.any(func(map: Dictionary) -> bool: return int(map.map) == number):
		say("Map %03d takes the place of the game's own." % number)
	var map := OwnMapFiles.new_map(number, title)
	var scene := PackedScene.new()
	var error := scene.pack(map)
	map.free()
	DirAccess.make_dir_recursive_absolute(OwnMapFiles.SCENES)
	if error == OK:
		error = ResourceSaver.save(scene, path)
	if error != OK:
		say("%s cannot be written: %s" % [path, error_string(error)])
		return false
	_fill_maps()
	_fill_starts()
	open_map(number)
	return true


# What every map has in common is read from the disc's first one
func _take_first_map() -> bool:
	var problems := PackedStringArray()
	if Game.export_map(MapData.FIRST_MAP, problems):
		return true
	say(problems[0])
	return false


func _save_own_map(map: OwnMap) -> void:
	var notes := PackedStringArray()
	var saved := OwnMapFiles.save(map, notes)
	for note in notes:
		say(note)
	if not saved:
		return
	if not FileAccess.file_exists(ModFiles.folder() + "/mod.json"):
		ModFiles.set_details({})
	_fill_maps()
	_fill_starts()
	for line in Game.check_maps(ModFiles.MODS, map.number):
		say(line)


## (the plugin, when the scene was saved) writes the mod's changes to the map
func save_map(map: HolylandMap) -> void:
	if map is OwnMap:
		_save_own_map(map)
		return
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
	var buttons := HBoxContainer.new()
	for button: Button in [_button("Open", _open_chosen), _button("New Map...", _ask_new_map)]:
		button.size_flags_horizontal = SIZE_EXPAND_FILL
		buttons.add_child(button)
	tab.add_child(buttons)
	tab.add_child(_map_part)
	_map_part.add_child(HSeparator.new())
	_collision.text = "Show Collision"
	_collision.toggled.connect(_show_collision)
	_map_part.add_child(_collision)
	_map_part.add_child(_own_part)
	_own_part.add_child(_button("Add Room", _add_room))
	_own_part.add_child(_button("Add Link...", _ask_link))
	_own_part.add_child(_button("Add Trigger", _add_trigger))
	_map_part.add_child(_label("Things From"))
	_from_map.clip_text = true
	_from_map.item_selected.connect(func(item: int) -> void: _list_things_of(_from_map.get_item_metadata(item)))
	_map_part.add_child(_from_map)
	var add := HBoxContainer.new()
	_what.size_flags_horizontal = SIZE_EXPAND_FILL
	_what.clip_text = true
	add.add_child(_what)
	add.add_child(_button("Add", _add_chosen))
	_map_part.add_child(add)
	_map_part.add_child(_counts)
	_play = _button("Play Here", _play_here)
	_play.tooltip_text = "Saves the map and starts Holyland where the view is, again if it is running"
	_map_part.add_child(_play)
	return tab


func _list_maps() -> void:
	var problems := PackedStringArray()
	_all_maps = Game.maps(problems)
	for problem in problems:
		say(problem)
	for map: Dictionary in _all_maps:
		_from_map.add_item("%03d  %s" % [map.map, map.title])
		_from_map.set_item_metadata(-1, int(map.map))
	_fill_maps()


func _fill_maps() -> void:
	_maps.clear()
	for number in OwnMapFiles.numbers():
		var line := "%03d  %s" % [number, OwnMapFiles.title_of(number)]
		if _map_filter.text == "" or line.containsn(_map_filter.text):
			var item := _maps.add_item(line)
			_maps.set_item_metadata(item, number)
			_maps.set_item_custom_fg_color(item, get_theme_color(&"accent_color", &"Editor"))
			_maps.set_item_tooltip(item, "A map of your own")
	for map: Dictionary in _all_maps:
		if OwnMapFiles.numbers().has(int(map.map)):
			continue # (it is in the place of the disc's)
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
	MapData.forget(number)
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

func _choose_from_map(number: int) -> void:
	for item in _from_map.item_count:
		if _from_map.get_item_metadata(item) == number:
			_from_map.select(item)
	_list_things_of(number)


func _list_things_of(number: int) -> void:
	var problems := PackedStringArray()
	_what.clear()
	if Game.export_map(number, problems):
		_list_kinds(MapData.of(number))
	for problem in problems:
		say(problem)


func _list_kinds(data: MapData) -> void:
	var map := current_map()
	var from := data.number if map is OwnMap or data.number != map.number else Record.THIS_MAP
	for list: String in ["objects", "enemies"]:
		var kinds := {}
		for index in data.count(list):
			kinds.get_or_add(int(data.record(list, index).kind), index)
		for kind: int in kinds:
			var values := data.record(list, kinds[kind])
			_add_choice("%s: %s" % [data.type_of(values) if list == "objects" else "Enemy", data.name_of(list, values)],
					{"list": list, "of": kinds[kind], "from": from, "values": {}})
	var here := map.map_data()
	if here.count("items") > 0:
		for item: int in here.items(false):
			_add_choice("Item: %s" % here.item_name(item), {"list": "items", "of": 0, "from": Record.THIS_MAP,
					"values": {"item": float(item), "chance": 100.0, "times": 1.0, "group": 0.0}})


func _add_choice(text: String, choice: Dictionary) -> void:
	_what.add_item(text)
	_what.set_item_metadata(_what.item_count - 1, choice)


func _add_chosen() -> void:
	var map := current_map()
	if map != null and _what.selected >= 0:
		add_record(map, _what.get_item_metadata(_what.selected), _ahead(map))


## Adds a copy of a thing of the map's at a place in Godot's space, with undo
func add_record(map: HolylandMap, choice: Dictionary, at: Vector3) -> Record:
	var record := Record.new()
	var from: int = choice.get("from", Record.THIS_MAP)
	var source := map.map_data() if from == Record.THIS_MAP else MapData.of(from)
	record.set_up_added(source, choice.list, choice.of, from)
	record.take(source, choice.values)
	if map is OwnMap:
		record.name = record.name.trim_prefix("New ").validate_node_name()
	record.position = at
	_add_node(map, map.folder(choice.list), record)
	return record


func _add_node(map: HolylandMap, folder: Node, node: Node3D) -> void:
	undo.create_action("Add %s" % node.name.trim_prefix("New "), UndoRedo.MERGE_DISABLE, map)
	undo.add_do_method(folder, "add_child", node, true)
	undo.add_do_property(node, "owner", map)
	for child in node.find_children("*", "", true, false): # (a room comes with its walls)
		undo.add_do_property(child, "owner", map)
	undo.add_do_reference(node)
	undo.add_undo_method(folder, "remove_child", node)
	undo.commit_action()
	EditorInterface.get_selection().clear()
	EditorInterface.get_selection().add_node(node)


# ---- Maps of one's own -----------------------------------------------------------------------------------------------

func _add_room() -> void:
	var map := current_map()
	var room := OwnMapFiles.starting_room("Room %d" % ((map as OwnMap).rooms().size() + 1))
	room.position = _ahead(map)
	_add_node(map, _folder(map, "Rooms"), room)


func _add_trigger() -> void:
	var trigger := HolylandTrigger.new()
	trigger.name = "Trigger"
	trigger.position = _ahead(current_map()) + Vector3(0, trigger.size.y / 2, 0)
	_add_node(current_map(), _folder(current_map(), "Triggers"), trigger)


## Adds a link to a map; to one of one's own that leads here already, where the two fit
func add_link(to: int) -> HolylandLink:
	var map := current_map()
	var problems := PackedStringArray()
	if not OwnMapFiles.numbers().has(to) and not Game.export_map(to, problems):
		say(problems[0])
		return null
	var link := HolylandLink.new()
	link.name = "To Map %03d" % to
	link.map = to
	for back: Dictionary in MapChanges.read(OwnMapFiles.folder(to) + "/map.json").get("links", []):
		if int(back.map) == map.number:
			link.position = -Space.position_to_godot(back.position)
	_add_node(map, _folder(map, "Links"), link)
	return link


static func _folder(map: Node, name: String) -> Node:
	var found := map.get_node_or_null(NodePath(name))
	return found if found != null else map


func _ask_new_map() -> void:
	var number := SpinBox.new()
	number.min_value = OwnMap.FIRST_NUMBER
	number.max_value = OwnMap.LAST_NUMBER
	number.value = _free_number()
	var title := LineEdit.new()
	title.text = "New Map"
	_ask("New Map", "Create", {"Number": number, "Title": title},
			func() -> void: new_map(int(number.value), title.text.strip_edges()))


func _ask_link() -> void:
	var to := OptionButton.new()
	for item in _maps.item_count:
		if _maps.get_item_metadata(item) != current_map().number:
			to.add_item(_maps.get_item_text(item))
			to.set_item_metadata(-1, _maps.get_item_metadata(item))
	_ask("Add Link", "Add", {"To Map": to}, func() -> void:
		if to.selected >= 0:
			add_link(to.get_selected_metadata()))


# The first number neither the game nor a map of one's own has
func _free_number() -> int:
	var taken := OwnMapFiles.numbers()
	for map: Dictionary in _all_maps:
		taken.append(int(map.map))
	for number in range(OwnMap.FIRST_NUMBER, OwnMap.LAST_NUMBER + 1):
		if not taken.has(number):
			return number
	return OwnMap.LAST_NUMBER


# Where the view's middle meets the map, or some way ahead
func _ahead(map: HolylandMap) -> Vector3:
	var camera := EditorInterface.get_editor_viewport_3d().get_camera_3d().global_transform
	var direction := -camera.basis.z.normalized()
	var distance := map.distance_along(camera.origin, direction)
	return camera.origin + direction * (distance if distance < REACH else 3.0)


# ---- Playing ---------------------------------------------------------------------------------------------------------

func _play_here(give := "") -> void:
	var map := current_map()
	if map == null:
		say("Open a map to play in.")
		return
	EditorInterface.save_scene()
	write_content()
	var camera := EditorInterface.get_editor_viewport_3d().get_camera_3d().global_transform
	var missing := Game.missing()
	if missing != "":
		say(missing)
	elif game.play(map.number, Space.position_to_game(camera.origin),
			Space.heading_to_game(camera.basis.get_euler().y), ModFiles.MODS, give):
		say("Starting Holyland in map %03d." % map.number)
	else:
		say("%s did not start." % Game.path(Game.PROGRAM))


func _game_stopped() -> void:
	if not game.is_running(): # (not the one before, closed for a new start)
		say("Holyland was closed.")


# ---- Content: the mod's items -----------------------------------------------------------------------------------------

func _content_tab() -> Control:
	var tab := VBoxContainer.new()
	tab.name = "Content"
	_item_filter.placeholder_text = "Filter Items"
	_item_filter.clear_button_enabled = true
	_item_filter.text_changed.connect(func(_text: String) -> void: fill_items())
	tab.add_child(_item_filter)
	_items.size_flags_vertical = SIZE_EXPAND_FILL
	_items.item_activated.connect(func(item: int) -> void: EditorInterface.edit_resource(load(_items.get_item_metadata(item))))
	tab.add_child(_items)
	var kinds := HBoxContainer.new()
	for kind: Array in [["New Item...", HolylandItem], ["New Weapon...", HolylandWeapon], ["New Armour...", HolylandWorn]]:
		var button := _button(kind[0], _ask_new_item.bind(kind[1], kind[0].trim_suffix("...")))
		button.size_flags_horizontal = SIZE_EXPAND_FILL
		kinds.add_child(button)
	tab.add_child(kinds)
	var creatures := HBoxContainer.new()
	for button: Button in [_button("New Creature...", _ask_new_creature), _button("Copy a Game's Creature...", _ask_copy_creature),
			_button("Change a Game's Creature...", _ask_change_creature)]:
		button.size_flags_horizontal = SIZE_EXPAND_FILL
		creatures.add_child(button)
	tab.add_child(creatures)
	var magic := HBoxContainer.new()
	for button: Button in [_button("New Magic...", _ask_new_magic), _button("Change a Game's Magic...", _ask_change_magic)]:
		button.size_flags_horizontal = SIZE_EXPAND_FILL
		magic.add_child(button)
	tab.add_child(magic)
	var more := HBoxContainer.new()
	for button: Button in [_button("Change a Game's Item...", _ask_change), _button("Try It", _try_item)]:
		button.size_flags_horizontal = SIZE_EXPAND_FILL
		more.add_child(button)
	more.get_child(1).tooltip_text = "Starts Holyland where the view is, with the chosen item in hand, worn or carried"
	tab.add_child(more)
	var scripts := HBoxContainer.new()
	for button: Button in [_button("Behaviour", _item_behaviour), _button("Mod's Script", _mod_script)]:
		button.size_flags_horizontal = SIZE_EXPAND_FILL
		scripts.add_child(button)
	scripts.get_child(0).tooltip_text = "Opens the chosen item's, creature's or magic's script, or the selected map object's, made first when it has none"
	scripts.get_child(1).tooltip_text = "Opens the script that runs for the whole mod, made first when there is none"
	tab.add_child(scripts)
	tab.visibility_changed.connect(fill_items)
	return tab


func fill_items() -> void:
	_items.clear()
	for item in ContentFiles.all():
		var kind := "Weapon" if item is HolylandWeapon else "Worn" if item is HolylandWorn else "Item"
		var line := "%s  (%s%s)" % [ContentFiles.id_of(item), "changes the game's " if item.changes_the_game_s else "", kind]
		if _item_filter.text == "" or line.containsn(_item_filter.text) or item.shown_name.containsn(_item_filter.text):
			_items.set_item_metadata(_items.add_item(line), item.resource_path)
	for creature in CreatureFiles.all():
		var line := "%s  (%sCreature, like %d)" % [CreatureFiles.id_of(creature),
				"changes the game's " if creature.changes_the_game_s else "", creature.like]
		if _item_filter.text == "" or line.containsn(_item_filter.text):
			_items.set_item_metadata(_items.add_item(line), creature.resource_path)
	for magic in MagicFiles.all():
		var line := "%s  (%sMagic, like %d)" % [MagicFiles.id_of(magic), "changes the game's " if magic.changes_the_game_s else "", magic.like]
		if _item_filter.text == "" or line.containsn(_item_filter.text) or magic.shown_name.containsn(_item_filter.text):
			_items.set_item_metadata(_items.add_item(line), magic.resource_path)


## Writes content.json and the items' models into the mod, and says what is wrong
func write_content() -> void:
	var notes := PackedStringArray()
	if not ContentFiles.write(notes):
		say("%s/content.json cannot be written." % ModFiles.folder())
	BehaviourFiles.check(notes)
	for note in notes:
		say(note)
	if not ContentFiles.all().is_empty() and not FileAccess.file_exists(ModFiles.folder() + "/mod.json"):
		ModFiles.set_details({})


## (the plugin, when an item was saved) checks it in Holyland as the game will read it
func item_saved() -> void:
	write_content()
	fill_items()
	for line in Game.check_maps(ModFiles.MODS, -1):
		say(line)


func _ask_new_item(kind: GDScript, title: String) -> void:
	var typed := LineEdit.new()
	typed.placeholder_text = "Iron Key"
	_ask(title, "Create", {"Name": typed}, func() -> void:
		var notes := PackedStringArray()
		var path := ContentFiles.make(kind, typed.text, notes)
		for note in notes:
			say(note)
		if path != "":
			EditorInterface.get_resource_filesystem().update_file(path)
			fill_items()
			EditorInterface.edit_resource(load(path)))


func _ask_change() -> void:
	if not _take_first_map():
		return
	var data := MapData.of(MapData.FIRST_MAP)
	var which := OptionButton.new()
	for item in range(0, 380):
		which.add_item("%03d  %s" % [item, data.item_name(item)])
		which.set_item_metadata(-1, item)
	_ask("Change a Game's Item", "Change", {"Item": which}, func() -> void:
		var notes := PackedStringArray()
		var path := ContentFiles.make_change(which.get_selected_metadata(), notes)
		for note in notes:
			say(note)
		if path != "":
			fill_items()
			EditorInterface.edit_resource(load(path)))


func _item_behaviour() -> void:
	var chosen := _items.get_selected_items()
	var selected := EditorInterface.get_selection().get_selected_nodes()
	if chosen.is_empty() and selected.size() == 1 and selected[0] is Record and selected[0].list == "objects":
		var object_notes := PackedStringArray()
		_open_script(BehaviourFiles.make_for_object(selected[0], object_notes), object_notes)
		return
	if chosen.is_empty():
		say("Choose an item, a creature or a magic first, or a map's object.")
		return
	var notes := PackedStringArray()
	_open_script(BehaviourFiles.make_for(load(_items.get_item_metadata(chosen[0])), notes), notes)


func _mod_script() -> void:
	var notes := PackedStringArray()
	_open_script(BehaviourFiles.make_main(notes), notes)


func _open_script(path: String, notes: PackedStringArray) -> void:
	for note in notes:
		say(note)
	if path == "":
		return
	say("A mod with scripts runs code: players turn it on themselves, and Play Here turns it on for you.")
	write_content()
	EditorInterface.edit_script(load(path))
	EditorInterface.set_main_screen_editor("Script")


func _ask_new_creature() -> void:
	var typed := LineEdit.new()
	typed.placeholder_text = "Bone Lord"
	_ask("New Creature", "Create", {"Name": typed}, func() -> void:
		var notes := PackedStringArray()
		var path := CreatureFiles.make(typed.text, notes)
		_made_content(path, notes))


func _ask_copy_creature() -> void:
	var typed := LineEdit.new()
	typed.placeholder_text = "Pale Miner"
	var which := SpinBox.new()
	which.max_value = 255
	which.value = 56
	_ask("Copy a Game's Creature", "Copy", {"Name": typed, "Kind (a map's enemies' kind)": which}, func() -> void:
		var notes := PackedStringArray()
		var path := CreatureFiles.copy_game_s(typed.text, int(which.value), notes)
		if path != "":
			say("Its body is %s: open it in Blender to change it, and keep the joints, the \"Point\" nodes and the animations' names." % (load(path) as HolylandCreature).model)
		_made_content(path, notes))


func _ask_change_creature() -> void:
	var which := SpinBox.new()
	which.max_value = 255
	which.value = 56
	_ask("Change a Game's Creature", "Change", {"Kind (a map's enemies' kind)": which}, func() -> void:
		var notes := PackedStringArray()
		var path := CreatureFiles.make_change(int(which.value), notes)
		_made_content(path, notes))


func _ask_new_magic() -> void:
	var typed := LineEdit.new()
	typed.placeholder_text = "Blood Bolt"
	_ask("New Magic", "Create", {"Name": typed}, func() -> void:
		var notes := PackedStringArray()
		var path := MagicFiles.make(typed.text, notes)
		_made_content(path, notes))


func _ask_change_magic() -> void:
	var which := SpinBox.new()
	which.max_value = 255
	which.value = 1
	_ask("Change a Game's Magic", "Change", {"Row (1 to 90: the spells the player learns)": which}, func() -> void:
		var notes := PackedStringArray()
		var path := MagicFiles.make_change(int(which.value), notes)
		_made_content(path, notes))


func _made_content(path: String, notes: PackedStringArray) -> void:
	for note in notes:
		say(note)
	if path != "":
		EditorInterface.get_resource_filesystem().update_file(path)
		fill_items()
		EditorInterface.edit_resource(load(path))


func _try_item() -> void:
	var chosen := _items.get_selected_items()
	if chosen.is_empty():
		say("Choose an item to try.")
		return
	var item := load(_items.get_item_metadata(chosen[0])) as HolylandItem
	if item == null:
		say("Try It is for items: put a creature in a map (an enemy's Mod Creature) and Play Here; give a weapon the magic and try the weapon.")
		return
	var word := str(item.like) if item.changes_the_game_s else ContentFiles.name_of(item)
	_play_here(("+" if item.given_in_use() else "") + word)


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
	tab.add_child(_label("A New Game Starts On"))
	_start.item_selected.connect(func(item: int) -> void:
		if not ModFiles.set_start_map(_start.get_item_metadata(item)):
			say("%s/mod.json cannot be written." % ModFiles.folder()))
	tab.add_child(_start)
	_fill_starts()
	tab.add_child(_button("Add Sample Maps", _add_samples))
	tab.add_child(_button("Make Mod...", func() -> void:
		var typed := {}
		for detail: String in boxes:
			typed[detail] = boxes[detail].text
		if not ModFiles.set_details(typed):
			say("%s/mod.json cannot be written." % ModFiles.folder())
			return
		_choose_file(EditorFileDialog.FILE_MODE_SAVE_FILE, ["*.hlmod ; Holyland mod"], _make_package)))
	return tab


func _add_samples() -> void:
	var copied := OwnMapFiles.copy_samples()
	_fill_maps()
	say("The sample maps are here already." if copied.is_empty()
			else "Added maps %s. Open and save each to put it in the mod." % ", ".join(copied.map(func(map: int) -> String: return "%03d" % map)))


func _fill_starts() -> void:
	_start.clear()
	_start.add_item("The Game's First Map")
	_start.set_item_metadata(0, -1)
	for number in OwnMapFiles.numbers():
		_start.add_item("%03d  %s" % [number, OwnMapFiles.title_of(number)])
		_start.set_item_metadata(-1, number)
		if number == ModFiles.start_map():
			_start.select(_start.item_count - 1)


func _make_package(to: String) -> void:
	if EditorInterface.get_edited_scene_root() is HolylandMap:
		EditorInterface.save_scene()
	write_content()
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


func _ask(title: String, button: String, fields: Dictionary, then: Callable) -> void:
	var dialog := ConfirmationDialog.new()
	var box := VBoxContainer.new()
	dialog.title = title
	dialog.ok_button_text = button
	for text: String in fields:
		box.add_child(_label(text))
		box.add_child(fields[text])
	dialog.add_child(box)
	dialog.confirmed.connect(then)
	dialog.visibility_changed.connect(func() -> void:
		if not dialog.visible:
			dialog.queue_free.call_deferred())
	add_child(dialog)
	dialog.popup_centered(Vector2i(360, 0))


static func _label(text: String) -> Label:
	var label := Label.new()
	label.text = text
	return label


static func _button(text: String, pressed: Callable) -> Button:
	var button := Button.new()
	button.text = text
	button.pressed.connect(pressed)
	return button
