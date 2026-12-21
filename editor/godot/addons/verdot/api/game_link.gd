## How the API's classes reach the game. In Holyland the scripts' main loop (scripts_main.gd) has `host`, the game's
## one function for scripts (port/include/port/verdot.h); in the editor there is none, and nothing happens.
extends RefCounted


## The game's function `name` with `args`; null when not in the game
static func ask(name: String, args: Array = []) -> Variant:
	var loop := Engine.get_main_loop()
	var host: Variant = loop.get("host") if loop != null else null
	if not host is Callable:
		return null
	return host.callv([name] + args)


## The scripts' main loop in the game, null in the editor
static func scripts() -> Object:
	var loop := Engine.get_main_loop()
	return loop if loop != null and loop.get("host") is Callable else null
