extends Node
## Does the steps from the command line, for example: game -- build=a consent=yes crash=0

var result := {"sent": [], "failed": [], "freezes": []}


func _ready() -> void:
	if OS.get_name() == "iOS":
		RenderingServer.render_loop_enabled = false # The simulator draws without a graphics card. One frame can take a second.
	BlaziumCrash.report_sent.connect(func(id: String, code: String): result.sent.append([id, code]))
	BlaziumCrash.report_failed.connect(func(id: String, message: String, code: int): result.failed.append([id, message, code]))
	BlaziumCrash.freeze_report_ready.connect(func(id: String): result.freezes.append(id))
	print("Written by someone@example.com")
	var steps := OS.get_cmdline_user_args()
	if OS.get_name() == "Android":
		steps = FileAccess.get_file_as_string("user://steps.txt").split("\n", false)
		DirAccess.remove_absolute(ProjectSettings.globalize_path("user://steps.txt"))
	for argument in steps:
		var value := argument.get_slice("=", 1)
		match argument.get_slice("=", 0):
			"build":
				BlaziumCrash.configure("", value)
			"consent":
				BlaziumCrash.set_consent(value == "yes")
			"change_consent":
				for i in value.to_int():
					BlaziumCrash.set_consent(i % 2 == 0)
			"addon_consent":
				_save_addon_consent(value)
			"real_addon":
				var analytics = load("res://addons/blazium_games/blazium_analytics.gd").new()
				analytics.set_consent({"crashes": true, "errors": false, "performance": false, "usage": false})
			"ids":
				BlaziumCrash.set_player_ids("a0123456789abcdef0123456789abcde", "b0123456789abcdef0123456789abcde")
			"no_files":
				ProjectSettings.set_setting("blazium/crash/include_dump", false)
				ProjectSettings.set_setting("blazium/crash/include_log", false)
			"details":
				BlaziumCrash.add_breadcrumb("Wrote to other@example.com")
				BlaziumCrash.set_tag("level", "3")
				BlaziumCrash.set_tag("password", "hunter2")
			"engine":
				Engine.register_singleton("CrashReporter", Node.new())
				BlaziumCrash.reload_consent()
			"wait":
				await get_tree().create_timer(value.to_float()).timeout
			"freeze":
				OS.delay_msec(value.to_int())
			"send_freezes":
				for report in BlaziumCrash.get_freeze_reports():
					BlaziumCrash.send_report(report.id)
			"until_sent":
				var end := Time.get_ticks_msec() + 20000
				while Time.get_ticks_msec() < end and result.sent.is_empty() and result.failed.is_empty():
					await get_tree().process_frame
			"launcher":
				result.launcher = {"available": BlaziumLauncher.is_available(), "init": BlaziumLauncher.init(), "token": BlaziumLauncher.request_token("sapi"), "saved": BlaziumLauncher.save_bug_report("A bug")}
			"server":
				var server := BlaziumGameServer.new()
				server.api = str(ProjectSettings.get_setting("blazium/crash/endpoint")).trim_suffix("/public/crashes")
				add_child(server)
				result.players = []
				for player in [["test key", "good"], ["test key", "old"], ["other key", "good"], ["", "good"], ["test key", "a\nb"]]:
					result.players.append(await server.verify_player(player[0], player[1]))
			"crash":
				await get_tree().process_frame
				await get_tree().process_frame
				BlaziumCrash.induce_crash(value.to_int())
	result.status = BlaziumCrash.get_status()
	result.build_id = BlaziumCrash.get_build_id()
	result.pending = BlaziumCrash.get_pending_reports()
	result.debug = OS.is_debug_build()
	FileAccess.open("user://result.json", FileAccess.WRITE).store_string(JSON.stringify(result))
	get_tree().quit()


func _save_addon_consent(choices: String) -> void:
	var file := ConfigFile.new()
	file.set_value("consent", "set", true)
	for category in ["crashes", "errors", "performance", "usage"]:
		file.set_value("consent", category, category in choices.split(","))
	file.set_value("window_text", "usage", 2)
	if "without_dump" in choices.split(","):
		file.set_value("window_text", "crashes_without_dump", true)
	file.save("user://blazium_consent.cfg")
