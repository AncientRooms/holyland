## Run in the editor by tools/map_editor_test.py, in a copy of the project: opens each map it is given, checks an
## unchanged one saves nothing, changes it as a person would, saves, opens it again and compares.
@tool
extends EditorPlugin

const Dock := preload("res://addons/verdot/dock.gd")
const Game := preload("res://addons/verdot/game.gd")
const HolylandMap := preload("res://addons/verdot/holyland_map.gd")
const MapChanges := preload("res://addons/verdot/map_changes.gd")
const BehaviourFiles := preload("res://addons/verdot/content/behaviour_files.gd")
const CreatureFiles := preload("res://addons/verdot/content/creature_files.gd")
const MagicFiles := preload("res://addons/verdot/content/magic_files.gd")
const ContentFiles := preload("res://addons/verdot/content/content_files.gd")
const ModFiles := preload("res://addons/verdot/mod_files.gd")
const OldScenes := preload("res://addons/verdot/old_scenes.gd")
const OwnMap := preload("res://addons/verdot/own/own_map.gd")
const OwnMapFiles := preload("res://addons/verdot/own/own_map_files.gd")
const Record := preload("res://addons/verdot/holyland_record.gd")

var _failed := 0
var _checked := 0


func _ready() -> void:
	_run.call_deferred()


func _run() -> void:
	await _frames(20)
	Game.choose_path(Game.PROGRAM, OS.get_environment("TEST_KF4"))
	var dock: Dock = EditorInterface.get_base_control().find_children("Verdot", "VBoxContainer", true, false)[0]
	dock._list_maps()
	_check("the maps are listed", dock._all_maps.size() > 50)
	for number in OS.get_environment("TEST_MAPS").split(","):
		await _map(dock, int(number))
	await _own_maps(dock)
	await _items(dock)
	await _creatures(dock)
	await _magic_and_objects(dock)
	_old_scene()
	if OS.get_environment("TEST_PLAY") != "":
		await _play(dock)
	var package := ProjectSettings.globalize_path("res://test.hlmod")
	var problem := ModFiles.make_package(package)
	var zip := ZIPReader.new()
	_check("the mod is packed", problem == "" and zip.open(package) == OK
			and zip.get_files().has("my-mod/mod.json") and zip.get_files().has("my-mod/maps/120/map.glb"))
	print("%d of %d failed" % [_failed, _checked])
	get_tree().quit(1 if _failed > 0 else 0)


# A sample as it was when the plugin's folder had its old name
func _old_scene() -> void:
	var path := "res://my_maps/old.tscn"
	var now := FileAccess.get_file_as_string("res://samples/061.tscn")
	FileAccess.open(path, FileAccess.WRITE).store_string(now.replace("addons/verdot/", "addons/holyland/"))
	_check("a scene with the plugin's old name is found", OldScenes.rename_in() == PackedStringArray([path]))
	_check("  and is as one made now", FileAccess.get_file_as_string(path) == now and load(path).instantiate() is OwnMap)
	DirAccess.remove_absolute(path)


