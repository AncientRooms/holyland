## Writes the script of a map of your own from its actions (actions/) and the lines typed by hand. The language:
## port/map_file/script_text.hpp.
@tool
extends RefCounted

const FRAMES := 30                  # the game's, a second
const FIRST_SCRIPT := 20000         # numbers below are free for scripts typed by hand
const LAST_FLAG := 63               # the map's saved flags are given out from here down; typed scripts use the first
const ENTERED := 32767              # the script that starts with the map
const FEET := 10.0                  # cm below a trigger's box that still count: it may stand on the floor as the player does
const MOST_TRIGGERS := 12           # each has a script that goes on running, and the game runs 24

## The thing the actions now written belong to: its list, its number for scripts (0: the map itself), where it is
var owner_list := ""
var owner_id := 0
var owner_place := [0.0, 0.0, 0.0]
## What is wrong, for the person who makes the map
var problems := PackedStringArray()

var _things: Dictionary              # name -> {"list", "id", "only_by_actions"}
var _lines := PackedStringArray()    # of the script now written
var _scripts := PackedStringArray()  # those that are done
var _on_entry := PackedStringArray() # what has to be put back when the player comes in
var _labels := 0
var _triggers := 0
var _flags := 0
var _presence_kept := {}             # name -> true: it is put back on entry
var _flag_of := {}                   # what a flag is for -> the flag


## things: the map's, by name, as own_map_files.gd numbers them
func _init(things: Dictionary) -> void:
	_things = things


# ---- For the actions -------------------------------------------------------------------------------------------------

func line(text: String) -> void:
	_lines.append(text)


func label() -> String:
	_labels += 1
	return "a%d" % _labels


## One of the bytes the saves keep for this map
func flag() -> String:
	_flags += 1
	if _flags > LAST_FLAG:
		problem("has more actions to remember than a save has room for (%d)" % LAST_FLAG)
		return "here.u8[0]"
	return "here.u8[%d]" % (LAST_FLAG + 1 - _flags)


func id_of(name: String) -> int:
	if not _things.has(name):
		problem("is about \"%s\", which is not in the map" % name)
		return 0
	return _things[name].id


func list_of(name: String) -> String:
	return _things[name].list if _things.has(name) else ""


## Shown for a moment; nothing when it is empty
func notice(text: String, seconds: float) -> void:
	if text == "":
		return
	line("show_notice %s 1 0 %d" % [quoted(text), frames(seconds)])


## A door only actions open: from now on the player can use it as any other
func release(name: String) -> void:
	if not _things.has(name) or not _things[name].get("only_by_actions", false):
		return
	line("set_map_object_scripted %d 0" % id_of(name))
	line("%s = 1" % _flag_for("released " + name))


enum Presence {HERE = 1, GONE = 2}

## Makes a thing or a creature be there, or not. It is so again when the player comes back; a creature that was killed
## meanwhile is left as the game left it.
func set_presence(name: String, presence: Presence) -> void:
	var id := id_of(name)
	var creature := list_of(name) == "enemies"
	var commands := {Presence.HERE: "activate_map_object %d" % id, Presence.GONE: "deactivate_map_object %d" % id}
	if creature:
		commands = {Presence.HERE: "set_entity_flags %d 17 17" % id, Presence.GONE: "set_entity_flags %d 0 17" % id}
	var kept := _flag_for("presence " + name)
	line("%s = %d" % [kept, presence])
	line(commands[presence])
	if _presence_kept.has(name):
		return
	_presence_kept[name] = true
	var skip := label()
	if creature:
		_on_entry.append("get_entity_counter %d >local.s32[0]" % id)
		_on_entry.append("if local.s32[0] == 0 else %s" % skip)
	for each: Presence in commands:
		var next := label()
		_on_entry.append_array(["if %s == %d else %s" % [kept, each, next], commands[each], "%s:" % next])
	if creature:
		_on_entry.append("%s:" % skip)


func move_room(name: String, by: Vector3, seconds: float) -> void:
	var id := id_of(name)
	var moved := flag()
	var done := label()
	line("if %s == 0 else %s" % [moved, done])
	line("%s = 1" % moved)
	line(_move(id, by, frames(seconds)))
	line("%s:" % done)
	_when_set(moved, _move(id, by, 1))


## Lines typed by a person, with @Name for a thing's number
func own_lines(text: String) -> void:
	for typed in text.split("\n"):
		line(_with_numbers(typed))


func problem(text: String) -> void:
	problems.append("An action %s." % text)


static func frames(seconds: float) -> int:
	return maxi(1, roundi(seconds * FRAMES))


