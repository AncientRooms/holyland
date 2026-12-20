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
const SKY := 0x80000000 # a room's flag: the dome the sky is drawn on

@export_storage var list := ""
@export_storage var index := ADDED   ## its number in the map's list; ADDED: not on the disc
@export_storage var copy_of := ADDED ## (added) the number of the one it is a copy of
@export_storage var values := {}     ## field -> value as the game has it, those in the transform left out

var _visual: Node3D
var _collision: Node3D


## The record as the map has it on the disc; an added one's as the game starts it: no scripts
func disc_values() -> Dictionary:
	var data := _data()
	if data == null or data.problem != "":
		return {}
	var out := data.record(list, copy_of if index == ADDED else index).duplicate(true)
	if index == ADDED:
		for field: String in out:
			if field.ends_with("_script"):
				out[field] = 0.0
	return out


func set_up(data: MapData, in_list: String, number: int) -> void:
	list = in_list
	index = number
	take(data, data.record(list, number))
	name = "%s %d" % [data.name_of(list, values), number]


## Makes it a new thing, a copy of the disc's number `of`
func set_up_added(data: MapData, in_list: String, of: int) -> void:
	list = in_list
	index = ADDED
	copy_of = of
	take(data, data.record(list, of))
	_drop_scripts()
	name = "New %s" % data.name_of(list, values)


## Every field in `from` (some or all of them), transform and the rest
func take(data: MapData, from: Dictionary) -> void:
	var all := values.duplicate(true)
	for field: String in from:
		if not data.fields(list).has(field):
			continue
		match field:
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
	var data := _data()
	if data == null or data.problem != "" or not is_inside_tree():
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


func _data() -> MapData:
	var map := _map()
	return map.map_data() if map != null else null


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
	label.text = "Start" if list == "map" else data.name_of(list, values)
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
	var data := _data()
	if data == null or data.problem != "" or list == "":
		return out
	out.append({"name": "what", "type": TYPE_STRING, "usage": PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_READ_ONLY})
	for field: Dictionary in data.fields(list).values():
		if field.editable and not MapData.PLACED.has(field.name):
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
		return "%s (%s)" % [_data().name_of(list, values), number] if _data() != null else number
	var field := _field(property)
	return null if field.is_empty() else _to_editor(field, _value(property))


func _set(property: StringName, value: Variant) -> bool:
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
	return _to_editor(_field(property), disc_values()[String(property)])


func _value(field: String) -> Variant:
	return values[field] if values.has(field) else disc_values()[field]


# {} when it is not one of the Inspector's
func _field(property: StringName) -> Dictionary:
	if list == "" or MapData.PLACED.has(String(property)):
		return {}
	var data := _data()
	if data == null or data.problem != "":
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