# Two maps of one's own, linked, with things from two of the disc's and an action of every kind
func _own_maps(dock: Dock) -> void:
	_check("a map of one's own is made", dock.new_map(120, "First Hall"))
	await _frames(5)
	var map := dock.current_map() as OwnMap
	_check("  and opened", map != null and map.number == 120 and map.rooms().size() == 1 and dock._own_part.visible)
	if map == null:
		return
	_check("  not over another", not dock.new_map(120, "Again"))
	map.rooms()[0].link = "To Map 099"
	var link := dock.add_link(99)
	link.position = Vector3(0, 0, -200)
	_check("  a link to a map of the disc", map.link_names() == ["To Map 099"])
	link.free()
	dock._choose_from_map(0)
	var kinds := {}
	for item in dock._what.item_count:
		var choice: Dictionary = dock._what.get_item_metadata(item)
		kinds.get_or_add(dock._what.get_item_text(item).get_slice(":", 0), choice)
	_check("  things of another map to add", kinds.has_all(["Door", "Chest", "Container", "Enemy", "Item"]))
	var door := dock.add_record(map, kinds["Door"], Vector3(0, 0, -4))
	door.name = "Gate"
	door.only_by_actions = true
	var chest := dock.add_record(map, kinds["Chest"], Vector3(3, 0, 0))
	var enemy := dock.add_record(map, kinds["Enemy"], Vector3(-3, 0, 0))
	enemy.name = "Guard"
	dock.add_record(map, kinds["Item"], Vector3(0, 0, 3))
	await _frames(2)
	_check("  with their models", chest._visual is MeshInstance3D and chest.source().number == 0)
	dock._add_room()
	dock._add_trigger()
	await _frames(2)
	chest.set("when_used", _every_action(map))
	enemy.set("when_killed", [HolylandOpen.new()])
	enemy.actions["when_killed"][0].target = "Gate"
	map.triggers()[0].when_entered = [HolylandShowNotice.new()]
	map.set("material/Stone/collision", 0)
	map.set("material/Stone/sound", 2)
	_check("  its materials have rules", map.get("material/Stone/sound") == 2 and map.rules_of("Stone").sound == 2)
	EditorInterface.save_scene()
	await _frames(2)

	var json := MapChanges.read(OwnMapFiles.folder(120) + "/map.json")
	_check("  it is in the mod", json.get("title") == "First Hall" and json.rooms.size() == 2)
	_check("  things are said, not copied", json.objects.size() == 2 and json.objects[0].copy_of[0] == 0.0 and json.enemies.size() == 1)
	_check("  the materials' rules", json.materials == {"Stone": {"sound": 2.0}})
	_check("  the actions are in its script", json.objects[1].has("use_script") and json.enemies[0].has("death_script")
			and json.script.contains("The last page") and json.script.contains("set_map_object_scripted 1 1"))
	var said: PackedStringArray = Game.check_maps(ModFiles.MODS, 120)
	_check("  the game makes a map of it", said.size() == 1 and said[0].contains("made from"))
	if said.size() != 1 or not said[0].contains("made from"):
		print("\n".join(said), "\n", json.script)

	var path := map.scene_file_path
	EditorInterface.reload_scene_from_path(path)
	await _frames(5)
	EditorInterface.save_scene()
	_check("  opened and saved again, the same", _same(MapChanges.read(OwnMapFiles.folder(120) + "/map.json"), json))

	map = dock.current_map() as OwnMap
	_record_named(map, "Guard").actions["when_killed"][0].target = "Nobody"
	var notes := PackedStringArray()
	OwnMapFiles.save(map, notes)
	_check("  an action about nothing is told", "\n".join(notes).contains("\"Nobody\""))
	_record_named(map, "Guard").actions["when_killed"][0].target = "Gate"
	EditorInterface.save_scene()
	_check("a second map", dock.new_map(121, "Second Hall"))
	await _frames(5)
	map = dock.current_map() as OwnMap
	dock.add_link(120).position = Vector3(0, 0, 20)
	map.rooms()[0].link = "To Map 120"
	EditorInterface.save_scene()
	dock.open_map(120)
	await _frames(5)
	map = dock.current_map() as OwnMap
	_check("  the link back to it stands where it fits", dock.add_link(121).position.is_equal_approx(Vector3(0, 0, -20)))
	map.rooms()[0].link = "To Map 121"
	EditorInterface.save_scene()
	_check("  both are made", Game.check_maps(ModFiles.MODS, 120).size() == 1 and Game.check_maps(ModFiles.MODS, 121).size() == 1)
	_check("  with one material for the rooms that share it", _materials_in(OwnMapFiles.folder(120) + "/map.glb") == ["Stone"])
	await _samples(dock)
	_check("a new game starts there", ModFiles.set_start_map(120) and ModFiles.start_map() == 120)


