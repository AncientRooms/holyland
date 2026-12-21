## A magic of the mod's: a new one, made like one of the game's rows of magic, or a change to one of the game's. It looks
## and flies as the magic it is like (its effect); the fields are the game's (port/include/port/content.h), and one left
## at -1, or empty, stays that of the magic it is like. Kept as a .tres in the mod's magic/; Holyland reads content.json,
## made from these (magic_files.gd). A weapon casts one by its Magic (a swing at full strength) or Second Magic (a bow's
## shot). The game has room for 31 of a mod's; the spells the player learns (1 to 90) may be changed, not added to.
@tool
class_name HolylandMagic
extends Resource

## The game's magic this one is like (a row of param/magic.prm, 0 to 255)
@export_range(0, 255) var like := 1
## A change to the game's magic `like`, not a new one: only what is given here changes
@export var changes_the_game_s := false
## What it does in the game when cast and when it hits: a script in the mod's folder that extends HolylandMagicBehavior
@export var behaviour: Script
## Its name in the menus; empty: the file's name (a new one), or as it is (a change)
@export var shown_name := ""
@export_range(-1, 999) var mp_cost := -1

@export_group("Hit")
## Slash, strike, stab, fire, earth, wind, water, light, dark; empty: as the magic it is like
@export var attack := PackedInt32Array()
@export_range(-1, 9999, 1, "suffix:cm") var radius := -1
@export_range(-1, 255) var stun_frames := -1
@export_enum("As It Is Like:-1", "No:0", "Yes:1") var knockback := -1
@export_range(-1, 100, 1, "suffix:%") var instant_kill_chance := -1

@export_group("On the Player")
## Healing in all; 999: all of it
@export_range(-1, 999) var heal := -1
@export_range(-1, 999) var heal_at_once := -1
## Frames for each point of the rest
@export_range(-1, 999) var heal_step_frames := -1
## Poison, paralysis, darkness, curse, slow, magic seal: 1 cures it; empty: as the magic it is like
@export var cures := PackedInt32Array()
## Nine numbers added to the player's attack while it lasts
@export var strength_bonus := PackedInt32Array()
## Nine numbers added to the player's defence while it lasts
@export var defence_bonus := PackedInt32Array()
@export_range(-1, 65535) var bonus_frames := -1

@export_group("Casting")
## How slowly the magic gauge fills after it: more is slower
@export_range(-1, 999) var charge_divisor := -1
## Frames before the gauge starts to fill again
@export_range(-1, 999) var refill_delay := -1
## The game's effect it shows (param/sfx.prm's); -1: as the magic it is like
@export_range(-1, 1023) var effect := -1
@export_enum("As It Is Like:-1", "Flies:0", "On the Player:1") var on_the_player := -1


## The fields content.json has for it
func fields() -> Dictionary:
	var out := {}
	if not changes_the_game_s:
		out["like"] = like
	if shown_name != "":
		out["name"] = shown_name
	for field: String in ["mp_cost", "radius", "stun_frames", "knockback", "instant_kill_chance", "heal", "heal_at_once",
			"heal_step_frames", "bonus_frames", "charge_divisor", "refill_delay", "effect", "on_the_player"]:
		if get(field) >= 0:
			out[field] = get(field)
	for list: Array in [["attack", 9], ["cures", 6], ["strength_bonus", 9], ["defence_bonus", 9]]:
		if get(list[0]).size() == list[1]:
			out[list[0]] = Array(get(list[0]))
	return out
