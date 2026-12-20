## What all behaviours have. A behaviour is a script of a mod's that the game runs: one for the whole mod
## (HolylandModBehavior, mod.json's "script"), or one for each of its items that has one (HolylandItemBehavior and
## the others, an item's `behaviour` in Verdot). Its functions are called on the game's thread, in game time; one that
## takes long holds the game up (2 ms in a frame is said in the log; 2 s stops it).
@abstract
class_name HolylandBehavior
extends RefCounted

## The game: notices, giving items, waiting
var game: HolylandGame
## The player
var player: HolylandPlayer
## The mod's own values, kept in the save (each save of the mod's has its own). Plain values only: numbers, text,
## true and false, and arrays and dictionaries of them (a whole number comes back as an int, as JSON keeps no
## difference). Shared by the mod's behaviours.
var save: Dictionary
## Its mod's folder name ("my-mod")
var mod_id := ""


## A game was begun or a save loaded (and when the scripts are reloaded): `save` is that game's
func on_loaded() -> void:
	pass


## Each game frame in play; seconds: game time since the last
func on_frame(_seconds: float) -> void:
	pass


## The player came into a map: its number now
func on_map_entered(_map: int) -> void:
	pass