# Items of the mod's own: made, written as Holyland reads them, read by it, lying in a map and given by an action
func _items(dock: Dock) -> void:
	var notes := PackedStringArray()
	_check("an item's name needs a letter", ContentFiles.make(HolylandItem, "123", notes) == "" and notes.size() == 1)
	var sword_path := ContentFiles.make(HolylandWeapon, "Test Sword", notes)
	var key_path := ContentFiles.make(HolylandItem, "Bone Key", notes)
	var herb_path := ContentFiles.make_change(6, notes)
	_check("a weapon, an item and a change to the game's are made", sword_path == "res://mods/my-mod/items/test_sword.tres"
			and key_path == "res://mods/my-mod/items/bone_key.tres" and herb_path == "res://mods/my-mod/items/change_006.tres")
	_check("  not twice", ContentFiles.make(HolylandItem, "Bone Key", notes) == "")
	var sword := load(sword_path) as HolylandWeapon
	sword.model = _sword_model()
	sword.attack = PackedInt32Array([40, 0, 0, 0, 0, 0, 0, 0, 0])
	sword.reach = 320.0
	var key := load(key_path) as HolylandItem
	key.text = "It is cold."
	var herb := load(herb_path) as HolylandItem
	herb.hp_heal = 80
	for item: HolylandItem in [sword, key, herb]:
		ResourceSaver.save(item)
	dock.fill_items()
	_check("  and listed", dock._items.item_count == 3)
	notes.clear()
	_check("content.json is written", ContentFiles.write(notes) and notes.is_empty())
	var content: Dictionary = MapChanges.read(ModFiles.folder() + "/content.json")
	_check("  with the weapon", content.get("items", {}).get("test_sword", {}).get("like") == 160.0
			and content.items.test_sword.attack[0] == 40.0 and content.items.test_sword.reach == 320.0
			and content.items.test_sword.name == "Test Sword")
	_check("  its model in the mod", content.items.test_sword.get("model") == "models/test_sword.glb"
			and FileAccess.file_exists(ModFiles.folder() + "/models/test_sword.glb"))
	_check("  and only what was given", content.items.bone_key == {"like": 6.0, "name": "Bone Key", "text": "It is cold."}
			and content.changes == {"6": {"hp_heal": 80.0}})
	var wrong := Game.check_maps(ModFiles.MODS, -1)
	_check("  which the game takes", wrong.is_empty())
	if not wrong.is_empty():
		print("\n".join(wrong))

	dock.open_map(120)
	await _frames(5)
	var map := dock.current_map() as OwnMap
	dock._choose_from_map(0)
	var lying: Record = null
	for item in dock._what.item_count:
		if dock._what.get_item_text(item).begins_with("Item:"):
			lying = dock.add_record(map, dock._what.get_item_metadata(item), Vector3(0, 0, 5))
			break
	lying.name = "Sword On The Floor"
	lying.set("mod_item", sword)
	var give := HolylandGiveItem.new()
	give.mod_item = key
	map.triggers()[0].when_entered = [give]
	EditorInterface.save_scene()
	await _frames(2)
	var json := MapChanges.read(OwnMapFiles.folder(120) + "/map.json")
	_check("a mod's item lies in the map by name", json.items.any(func(item: Dictionary) -> bool: return str(item.item) == "my-mod/test_sword"))
	_check("  and an action gives one by name", json.script.contains("add_item my-mod/bone_key 1"))
	var said: PackedStringArray = Game.check_maps(ModFiles.MODS, 120)
	var made := "\n".join(said).contains("made from")
	_check("  the game makes the map with them", made)
	if not made:
		print("\n".join(said))
	EditorInterface.reload_scene_from_path(map.scene_file_path)
	await _frames(5)
	_check("  opened again, still the mod's", _record_named(dock.current_map(), "Sword On The Floor").get("mod_item") == sword)
	DirAccess.remove_absolute(ProjectSettings.globalize_path(sword_path))
	ContentFiles.write(notes)
	_check("an item taken away takes its model with it", not FileAccess.file_exists(ModFiles.folder() + "/models/test_sword.glb"))
	ResourceSaver.save(sword, sword_path)
	ContentFiles.write(notes)
	_scripts(sword, key)


