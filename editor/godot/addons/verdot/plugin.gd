## Verdot, the Holyland mod editor: the dock, and the mod's changes written when a map's scene is saved
@tool
extends EditorPlugin

const Dock := preload("dock.gd")
const HolylandMap := preload("holyland_map.gd")
const OldScenes := preload("old_scenes.gd")
const ModFiles := preload("mod_files.gd")

var _dock: Dock


func _enter_tree() -> void:
	OldScenes.rename_in()
	ModFiles.tidy()
	_dock = Dock.new()
	_dock.undo = get_undo_redo()
	add_control_to_dock(DOCK_SLOT_LEFT_UR, _dock)
	scene_changed.connect(_scene_changed)
	scene_saved.connect(_scene_saved)
	resource_saved.connect(_resource_saved)
	get_undo_redo().history_changed.connect(_dock.count)


func _exit_tree() -> void:
	_dock.game.stop()
	remove_control_from_docks(_dock)
	_dock.queue_free()


func _scene_changed(root: Node) -> void:
	_dock.show_map(root as HolylandMap)


func _resource_saved(resource: Resource) -> void:
	if resource is HolylandItem or resource is HolylandCreature:
		_dock.item_saved()


func _scene_saved(path: String) -> void:
	var map := _dock.current_map()
	if map != null and map.scene_file_path == path:
		_dock.save_map(map)
