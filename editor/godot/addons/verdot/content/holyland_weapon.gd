## A weapon of the mod's (HolylandItem says how the fields are). Attack and defence lists are, in order: slash, strike,
## stab, fire, earth, wind, water, light, dark.
@tool
class_name HolylandWeapon
extends HolylandItem

@export_group("Attack")
## Nine numbers, or none: the attack of the weapon it is like
@export var attack := PackedInt32Array()
@export var attack_level_2 := PackedInt32Array()
@export var attack_level_3 := PackedInt32Array()
@export_range(-1, 100, 1, "suffix:%") var double_hit := -1
@export_range(-1, 255) var damage_to_objects := -1

@export_group("Reach")
@export_range(-1, 10000, 1, "suffix:cm") var length := -1
## How far it hits from the player: centimetres, and 100 more
@export_range(-1.0, 10000.0, 0.5, "suffix:cm") var reach := -1.0
@export_range(-1.0, 360.0, 0.5, "suffix:°") var arc_up_down := -1.0
@export_range(-1.0, 360.0, 0.5, "suffix:°") var arc_sideways := -1.0
@export_enum("As It Is Like:-1", "One Hand:0", "Two Hands:1", "Bow:2") var handling := -1
## The game's item a bow shoots; -1: as the bow it is like
@export_range(-1, 149) var ammunition := -1

@export_group("Magic")
## The magic a swing at full strength casts: one of the mod's (magic/)
@export var magic: HolylandMagic
## One of the game's magic, when `magic` is none; -1: as the weapon it is like
@export_range(-1, 255) var magic_the_game_s := -1
## A bow's: the magic it shoots
@export var second_magic: HolylandMagic
@export_range(-1, 255) var second_magic_the_game_s := -1


func _init() -> void:
	like = 160


func like_range() -> Vector2i:
	return Vector2i(150, 219)


func given_in_use() -> bool:
	return true


func _more_fields(out: Dictionary) -> void:
	for field: String in ["attack", "attack_level_2", "attack_level_3"]:
		put_list(out, field, get(field), 9)
	for field: String in ["double_hit", "damage_to_objects", "length", "handling", "ammunition"]:
		if get(field) >= 0:
			out[field] = get(field)
	for field: String in ["reach", "arc_up_down", "arc_sideways"]:
		if get(field) >= 0:
			out[field] = get(field)
	for field: String in ["magic", "second_magic"]:
		var own: HolylandMagic = get(field)
		if own != null:
			out[field] = own.resource_path.get_file().get_basename() # (the mod's own, by name: magic_files.gd's id_of)
		elif get(field + "_the_game_s") >= 0:
			out[field] = get(field + "_the_game_s")
