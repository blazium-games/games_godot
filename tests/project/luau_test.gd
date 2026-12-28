extends SceneTree
## Tests the editor tools for Luau. Run it with the editor: godot --headless --script res://luau_test.gd

const TOOLS := "res://addons/blazium_games_native/luau"
var bad := 0


func check(good: bool, what: String) -> void:
	if not good:
		bad += 1
		print("FAILED luau: ", what)


func _init() -> void:
	var packs = load(TOOLS + "/luau_packs.gd")
	check(not packs.has_pack("scripted_api"), "a new project has no scripts")
	var made: PackedStringArray = packs.create("scripted_api", TOOLS)
	check("res://blazium/scripted_api/hello.luau" in made and "res://blazium/types/sapi.d.luau" in made, "the new files are %s" % [made])
	check(not "res://blazium/scripted_api/sapi.d.luau" in made, "the types are not in the pack")
	FileAccess.open("res://blazium/scripted_api/hello.luau", FileAccess.WRITE).store_string("mine")
	check(packs.create("scripted_api", TOOLS).is_empty(), "a second time makes nothing")
	check(FileAccess.get_file_as_string("res://blazium/scripted_api/hello.luau") == "mine", "a changed script stays")
	made = packs.create("lobby", TOOLS)
	check("res://blazium/lobby/main.luau" in made and "res://blazium/lobby/blazium.json" in made, "the lobby files are %s" % [made])
	var arguments: PackedStringArray = packs.arguments("publish", "scripted_api", "stable", true)
	check(arguments == PackedStringArray(["sapi", "publish", "--dir", ProjectSettings.globalize_path("res://blazium/scripted_api"), "--channel", "stable", "--activate"]), "the command is %s" % [arguments])
	check(not "--activate" in packs.arguments("publish", "scripted_api"), "a pack is not used without being asked for")

	var highlighter = load(TOOLS + "/luau_colors.gd").new()
	var colors := {"keyword_color": Color.RED, "comment_color": Color.GREEN, "string_color": Color.BLUE, "number_color": Color.CYAN, "function_color": Color.YELLOW, "text_color": Color.BLACK, "symbol_color": Color.WHITE, "base_type_color": Color.PINK}
	highlighter.colors = colors
	var line: Dictionary = highlighter.color_line("local a = call(\"end -- no\", 12) -- end")
	check(line.has(0) and line[0].color == Color.RED, "local is a keyword")
	check(line.has(10) and line[10].color == Color.YELLOW, "call is a function")
	check(line.has(15) and line[15].color == Color.BLUE, "a text")
	check(line.has(28) and line[28].color == Color.CYAN, "a number")
	check(line.has(32) and line[32].color == Color.GREEN, "a comment")
	check(highlighter.comment_lines("a --[[ b\nc\nd ]] e\nf") == [false, true, true, false], "a comment of three lines")
	line = highlighter.color_line("d ]] end", true)
	check(line[0].color == Color.GREEN and line.has(5) and line[5].color == Color.RED, "the end of a long comment")
	print("LUAU TESTS ENDED")
	quit(1 if bad else 0)