# The sword's behaviour and the mod's script, made from their templates and named where the game reads them
func _scripts(sword: HolylandWeapon, key: HolylandItem) -> void:
	var notes := PackedStringArray()
	var behaviour := BehaviourFiles.make_for(sword, notes)
	_check("a weapon's behaviour is made", behaviour == "res://mods/my-mod/scripts/test_sword.gd" and notes.is_empty()
			and FileAccess.get_file_as_string(behaviour).begins_with("extends HolylandWeaponBehavior")
			and (load(sword.resource_path) as HolylandWeapon).behaviour.resource_path == behaviour)
	FileAccess.open(behaviour, FileAccess.WRITE).store_string("extends HolylandWeaponBehavior\n\n\nfunc on_hit(hit: HolylandHit) -> void:\n\thit.attacker.heal(5)\n\tgame.give(preload(\"%s\"))\n" % key.resource_path)
	var main := BehaviourFiles.make_main(notes)
	_check("  and the mod's script", main == "res://mods/my-mod/scripts/main.gd" and ModFiles.details().get("script") == "scripts/main.gd")
	ContentFiles.write(notes)
	BehaviourFiles.check(notes)
	var content: Dictionary = MapChanges.read(ModFiles.folder() + "/content.json")
	_check("  content.json names it", content.items.test_sword.get("behaviour") == "scripts/test_sword.gd" and notes.is_empty())
	if not notes.is_empty():
		print("\n".join(notes))
	FileAccess.open(ModFiles.folder() + "/scripts/named.gd", FileAccess.WRITE).store_string("extends HolylandModBehavior\nclass_name Named\n")
	notes.clear()
	BehaviourFiles.check(notes)
	_check("  a class_name is told", notes.size() == 1 and notes[0].contains("class_name"))
	DirAccess.remove_absolute(ModFiles.folder() + "/scripts/named.gd")
	var wrong := Game.check_maps(ModFiles.MODS, -1)
	_check("  the game takes the mod with them", wrong.is_empty())
	if not wrong.is_empty():
		print("\n".join(wrong))


# A kind of creature of the mod's with a behaviour, an enemy of that kind in a map of the mod's own
func _creatures(dock: Dock) -> void:
	var notes := PackedStringArray()
	var path := CreatureFiles.make("Bone Lord", notes)
	_check("a creature is made", path == "res://mods/my-mod/creatures/bone_lord.tres" and notes.is_empty())
	var change := CreatureFiles.make_change(56, notes)
	_check("  and a change to the game's", change == "res://mods/my-mod/creatures/change_056.tres")
	dock.open_map(120)
	await _frames(5)
	var map := dock.current_map() as OwnMap
	dock._choose_from_map(9)
	var enemy: Record = null
	for i in dock._what.item_count:
		if dock._what.get_item_text(i).begins_with("Enemy:"):
			enemy = dock.add_record(map, dock._what.get_item_metadata(i), Vector3(2, 0, 6))
			break
	_check("  an enemy from a map of the disc is put in the map", enemy != null)
	if enemy == null:
		return
	enemy.name = "The Bone Lord"
	var lord := load(path) as HolylandCreature
	lord.like = int(enemy.all_values().get("kind", 56))
	lord.hit_points = 900
	lord.size = 150
	lord.resistances = PackedInt32Array([10, 10, 10, 0, 0, 0, 0, 0, -50])
	lord.drop = load("res://mods/my-mod/items/bone_key.tres")
	lord.thinks = true
	lord.melee = [{}, {"weight": 9, "hits": [{"frames": [8, 14]}]}]
	ResourceSaver.save(lord)
	var behaviour := BehaviourFiles.make_for(lord, notes)
	_check("  its behaviour is made", behaviour == "res://mods/my-mod/scripts/bone_lord.gd"
			and FileAccess.get_file_as_string(behaviour).begins_with("extends HolylandCreatureBehavior"))
	FileAccess.open(behaviour, FileAccess.WRITE).store_string("extends HolylandCreatureBehavior\n\n\nfunc on_spawn() -> void:\n\tprint(\"[bone-lord] %s came with %d HP\" % [creature, enemy.hp])\n")
	enemy.set("mod_creature", load(path))
	EditorInterface.save_scene()
	await _frames(2)
	notes.clear()
	ContentFiles.write(notes)
	var content: Dictionary = MapChanges.read(ModFiles.folder() + "/content.json")
	var made: Dictionary = content.get("creatures", {}).get("bone_lord", {})
	_check("content.json has the creature", made.get("like") == float(lord.like) and made.get("hit_points") == 900.0
			and made.get("drop") == "my-mod/bone_key" and made.get("behaviour") == "scripts/bone_lord.gd"
			and made.get("resistances", []).size() == 9 and made.get("thinks") == true
			and made.get("melee", []).size() == 2 and made["melee"][1].get("hits", [{}])[0].get("frames") == [8.0, 14.0]
			and content.get("creature_changes", {}).has("56") and notes.is_empty())
	if not notes.is_empty():
		print("\n".join(notes))
	# one with a body of its own, copied from the game's
	var copied := CreatureFiles.copy_game_s("Pale Miner", 3, notes)
	var miner := load(copied) as HolylandCreature if copied != "" else null
	_check("a game's creature is copied, its body a glTF file of the mod's", miner != null and miner.like == 3
			and FileAccess.file_exists(miner.model) and miner.actions.get(3) == "Motion 01" and notes.is_empty())
	if not notes.is_empty():
		print("\n".join(notes))
	notes.clear()
	ContentFiles.write(notes)
	content = MapChanges.read(ModFiles.folder() + "/content.json")
	var body: Dictionary = content.get("creatures", {}).get("pale_miner", {})
	_check("  content.json has its model and actions", body.get("model") == "bodies/pale_miner.glb"
			and FileAccess.file_exists(ModFiles.folder().path_join("bodies/pale_miner.glb")) and body.get("actions", {}).get("3") == "Motion 01")
	var told := Game.check_maps(ModFiles.MODS, -1)
	_check("  the game makes its body", not "\n".join(told).contains("pale_miner"))
	if not told.is_empty():
		print("\n".join(told))
	var json := MapChanges.read(OwnMapFiles.folder(120) + "/map.json")
	_check("  and the map's enemy is of its kind, by name", json.enemies.any(func(e: Dictionary) -> bool: return str(e.get("kind")) == "my-mod/bone_lord"))
	var said: PackedStringArray = Game.check_maps(ModFiles.MODS, 120)
	var game_made := "\n".join(said).contains("made from")
	_check("  the game makes the map with it", game_made)
	if not game_made:
		print("\n".join(said))
	EditorInterface.reload_scene_from_path(map.scene_file_path)
	await _frames(5)
	_check("  opened again, still the mod's", _record_named(dock.current_map(), "The Bone Lord").get("mod_creature") == lord)


