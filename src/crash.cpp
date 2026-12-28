// Follows modules/crash_reporter of Blazium Engine (MIT, see THIRD_PARTY.md).

#include "crash.h"

#include "capture.h"
#include "clean_text.h"
#include "report_files.h"
#include "version.h"

#include <godot_cpp/classes/config_file.hpp>
#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/engine_debugger.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/translation_server.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <chrono>
#include <cstdlib>

#ifdef _WIN32
#include <windows.h>
#endif

using namespace godot;

static const char *const SERVICE = "https://api.blazium.online/api/v1/public/crashes";
// The addon "Blazium Games" writes the player's four answers here.
static const char *const CONSENT_FILE = "user://blazium_consent.cfg";
static const char *const CATEGORIES[] = { "crashes", "errors", "performance", "usage" };
// Only this wording of the consent window told the player about play sessions.
static const int PLAY_SESSION_TEXT = 2;
static const int FREEZE_MS = 5000;

BlaziumCrash *BlaziumCrash::singleton = nullptr;

bool is_restricted_session() {
	OS *os = OS::get_singleton();
	const PackedStringArray arguments = os->get_cmdline_args();
	return bool(ProjectSettings::get_singleton()->get_setting("application/analytics/school_project", false)) ||
			arguments.has("--school-project") || arguments.has("--child-session") ||
			os->get_environment("BLAZIUM_SCHOOL_PROJECT") == "1" || os->get_environment("BLAZIUM_CHILD_SESSION") == "1";
}

BlaziumCrash::BlaziumCrash() {
	singleton = this;
}

BlaziumCrash::~BlaziumCrash() {
	shutdown();
	singleton = nullptr;
}

// ---- Settings ----------------------------------------------------------------------------------

struct SettingInfo {
	const char *name;
	Variant value;
	PropertyHint hint;
	const char *hint_string;
	bool basic;
};

void BlaziumCrash::register_settings() {
	const SettingInfo settings[] = {
		{ "blazium/game/game_uid", String(), PROPERTY_HINT_NONE, "", true },
		{ "blazium/game/build_id", String(), PROPERTY_HINT_NONE, "", true },
		{ "blazium/crash/enabled", true, PROPERTY_HINT_NONE, "", true },
		{ "blazium/crash/send", int(SEND_AT_NEXT_START), PROPERTY_HINT_ENUM, "At the Next Start,With the Crash Window,Only When the Game Asks", true },
		{ "blazium/crash/include_dump", true, PROPERTY_HINT_NONE, "", true },
		{ "blazium/crash/include_log", true, PROPERTY_HINT_NONE, "", true },
		{ "blazium/crash/log_kb", 64, PROPERTY_HINT_RANGE, "1,1024,1,suffix:KiB", false },
		{ "blazium/crash/include_system_info", true, PROPERTY_HINT_NONE, "", true },
		{ "blazium/crash/capture_context", false, PROPERTY_HINT_NONE, "", true },
		{ "blazium/crash/detect_freezes", false, PROPERTY_HINT_NONE, "", true },
		{ "blazium/crash/build_channel", String("stable"), PROPERTY_HINT_NONE, "", false },
		{ "blazium/crash/crash_window", String("crash_reporter"), PROPERTY_HINT_NONE, "", false },
		{ "blazium/crash/contact_url", String(), PROPERTY_HINT_NONE, "", false },
		{ "blazium/crash/privacy_policy_url", String(), PROPERTY_HINT_NONE, "", false },
		{ "blazium/crash/max_reports", 10, PROPERTY_HINT_RANGE, "1,100,1", false },
		{ "blazium/crash/retain_days", 30, PROPERTY_HINT_RANGE, "1,365,1,suffix:days", false },
		{ "blazium/crash/endpoint", String(SERVICE), PROPERTY_HINT_NONE, "", false },
	};
	ProjectSettings *project = ProjectSettings::get_singleton();
	for (const SettingInfo &setting : settings) {
		if (!project->has_setting(setting.name)) {
			project->set_setting(setting.name, setting.value);
		}
		project->set_initial_value(setting.name, setting.value);
		Dictionary info;
		info["name"] = setting.name;
		info["type"] = setting.value.get_type();
		info["hint"] = setting.hint;
		info["hint_string"] = setting.hint_string;
		project->add_property_info(info);
		project->set_as_basic(setting.name, setting.basic);
	}
}

static Variant _setting(const String &p_name) {
	return ProjectSettings::get_singleton()->get_setting_with_override(p_name);
}

static String _first_setting(std::initializer_list<const char *> p_names) {
	for (const char *name : p_names) {
		const String value = String(ProjectSettings::get_singleton()->get_setting(name, String())).strip_edges();
		if (!value.is_empty()) {
			return value;
		}
	}
	return String();
}

