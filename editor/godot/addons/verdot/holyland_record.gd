## One thing of a map: an object, an enemy, an item, a room, a set of lights, or the map's own settings with the
## player's start. Where it stands is the node's transform; the rest of its fields are in `values`, and the Inspector
## shows those the map's data names, so a field the game's side learns of needs nothing here.
##
## A copy of the node (Ctrl+D) is a new thing in the map, and deleting the node takes the thing out of it.
@tool
extends Node3D

const Space := preload("map_space.gd")
const MapData := preload("map_data.gd")
const ADDED := -1
const THIS_MAP := -1
# What can happen to a thing, and the field with the script the game then starts
const EVENTS := {
	"objects": {"when_used": "use_script", "when_broken": "break_script", "when_an_item_is_used_on_it": "item_use_script"},
	"enemies": {"when_killed": "death_script", "when_talked_to": "talk_script", "when_given_an_item": "item_script"},
	"items": {"when_picked_up": "pickup_script"},
}
const SKY := 0x80000000 # a room's flag: the dome the sky is drawn on

@export_storage var list := ""
@export_storage var index := ADDED   ## its number in the map's list; ADDED: not on the disc
@export_storage var copy_of := ADDED ## (added) the number of the one it is a copy of
@export_storage var from_map := THIS_MAP ## (added) the disc's map it is a copy from, when that is another one
@export_storage var actions := {}    ## (in a map of your own) event -> Array of HolylandAction
@export_storage var only_by_actions := false ## (there) a door the player cannot open until an action has
@export_storage var item_of_mod: HolylandItem ## (an item, or an enemy's drop) one of the mod's in place of "item"
@export_storage var creature_of_mod: HolylandCreature ## (an enemy) a kind of the mod's in place of "kind"
@export_storage var behaviour: Script ## (an object) its script, in the mod's folder: a HolylandObjectBehavior
@export_storage var values := {}     ## field -> value as the game has it, those in the transform left out; an added
                                     ## one's only where they were changed, so that no scene holds the disc's

var _visual: Node3D
var _collision: Node3D


## The record as the map has it on the disc; an added one's as the game starts it: no scripts
func disc_values() -> Dictionary:
	var data := source()
	if data.problem != "":
		return {}
	var out := data.record(list, copy_of if index == ADDED else index).duplicate(true)
	if index == ADDED:
		for field: String in out:
			if field.ends_with("_script"):
				out[field] = 0.0
	return out


## Its item as the mod's files have it: the game's number, or the name of one of the mod's
func item_in_files() -> Variant:
	const ContentFiles := preload("content/content_files.gd")
	return ContentFiles.name_of(item_of_mod) if item_of_mod != null else all_values().get("item")


## Its kind as the mod's files have it, for an enemy: the game's number, or the name of one of the mod's
func kind_in_files() -> Variant:
	const CreatureFiles := preload("content/creature_files.gd")
	return CreatureFiles.name_of(creature_of_mod) if creature_of_mod != null else all_values().get("kind")


## Its behaviour as the mod's files have it: the script's path in the mod's folder, "" none (or one outside it)
func behaviour_in_files() -> String:
	const ModFiles := preload("mod_files.gd")
	var path := behaviour.resource_path if behaviour != null else ""
	return path.trim_prefix(ModFiles.folder() + "/") if path.begins_with(ModFiles.folder() + "/") else ""


## Every field outside the transform, changed or not
func all_values() -> Dictionary:
	var out := disc_values()
	out.merge(values, true)
	return out


func set_up(data: MapData, in_list: String, number: int) -> void:
	list = in_list
	index = number
	take(data, data.record(list, number))
	name = "%s %d" % [data.name_of(list, values), number]


## Makes it a new thing, a copy of the disc's number `of`, in this map or another
func set_up_added(data: MapData, in_list: String, of: int, from := THIS_MAP) -> void:
	list = in_list
	index = ADDED
	copy_of = of
	from_map = from
	var there := data.record(list, of)
	var place := {}
	for field: String in MapData.PLACED:
		if there.has(field):
			place[field] = there[field]
	take(data, place)
	name = "New %s" % data.name_of(list, there)