static func quoted(text: String) -> String:
	return "\"%s\"" % text.replace("\\", "\\\\").replace("\"", "\\\"").replace("\n", "\\n")


## A float as the script has it, always with a point
static func number(value: float) -> String:
	return "%.4f" % value


# ---- The whole script ------------------------------------------------------------------------------------------------

## A script for a thing's event: its number, 0 when there are no actions
func add_event(list: String, id: int, place: Array, actions: Array) -> int:
	var some := actions.filter(func(action: Variant) -> bool: return action is HolylandAction)
	if some.is_empty():
		return 0
	owner_list = list
	owner_id = id
	owner_place = place
	var script := FIRST_SCRIPT + _scripts.size()
	for action: HolylandAction in some:
		action.write(self)
	_finish(script)
	return script


## low, high: the box in the game's space
func add_trigger(low: Vector3, high: Vector3, only_once: bool, actions: Array) -> void:
	var middle := (low + high) / 2
	var what := add_event("triggers", 0, [middle.x, middle.y, middle.z], actions)
	if what == 0:
		return
	var inside := "if %s else " % " and ".join(["player.f32[0] > " + number(low.x), "player.f32[0] < " + number(high.x),
			"player.f32[4] > " + number(low.y), "player.f32[4] < " + number(high.y + FEET),
			"player.f32[8] > " + number(low.z), "player.f32[8] < " + number(high.z)])
	var watch := FIRST_SCRIPT + _scripts.size()
	var once := flag() if only_once else ""
	var first := label()
	if only_once:
		line("if %s != 0 else %s" % [once, first])
		line("end")
		line("%s:" % first)
	var outside := label()
	var again := label()
	line("%s:" % outside)
	line("wait 3")
	line(inside + again)
	if only_once:
		line("%s = 1" % once)
		line("run_script %d 1" % what)
		line("end")
	else:
		var left := label()
		var stays := label()
		line("run_script %d 0" % what)
		line("%s:" % stays)
		line("wait 3")
		line(inside + left)
		line("jump %s" % stays)
		line("%s:" % left)
	line("%s:" % again)
	line("jump %s" % outside)
	_finish(watch, false)
	_on_entry.append("run_script %d 1" % watch)
	_triggers += 1
	if _triggers == MOST_TRIGGERS + 1:
		problems.append("The map has more triggers than the %d the game can watch." % MOST_TRIGGERS)


## All of it. entered: the actions of the map itself; typed: scripts written by hand.
func finish(entered: Array, typed: String) -> String:
	for name: String in _things:
		if _things[name].get("only_by_actions", false):
			var free := label()
			_on_entry.append("if %s == 0 else %s" % [_flag_for("released " + name), free])
			_on_entry.append("set_map_object_scripted %d 1" % _things[name].id)
			_on_entry.append("%s:" % free)
	var what := add_event("map", 0, [0.0, 0.0, 0.0], entered)
	if what != 0:
		_on_entry.append("run_script %d 1" % what)
	if typed.contains("script %d" % ENTERED):
		if not _on_entry.is_empty():
			problems.append("The map's Script has a script %d, and so do its actions. Move its lines to When Entered." % ENTERED)
	else:
		_lines = _on_entry.duplicate()
		_finish(ENTERED)
	return "\n".join(_scripts) + "\n" + _with_numbers(typed) + "\n"


func _finish(script: int, ends := true) -> void:
	_scripts.append("script %d\n    %s%s" % [script, "\n    ".join(_lines), "\n    end" if ends else ""])
	_lines.clear()


func _flag_for(what: String) -> String:
	if not _flag_of.has(what):
		_flag_of[what] = flag()
	return _flag_of[what]


func _when_set(set_flag: String, then: String) -> void:
	var skip := label()
	_on_entry.append_array(["if %s != 0 else %s" % [set_flag, skip], then, "%s:" % skip])


# (move_prop_by moves by as much every frame)
static func _move(id: int, by: Vector3, in_frames: int) -> String:
	const Space := preload("../map_space.gd")
	var step := by * Space.AXES / Space.METRES / in_frames
	return "move_prop_by %d %s %s %s %d" % [id, number(step.x), number(step.y), number(step.z), in_frames]


func _with_numbers(text: String) -> String:
	var names := RegEx.create_from_string("@(?:\"([^\"]+)\"|([A-Za-z0-9_]+))")
	var out := text
	for found in names.search_all(text):
		var name := found.get_string(1) if found.get_string(1) != "" else found.get_string(2)
		out = out.replace(found.get_string(), str(id_of(name)))
	return out
