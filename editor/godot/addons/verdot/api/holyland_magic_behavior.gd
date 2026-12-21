## A magic's behaviour: one made for each of the mod's magic that has it as its `behaviour` (a mod's HolylandMagic, or a
## change to one of the game's).
@abstract
class_name HolylandMagicBehavior
extends HolylandBehavior

## The magic's name ("my-mod/blood_bolt", or "12" for one of the game's own that the mod changed)
var magic := ""


## The player cast it, as a spell or by a weapon's swing or shot (its MP is paid)
func on_cast() -> void:
	pass


## It hurt an enemy: hit.target is the enemy, hit.attacker the player
func on_hit(_hit: HolylandHit) -> void:
	pass
