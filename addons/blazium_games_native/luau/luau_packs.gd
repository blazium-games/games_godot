@tool
extends RefCounted
## The folders with Luau scripts, and the commands that test and publish them.

const FOLDER_SETTING := {"scripted_api": "blazium/luau/scripted_api_folder", "lobby": "blazium/luau/lobby_folder"}
const DEFAULT_FOLDER := {"scripted_api": "res://blazium/scripted_api", "lobby": "res://blazium/lobby"}
const TYPES := {"scripted_api": "sapi.d.luau", "lobby": "blazium_lobby.d.luau"}


static func folder(kind: String) -> String:
	var path := str(ProjectSettings.get_setting(FOLDER_SETTING[kind], DEFAULT_FOLDER[kind])).strip_edges()
	return path.trim_suffix("/") if path != "" else DEFAULT_FOLDER[kind]


static func has_pack(kind: String) -> bool:
	return DirAccess.dir_exists_absolute(folder(kind))


## Copies the first scripts of a pack into the project. It changes no file that is there.
## Returns the paths of the new files.
static func create(kind: String, templates: String) -> PackedStringArray:
	var made := PackedStringArray()
	var target := folder(kind)
	if DirAccess.make_dir_recursive_absolute(target) != OK:
		return made
	var source := templates.path_join(kind)
	for file in DirAccess.get_files_at(source):
		_copy(source.path_join(file), target.path_join(file), made)
	# The types lie beside the pack and not in it, because each .luau file of a pack is uploaded.
	_copy(templates.path_join("types").path_join(TYPES[kind]), target.get_base_dir().path_join("types").path_join(TYPES[kind]), made)
	return made


static func _copy(from: String, to: String, made: PackedStringArray) -> void:
	if FileAccess.file_exists(to):
		return
	DirAccess.make_dir_recursive_absolute(to.get_base_dir())
	if DirAccess.copy_absolute(from, to) == OK:
		made.append(to)


## The arguments for chauffeur, the command line tool of Blazium Games.
static func arguments(action: String, kind: String, channel: String = "beta", activate: bool = false) -> PackedStringArray:
	var path := ProjectSettings.globalize_path(folder(kind))
	match action:
		"test":
			return PackedStringArray(["sapi", "test", "--dir", path])
		"logs":
			return PackedStringArray(["sapi", "logs"])
		"publish":
			if kind == "lobby":
				return PackedStringArray(["lobby", "publish", "--dir", path, "--type", "scripted"])
			var result := PackedStringArray(["sapi", "publish", "--dir", path, "--channel", channel])
			if activate:
				result.append("--activate")
			return result
	return PackedStringArray()
