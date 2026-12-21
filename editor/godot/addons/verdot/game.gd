## Holyland itself (kf4): where it and the disc are, taking maps from the disc, and starting it on a map.
@tool
extends RefCounted

const MapData := preload("map_data.gd")
const ModFiles := preload("mod_files.gd")
const PROGRAM := "holyland/program"
const DISC := "holyland/disc"

## A line of the running game's log about mods (from another thread: connect deferred)
signal told(line: String)
signal stopped

var _thread: Thread
var _process := 0


## The paths are the person's, not the project's: in the editor's settings
static func path(setting: String) -> String:
	var settings := EditorInterface.get_editor_settings()
	if settings.has_setting(setting) and settings.get_setting(setting) != "":
		return settings.get_setting(setting)
	return _installed_program() if setting == PROGRAM else _launcher_disc()


static func choose_path(setting: String, to: String) -> void:
	EditorInterface.get_editor_settings().set_setting(setting, to)


## What is missing before anything can run, "" when nothing is
static func missing() -> String:
	if not FileAccess.file_exists(path(PROGRAM)):
		return "Choose the Holyland program (kf4)."
	if path(DISC) == "" or not (FileAccess.file_exists(path(DISC)) or DirAccess.dir_exists_absolute(path(DISC))):
		return "Choose your King's Field IV disc image."
	return ""


## [{map, title}], every map there is; [] with the problem in `problems`
static func maps(problems: PackedStringArray) -> Array:
	if not FileAccess.file_exists(MapData.CACHE + "/maps.json") and not _export("list", MapData.CACHE, problems):
		return []
	var read: Variant = JSON.parse_string(FileAccess.get_file_as_string(MapData.CACHE + "/maps.json"))
	return read if read is Array else []


## Takes a map from the disc, unless it was before
static func export_map(map: int, problems: PackedStringArray) -> bool:
	return MapData.is_exported(map) or _export(str(map), MapData.folder_of(map), problems)


## Takes one of the game's kinds of creature from the disc: `to`/creature_NNN.glb and .json (port/include/port/map_export.h)
static func export_creature(kind: int, to: String, problems: PackedStringArray) -> bool:
	return _export("creature%d" % kind, to, problems)


## Has Holyland make the mod's maps and items, as it does when it starts: what it says about map `map`, and what is
## wrong; map -1: what is wrong with anything
static func check_maps(mods: String, map: int) -> PackedStringArray:
	if missing() != "":
		return []
	var output := []
	var failed := OS.execute(path(PROGRAM), ["--disc", path(DISC), "--mods", ProjectSettings.globalize_path(mods),
			"--check-maps"], output, true) != 0
	var out := PackedStringArray()
	for line: String in "\n".join(output).split("\n"):
		line = line.strip_edges()
		if line.begins_with("[mods]") and (line.contains("map %03d" % map) or line.contains("%03d.map" % map)
				or ((failed or map < 0) and line.contains("left out"))):
			out.append(line.trim_prefix("[mods]").strip_edges())
	return out


## Forgets what was taken from the disc (another disc or program was chosen)
static func forget_exports() -> void:
	MapData.forget_all()
	for name in DirAccess.get_directories_at(MapData.CACHE):
		for file in ["map.json", "map.glb"]:
			DirAccess.remove_absolute("%s/%s/%s" % [MapData.CACHE, name, file])
	DirAccess.remove_absolute(MapData.CACHE + "/maps.json")


## Starts the game in a map at a place (the game's space), with the mods in a folder; the one it started before is closed.
## give: --give's items, "" none
func play(map: int, position: Array, heading: float, mods: String, give := "") -> bool:
	stop()
	var place := "%d@%s,%s,%s,%s" % [map, position[0], position[1], position[2], heading]
	# (found first: the launcher's disc and build are in the person's own data folder, not the one set below)
	var program := path(PROGRAM)
	var arguments := ["--disc", path(DISC), "--mods", ProjectSettings.globalize_path(mods), "--teleport", place,
			"--invincible", "--saves", "none", "--verdot-watch"]
	if give != "":
		arguments.append_array(["--give", give])
	# settings like the person's own, but quick saves, explored maps and the rest kept apart from theirs
	var before := OS.get_environment("KF4_DATA_DIR")
	OS.set_environment("KF4_DATA_DIR", _play_folder())
	var pipes := OS.execute_with_pipe(program, arguments)
	if before == "":
		OS.unset_environment("KF4_DATA_DIR")
	else:
		OS.set_environment("KF4_DATA_DIR", before)
	if pipes.is_empty():
		return false
	_process = pipes.pid
	_thread = Thread.new()
	_thread.start(_listen.bind(pipes.stderr, pipes.stdio))
	return true


