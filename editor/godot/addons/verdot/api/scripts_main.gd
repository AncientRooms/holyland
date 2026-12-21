## The main loop of the game's scripts (port/verdot/verdot.cpp runs Godot with it): it makes the mods' behaviours,
## tells them what happens in the game, keeps their waits and their `save`, and turns off one with too many errors.
## Not for mods: nothing here is called from their scripts but wait().
extends SceneTree

const ERRORS_OFF := 5 # (PORT_VERDOT_ERRORS_OFF)
const SLOW_USEC := 2000 # a frame's scripts that take longer are said in the log (PORT_VERDOT_SLOW_MS)

## The game's function for scripts (game_link.gd), set by the game before anything else
var host: Callable

var _game := HolylandGame.new()
var _player := HolylandPlayer.new()
var _mods := {} # mod id -> its script's path, "" none
var _item_scripts := {} # item number -> [its name, its mod, its script's path]
var _creature_scripts := {} # kind -> [its name, its mod, its script's path]
var _magic_scripts := {} # row of the magic table -> [its name, its mod, its script's path]
var _object_scripts := {} # map object's number -> [its name, its mod, its script's path]
var _creatures := {} # enemy handle -> its behaviour, for each creature in play of a kind with one
var _kinds := {} # enemy handle -> its kind, to make its behaviour again on a reload
var _behaviours: Array[HolylandBehavior] = []
var _of_item := {} # item number -> its behaviour
var _of_magic := {} # row -> its behaviour
var _of_object := {} # map object's number -> its behaviour
var _map := -1 # the map the player is in
var _magic_hit := [] # [enemy handle, the magic's name] of the magic hit told last, for the enemy's hurt after it
var _saves := {} # mod id -> its save
var _kept := {} # saves of mods that are not here now, written again as they were
var _waits: Array[Wait] = []
var _errors := {} # behaviour -> errors so far
var _running: HolylandBehavior # the one being called, for the errors' logger
var _failures: Array = [] # [where, the behaviour running then], from the logger, to be counted after the call
var _slow_said_usec := -60_000_000
var _errors_logger: Errors


class Wait:
	signal done
	var seconds: float


class Errors extends Logger:
	var scripts: Object

	func _log_error(function: String, file: String, line: int, code: String, rationale: String, _editor_notify: bool,
			error_type: int, _backtraces: Array[ScriptBacktrace]) -> void:
		# (only noted here: the logger is told inside the failing call)
		if error_type == ERROR_TYPE_SCRIPT or file.begins_with("res://mods/"):
			scripts._failures.append(["%s:%d (%s): %s" % [file, line, function, rationale if rationale != "" else code],
					scripts._running])


func set_host(function: Callable) -> void:
	host = function


## A mod whose scripts are in the project: its main script's path, "" when it has only items'
func add_mod(id: String, script: String) -> void:
	_mods[id] = script


## An item with a behaviour
func add_item(number: int, name: String, mod: String, script: String) -> void:
	_item_scripts[number] = [name, mod, script]


## A kind of creature with a behaviour
func add_creature(kind: int, name: String, mod: String, script: String) -> void:
	_creature_scripts[kind] = [name, mod, script]


## A magic with a behaviour
func add_magic(row: int, name: String, mod: String, script: String) -> void:
	_magic_scripts[row] = [name, mod, script]


## A map object with a behaviour
func add_object(number: int, name: String, mod: String, script: String) -> void:
	_object_scripts[number] = [name, mod, script]


func start() -> void:
	_errors_logger = Errors.new()
	_errors_logger.scripts = self
	OS.add_logger(_errors_logger)
	_make_behaviours()


## At the game's end: nothing of the mods' is left
func stop() -> void:
	OS.remove_logger(_errors_logger)
	_errors_logger = null
	_waits.clear()
	_behaviours.clear()
	_of_item.clear()
	_of_magic.clear()
	_of_object.clear()
	_creatures.clear()
	_errors.clear()


