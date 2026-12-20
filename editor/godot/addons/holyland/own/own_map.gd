## A map of your own: the scene's root. Rooms, Links and Triggers hold nodes of own/, the other folders the same records
## a map of the disc has, copied from any of its maps. Saving the scene writes it into the mod (own_map_files.gd).
@tool
extends "../holyland_map.gd"

const RoomMeshes := preload("room_meshes.gd")
const FIRST_NUMBER := 1
const LAST_NUMBER := 127            # the saves have room for as many
const DRAWS := ["As in Godot", "Solid", "With Holes", "See-through", "Added Light"]
const COLLISIONS := ["As Its Slope Says", "None", "Floor", "Wall", "Ceiling", "Water (No Floor)", "Hazard (No Floor)", "Barrier to Creatures"]

@export var title := "New Map"
## The music, by its number on the disc (1 to 21). 0: the music of the map the sounds are from.
@export_range(0, 21) var music := 0
## The map of the disc whose sounds this one has: steps, doors and those of its objects
@export_range(0, 999) var sounds_of := 99
@export var fogs: Array[HolylandFog] = []
@export var lights: Array[HolylandLight] = []
## Each time the player comes into the map
@export var when_entered: Array[HolylandAction] = []
## Scripts in the game's own language, for what actions cannot do. They may have the numbers 1 to 19999.
@export_multiline var script_text := ""
@export_storage var material_rules := {} # material name -> {"draw", "collision", "sound"}, as numbers


## What is the same for every map: the fields, the room there is, the items. (Nothing of it is in this map.)
func map_data() -> MapData:
	return MapData.of(MapData.FIRST_MAP)


func distance_along(from: Vector3, direction: Vector3) -> float:
	var nearest := INF
	for room in rooms():
		var mesh := RoomMeshes.of_room(room)
		if mesh == null:
			continue
		var place := room.global_transform.affine_inverse()
		var hit := mesh.generate_triangle_mesh().intersect_ray(place * from, place.basis * direction)
		if not hit.is_empty():
			nearest = minf(nearest, from.distance_to(room.global_transform * (hit.position as Vector3)))
	return nearest


func rooms() -> Array[HolylandRoom]:
	var out: Array[HolylandRoom] = []
	out.assign(_all_of(self, func(node: Node) -> bool: return node is HolylandRoom))
	return out


func links() -> Array[HolylandLink]:
	var out: Array[HolylandLink] = []
	out.assign(_all_of(self, func(node: Node) -> bool: return node is HolylandLink))
	return out


func triggers() -> Array[HolylandTrigger]:
	var out: Array[HolylandTrigger] = []
	out.assign(_all_of(self, func(node: Node) -> bool: return node is HolylandTrigger))
	return out


func link_names() -> Array:
	return links().map(func(link: HolylandLink) -> String: return link.name)


## The names of the records of some lists ("rooms": the rooms)
func thing_names(lists: Array) -> PackedStringArray:
	var out := PackedStringArray()
	for record in records():
		if lists.has(record.list):
			out.append(record.name)
	if lists.has("rooms"):
		for room in rooms():
			out.append(room.name)
	return out


## A material's rules; 0 is the first of each list, sound -1 none
func rules_of(material: String) -> Dictionary:
	return {"draw": 0, "collision": 0, "sound": -1}.merged(material_rules.get(material, {}), true)


# (only nodes of this scene: not those a link shows of another map)
func _all_of(node: Node, wanted: Callable) -> Array:
	var out := []
	for child in node.get_children():
		if wanted.call(child):
			out.append(child)
		out.append_array(_all_of(child, wanted))
	return out


# ---- The Inspector: a group for each material of the rooms -----------------------------------------------------------

func _get_property_list() -> Array[Dictionary]:
	var out: Array[Dictionary] = []
	if not is_inside_tree():
		return out
	for name: String in RoomMeshes.materials_of(rooms()):
		var start := "material/%s/" % name.replace("/", " ")
		out.append({"name": start + "drawn", "type": TYPE_INT, "usage": PROPERTY_USAGE_EDITOR, "hint": PROPERTY_HINT_ENUM,
				"hint_string": ",".join(DRAWS)})
		out.append({"name": start + "collision", "type": TYPE_INT, "usage": PROPERTY_USAGE_EDITOR, "hint": PROPERTY_HINT_ENUM,
				"hint_string": ",".join(COLLISIONS)})
		out.append({"name": start + "sound", "type": TYPE_INT, "usage": PROPERTY_USAGE_EDITOR, "hint": PROPERTY_HINT_RANGE,
				"hint_string": "-1,7"})
	return out


func _get(property: StringName) -> Variant:
	var rule := _rule(property)
	return rules_of(rule[0])[rule[1]] if not rule.is_empty() else null


func _set(property: StringName, value: Variant) -> bool:
	var rule := _rule(property)
	if rule.is_empty():
		return false
	var all := material_rules.duplicate(true)
	all.get_or_add(rule[0], {})[rule[1]] = value
	material_rules = all
	return true


# "material/Stone Floor/sound" -> ["Stone Floor", "sound"]; [] for any other property
static func _rule(property: StringName) -> Array:
	var parts := String(property).split("/")
	if parts.size() != 3 or parts[0] != "material":
		return []
	return [parts[1], "draw" if parts[2] == "drawn" else parts[2]]


func _get_configuration_warnings() -> PackedStringArray:
	return [] if not rooms().is_empty() else ["The map has no rooms: add one under Rooms from the Holyland dock."]