## Every field in `from` (some or all of them), transform and the rest
func take(data: MapData, from: Dictionary) -> void:
	const ContentFiles := preload("content/content_files.gd")
	var all := values.duplicate(true)
	for field: String in from:
		if field == "behaviour" and from[field] is String and list == "objects":
			const ModFiles := preload("mod_files.gd")
			behaviour = load(ModFiles.folder().path_join(from[field])) as Script
		if not data.fields(list).has(field):
			continue
		match field:
			"item" when from[field] is String: # (one of the mod's, by name)
				item_of_mod = load("%s/%s.tres" % [ContentFiles.folder(), from[field].get_slice("/", 1)]) as HolylandItem
			"kind" when from[field] is String and list == "enemies":
				const CreatureFiles := preload("content/creature_files.gd")
				creature_of_mod = load("%s/%s.tres" % [CreatureFiles.folder(), from[field].get_slice("/", 1)]) as HolylandCreature
			"position", "start_position":
				position = Space.position_to_godot(from[field])
			"rotation":
				rotation = Space.rotation_to_godot(from[field])
			"start_heading":
				rotation = Vector3(0, -from[field], 0)
			"scale":
				scale = Space.scale_to_godot(from[field])
			_:
				all[field] = from[field]
	values = all


func set_collision_shown(shown: bool) -> void:
	if _collision != null:
		_collision.visible = shown


## Draws it again: after a value that shows was changed
func refresh() -> void:
	for old: Node3D in [_visual, _collision]:
		if old != null:
			old.queue_free()
	_visual = null
	_collision = null
	var data := source()
	if data.problem != "" or not is_inside_tree():
		return
	set_meta("_edit_group_", true) # (a click on what is drawn picks this node)
	var disc := disc_values()
	if list == "rooms" and int(disc.flags) & SKY != 0:
		return # (it would be a white dome over the map)
	if data.model(disc.get("model_node", "")) != null:
		_visual = _mesh_node(data.model(disc.model_node))
	elif list != "rooms" and list != "lights":
		_visual = _marker(data)
	if data.model(disc.get("collision_node", "")) != null:
		_collision = _mesh_node(data.model(disc.collision_node))
		_collision.visible = _map().show_collision


func _enter_tree() -> void:
	_tell_copies_apart()
	refresh.call_deferred()


# A duplicated node has its original's number. The one that comes later among the nodes is the copy.
func _tell_copies_apart() -> void:
	if index == ADDED or _map() == null:
		return
	for other in _map().records():
		if other != self and other.list == list and other.index == index:
			copy_of = index
			index = ADDED
			_drop_scripts()
			return


func _drop_scripts() -> void:
	var all := values.duplicate(true)
	for field: String in all:
		if field.ends_with("_script"):
			all[field] = 0.0
	values = all


func _map() -> Node:
	var node := get_parent()
	while node != null and not node.has_method("map_data"):
		node = node.get_parent()
	return node


## The disc's map whose thing it is, or is a copy of. Never null; its `problem` says when it cannot be read.
func source() -> MapData:
	var map := _map()
	return MapData.of(from_map) if from_map != THIS_MAP or map == null else map.map_data()


## The number of the map it is in
func map_number() -> int:
	return _map().number if _map() != null else source().number


func _in_own_map() -> bool:
	return _map() != null and _map().has_method("thing_names")


func _events() -> Dictionary:
	return EVENTS.get(list, {}) if _in_own_map() else {}


# ---- What is drawn (nodes of ours alone: not in the scene's file, nor in its tree) -----------------------------------

func _mesh_node(mesh: Mesh) -> MeshInstance3D:
	var node := MeshInstance3D.new()
	node.mesh = mesh
	add_child(node, false, INTERNAL_MODE_BACK)
	return node