func is_running() -> bool:
	return _process != 0 and OS.is_process_running(_process)


## Closes the game, if this started one that still runs
func stop() -> void:
	if is_running():
		OS.kill(_process)
	_process = 0
	if _thread != null:
		_thread.wait_to_finish()
		_thread = null


# (its own thread) reads the game's log until it ends: a full pipe would hold the game up
func _listen(log_pipe: FileAccess, _stdio: FileAccess) -> void:
	while log_pipe.is_open() and log_pipe.get_error() == OK:
		var line := log_pipe.get_line()
		if line.begins_with("[mods]") or line.contains("cannot") or line.contains("error"):
			told.emit(line)
	stopped.emit()


static func _export(what: String, to: String, problems: PackedStringArray) -> bool:
	var need := missing()
	if need != "":
		problems.append(need)
		return false
	DirAccess.make_dir_recursive_absolute(to)
	_write_note()
	var output := []
	if OS.execute(path(PROGRAM), ["--disc", path(DISC), "--map-export", "%s:%s" % [what,
			ProjectSettings.globalize_path(to)]], output, true) == 0:
		return true
	var lines := "\n".join(output).strip_edges().split("\n")
	problems.append("Holyland could not read it from the disc: %s" % lines[-1])
	return false


# The data folder Play Here gives the game: the person's settings, and the graphics driver's work so it starts quickly
static func _play_folder() -> String:
	var folder := ProjectSettings.globalize_path(MapData.CACHE + "/play")
	DirAccess.make_dir_recursive_absolute(folder)
	for name in ["settings.json", "pc_pipelines.bin", "pc_pipeline_list.bin"]:
		var theirs := _data_folder().path_join(name)
		var ours := folder.path_join(name)
		if FileAccess.file_exists(theirs) and (not FileAccess.file_exists(ours)
				or FileAccess.get_modified_time(theirs) > FileAccess.get_modified_time(ours)):
			DirAccess.copy_absolute(theirs, ours)
	_turn_mods_on(folder.path_join("settings.json"))
	return folder


# The project's mods on in the play folder's settings: a mod with scripts is off until it is turned on
static func _turn_mods_on(settings_file: String) -> void:
	var text := FileAccess.get_file_as_string(settings_file)
	var settings: Variant = JSON.parse_string(text) if text != "" else {}
	if not settings is Dictionary:
		return
	if not settings.get("mod_list") is Dictionary:
		settings["mod_list"] = {}
	for id in DirAccess.get_directories_at(ModFiles.MODS):
		if not id.begins_with("."):
			var choice: Variant = settings["mod_list"].get(id)
			settings["mod_list"][id] = choice if choice is Dictionary else {}
			settings["mod_list"][id]["on"] = true
	var out := FileAccess.open(settings_file, FileAccess.WRITE)
	if out != null:
		out.store_string(JSON.stringify(settings, "  "))


static func _write_note() -> void:
	var file := FileAccess.open(MapData.CACHE + "/DO NOT SHARE.txt", FileAccess.WRITE)
	if file != null:
		file.store_string("These files are King's Field IV's own data, made from your disc for the map editor.\n"
				+ "Do not share them. Share the mod the editor makes: it holds only your changes.\n"
				+ "The editor makes them again when they are missing.\n")


# ---- What the launcher set up, so most people need to choose nothing -------------------------------------------------

static func _data_folder() -> String:
	var given := OS.get_environment("KF4_DATA_DIR")
	return given if given != "" else OS.get_data_dir().path_join("Holyland" if OS.get_name() == "macOS" else "holyland")


static func _installed_program() -> String:
	var builds := _data_folder().path_join("builds")
	var program := "kf4.exe" if OS.get_name() == "Windows" else "kf4"
	var newest := ""
	for build in DirAccess.get_directories_at(builds) if DirAccess.dir_exists_absolute(builds) else PackedStringArray():
		var found := builds.path_join(build).path_join(program)
		if FileAccess.file_exists(found) and (newest == ""
				or FileAccess.get_modified_time(found) > FileAccess.get_modified_time(newest)):
			newest = found
	return newest


static func _launcher_disc() -> String:
	var file := _data_folder().path_join("launcher.json")
	var read: Variant = JSON.parse_string(FileAccess.get_file_as_string(file)) if FileAccess.file_exists(file) else null
	return str(read.get("disc", "")) if read is Dictionary else ""
