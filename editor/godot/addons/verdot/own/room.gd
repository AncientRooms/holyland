## A room of a map of your own: every mesh, CSG shape and grid map under this node. The game draws, lights and collides
## room by room. Shapes under a child named "Collision" are walked on and into in place of what is seen.
@tool
class_name HolylandRoom
extends Node3D

const COLLISION := "Collision"
const KINDS: Array[String] = ["room", "sky", "late"]

## Sky is drawn round the player wherever they are. Late is drawn after everything else: for glass and water.
@export_enum("Room", "Sky", "Glass or Water") var kind := 0
## Which of the map's fogs
@export_range(0, 31) var fog := 0
## Which of the map's lights
@export_range(0, 31) var light := 0
## The link that begins here: its map is loaded once the player is in this room
@export var link := "":
	set(to):
		link = to
		update_configuration_warnings()
## The game stops for a moment here until the linked map is there. Turn it off for a room with another one after it.
@export var wait_for_link := true


func _validate_property(property: Dictionary) -> void:
	if property.name == "link":
		property.hint = PROPERTY_HINT_ENUM_SUGGESTION
		property.hint_string = ",".join(_links())


func _get_configuration_warnings() -> PackedStringArray:
	return [] if link == "" or _links().has(link) else ["There is no link \"%s\" in the map." % link]


func to_game(links: Array) -> Dictionary:
	var out := {"kind": KINDS[kind], "fog": fog, "light": light}
	if link != "" and links.has(link):
		out["link"] = links.find(link)
		out["waits"] = wait_for_link
	return out


func _links() -> Array:
	var node := get_parent()
	while node != null and not node.has_method("link_names"):
		node = node.get_parent()
	return node.link_names() if node != null else []