# A body and an arrow the way it faces, for what has no model here
func _marker(data: MapData) -> Node3D:
	const COLOURS := {"enemies": Color(0.85, 0.15, 0.1), "items": Color(1.0, 0.85, 0.2), "map": Color(0.2, 0.9, 0.4),
			"objects": Color(0.4, 0.6, 1.0)}
	var material := StandardMaterial3D.new()
	material.albedo_color = COLOURS.get(list, Color.WHITE)
	var body := MeshInstance3D.new()
	body.mesh = _body_shape()
	body.material_override = material
	var height: float = body.mesh.get_aabb().size.y
	body.position.y = height / 2
	if list == "enemies" or list == "map":
		var arrow := MeshInstance3D.new()
		var shape := PrismMesh.new()
		shape.size = Vector3(0.3, 0.5, 0.08)
		arrow.mesh = shape
		arrow.material_override = material
		var ahead := -1.0 if list == "map" else 1.0 # (the game's creatures face the other way from its player)
		arrow.position = Vector3(0, 0, ahead * 0.5)
		arrow.rotation = Vector3(ahead * PI / 2, 0, 0)
		body.add_child(arrow)
	var label := Label3D.new()
	label.text = "Start" if list == "map" else data.name_of(list, all_values())
	label.billboard = BaseMaterial3D.BILLBOARD_ENABLED
	label.pixel_size = 0.004
	label.position.y = height / 2 + 0.25
	label.visibility_range_end = 25.0
	body.add_child(label)
	add_child(body, false, INTERNAL_MODE_BACK)
	return body


func _body_shape() -> Mesh:
	match list:
		"enemies", "map":
			var capsule := CapsuleMesh.new()
			capsule.radius = 0.25
			capsule.height = 1.7
			return capsule
		"items":
			var gem := SphereMesh.new()
			gem.radius = 0.15
			gem.height = 0.4
			gem.radial_segments = 4
			gem.rings = 1
			return gem
	var box := BoxMesh.new()
	box.size = Vector3.ONE * 0.3
	return box


# ---- The Inspector ---------------------------------------------------------------------------------------------------

func _get_property_list() -> Array[Dictionary]:
	var out: Array[Dictionary] = []
	var data := source()
	if data.problem != "" or list == "":
		return out
	out.append({"name": "what", "type": TYPE_STRING, "usage": PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_READ_ONLY})
	for event: String in _events():
		out.append({"name": event, "type": TYPE_ARRAY, "usage": PROPERTY_USAGE_EDITOR, "hint": PROPERTY_HINT_TYPE_STRING,
				"hint_string": "%d/%d:HolylandAction" % [TYPE_OBJECT, PROPERTY_HINT_RESOURCE_TYPE]})
	if list == "items" or list == "enemies":
		out.append({"name": "mod_item", "type": TYPE_OBJECT, "usage": PROPERTY_USAGE_EDITOR,
				"hint": PROPERTY_HINT_RESOURCE_TYPE, "hint_string": "HolylandItem"})
	if list == "enemies":
		out.append({"name": "mod_creature", "type": TYPE_OBJECT, "usage": PROPERTY_USAGE_EDITOR,
				"hint": PROPERTY_HINT_RESOURCE_TYPE, "hint_string": "HolylandCreature"})
	if list == "objects":
		out.append({"name": "behaviour", "type": TYPE_OBJECT, "usage": PROPERTY_USAGE_EDITOR,
				"hint": PROPERTY_HINT_RESOURCE_TYPE, "hint_string": "Script"})
	if _in_own_map() and list == "objects" and data.type_of(disc_values()) == "Door":
		out.append({"name": "only_opened_by_actions", "type": TYPE_BOOL, "usage": PROPERTY_USAGE_EDITOR})
	for field: Dictionary in data.fields(list).values():
		if field.editable and not MapData.PLACED.has(field.name) and not _events().values().has(field.name):
			out.append(_property(data, field))
	return out


func _property(data: MapData, field: Dictionary) -> Dictionary:
	var out := {"name": field.name, "type": typeof(_to_editor(field, _value(field.name))),
			"usage": PROPERTY_USAGE_EDITOR, "hint": PROPERTY_HINT_NONE, "hint_string": ""}
	if field.name == "item":
		out.hint = PROPERTY_HINT_ENUM
		out.hint_string = ",".join(_item_choices(data))
	elif field.name == "start":
		out.hint = PROPERTY_HINT_ENUM
		out.hint_string = "When the player is near:0,Other (1):1,When a script starts it:2"
	elif _is_colour(field) and field.count == 3:
		out.hint = PROPERTY_HINT_COLOR_NO_ALPHA
	elif out.type == TYPE_INT:
		const LIMITS := {"u8": "0,255", "u16": "0,65535", "s16": "-32768,32767"}
		out.hint = PROPERTY_HINT_RANGE
		out.hint_string = LIMITS.get(field.type, "0,%d" % ((1 << int(field.get("width", 1))) - 1))
	return out


