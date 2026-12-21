## A map object's behaviour: one made for each object that has it as its `behaviour` (an object's Behaviour in Verdot's
## Inspector, in a map the mod changes or makes). Its on_frame is called only while the player is in the object's map.
@abstract
class_name HolylandObjectBehavior
extends HolylandBehavior

## The object
var object: HolylandObject


## The player used it: the use button, facing it
func on_use() -> void:
	pass


## The game signalled it (a switch, a trigger, the map's script; not a script of a mod's, as signal_it): 1 on, 0 off
func on_signal(_signal: int) -> void:
	pass


## The player struck it: magic is the magic's name ("my-mod/blood_bolt", "12"), "" for the weapon
func on_struck(_magic: String) -> void:
	pass
