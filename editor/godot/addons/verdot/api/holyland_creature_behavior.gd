## A kind of creature's behaviour: one is made for each creature of the kind while it is in play, for the kinds whose
## `behaviour` it is (a mod's HolylandCreature, or a change to one of the game's).
@abstract
class_name HolylandCreatureBehavior
extends HolylandBehavior

## The kind's name ("my-mod/bone_lord", or "12" for one of the game's own that the mod changed)
var creature := ""
## This one of the kind
var enemy: HolylandEnemy


## It came into play: it appeared, or its map was entered with it there
func on_spawn() -> void:
	pass


## It lost HP, to the player's weapon or to anything else (hit.attacker is the player for a weapon's blow)
func on_hurt(_hit: HolylandHit) -> void:
	pass


## It died
func on_death() -> void:
	pass