func _item_choices(data: MapData) -> Array:
	var now := int(_value("item"))
	var numbers := data.items(list == "items")
	if not numbers.has(now):
		numbers.append(now) # (what the disc has here, whatever it is)
	return numbers.map(func(item: int) -> String: return "%s:%d" % [
			"None" if item == 0xFFFF else data.item_name(item).replace(",", " ").replace(":", " "), item])


func _get(property: StringName) -> Variant:
	if property == &"what":
		var number := "new, a copy of %d" % copy_of if index == ADDED else "number %d" % index
		return "%s (%s)" % [source().name_of(list, all_values()), number] if source().problem == "" else number
	if _events().has(String(property)):
		return actions.get(String(property), [])
	if property == &"only_opened_by_actions":
		return only_by_actions
	if property == &"mod_item":
		return item_of_mod
	if property == &"mod_creature":
		return creature_of_mod
	if property == &"behaviour":
		return behaviour
	var field := _field(property)
	return null if field.is_empty() else _to_editor(field, _value(property))


func _set(property: StringName, value: Variant) -> bool:
	if _events().has(String(property)):
		var all_actions := actions.duplicate()
		all_actions[String(property)] = value
		actions = all_actions
		return true
	if property == &"only_opened_by_actions":
		only_by_actions = value
		return true
	if property == &"mod_item":
		item_of_mod = value
		return true
	if property == &"mod_creature":
		creature_of_mod = value
		return true
	if property == &"behaviour":
		behaviour = value
		return true
	var field := _field(property)
	if field.is_empty():
		return false
	var all := values.duplicate(true)
	all[String(property)] = _to_game(field, value)
	values = all
	if property == &"item" and is_inside_tree():
		refresh()
	return true


func _property_can_revert(property: StringName) -> bool:
	return not _field(property).is_empty()


func _property_get_revert(property: StringName) -> Variant:
	return null if _field(property).is_empty() else _to_editor(_field(property), disc_values()[String(property)])


func _value(field: String) -> Variant:
	return values[field] if values.has(field) else disc_values()[field]


# {} when it is not one of the Inspector's
func _field(property: StringName) -> Dictionary:
	if list == "" or MapData.PLACED.has(String(property)):
		return {}
	var data := source()
	if data.problem != "":
		return {}
	var field: Dictionary = data.fields(list).get(String(property), {})
	return field if field.get("editable", false) else {}


static func _is_colour(field: Dictionary) -> bool:
	return field.name.contains("color") or field.name == "ambient"


static func _to_editor(field: Dictionary, value: Variant) -> Variant:
	if field.count == 1:
		if field.type == "bits" and field.width == 1:
			return value != 0
		return float(value) if field.type == "f32" else int(value)
	if _is_colour(field):
		var most := 1.0 if field.type == "f32" else 255.0
		return Color(value[0] / most, value[1] / most, value[2] / most, value[3] / most if field.count == 4 else 1.0)
	if field.type == "f32":
		return Vector3(value[0], value[1], value[2])
	return PackedInt32Array(value)


static func _to_game(field: Dictionary, value: Variant) -> Variant:
	if value is Color:
		var parts := [value.r, value.g, value.b, value.a].slice(0, int(field.count))
		if field.type == "f32":
			return parts
		return parts.map(func(part: float) -> float: return roundf(clampf(part, 0, 1) * 255))
	if value is Vector3:
		return [value.x, value.y, value.z]
	if value is PackedInt32Array:
		var numbers := Array(value).map(func(number: int) -> float: return float(clampi(number, -32768, 32767)))
		numbers.resize(int(field.count)) # (there are as many as the game has)
		return numbers.map(func(number: Variant) -> float: return 0.0 if number == null else number)
	return float(value)
