## An item's behaviour: one made for each of the mod's items that has it as its `behaviour`.
@abstract
class_name HolylandItemBehavior
extends HolylandBehavior

## The item's name ("my-mod/blood_gem", or "6" for one of the game's own that the mod changed)
var item := ""


## The player used it (carried items)
func on_use() -> void:
	pass