## What happens in the game (PortVerdotEvent's order); a, b, c, d: its numbers
func event(what: int, a := 0, b := 0, c := 0, d := 0) -> void:
	var started := Time.get_ticks_usec()
	match what:
		0: _frame(a / 60.0)
		1: _loaded()
		2:
			_waits.clear()
			_map = a
			_tell(_behaviours, "on_map_entered", [a])
		3: _item_used(a)
		4: _weapon_hit(a, b, c, d != 0)
		5: _player_hit(a)
		6: _creature_came(a, b)
		7:
			_creatures.erase(a)
			_kinds.erase(a)
		8: _enemy_hurt(a, b, c != 0, d != 0)
		9: _magic_cast(a)
		10: _magic_hit_enemy(a, b, c, d != 0)
		11: _tell(_object(a), "on_use", [])
		12: _tell(_object(a), "on_signal", [b])
		13: _tell(_object(a), "on_struck", ["" if b < 0 else _magic_name(b)])
		14:
			if _creatures.has(a):
				_tell([_creatures[a]], "on_think", [])
	_count_failures()
	_say_if_slow(Time.get_ticks_usec() - started)


## Each mod's save as JSON ({"<mod>": {...}}), those of mods not here now as they were
func save_json() -> String:
	var all := _kept.duplicate()
	for id in _saves:
		if not _saves[id].is_empty():
			all[id] = _plain(_saves[id], id)
	return JSON.stringify(all) if not all.is_empty() else ""


## What save_json gave when the save was made ("": a new game)
func load_json(text: String) -> void:
	var all: Variant = JSON.parse_string(text) if text != "" else {}
	_kept = {}
	for id in _saves:
		_saves[id].clear() # (the same dictionaries: the behaviours have them)
	if all is Dictionary:
		for id: String in all:
			if _saves.has(id) and all[id] is Dictionary:
				_saves[id].merge(_whole_numbers(all[id]))
			else:
				_kept[id] = all[id]


## Every behaviour made again from its file (Verdot's Play Here, when a script changed); `save` is kept
func reload() -> void:
	_waits.clear() # (first: what holds a behaviour stops Godot reloading its script)
	_errors.clear()
	_behaviours.clear()
	_of_item.clear()
	_of_magic.clear()
	_of_object.clear()
	_creatures.clear()
	for path in _scripts_in_use():
		var script := ResourceLoader.load(path) as GDScript
		if script != null:
			script.source_code = FileAccess.get_file_as_string(path)
			if script.reload() != OK:
				host.call("log", "%s could not be reloaded: the one before stays" % path)
	_make_behaviours()
	for handle: int in _kinds:
		_creature_came(_kinds[handle], handle)
	_loaded()


func wait(seconds: float) -> Signal:
	var waiting := Wait.new()
	waiting.seconds = seconds
	_waits.append(waiting)
	return waiting.done


func _make_behaviours() -> void:
	_behaviours.clear()
	_of_item.clear()
	_of_magic.clear()
	_of_object.clear()
	for id: String in _mods:
		if not _saves.has(id):
			_saves[id] = {}
		if _mods[id] != "":
			var made := _made(_mods[id], id, HolylandModBehavior)
			if made != null:
				_behaviours.append(made)
	for number: int in _item_scripts:
		var made := _made(_item_scripts[number][2], _item_scripts[number][1], HolylandItemBehavior) as HolylandItemBehavior
		if made != null:
			made.item = _item_scripts[number][0]
			_behaviours.append(made)
			_of_item[number] = made
	for row: int in _magic_scripts:
		var made := _made(_magic_scripts[row][2], _magic_scripts[row][1], HolylandMagicBehavior) as HolylandMagicBehavior
		if made != null:
			made.magic = _magic_scripts[row][0]
			_behaviours.append(made)
			_of_magic[row] = made
	for number: int in _object_scripts:
		var made := _made(_object_scripts[number][2], _object_scripts[number][1], HolylandObjectBehavior) as HolylandObjectBehavior
		if made != null:
			made.object = HolylandObject.new(number)
			_behaviours.append(made)
			_of_object[number] = made


func _made(path: String, mod: String, kind: Variant) -> HolylandBehavior:
	var script := ResourceLoader.load(path, "Script") as Script
	var made: Variant = script.new() if script != null and script.can_instantiate() else null
	if not is_instance_of(made, kind):
		host.call("log", "%s: %s is not a %s: it does nothing" % [mod, path, kind.get_global_name()])
		return null
	made.game = _game
	made.player = _player
	made.save = _saves[mod]
	made.mod_id = mod
	return made


