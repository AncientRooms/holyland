## A kind of creature of the mod's: a new one, made like one of the game's kinds, or a change to one of the game's. It
## has the body, model, motions and way of fighting of the kind it is like; the fields are the game's
## (port/include/port/content.h), and one left at -1, or empty, stays that of the kind it is like. Kept as a .tres in the
## mod's creatures/; Holyland reads content.json, made from these (creature_files.gd). A map's enemy is one of the kind
## by its Inspector's Mod Creature.
@tool
class_name HolylandCreature
extends Resource

## The game's kind of creature this one is like (a map's enemies' "kind", 0 to 255)
@export_range(0, 255) var like := 56
## A change to the game's kind `like`, not a new kind: only what is given here changes
@export var changes_the_game_s := false
## What each creature of the kind does in the game: a script in the mod's folder that extends HolylandCreatureBehavior
@export var behaviour: Script
@export_range(-1, 65535) var hit_points := -1
@export_range(-1, 65535) var experience := -1
## Percent of the size of the kind it is like
@export_range(-1, 255, 1, "suffix:%") var size := -1

@export_group("Drops")
## Gold it drops: half for sure, the rest by chance
@export_range(-1, 65535) var gold := -1
@export var drop: HolylandItem
## One of the game's items it drops, when `drop` is none; -1: as the kind it is like
@export_range(-1, 379) var drop_the_game_s := -1
@export_range(-1, 100, 1, "suffix:%") var drop_chance := -1

@export_group("Defence")
## Slash, strike, stab, fire, earth, wind, water, light, dark: 100 and up is immune; empty: as the kind it is like
@export var resistances := PackedInt32Array()
@export_range(-1, 999) var physical_defence := -1
@export_range(-1, 999) var magic_defence := -1
## Chances out of 500 that it dodges, or guards, the player's swing
@export_range(-1, 255) var dodge_chance := -1
@export_range(-1, 255) var guard_chance := -1

@export_group("Moving")
@export_range(-1, 1000, 0.01) var speed := -1.0
@export_range(-1, 1000, 0.01) var turn_speed := -1.0
## Frames it waits after an attack before the next
@export_range(-1, 255) var attack_delay := -1


## The fields content.json has for it; `names` gives a mod's item's name
func fields(names: Callable) -> Dictionary:
	var out := {}
	if not changes_the_game_s:
		out["like"] = like
	for field: String in ["hit_points", "experience", "size", "gold", "drop_chance", "physical_defence", "magic_defence",
			"dodge_chance", "guard_chance", "attack_delay"]:
		if get(field) >= 0:
			out[field] = get(field)
	for field: String in ["speed", "turn_speed"]:
		if get(field) >= 0.0:
			out[field] = snappedf(get(field), 0.01)
	if drop != null:
		out["drop"] = names.call(drop)
	elif drop_the_game_s >= 0:
		out["drop"] = drop_the_game_s
	if resistances.size() == 9:
		out["resistances"] = Array(resistances)
	return out
