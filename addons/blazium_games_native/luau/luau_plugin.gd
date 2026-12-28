@tool
extends EditorPlugin
## Project > Tools > Blazium Luau: scripts for the Scripted API and for scripted lobbies.

const Packs := preload("luau_packs.gd")
const Highlighter := preload("luau_highlighter.gd")
const MENU := "Blazium Luau"
const TOOL_SETTING := "blazium/luau/chauffeur"
const EXTENSIONS_SETTING := "docks/filesystem/textfile_extensions"
const DOCS := "https://docs.blazium.games/docs/scriptable"

enum { NEW_API, NEW_LOBBY, TEST, LOGS, PUBLISH_API, PUBLISH_LOBBY, OPEN_DOCS }

var _highlighter: EditorSyntaxHighlighter
var _thread: Thread
var _dialog: ConfirmationDialog
var _channel: OptionButton
var _activate: CheckBox


func _enter_tree() -> void:
	for kind in Packs.FOLDER_SETTING:
		var name: String = Packs.FOLDER_SETTING[kind]
		if not ProjectSettings.has_setting(name):
			ProjectSettings.set_setting(name, Packs.DEFAULT_FOLDER[kind])
		ProjectSettings.set_initial_value(name, Packs.DEFAULT_FOLDER[kind])
		ProjectSettings.add_property_info({"name": name, "type": TYPE_STRING, "hint": PROPERTY_HINT_DIR})
	var settings := get_editor_interface().get_editor_settings()
	if not settings.has_setting(TOOL_SETTING):
		settings.set_setting(TOOL_SETTING, "chauffeur")
	settings.set_initial_value(TOOL_SETTING, "chauffeur", false)
	settings.add_property_info({"name": TOOL_SETTING, "type": TYPE_STRING, "hint": PROPERTY_HINT_GLOBAL_FILE})
	# Without this the FileSystem dock does not show the scripts.
	var extensions := str(settings.get_setting(EXTENSIONS_SETTING)) if settings.has_setting(EXTENSIONS_SETTING) else ""
	if extensions != "" and not "luau" in extensions.split(","):
		settings.set_setting(EXTENSIONS_SETTING, extensions + ",luau")
		get_editor_interface().get_resource_filesystem().scan.call_deferred()

	var menu := PopupMenu.new()
	menu.add_item("New Scripted API Scripts", NEW_API)
	menu.add_item("New Lobby Script", NEW_LOBBY)
	menu.add_separator()
	menu.add_item("Test Scripted API", TEST)
	menu.add_item("Show Scripted API Logs", LOGS)
	menu.add_separator()
	menu.add_item("Publish Scripted API...", PUBLISH_API)
	menu.add_item("Publish Lobby Script...", PUBLISH_LOBBY)
	menu.add_separator()
	menu.add_item("Documentation", OPEN_DOCS)
	menu.id_pressed.connect(_on_menu)
	add_tool_submenu_item(MENU, menu)

	_highlighter = Highlighter.new()
	_highlighter.colors.set_colors(settings)
	get_editor_interface().get_script_editor().register_syntax_highlighter(_highlighter)


func _exit_tree() -> void:
	remove_tool_menu_item(MENU)
	if _highlighter != null:
		get_editor_interface().get_script_editor().unregister_syntax_highlighter(_highlighter)
		_highlighter = null
	if _dialog != null:
		_dialog.queue_free()
		_dialog = null
	if _thread != null:
		_thread.wait_to_finish()
		_thread = null


func _on_menu(id: int) -> void:
	match id:
		NEW_API:
			_create("scripted_api")
		NEW_LOBBY:
			_create("lobby")
		TEST:
			if _needs_pack("scripted_api"):
				_run(Packs.arguments("test", "scripted_api"))
		LOGS:
			_run(Packs.arguments("logs", "scripted_api"))
		PUBLISH_API:
			if _needs_pack("scripted_api"):
				_ask("scripted_api")
		PUBLISH_LOBBY:
			if _needs_pack("lobby"):
				_ask("lobby")
		OPEN_DOCS:
			OS.shell_open(DOCS)


func _create(kind: String) -> void:
	var made := Packs.create(kind, (get_script() as Script).resource_path.get_base_dir())
	if made.is_empty():
		print("Blazium Luau: %s has these scripts already, so nothing changed." % Packs.folder(kind))
		return
	print("Blazium Luau: made " + ", ".join(made))
	get_editor_interface().get_resource_filesystem().scan()


func _needs_pack(kind: String) -> bool:
	if Packs.has_pack(kind):
		return true
	push_error("Blazium Luau: there is no folder %s. Make one with Project > Tools > %s." % [Packs.folder(kind), MENU])
	return false


## Publishing changes what players get, so it always asks first.
func _ask(kind: String) -> void:
	if _dialog != null:
		_dialog.queue_free()
	_dialog = ConfirmationDialog.new()
	_dialog.title = "Publish the Scripted API" if kind == "scripted_api" else "Publish the Lobby Script"
	var box := VBoxContainer.new()
	var label := Label.new()
	label.text = "Upload all Luau scripts of %s to your game on Blazium Games?" % Packs.folder(kind)
	if kind == "lobby":
		label.text += "\nThe next lobby that a player opens uses them."
	box.add_child(label)
	_channel = OptionButton.new()
	_channel.add_item("beta")
	_channel.add_item("stable")
	_activate = CheckBox.new()
	_activate.text = "Use them on this channel at once"
	if kind == "scripted_api":
		box.add_child(_channel)
		box.add_child(_activate)
	else:
		_channel.queue_free()
		_activate.queue_free()
	_dialog.add_child(box)
	_dialog.confirmed.connect(func() -> void:
		if kind == "lobby":
			_run(Packs.arguments("publish", kind))
		else:
			_run(Packs.arguments("publish", kind, _channel.get_item_text(_channel.selected), _activate.button_pressed)))
	get_editor_interface().get_base_control().add_child(_dialog)
	_dialog.popup_centered()


func _run(arguments: PackedStringArray) -> void:
	if _thread != null:
		push_warning("Blazium Luau: wait until the last command ended.")
		return
	var program := str(get_editor_interface().get_editor_settings().get_setting(TOOL_SETTING)).strip_edges()
	print("Blazium Luau: chauffeur " + " ".join(arguments))
	_thread = Thread.new()
	_thread.start(_work.bind(program if program != "" else "chauffeur", arguments))


func _work(program: String, arguments: PackedStringArray) -> void:
	var output := []
	var code := OS.execute(program, arguments, output, true)
	_done.call_deferred(code, "".join(output).strip_edges())


func _done(code: int, output: String) -> void:
	if _thread != null:
		_thread.wait_to_finish()
		_thread = null
	if output != "":
		print(output)
	if code == 0:
		print("Blazium Luau: done.")
	elif code == -1 or code == 127:
		push_error("Blazium Luau: chauffeur did not start. Install it (https://docs.blazium.games/docs/cli) and set its path in Editor Settings > Blazium > Luau.")
	else:
		push_error("Blazium Luau: chauffeur ended with the code %d. Its text is in the Output panel." % code)