func _scripts_in_use() -> PackedStringArray:
	var paths := PackedStringArray()
	for id in _mods:
		if _mods[id] != "":
			paths.append(_mods[id])
	for number in _item_scripts:
		paths.append(_item_scripts[number][2])
	for kind in _creature_scripts:
		paths.append(_creature_scripts[kind][2])
	for row in _magic_scripts:
		paths.append(_magic_scripts[row][2])
	for number in _object_scripts:
		paths.append(_object_scripts[number][2])
	return paths


func _frame(seconds: float) -> void:
	for waiting in _waits.duplicate():
		waiting.seconds -= seconds
		if waiting.seconds <= 0.0:
			_waits.erase(waiting)
			waiting.done.emit()
	_tell(_behaviours.filter(_in_play), "on_frame", [seconds])
	_tell(_creatures.values(), "on_frame", [seconds])


func _loaded() -> void:
	_waits.clear()
	_tell(_behaviours, "on_loaded", [])


func _item_used(number: int) -> void:
	if _of_item.has(number):
		_tell([_of_item[number]], "on_use", [])
	_tell(_mod_behaviours(), "on_item_used", [_name_of(number)])


func _weapon_hit(number: int, enemy: int, damage: int, killed: bool) -> void:
	var hit := HolylandHit.new()
	hit.attacker = _player
	hit.target = HolylandEnemy.new(enemy)
	hit.damage = damage
	hit.killed = killed
	hit.by_weapon = true
	hit.item = _name_of(number)
	if _of_item.has(number):
		_tell([_of_item[number]], "on_hit", [hit])
	_tell(_mod_behaviours(), "on_enemy_hit", [hit])


func _magic_cast(row: int) -> void:
	if _of_magic.has(row):
		_tell([_of_magic[row]], "on_cast", [])
	_tell(_mod_behaviours(), "on_magic_cast", [_magic_name(row)])


func _magic_hit_enemy(row: int, enemy: int, damage: int, killed: bool) -> void:
	var hit := HolylandHit.new()
	hit.attacker = _player
	hit.target = HolylandEnemy.new(enemy)
	hit.damage = damage
	hit.killed = killed
	hit.magic = _magic_name(row)
	_magic_hit = [enemy, hit.magic]
	if _of_magic.has(row):
		_tell([_of_magic[row]], "on_hit", [hit])
	_tell(_mod_behaviours(), "on_enemy_hit", [hit])


func _creature_came(kind: int, handle: int) -> void:
	_kinds[handle] = kind
	if not _creature_scripts.has(kind):
		return
	var made := _made(_creature_scripts[kind][2], _creature_scripts[kind][1], HolylandCreatureBehavior) as HolylandCreatureBehavior
	if made == null:
		return
	made.creature = _creature_scripts[kind][0]
	made.enemy = HolylandEnemy.new(handle)
	_creatures[handle] = made
	_tell([made], "on_spawn", [])


func _enemy_hurt(handle: int, damage: int, killed: bool, by_weapon: bool) -> void:
	var magic: String = _magic_hit[1] if not _magic_hit.is_empty() and _magic_hit[0] == handle else ""
	_magic_hit = []
	if not _creatures.has(handle):
		return
	var creature: HolylandCreatureBehavior = _creatures[handle]
	var hit := HolylandHit.new()
	hit.attacker = _player if by_weapon else null
	hit.target = creature.enemy
	hit.damage = damage
	hit.killed = killed
	hit.by_weapon = by_weapon
	if by_weapon:
		hit.item = _player.weapon()
	hit.magic = magic
	_tell([creature], "on_hurt", [hit])
	if killed:
		_tell([creature], "on_death", [])


func _player_hit(damage: int) -> void:
	var hit := HolylandHit.new()
	hit.target = _player
	hit.damage = damage
	hit.killed = _player.hp <= 0
	var worn: Array[HolylandBehavior] = []
	for name in _player.worn():
		var number: Variant = host.call("item_number", name)
		if number is int and _of_item.has(number):
			worn.append(_of_item[number])
	_tell(worn, "on_player_hit", [hit])
	_tell(_mod_behaviours(), "on_player_hit", [hit])


# Whether a behaviour is told of frames now: a map object's only while the player is in its map
func _in_play(behaviour: HolylandBehavior) -> bool:
	return not (behaviour is HolylandObjectBehavior) or (behaviour as HolylandObjectBehavior).object.map == _map


func _mod_behaviours() -> Array[HolylandBehavior]:
	return _behaviours.filter(func(b: HolylandBehavior) -> bool: return b is HolylandModBehavior)