# A magic of the mod's that the sword casts, with a behaviour; an object of a map of the mod's own with one
func _magic_and_objects(dock: Dock) -> void:
	var notes := PackedStringArray()
	var path := MagicFiles.make("Blood Bolt", notes)
	_check("a magic is made", path == "res://mods/my-mod/magic/blood_bolt.tres" and notes.is_empty())
	var change := MagicFiles.make_change(1, notes)
	_check("  and a change to the game's", change == "res://mods/my-mod/magic/change_001.tres")
	var bolt := load(path) as HolylandMagic
	bolt.like = 91
	bolt.mp_cost = 3
	bolt.attack = PackedInt32Array([0, 0, 0, 0, 0, 0, 0, 0, 120])
	ResourceSaver.save(bolt)
	var behaviour := BehaviourFiles.make_for(bolt, notes)
	_check("  its behaviour is made", behaviour == "res://mods/my-mod/scripts/blood_bolt.gd"
			and FileAccess.get_file_as_string(behaviour).begins_with("extends HolylandMagicBehavior"))
	var sword := load("res://mods/my-mod/items/test_sword.tres") as HolylandWeapon
	sword.magic = bolt
	ResourceSaver.save(sword)
	ContentFiles.write(notes)
	var content: Dictionary = MapChanges.read(ModFiles.folder() + "/content.json")
	var made: Dictionary = content.get("magic", {}).get("blood_bolt", {})
	_check("content.json has the magic", made.get("like") == 91.0 and made.get("mp_cost") == 3.0
			and made.get("name") == "Blood Bolt" and made.get("behaviour") == "scripts/blood_bolt.gd"
			and made.get("attack", []).size() == 9 and content.get("magic_changes", {}).has("1") and notes.is_empty())
	_check("  and the sword casts it", content.get("items", {}).get("test_sword", {}).get("magic") == "blood_bolt")
	if not notes.is_empty():
		print("\n".join(notes))

	dock.open_map(120)
	await _frames(5)
	var map := dock.current_map() as OwnMap
	var lever: Record = null
	for record in map.find_children("*", "", true, false):
		if record is Record and record.list == "objects" and String(record.name) == "Gate":
			lever = record
	_check("  the map's gate is there", lever != null)
	if lever == null:
		return
	var script := BehaviourFiles.make_for_object(lever, notes)
	_check("  an object's behaviour is made", script == "res://mods/my-mod/scripts/object_120_gate.gd"
			and FileAccess.get_file_as_string(script).begins_with("extends HolylandObjectBehavior") and lever.behaviour != null)
	EditorInterface.save_scene()
	await _frames(2)
	var json := MapChanges.read(OwnMapFiles.folder(120) + "/map.json")
	_check("  the map's object has it", json.objects.any(func(o: Dictionary) -> bool: return o.get("behaviour") == "scripts/object_120_gate.gd"))
	var said: PackedStringArray = Game.check_maps(ModFiles.MODS, 120)
	_check("  the game makes the map with it", "\n".join(said).contains("made from"))
	EditorInterface.reload_scene_from_path(map.scene_file_path)
	await _frames(5)
	var again := _record_named(dock.current_map(), "Gate")
	_check("  opened again, it still has it", again != null and again.get("behaviour") != null
			and again.get("behaviour").resource_path == script)


