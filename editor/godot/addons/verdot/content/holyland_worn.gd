## Armour, a shield or a ring of the mod's: what is worn (HolylandItem says how the fields are). Defence is, in order:
## slash, strike, stab, fire, earth, wind, water, light, dark.
@tool
class_name HolylandWorn
extends HolylandItem

@export_group("Defence")
## Nine numbers, or none: the defence of the item it is like
@export var defence := PackedInt32Array()
## Six percentages, or none
@export var ailment_defence := PackedInt32Array()


func _init() -> void:
	like = 221


func like_range() -> Vector2i:
	return Vector2i(220, 379)


func given_in_use() -> bool:
	return true


func _more_fields(out: Dictionary) -> void:
	put_list(out, "defence", defence, 9)
	put_list(out, "ailment_defence", ailment_defence, 6)