static bool _is_uuid(const String &p_text) {
	if (p_text.length() != 36) {
		return false;
	}
	for (int i = 0; i < 36; i++) {
		const char32_t c = p_text[i];
		const bool dash = i == 8 || i == 13 || i == 18 || i == 23;
		if (dash ? c != '-' : !((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) {
			return false;
		}
	}
	return true;
}

static bool _is_build_id(const String &p_text) {
	if (p_text.is_empty() || p_text.length() > 128) {
		return false;
	}
	for (int i = 0; i < p_text.length(); i++) {
		if (p_text[i] < 0x20 || p_text[i] == 0x7f || p_text[i] == '"') {
			return false;
		}
	}
	return true;
}

// The Blazium command line tool writes this file into each build that it uploads.
static String _build_id_from_manifest() {
	const String program = OS::get_singleton()->get_executable_path();
	const String candidates[] = {
		program + String(".blazium-build.yml"),
		program.get_base_dir().path_join(".blazium-build.yml"),
		"res://.blazium-build.yml",
	};
	for (const String &path : candidates) {
		const PackedStringArray lines = ReportFiles::read_text(path).split("\n");
		for (int i = 0; i < lines.size(); i++) {
			if (!lines[i].begins_with("build_id:")) {
				continue;
			}
			String value = lines[i].substr(9).strip_edges();
			if (value.length() >= 2 && (value.begins_with("\"") || value.begins_with("'"))) {
				value = value.substr(1, value.find(value.substr(0, 1), 1) - 1);
			} else {
				value = value.get_slice(" #", 0).strip_edges();
			}
			if (_is_build_id(value)) {
				return value;
			}
		}
	}
	return String();
}

static String _engine_version() {
	const Dictionary info = Engine::get_singleton()->get_version_info();
	String text = vformat("Godot Engine v%s.%s", info["major"], info["minor"]);
	if (int(info["patch"]) > 0) {
		text += vformat(".%s", info["patch"]);
	}
	return text + vformat(".%s.%s", info["status"], info["build"]);
}

static void _copy(void (*p_function)(const char *), const String &p_text) {
	const CharString text = p_text.utf8();
	p_function(text.get_data());
}

// ---- Start and stop ----------------------------------------------------------------------------

void BlaziumCrash::start() {
	if (started) {
		return;
	}
	started = true;
	_update();
	if (status != STATUS_ENGINE && status != STATUS_EDITOR) {
		call_deferred("_attach");
	}
}

// Finds out if reports are possible now, and starts or stops the capture.
void BlaziumCrash::_update() {
	if (!started || stopped) {
		return;
	}
	OS *os = OS::get_singleton();
	if (Engine::get_singleton()->has_singleton("CrashReporter")) {
		status = STATUS_ENGINE;
		return;
	}
	if (os->has_feature("editor")) {
		status = STATUS_EDITOR;
		return;
	}

	game_uid = configured_game_uid.is_empty() ? _first_setting({ "blazium/game/game_uid", "application/analytics/app_id", "application/crash_reporter/app_id" }) : configured_game_uid;
	build_id = configured_build_id.is_empty() ? _build_id_from_manifest() : configured_build_id;
	if (build_id.is_empty()) {
		build_id = _first_setting({ "blazium/game/build_id", "application/analytics/build_id", "application/crash_reporter/build_id", "application/config/version" });
	}
	if (!_is_build_id(build_id)) {
		build_id = "dev";
	}
	endpoint = String(_setting("blazium/crash/endpoint")).strip_edges();
	directory = os->get_user_data_dir().path_join("crashes");
	capture_context = _setting("blazium/crash/capture_context");

	restricted = is_restricted_session();
	_read_consent();

	if (!bool(_setting("blazium/crash/enabled")) || !is_safe_endpoint(endpoint)) {
		status = STATUS_OFF;
	} else if (!_is_uuid(game_uid)) {
		status = STATUS_NOT_SET_UP;
	} else if (!crashes_allowed) {
		status = STATUS_NO_CONSENT;
	} else {
		status = STATUS_ACTIVE;
	}

	if (!crashes_allowed) {
		// A player who did not agree, or no longer agrees, keeps no reports either.
		cancel_sending();
		_stop_capture();
		if (!sending) {
			ReportFiles::discard_all(directory);
		}
	} else if (status == STATUS_ACTIVE) {
		_start_capture();
	} else {
		_stop_capture();
	}
}

void BlaziumCrash::_start_capture() {
	if (!capturing) {
		// In Godot 4.1 on Android, a folder that is there already is an error.
		if (!DirAccess::dir_exists_absolute(directory) && DirAccess::make_dir_recursive_absolute(directory) != OK) {
			UtilityFunctions::push_warning("BlaziumCrash cannot make the folder for crash reports: ", directory);
			status = STATUS_OFF;
			return;
		}
		ReportFiles::prune(directory, _setting("blazium/crash/max_reports"), _setting("blazium/crash/retain_days"));
#ifdef _WIN32
		_copy(capture_set_dump_path, directory.replace("/", "\\"));
#else
		_copy(capture_set_dump_path, directory);
#endif
	}

	ProjectSettings *project = ProjectSettings::get_singleton();
	const CharString app = game_uid.utf8();
	const CharString name = String(project->get_setting("application/config/name", String())).utf8();
	const CharString version = String(project->get_setting("application/config/version", String())).utf8();
	const CharString engine = _engine_version().utf8();
	const CharString hash = String(Engine::get_singleton()->get_version_info()["hash"]).utf8();
	const CharString system = OS::get_singleton()->get_name().utf8();
	const CharString arch = Engine::get_singleton()->get_architecture_name().utf8();
	const CharString channel = String(_setting("blazium/crash/build_channel")).utf8();
	const CharString contact = String(_setting("blazium/crash/contact_url")).utf8();
	const CharString build = build_id.utf8();
	capture_cache_identity(app.get_data(), name.get_data(), version.get_data(), engine.get_data(), hash.get_data(), system.get_data(), arch.get_data(), channel.get_data(), contact.get_data(), build.get_data(), endpoint == SERVICE);
	capture_cache_run_flags(OS::get_singleton()->is_debug_build() ? ", \"debug_build\": true" : "");

	const String window = int(_setting("blazium/crash/send")) == SEND_WITH_CRASH_WINDOW ? _crash_window_path() : String();
	const CharString window_path = window.utf8();
	const CharString game_path = OS::get_singleton()->get_executable_path().utf8();
	capture_cache_spawn(window_path.get_data(), game_path.get_data(), !window.is_empty());

	if (bool(_setting("blazium/crash/include_log")) && bool(_setting("debug/file_logging/enable_file_logging"))) {
		const String log = project->globalize_path(_setting("debug/file_logging/log_path"));
		const CharString log_path = log.utf8();
		capture_set_log(log_path.get_data(), CLAMP(int(_setting("blazium/crash/log_kb")), 1, 1024) * 1024);
		context["log_filename"] = log.get_file();
	}
	if (bool(_setting("blazium/crash/include_system_info"))) {
		const String cpu = OS::get_singleton()->get_processor_name();
		// Godot knows no name on many ARM computers with Linux.
		context["cpu"] = cpu.is_empty() ? Engine::get_singleton()->get_architecture_name() : cpu;
	}
	_apply_player_ids();
	_publish_context();
	if (!capturing) {
		capture_start(true);
		capturing = true;
	}
	_sample_early();
}

// A game can crash before the first frame that counts. Its report still names the scene.
void BlaziumCrash::_sample_early() {
	if (attached && capturing && !system_sampled) {
		sampled_ms = Time::get_singleton()->get_ticks_msec();
		_sample_context(sampled_ms);
	}
}

void BlaziumCrash::_stop_capture() {
	_stop_watchdog();
	if (capturing) {
		capture_stop();
		capturing = false;
	}
	context.clear();
	breadcrumbs.clear();
	tags.clear();
	system_sampled = false;
}

void BlaziumCrash::shutdown() {
	if (stopped) {
		return;
	}
	stopped = true;
	_stop_capture();
	queue.clear();
	cancel.store(true);
	if (thread.is_valid()) {
		thread->wait_to_finish();
		thread.unref();
	}
	sending = false;
	status = STATUS_OFF;
}

Error BlaziumCrash::configure(const String &p_game_uid, const String &p_build_id) {
	const String uid = p_game_uid.strip_edges();
	const String build = p_build_id.strip_edges();
	ERR_FAIL_COND_V_MSG(!uid.is_empty() && !_is_uuid(uid), ERR_INVALID_PARAMETER, "The game UID is a UUID. Copy it from the game's page on blazium.games.");
	ERR_FAIL_COND_V_MSG(!build.is_empty() && !_is_build_id(build), ERR_INVALID_PARAMETER, "The build ID is empty, too long or has a character that is not allowed.");
	configured_game_uid = uid;
	configured_build_id = build;
	_update();
	return OK;
}

// ---- Consent -----------------------------------------------------------------------------------

void BlaziumCrash::_read_consent() {
	consent_checked_ms = Time::get_singleton()->get_ticks_msec();
	consent_text = ReportFiles::read_text(CONSENT_FILE);
	crashes_allowed = false;
	usage_allowed = false;
	if (restricted || consent_text.is_empty()) {
		return;
	}
	Ref<ConfigFile> file;
	file.instantiate();
	if (file->parse(consent_text) != OK || !bool(file->get_value("consent", "set", false))) {
		return;
	}
	// The addon writes this down when its window named no crash dump, because the game had no extension yet.
	crashes_allowed = bool(file->get_value("consent", "crashes", false)) && !bool(file->get_value("window_text", "crashes_without_dump", false));
	usage_allowed = bool(file->get_value("consent", "usage", false)) && int(file->get_value("window_text", "usage", 0)) >= PLAY_SESSION_TEXT;
}

void BlaziumCrash::reload_consent() {
	_update();
}

Error BlaziumCrash::set_consent(bool p_accepted) {
	ERR_FAIL_COND_V_MSG(Engine::get_singleton()->has_singleton("CrashReporter"), ERR_UNAVAILABLE, "Blazium Engine keeps the player's answers itself. Use BlaziumGames.set_consent().");
	if (p_accepted && restricted) {
		return ERR_UNAUTHORIZED;
	}
	Ref<ConfigFile> file;
	file.instantiate();
	// The other three answers stay as they are. Without an answer they mean no.
	if (FileAccess::file_exists(CONSENT_FILE)) {
		file->load(CONSENT_FILE);
	}
	file->set_value("consent", "set", true);
	for (const char *category : CATEGORIES) {
		if (!file->has_section_key("consent", category)) {
			file->set_value("consent", category, false);
		}
	}
	file->set_value("consent", "crashes", p_accepted);
	if (file->has_section_key("window_text", "crashes_without_dump")) {
		file->erase_section_key("window_text", "crashes_without_dump"); // This answer is newer.
	}
	const Error error = file->save(CONSENT_FILE);
	_update();
	return error;
}

void BlaziumCrash::set_player_ids(const String &p_install_id, const String &p_play_session_id) {
	const auto check = [](const String &p_id) {
		return p_id.length() == 32 && p_id.is_valid_hex_number() ? p_id : String();
	};
	install_id = check(p_install_id);
	play_session_id = check(p_play_session_id);
	_apply_player_ids();
}

void BlaziumCrash::_apply_player_ids() {
	const CharString install = (usage_allowed ? install_id : String()).utf8();
	const CharString session = (usage_allowed ? play_session_id : String()).utf8();
	capture_cache_player(install.get_data(), session.get_data());
}

void BlaziumCrash::set_run_file(const String &p_path) {
	_copy(capture_set_run_file, p_path.is_empty() ? String() : ProjectSettings::get_singleton()->globalize_path(p_path));
}

// ---- Details of the running game ---------------------------------------------------------------

bool BlaziumCrash::_can_call(const char *p_method) const {
	ERR_FAIL_COND_V_MSG(OS::get_singleton()->get_thread_caller_id() != OS::get_singleton()->get_main_thread_id(), false, vformat("Call BlaziumCrash.%s() on the main thread.", p_method));
	return true;
}

void BlaziumCrash::add_breadcrumb(const String &p_message) {
	if (!capturing || !capture_context || p_message.is_empty() || !_can_call("add_breadcrumb")) {
		return;
	}
	Dictionary entry;
	entry["at_ms"] = Time::get_singleton()->get_ticks_msec();
	// Cleaned before it is cut, so that no half of an address stays.
	entry["message"] = CleanText::text(p_message.left(4096)).left(120);
	if (breadcrumbs.size() >= 50) {
		breadcrumbs.pop_front();
	}
	breadcrumbs.push_back(entry);
	_publish_context();
}

void BlaziumCrash::set_tag(const String &p_name, const String &p_value) {
	if (!capturing || !capture_context || p_name.is_empty() || p_name.length() > 48 || !_can_call("set_tag")) {
		return;
	}
	const String name = CleanText::text(p_name);
	if (p_value.is_empty()) {
		tags.erase(name);
	} else if (tags.size() < 24 || tags.has(name)) {
		tags[name] = CleanText::field(p_name, p_value.left(4096)).left(128);
	}
	_publish_context();
}

void BlaziumCrash::_publish_context() {
	if (capture_context) {
		context["breadcrumbs"] = breadcrumbs;
		context["tags"] = tags;
	}
	const CharString json = JSON::stringify(context).utf8();
	capture_cache_context(json.get_data(), "");
}

void BlaziumCrash::_sample_context(uint64_t p_now) {
	if (bool(_setting("blazium/crash/include_system_info"))) {
		if (!system_sampled) {
			context["gpu"] = RenderingServer::get_singleton()->get_video_adapter_name();
			context["driver"] = OS::get_singleton()->get_video_adapter_driver_info();
			system_sampled = true;
		}
	}
	if (capture_context) {
		SceneTree *tree = Object::cast_to<SceneTree>(Engine::get_singleton()->get_main_loop());
		const Node *scene = tree ? tree->get_current_scene() : nullptr;
		const String name = scene ? CleanText::text(String(scene->get_name())).left(100) : String();
		if (String(context.get("scene", String())) != name) {
			context["scene"] = name;
			add_breadcrumb("Scene: " + name);
		}
		Dictionary metrics;
		metrics["window_ms"] = p_now - sampled_ms;
		metrics["frames"] = frames;
		metrics["fps"] = Engine::get_singleton()->get_frames_per_second();
		metrics["memory_bytes"] = OS::get_singleton()->get_static_memory_usage();
		context["metrics"] = metrics;
		context["uptime_ms"] = p_now;
	}
	_publish_context();
}

// ---- Every frame -------------------------------------------------------------------------------

void BlaziumCrash::_attach() {
	if (attached || stopped) {
		return;
	}
	SceneTree *tree = Object::cast_to<SceneTree>(Engine::get_singleton()->get_main_loop());
	if (!tree || !tree->get_root()) {
		return; // A game with its own main loop. Crashes are saved, and the game sends them.
	}
	attached = true;
	tree->connect("process_frame", Callable(this, "_process_frame"));
	tree->get_root()->connect("tree_exiting", Callable(this, "_detach"));
	// Let the game finish its first frames before anything is sent.
	startup_frames = 10;
	_sample_early();
}

void BlaziumCrash::_detach() {
	// The last steps of a game can take long. That is no freeze.
	_stop_watchdog();
	cancel_sending();
}

void BlaziumCrash::_process_frame() {
	if (stopped) {
		return;
	}
	if (sending && finished.load()) {
		_finish_sending();
	}
	const uint64_t now = Time::get_singleton()->get_ticks_msec();
	if (now - consent_checked_ms >= 1000) {
		consent_checked_ms = now;
		if (ReportFiles::read_text(CONSENT_FILE) != consent_text) {
			_update();
		}
	}
	if (startup_frames > 0 && --startup_frames == 0) {
		_look_for_reports();
	}
	if (!capturing) {
		return;
	}
	const String locale = TranslationServer::get_singleton()->get_locale();
	if (locale != language) {
		language = locale;
		_copy(capture_cache_language, locale);
	}
#if !defined(__APPLE__) && !defined(__ANDROID__)
	// Android stops the frames of a game in the background. On a Mac an open menu or a covered window stops the frames of a healthy game.
	if (slow_start_frames > 0) {
		slow_start_frames--; // A game can load for a long time in its first two frames.
	} else if (bool(_setting("blazium/crash/detect_freezes"))) {
		DisplayServer *display = DisplayServer::get_singleton();
		const bool background = display->get_name() != "headless" && display->window_get_mode() == DisplayServer::WINDOW_MODE_MINIMIZED;
		// A stop in the debugger is no freeze.
		heartbeat.store(background || EngineDebugger::get_singleton()->is_active() ? 0 : now + 1);
		if (!watchdog.joinable()) {
			watchdog_stop.store(false);
			capture_watchdog_enable(true);
			watchdog = std::thread(&BlaziumCrash::_watch, this);
		}
	}
#endif
	frames++;
	if (!system_sampled || (capture_context && now - sampled_ms >= 500)) {
		_sample_context(now);
		sampled_ms = now;
		frames = 0;
	}
}

// Runs on its own thread. It calls nothing of the engine.
void BlaziumCrash::_watch() {
	uint64_t last = 0;
	uint64_t reported = 0;
	uint64_t silent = 0;
	auto looked = std::chrono::steady_clock::now();
	while (!watchdog_stop.load()) {
		std::this_thread::sleep_for(std::chrono::milliseconds(100));
		const auto now = std::chrono::steady_clock::now();
		const uint64_t passed = uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(now - looked).count());
		looked = now;
		const uint64_t beat = heartbeat.load();
		// The time in which the computer sleeps does not count.
		silent = beat && beat == last ? silent + (passed < 200 ? passed : 200) : 0;
		last = beat;
		if (silent >= FREEZE_MS && beat != reported && !watchdog_stop.load()) {
			reported = beat;
			capture_write_hang();
		}
	}
}

void BlaziumCrash::_stop_watchdog() {
	heartbeat.store(0);
	watchdog_stop.store(true);
	if (watchdog.joinable()) {
		watchdog.join();
		capture_watchdog_enable(false);
	}
}

// ---- Reports -----------------------------------------------------------------------------------

Array BlaziumCrash::get_pending_reports() const {
	return directory.is_empty() ? Array() : ReportFiles::list(directory);
}

Array BlaziumCrash::get_freeze_reports() const {
	const Array rows = get_pending_reports();
	Array freezes;
	for (int i = 0; i < rows.size(); i++) {
		if (Dictionary(rows[i])["kind"] == Variant("hang")) {
			freezes.push_back(rows[i]);
		}
	}
	return freezes;
}

Dictionary BlaziumCrash::_find_report(const String &p_id) const {
	const Array rows = get_pending_reports();
	for (int i = 0; i < rows.size(); i++) {
		const Dictionary row = rows[i];
		if (String(row["id"]) == p_id) {
			return row;
		}
	}
	return Dictionary();
}

void BlaziumCrash::_look_for_reports() {
	if (status != STATUS_ACTIVE) {
		return;
	}
	const Array rows = get_pending_reports();
	const int mode = _setting("blazium/crash/send");
	String newest_crash;
	for (int i = 0; i < rows.size(); i++) {
		const Dictionary row = rows[i];
		const String id = row["id"];
		if (String(row["kind"]) == "hang") {
			// A freeze is only sent when the player asks for it. The game shows the question.
			if (String(row["state"]) == "pending" && get_signal_connection_list("freeze_report_ready").size() > 0) {
				ReportFiles::set_state(directory, id, "shown");
				emit_signal("freeze_report_ready", id);
			}
		} else if (String(row["state"]) != "refused") {
			if (newest_crash.is_empty()) {
				newest_crash = id;
			}
			if (!queue.has(id)) {
				queue.push_back(id);
			}
		}
	}
	if (newest_crash.is_empty() || mode == SEND_WHEN_ASKED || (mode == SEND_WITH_CRASH_WINDOW && open_crash_window(newest_crash) == OK)) {
		queue.clear();
		return;
	}
	if (!sending) {
		_send_next();
	}
}

String BlaziumCrash::_crash_window_path() const {
	String path = String(_setting("blazium/crash/crash_window")).strip_edges();
	// The window always sends the dump.
	if (path.is_empty() || !bool(_setting("blazium/crash/include_dump"))) {
		return String();
	}
	if (!path.is_absolute_path()) {
		path = OS::get_singleton()->get_executable_path().get_base_dir().path_join(path);
	}
#ifdef _WIN32
	if (path.get_extension().is_empty()) {
		path += ".exe";
	}
#endif
	return FileAccess::file_exists(path) ? path : String();
}

Error BlaziumCrash::open_crash_window(const String &p_id) {
	if (status != STATUS_ACTIVE) {
		return ERR_UNAUTHORIZED;
	}
	const String path = _crash_window_path();
	if (path.is_empty()) {
		return ERR_FILE_NOT_FOUND;
	}
	PackedStringArray arguments;
	const auto add = [&](const char *p_name, const String &p_value) {
		if (!p_value.is_empty()) {
			arguments.push_back(p_name);
			arguments.push_back(p_value);
		}
	};
	add("--crash-dir", directory);
	add("--report-id", p_id);
	add("--endpoint", endpoint);
	add("--app-id", game_uid);
	add("--build-id", build_id);
	add("--contact-url", _setting("blazium/crash/contact_url"));
	add("--privacy-url", _setting("blazium/crash/privacy_policy_url"));
	add("--language", TranslationServer::get_singleton()->get_locale());
	return OS::get_singleton()->create_process(path, arguments) > 0 ? OK : ERR_CANT_FORK;
}

Error BlaziumCrash::discard_report(const String &p_id) {
	if (directory.is_empty() || !ReportFiles::is_valid_id(p_id)) {
		return ERR_INVALID_PARAMETER;
	}
	if (sending && job_id == p_id) {
		return ERR_BUSY;
	}
	if (!FileAccess::file_exists(directory.path_join(p_id + String(".dmp")))) {
		return ERR_FILE_NOT_FOUND;
	}
	ReportFiles::discard(directory, p_id);
	return OK;
}

void BlaziumCrash::clear_reports() {
	const Array rows = get_pending_reports();
	for (int i = 0; i < rows.size(); i++) {
		discard_report(Dictionary(rows[i])["id"]);
	}
}

// ---- Sending -----------------------------------------------------------------------------------

Error BlaziumCrash::send_report(const String &p_id) {
	if (status != STATUS_ACTIVE) {
		return ERR_UNAUTHORIZED;
	}
	if (sending) {
		if (job_id != p_id && !queue.has(p_id)) {
			queue.push_back(p_id);
		}
		return OK;
	}
	const Error error = _prepare_job(p_id);
	if (error != OK) {
		return error;
	}
	cancel.store(false);
	finished.store(false);
	thread.instantiate();
	if (thread->start(Callable(this, "_send_worker")) != OK) {
		thread.unref();
		return ERR_CANT_CREATE;
	}
	sending = true;
	return OK;
}

Error BlaziumCrash::send_pending() {
	if (status != STATUS_ACTIVE) {
		return ERR_UNAUTHORIZED;
	}
	const Array rows = get_pending_reports();
	for (int i = 0; i < rows.size(); i++) {
		const Dictionary row = rows[i];
		const String id = row["id"];
		if (String(row["kind"]) != "hang" && !queue.has(id) && !(sending && job_id == id)) {
			queue.push_back(id);
		}
	}
	if (queue.is_empty()) {
		return ERR_DOES_NOT_EXIST;
	}
	if (!sending) {
		_send_next();
	}
	return OK;
}

void BlaziumCrash::cancel_sending() {
	queue.clear();
	cancel.store(true);
}

// Everything that needs the engine happens here, on the main thread.
Error BlaziumCrash::_prepare_job(const String &p_id) {
	const Dictionary row = _find_report(p_id);
	if (row.is_empty()) {
		return ERR_FILE_NOT_FOUND;
	}
	const String base = directory.path_join(p_id);
	Dictionary report = row["report"];
	const String report_app = report.get("app_id", String());
	if (!report_app.is_empty() && report_app != game_uid) {
		return ERR_INVALID_DATA; // Another game with the same user folder.
	}
	const String report_build = report.get("build_id", String());
	UploadTask task;
	task.endpoint = endpoint;
	task.app_id = game_uid;
	task.build_id = report_build.is_empty() ? build_id : report_build;
	task.user_agent = "BlaziumGamesGodot/" BLAZIUM_GAMES_GODOT_VERSION;
	const bool include_dump = _setting("blazium/crash/include_dump");
	if (include_dump) {
		task.dump = FileAccess::get_file_as_bytes(base + String(".dmp"));
		if (task.dump.is_empty()) {
			return ERR_FILE_CANT_READ;
		}
	}
	if (bool(_setting("blazium/crash/include_log"))) {
		task.log = CleanText::log(ReportFiles::read_tail(base + String(".log"), CLAMP(int(_setting("blazium/crash/log_kb")), 1, 1024) * 1024));
	}
	if (usage_allowed) {
		const Dictionary player = ReportFiles::read_json(base + String(".player"));
		for (const char *key : { "install_id", "play_session_id" }) {
			if (player.has(key)) {
				report[key] = player[key];
			}
		}
	}
	Dictionary details = report.get("metadata", Dictionary());
	Dictionary saved = details.get("context", Dictionary());
	for (const char *key : { "breadcrumbs", "tags" }) {
		if (saved.has(key)) {
			saved[key] = CleanText::value(saved[key]);
		}
	}
	report.erase("dump_path");
	report.erase("endpoint");
	report["id"] = p_id;
	report["app_id"] = game_uid;
	report["build_id"] = task.build_id;
	report["report_format"] = 1;
	report["reads_upload_refusals"] = true;
	report["has_dump"] = include_dump;
	report["has_log"] = !task.log.is_empty();
	report["sent_at"] = Time::get_singleton()->get_datetime_string_from_system(true) + String("Z");
	task.report = JSON::stringify(report).to_utf8_buffer();
	job = task;
	job_id = p_id;
	return OK;
}

void BlaziumCrash::_send_worker() {
	job_result = upload_report(job, cancel);
	finished.store(true);
}

void BlaziumCrash::_finish_sending() {
	thread->wait_to_finish();
	thread.unref();
	sending = false;
	job = UploadTask();
	const UploadResult result = job_result;
	const String id = job_id;
	if (!crashes_allowed) {
		ReportFiles::discard_all(directory);
		return;
	}
	if (result.error == OK) {
		ReportFiles::discard(directory, id);
		UtilityFunctions::print("Crash report ", id, " was sent.");
		emit_signal("report_sent", id, result.support_code);
	} else if (result.error != ERR_SKIP) {
		const bool refused = result.is_refused();
		ReportFiles::set_state(directory, id, refused ? "refused" : "failed", result.message);
		UtilityFunctions::print("Crash report ", id, refused ? " was refused (" : " was not sent (", result.message, refused ? "). It is not sent again by itself." : "). It is kept for the next try.");
		if (!refused) {
			queue.clear(); // The others would fail as well.
		}
		emit_signal("report_failed", id, result.message, result.code);
	}
	if (!sending) {
		_send_next();
	}
}

void BlaziumCrash::_send_next() {
	while (!queue.is_empty()) {
		const String id = queue[0];
		queue.remove_at(0);
		if (send_report(id) == OK) {
			return;
		}
	}
}

// ---- Test --------------------------------------------------------------------------------------

#if defined(_MSC_VER)
#define NO_INLINE __declspec(noinline)
#else
#define NO_INLINE __attribute__((noinline))
#endif

static NO_INLINE void blazium_test_crash() {
	// The pointer itself is volatile too, or the compiler sees the mistake and leaves the call out.
	volatile int *volatile nothing = nullptr;
	*nothing = 0xDEAD;
}

void BlaziumCrash::induce_crash(CrashKind p_kind) {
	switch (p_kind) {
		case CRASH_MAIN_THREAD:
			blazium_test_crash();
			break;
		case CRASH_OTHER_THREAD:
			std::thread(blazium_test_crash).join();
			break;
		case CRASH_ENGINE_ABORT: {
#ifdef _WIN32
			const HMODULE runtime = GetModuleHandleW(L"msvcrt.dll");
			const FARPROC function = runtime ? GetProcAddress(runtime, "abort") : nullptr;
			if (function) {
				function();
			}
#endif
			std::abort();
		}
		case CRASH_ABORT:
			std::abort();
	}
}

// ---- Binding -----------------------------------------------------------------------------------

void BlaziumCrash::_bind_methods() {
	ClassDB::bind_method(D_METHOD("_attach"), &BlaziumCrash::_attach);
	ClassDB::bind_method(D_METHOD("_process_frame"), &BlaziumCrash::_process_frame);
	ClassDB::bind_method(D_METHOD("_detach"), &BlaziumCrash::_detach);
	ClassDB::bind_method(D_METHOD("_send_worker"), &BlaziumCrash::_send_worker);
	ClassDB::bind_method(D_METHOD("get_status"), &BlaziumCrash::get_status);
	ClassDB::bind_method(D_METHOD("is_active"), &BlaziumCrash::is_active);
	ClassDB::bind_method(D_METHOD("configure", "game_uid", "build_id"), &BlaziumCrash::configure, DEFVAL(String()));
	ClassDB::bind_method(D_METHOD("get_game_uid"), &BlaziumCrash::get_game_uid);
	ClassDB::bind_method(D_METHOD("get_build_id"), &BlaziumCrash::get_build_id);
	ClassDB::bind_method(D_METHOD("has_consent"), &BlaziumCrash::has_consent);
	ClassDB::bind_method(D_METHOD("set_consent", "accepted"), &BlaziumCrash::set_consent);
	ClassDB::bind_method(D_METHOD("reload_consent"), &BlaziumCrash::reload_consent);
	ClassDB::bind_method(D_METHOD("get_pending_reports"), &BlaziumCrash::get_pending_reports);
	ClassDB::bind_method(D_METHOD("get_freeze_reports"), &BlaziumCrash::get_freeze_reports);
	ClassDB::bind_method(D_METHOD("send_report", "id"), &BlaziumCrash::send_report);
	ClassDB::bind_method(D_METHOD("send_pending"), &BlaziumCrash::send_pending);
	ClassDB::bind_method(D_METHOD("is_sending"), &BlaziumCrash::is_sending);
	ClassDB::bind_method(D_METHOD("cancel_sending"), &BlaziumCrash::cancel_sending);
	ClassDB::bind_method(D_METHOD("discard_report", "id"), &BlaziumCrash::discard_report);
	ClassDB::bind_method(D_METHOD("clear_reports"), &BlaziumCrash::clear_reports);
	ClassDB::bind_method(D_METHOD("open_crash_window", "id"), &BlaziumCrash::open_crash_window);
	ClassDB::bind_method(D_METHOD("add_breadcrumb", "message"), &BlaziumCrash::add_breadcrumb);
	ClassDB::bind_method(D_METHOD("set_tag", "name", "value"), &BlaziumCrash::set_tag);
	ClassDB::bind_method(D_METHOD("set_player_ids", "install_id", "play_session_id"), &BlaziumCrash::set_player_ids);
	ClassDB::bind_method(D_METHOD("set_run_file", "path"), &BlaziumCrash::set_run_file);
	ClassDB::bind_method(D_METHOD("induce_crash", "kind"), &BlaziumCrash::induce_crash, DEFVAL(CRASH_MAIN_THREAD));

	ADD_SIGNAL(MethodInfo("report_sent", PropertyInfo(Variant::STRING, "id"), PropertyInfo(Variant::STRING, "support_code")));
	ADD_SIGNAL(MethodInfo("report_failed", PropertyInfo(Variant::STRING, "id"), PropertyInfo(Variant::STRING, "message"), PropertyInfo(Variant::INT, "code")));
	ADD_SIGNAL(MethodInfo("freeze_report_ready", PropertyInfo(Variant::STRING, "id")));

	BIND_ENUM_CONSTANT(STATUS_OFF);
	BIND_ENUM_CONSTANT(STATUS_EDITOR);
	BIND_ENUM_CONSTANT(STATUS_NOT_SET_UP);
	BIND_ENUM_CONSTANT(STATUS_NO_CONSENT);
	BIND_ENUM_CONSTANT(STATUS_ENGINE);
	BIND_ENUM_CONSTANT(STATUS_ACTIVE);
	BIND_ENUM_CONSTANT(SEND_AT_NEXT_START);
	BIND_ENUM_CONSTANT(SEND_WITH_CRASH_WINDOW);
	BIND_ENUM_CONSTANT(SEND_WHEN_ASKED);
	BIND_ENUM_CONSTANT(CRASH_MAIN_THREAD);
	BIND_ENUM_CONSTANT(CRASH_OTHER_THREAD);
	BIND_ENUM_CONSTANT(CRASH_ABORT);
	BIND_ENUM_CONSTANT(CRASH_ENGINE_ABORT);
}
