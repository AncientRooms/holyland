## A blow that landed: what a weapon's or a magic's on_hit, a worn item's on_player_hit and a creature's on_hurt are
## given.
class_name HolylandHit
extends RefCounted

## Who struck: the HolylandPlayer, or a HolylandEnemy (null when the game does not say)
var attacker: Object
## Who was struck: a HolylandEnemy, or the HolylandPlayer
var target: Object
## The HP it took
var damage := 0
## Whether it left the target with no HP
var killed := false
## The weapon's name, when a weapon struck ("my-mod/blood_katana", "160")
var item := ""
## Whether the player's weapon struck it (else magic, a trap or anything else of the game's)
var by_weapon := false
## The player's magic that struck, when one did ("my-mod/blood_bolt", "12")
var magic := ""
