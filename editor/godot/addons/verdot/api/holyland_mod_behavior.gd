## The behaviour of a whole mod: mod.json's "script". It hears what all of the game does.
@abstract
class_name HolylandModBehavior
extends HolylandBehavior


## The player used a carried item (any, the game's own too): its name
func on_item_used(_item: String) -> void:
	pass


## The player's weapon or magic hurt an enemy (hit.by_weapon, hit.magic say which)
func on_enemy_hit(_hit: HolylandHit) -> void:
	pass


## The player cast magic (any, the game's own too): its name
func on_magic_cast(_magic: String) -> void:
	pass


## The player was hurt
func on_player_hit(_hit: HolylandHit) -> void:
	pass