func _name_of(number: int) -> String:
	var name: Variant = host.call("item_name", number)
	return name if name is String else str(number)


# A map object's behaviour, as a list of none or one
func _object(number: int) -> Array:
	return [_of_object[number]] if _of_object.has(number) else []


func _magic_name(row: int) -> String:
	return _magic_scripts[row][0] if _magic_scripts.has(row) else str(row)


# Each behaviour's `method`, one at a time; one turned off is skipped
func _tell(behaviours: Array, method: String, args: Array) -> void:
	for behaviour: HolylandBehavior in behaviours:
		if _errors.get(_errors_of(behaviour), 0) >= ERRORS_OFF:
			continue
		_running = behaviour
		behaviour.callv(method, args)
		_running = null
		if not _failures.is_empty(): # (before any jump back: one stopped for running too long stops the next too)
			host.call("resume")
		_count_failures()


func _count_failures() -> void:
	var failures := _failures
	_failures = []
	for failure: Array in failures:
		_failed(failure[0], failure[1])


# A script's error, while `running` was called (null: in none, as when a wait's signal resumed one)
func _failed(where: String, running: HolylandBehavior) -> void:
	var behaviour := running if running != null else _last_failed_behaviour(where)
	if behaviour == null:
		host.call("log", where)
		return
	var count: int = _errors.get(_errors_of(behaviour), 0) + 1
	_errors[_errors_of(behaviour)] = count
	host.call("log", "%s: %s" % [behaviour.mod_id, where])
	if count == ERRORS_OFF:
		var what := (behaviour as HolylandItemBehavior).item if behaviour is HolylandItemBehavior \
				else (behaviour as HolylandCreatureBehavior).creature if behaviour is HolylandCreatureBehavior \
				else (behaviour as HolylandMagicBehavior).magic if behaviour is HolylandMagicBehavior \
				else "map %d's object %d" % [(behaviour as HolylandObjectBehavior).object.map, (behaviour as HolylandObjectBehavior).object.row] \
						if behaviour is HolylandObjectBehavior \
				else "its main script"
		host.call("log", "%s: %s is turned off after %d errors, until the game starts again" % [behaviour.mod_id, what, count])
		host.call("turned_off", behaviour.mod_id)


# What errors are counted for: a behaviour, or for a kind of creature's, its script (one for all of the kind)
func _errors_of(behaviour: HolylandBehavior) -> Object:
	return behaviour.get_script() if behaviour is HolylandCreatureBehavior else behaviour


func _last_failed_behaviour(where: String) -> HolylandBehavior:
	var all: Array = _behaviours.duplicate()
	all.append_array(_creatures.values())
	for behaviour: HolylandBehavior in all:
		if where.begins_with(behaviour.get_script().resource_path + ":"):
			return behaviour
	return null


func _say_if_slow(usec: int) -> void:
	var now := Time.get_ticks_usec()
	if usec > SLOW_USEC and now - _slow_said_usec > 60_000_000:
		_slow_said_usec = now
		host.call("log", "the mods' scripts took %.1f ms in one frame (more than %d ms holds the game up)" % [usec / 1000.0, SLOW_USEC / 1000])


# JSON's numbers are all floats: those that are whole come back as ints, as they most likely went in
func _whole_numbers(value: Variant) -> Variant:
	match typeof(value):
		TYPE_FLOAT:
			return int(value) if value == floorf(value) and absf(value) < 9.0e15 else value
		TYPE_ARRAY:
			return (value as Array).map(_whole_numbers)
		TYPE_DICTIONARY:
			var out := {}
			for key: Variant in value:
				out[key] = _whole_numbers(value[key])
			return out
	return value


# Only what a save keeps: numbers, text, true and false, and arrays and dictionaries of them
func _plain(value: Variant, mod: String) -> Variant:
	match typeof(value):
		TYPE_NIL, TYPE_BOOL, TYPE_INT, TYPE_FLOAT, TYPE_STRING, TYPE_STRING_NAME:
			return value
		TYPE_ARRAY:
			return (value as Array).map(func(v: Variant) -> Variant: return _plain(v, mod))
		TYPE_DICTIONARY:
			var out := {}
			for key: Variant in value:
				out[str(key)] = _plain(value[key], mod)
			return out
	host.call("log", "%s: its save has a %s, which a save cannot keep: left out" % [mod, type_string(typeof(value))])
	return null