# A sword of two boxes standing up, its hand and edge marked, as a .glb
func _sword_model() -> String:
	var root := Node3D.new()
	for part: Array in [["Blade", Vector3(0.06, 0.88, 0.012), Vector3(0, 0.56, 0)], ["Handle", Vector3(0.04, 0.27, 0.04), Vector3(0, -0.015, 0)]]:
		var mesh := MeshInstance3D.new()
		mesh.name = part[0]
		mesh.mesh = BoxMesh.new()
		mesh.mesh.size = part[1]
		mesh.position = part[2]
		root.add_child(mesh)
		mesh.owner = root # (only what the root owns is exported)
	for marker: Array in [["Grip", Vector3.ZERO], ["EdgeStart", Vector3(0, 0.12, 0)], ["EdgeEnd", Vector3(0, 1.0, 0)]]:
		var node := Node3D.new()
		node.name = marker[0]
		node.position = marker[1]
		root.add_child(node)
		node.owner = root
	var document := GLTFDocument.new()
	var state := GLTFState.new()
	var path := "res://art/sword.glb"
	DirAccess.make_dir_recursive_absolute("res://art")
	document.append_from_scene(root, state)
	document.write_to_filesystem(state, path)
	root.free()
	return path


func _samples(dock: Dock) -> void:
	dock._add_samples()
	for number: int in [60, 61, 62]:
		dock.open_map(number)
		await _frames(5)
		var map := dock.current_map() as OwnMap
		_check("sample map %d opens" % number, map != null and map.number == number)
		_check("  names the disc's things without holding their data", map.records().all(
				func(record: Record) -> bool: return not record.values.has("kind")))
		EditorInterface.save_scene()
	for number: int in [60, 61, 62]:
		var made := Game.check_maps(ModFiles.MODS, number)
		_check("  and the game makes map %d of it" % number, made.size() == 1 and made[0].contains("made from"))


func _materials_in(path: String) -> Array:
	var file := FileAccess.open(path, FileAccess.READ)
	file.seek(12)
	var size := file.get_32()
	file.seek(20)
	var gltf: Dictionary = JSON.parse_string(file.get_buffer(size).get_string_from_utf8())
	return gltf.materials.map(func(material: Dictionary) -> String: return material.name)


func _every_action(map: OwnMap) -> Array:
	var message := HolylandShowMessage.new()
	message.text = "A \"quoted\" line\nand another"
	var talk := HolylandDialogue.new()
	talk.pages = ["The first page", "The last page"] as Array[String]
	var open := HolylandOpen.new()
	open.target = "Gate"
	open.what = 2
	var appear := HolylandAppear.new()
	appear.target = "Guard"
	var move := HolylandMoveRoom.new()
	move.room = map.rooms()[1].name
	var lines := HolylandScriptLines.new()
	lines.lines = "set_entity_flags @Guard 0 0"
	return [HolylandOnce.new(), HolylandNeedItem.new(), message, talk, HolylandGiveItem.new(), open, appear, move,
			HolylandPlaySound.new(), HolylandWait.new(), lines]


func _record_named(map: HolylandMap, name: String) -> Record:
	for record in map.records():
		if record.name == name:
			return record
	return null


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
