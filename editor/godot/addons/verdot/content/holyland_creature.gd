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
## The behaviour is its mind: the code of the kind it is like no longer runs, and each frame the behaviour's on_think
## gives it orders (walk_to, attack, guard...). Its attacks, senses, hurt and death are still the game's.
@export var thinks := false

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

@export_group("Attacks")
## Its three melee attacks (action 20 + n), each as port/content/param_fields.cpp's creature_attacks names their fields:
## {"weight": 10, "hits": [{"attack": [20, 0, 0, 0, 0, 0, 0, 0, 0], "frames": [8, 14]}]}; an empty one is the like's
@export var melee: Array[Dictionary] = []
## Its three ranged attacks (action 23 + n): {"shots": [{"effect": 12, "point": 3, "frame": 10}]}
@export var ranged: Array[Dictionary] = []

@export_group("Body")
## A glTF file (.glb) of a body of its own: skeleton, skin, points and animations, made as
## port/map_file/creature_gltf.hpp says ("Copy a Game's Creature" gives one to start from); empty: the body of the kind
## it is like. Not for a change to the game's kind.
@export_file("*.glb") var model := ""
## Which of the model's animations, by name, each of the game's actions plays (0 to 31, as the kind it is like asks for
## them): {3: "Walk"}. An action left out plays the like's motion of that number, or the model's first.
@export var actions: Dictionary[int, String] = {}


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
	if thinks:
		out["thinks"] = true
	for field: String in ["melee", "ranged"]:
		var attacks: Array[Dictionary] = get(field)
		if not attacks.is_empty():
			out[field] = attacks.duplicate(true)
	if model != "" and not changes_the_game_s and not actions.is_empty():
		var named := {}
		for action: int in actions:
			named[str(action)] = actions[action]
		out["actions"] = named
	return out
