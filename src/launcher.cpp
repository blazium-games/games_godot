#include "launcher.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/scene_tree.hpp>

#include <cstdint>
#include <cstring>

#if defined(_WIN32)
#include <windows.h>
#elif defined(__linux__)
#include <dlfcn.h>
#endif

using namespace godot;

// The names and types of blazium_api_flat.h in https://github.com/blazium-games/games_sdk.
#define REQUIRED_FUNCTIONS(F) \
	F(int, BlaziumAPI_InitFlat, (char *)) \
	F(void, BlaziumAPI_Shutdown, ()) \
	F(void, BlaziumAPI_RunCallbacks, ()) \
	F(int, BlaziumAPI_IBlaziumUser_BLoggedOn, ()) \
	F(const char *, BlaziumAPI_IBlaziumUser_GetUserUid, ()) \
	F(const char *, BlaziumAPI_IBlaziumUser_GetUsername, ()) \
	F(const char *, BlaziumAPI_IBlaziumUser_GetDisplayName, ()) \
	F(const char *, BlaziumAPI_IBlaziumUser_GetAvatarUrl, ()) \
	F(const char *, BlaziumAPI_IBlaziumUser_GetGameUid, ()) \
	F(const char *, BlaziumAPI_RequestToken, (const char *)) \
	F(void, BlaziumAPI_ForgetTokens, ()) \
	F(int, BlaziumGameServer_InitFlat, (uint16_t, const char *, char *)) \
	F(void, BlaziumGameServer_Shutdown, ()) \
	F(void, BlaziumGameServer_RunCallbacks, ()) \
	F(int, BlaziumGameServer_LogOn, ()) \
	F(void, BlaziumGameServer_LogOff, ()) \
	F(int, BlaziumGameServer_BLoggedOn, ()) \
	F(const char *, BlaziumGameServer_GetServerId, ())

// A library of an older SDK can miss one of these. Then the call answers with an error.
#define OPTIONAL_FUNCTIONS(F) \
	F(void, BlaziumAPI_SetConnectionCallback, (void (*)(int))) \
	F(void, BlaziumAPI_SetUserChangedCallback, (void (*)(int))) \
	F(const char *, BlaziumAPI_StartLogin, ()) \
	F(const char *, BlaziumAPI_LoginState, ()) \
	F(const char *, BlaziumAPI_CancelLogin, ()) \
	F(const char *, BlaziumAPI_Logout, ()) \
	F(const char *, BlaziumAPI_Ownership, (const char *, const char *)) \
	F(const char *, BlaziumAPI_Progress, ()) \
	F(const char *, BlaziumAPI_UnlockAchievement, (const char *)) \
	F(const char *, BlaziumAPI_SetStat, (const char *, int64_t)) \
	F(const char *, BlaziumAPI_SetPresence, (const char *)) \
	F(const char *, BlaziumAPI_PatchNotices, ()) \
	F(const char *, BlaziumGameServer_VerifyPlayer, (const char *, const char *)) \
	F(const char *, BlaziumAPI_ServerProgressRead, (const char *, const char *)) \
	F(const char *, BlaziumGameServer_UnlockAchievement, (const char *, const char *, const char *)) \
	F(const char *, BlaziumGameServer_SetStat, (const char *, const char *, const char *, int64_t))

#ifdef _WIN32
#define CALLTYPE __cdecl
#else
#define CALLTYPE
#endif

struct Library {
	bool loaded = false;
#define DECLARE(m_result, m_name, m_arguments) m_result(CALLTYPE *m_name) m_arguments = nullptr;
	REQUIRED_FUNCTIONS(DECLARE)
	OPTIONAL_FUNCTIONS(DECLARE)
#undef DECLARE
};
static Library api;

BlaziumLauncher *BlaziumLauncher::singleton = nullptr;

#if defined(_WIN32)
static const char *const LIBRARY_NAME = "blazium_api64.dll";
static const char *const LIBRARY_FOLDER = "res://addons/blazium_games_native/bin/windows";
static void *_open(const String &p_path) {
	// The full path, so that no other folder can put its own library in the way.
	const Char16String path = p_path.replace("/", "\\").utf16();
	return LoadLibraryExW(reinterpret_cast<const wchar_t *>(path.get_data()), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
}
static void *_symbol(void *p_library, const char *p_name) {
	return reinterpret_cast<void *>(GetProcAddress(static_cast<HMODULE>(p_library), p_name));
}
static void _close(void *p_library) {
	FreeLibrary(static_cast<HMODULE>(p_library));
}
#elif defined(__linux__)
static const char *const LIBRARY_NAME = "libblazium_api.so";
static const char *const LIBRARY_FOLDER = "res://addons/blazium_games_native/bin/linux";
static void *_open(const String &p_path) {
	return dlopen(p_path.utf8().get_data(), RTLD_NOW | RTLD_LOCAL);
}
static void *_symbol(void *p_library, const char *p_name) {
	return dlsym(p_library, p_name);
}
static void _close(void *p_library) {
	dlclose(p_library);
}
#endif

static void _load() {
#if (defined(_WIN32) && defined(_M_X64)) || (defined(__linux__) && defined(__x86_64__))
	const String candidates[] = {
		OS::get_singleton()->get_executable_path().get_base_dir().path_join(LIBRARY_NAME),
		ProjectSettings::get_singleton()->globalize_path(String(LIBRARY_FOLDER).path_join(LIBRARY_NAME)),
	};
	for (const String &path : candidates) {
		if (!path.is_absolute_path() || path.begins_with("res://") || !FileAccess::file_exists(path)) {
			continue;
		}
		void *library = _open(path);
		if (!library) {
			continue;
		}
		bool complete = true;
#define LOAD(m_result, m_name, m_arguments) api.m_name = reinterpret_cast<decltype(api.m_name)>(_symbol(library, #m_name));
#define CHECK(m_result, m_name, m_arguments) complete = complete && api.m_name;
		REQUIRED_FUNCTIONS(LOAD)
		OPTIONAL_FUNCTIONS(LOAD)
		REQUIRED_FUNCTIONS(CHECK)
#undef LOAD
#undef CHECK
		if (complete) {
			// It stays loaded until the game ends, because it can have threads of its own.
			api.loaded = true;
			return;
		}
		api = Library();
		_close(library);
	}
#endif
}

static Dictionary _error(const String &p_code, const String &p_message) {
	Dictionary answer;
	answer["ok"] = false;
	answer["code"] = p_code;
	answer["error"] = p_message;
	return answer;
}

static Dictionary _answer(const char *p_json) {
	Ref<JSON> json;
	json.instantiate();
	if (p_json && json->parse(String::utf8(p_json)) == OK && json->get_data().get_type() == Variant::DICTIONARY) {
		return json->get_data();
	}
	return _error("no_answer", "The Blazium library gave no answer.");
}

#define UTF8(m_text) (m_text).utf8().get_data()
#define CALL(m_mode, m_function, ...) \
	if (mode != m_mode) { \
		return _error("not_started", m_mode == MODE_SERVER ? "Call init_server() first." : "Call init() first."); \
	} \
	if (!api.m_function) { \
		return _error("library_too_old", "This Blazium library does not have the call. Use a newer one."); \
	} \
	return _answer(api.m_function(__VA_ARGS__))

BlaziumLauncher::BlaziumLauncher() {
	singleton = this;
}

BlaziumLauncher::~BlaziumLauncher() {
	shutdown();
	singleton = nullptr;
}

bool BlaziumLauncher::is_available() {
	if (!searched) {
		searched = true;
		_load();
	}
	return api.loaded;
}

Dictionary BlaziumLauncher::_started(int p_result, const char *p_message, Mode p_mode) {
	static const char *const CODES[] = { "ok", "failed", "no_host", "version_mismatch", "no_config", "invalid_config", "not_logged_on", "unknown_game", "not_owned" };
	if (p_result != 0) {
		return _error(p_result > 0 && p_result < 9 ? CODES[p_result] : CODES[1], String::utf8(p_message));
	}
	mode = p_mode;
	if (api.BlaziumAPI_SetConnectionCallback) {
		api.BlaziumAPI_SetConnectionCallback(_on_connection);
	}
	if (api.BlaziumAPI_SetUserChangedCallback) {
		api.BlaziumAPI_SetUserChangedCallback(_on_user);
	}
	_follow_frames(true);
	Dictionary answer;
	answer["ok"] = true;
	return answer;
}

Dictionary BlaziumLauncher::init() {
	if (!is_available()) {
		return _error("no_library", "The Blazium library is not beside the game, or this system has none.");
	}
	if (mode == MODE_SERVER) {
		return _error("server_mode", "This process is a dedicated server.");
	}
	char message[1024] = {};
	const int result = mode == MODE_CLIENT ? 0 : api.BlaziumAPI_InitFlat(message);
	message[sizeof(message) - 1] = 0;
	return _started(result, message, MODE_CLIENT);
}

Dictionary BlaziumLauncher::init_server(int p_game_port, const String &p_version) {
	if (!is_available()) {
		return _error("no_library", "The Blazium library is not beside the game, or this system has none.");
	}
	if (mode == MODE_CLIENT) {
		return _error("client_mode", "This process is a player's game.");
	}
	if (p_game_port < 0 || p_game_port > 65535) {
		return _error("bad_port", "The port is a number from 0 to 65535.");
	}
	char message[1024] = {};
	const int result = mode == MODE_SERVER ? 0 : api.BlaziumGameServer_InitFlat(uint16_t(p_game_port), UTF8(p_version), message);
	message[sizeof(message) - 1] = 0;
	return _started(result, message, MODE_SERVER);
}

void BlaziumLauncher::shutdown() {
	if (mode == MODE_NONE) {
		return;
	}
	_follow_frames(false);
	if (api.BlaziumAPI_SetConnectionCallback) {
		api.BlaziumAPI_SetConnectionCallback(nullptr);
	}
	if (api.BlaziumAPI_SetUserChangedCallback) {
		api.BlaziumAPI_SetUserChangedCallback(nullptr);
	}
	if (mode == MODE_CLIENT) {
		api.BlaziumAPI_Shutdown();
	} else {
		api.BlaziumGameServer_Shutdown();
	}
	mode = MODE_NONE;
}

void BlaziumLauncher::_follow_frames(bool p_enabled) {
	SceneTree *tree = Object::cast_to<SceneTree>(Engine::get_singleton()->get_main_loop());
	const Callable callback = callable_mp(this, &BlaziumLauncher::_process_frame);
	if (tree && tree->is_connected("process_frame", callback) != p_enabled) {
		if (p_enabled) {
			tree->connect("process_frame", callback);
		} else {
			tree->disconnect("process_frame", callback);
		}
	}
}

void BlaziumLauncher::_process_frame() {
	if (mode == MODE_CLIENT) {
		api.BlaziumAPI_RunCallbacks();
	} else if (mode == MODE_SERVER) {
		api.BlaziumGameServer_RunCallbacks();
	}
}

// The library can call these from its own thread.
void BlaziumLauncher::_on_connection(int p_connected) {
	if (singleton) {
		singleton->call_deferred("emit_signal", "connection_changed", p_connected != 0);
	}
}

void BlaziumLauncher::_on_user(int p_logged_on) {
	if (singleton) {
		singleton->call_deferred("emit_signal", "user_changed", p_logged_on != 0);
	}
}

bool BlaziumLauncher::is_logged_on() const {
	if (mode == MODE_SERVER) {
		return api.BlaziumGameServer_BLoggedOn() != 0;
	}
	return mode == MODE_CLIENT && api.BlaziumAPI_IBlaziumUser_BLoggedOn() != 0;
}

#define USER_TEXT(m_function) \
	const char *text = mode == MODE_CLIENT ? api.m_function() : nullptr; \
	return text ? String::utf8(text) : String()

String BlaziumLauncher::get_user_uid() const {
	USER_TEXT(BlaziumAPI_IBlaziumUser_GetUserUid);
}

String BlaziumLauncher::get_username() const {
	USER_TEXT(BlaziumAPI_IBlaziumUser_GetUsername);
}

String BlaziumLauncher::get_display_name() const {
	USER_TEXT(BlaziumAPI_IBlaziumUser_GetDisplayName);
}

String BlaziumLauncher::get_avatar_url() const {
	USER_TEXT(BlaziumAPI_IBlaziumUser_GetAvatarUrl);
}

String BlaziumLauncher::get_game_uid() const {
	USER_TEXT(BlaziumAPI_IBlaziumUser_GetGameUid);
}

Dictionary BlaziumLauncher::request_token(const String &p_audience) {
	CALL(MODE_CLIENT, BlaziumAPI_RequestToken, UTF8(p_audience));
}

void BlaziumLauncher::forget_tokens() {
	if (mode == MODE_CLIENT) {
		api.BlaziumAPI_ForgetTokens();
	}
}

Dictionary BlaziumLauncher::start_login() {
	CALL(MODE_CLIENT, BlaziumAPI_StartLogin);
}

Dictionary BlaziumLauncher::get_login_state() {
	CALL(MODE_CLIENT, BlaziumAPI_LoginState);
}

Dictionary BlaziumLauncher::cancel_login() {
	CALL(MODE_CLIENT, BlaziumAPI_CancelLogin);
}

Dictionary BlaziumLauncher::logout() {
	CALL(MODE_CLIENT, BlaziumAPI_Logout);
}

Dictionary BlaziumLauncher::get_ownership(const String &p_edition, const String &p_listing_uid) {
	CALL(MODE_CLIENT, BlaziumAPI_Ownership, UTF8(p_edition), UTF8(p_listing_uid));
}

Dictionary BlaziumLauncher::get_progress() {
	CALL(MODE_CLIENT, BlaziumAPI_Progress);
}

Dictionary BlaziumLauncher::unlock_achievement(const String &p_slug) {
	CALL(MODE_CLIENT, BlaziumAPI_UnlockAchievement, UTF8(p_slug));
}

Dictionary BlaziumLauncher::set_stat(const String &p_slug, int64_t p_value) {
	CALL(MODE_CLIENT, BlaziumAPI_SetStat, UTF8(p_slug), p_value);
}

Dictionary BlaziumLauncher::set_presence(const String &p_status) {
	CALL(MODE_CLIENT, BlaziumAPI_SetPresence, UTF8(p_status));
}

Dictionary BlaziumLauncher::get_patch_notices() {
	CALL(MODE_CLIENT, BlaziumAPI_PatchNotices);
}

bool BlaziumLauncher::server_log_on() {
	return mode == MODE_SERVER && api.BlaziumGameServer_LogOn() != 0;
}

void BlaziumLauncher::server_log_off() {
	if (mode == MODE_SERVER) {
		api.BlaziumGameServer_LogOff();
	}
}

String BlaziumLauncher::get_server_id() const {
	const char *text = mode == MODE_SERVER ? api.BlaziumGameServer_GetServerId() : nullptr;
	return text ? String::utf8(text) : String();
}

Dictionary BlaziumLauncher::server_verify_player(const String &p_server_key, const String &p_token) {
	CALL(MODE_SERVER, BlaziumGameServer_VerifyPlayer, UTF8(p_server_key), UTF8(p_token));
}

Dictionary BlaziumLauncher::server_get_progress(const String &p_server_key, const String &p_user_uid) {
	CALL(MODE_SERVER, BlaziumAPI_ServerProgressRead, UTF8(p_server_key), UTF8(p_user_uid));
}

Dictionary BlaziumLauncher::server_unlock_achievement(const String &p_server_key, const String &p_user_uid, const String &p_slug) {
	CALL(MODE_SERVER, BlaziumGameServer_UnlockAchievement, UTF8(p_server_key), UTF8(p_user_uid), UTF8(p_slug));
}

Dictionary BlaziumLauncher::server_set_stat(const String &p_server_key, const String &p_user_uid, const String &p_slug, int64_t p_value) {
	CALL(MODE_SERVER, BlaziumGameServer_SetStat, UTF8(p_server_key), UTF8(p_user_uid), UTF8(p_slug), p_value);
}

void BlaziumLauncher::_bind_methods() {
	ClassDB::bind_method(D_METHOD("is_available"), &BlaziumLauncher::is_available);
	ClassDB::bind_method(D_METHOD("is_running"), &BlaziumLauncher::is_running);
	ClassDB::bind_method(D_METHOD("init"), &BlaziumLauncher::init);
	ClassDB::bind_method(D_METHOD("init_server", "game_port", "version"), &BlaziumLauncher::init_server);
	ClassDB::bind_method(D_METHOD("shutdown"), &BlaziumLauncher::shutdown);
	ClassDB::bind_method(D_METHOD("is_logged_on"), &BlaziumLauncher::is_logged_on);
	ClassDB::bind_method(D_METHOD("get_user_uid"), &BlaziumLauncher::get_user_uid);
	ClassDB::bind_method(D_METHOD("get_username"), &BlaziumLauncher::get_username);
	ClassDB::bind_method(D_METHOD("get_display_name"), &BlaziumLauncher::get_display_name);
	ClassDB::bind_method(D_METHOD("get_avatar_url"), &BlaziumLauncher::get_avatar_url);
	ClassDB::bind_method(D_METHOD("get_game_uid"), &BlaziumLauncher::get_game_uid);
	ClassDB::bind_method(D_METHOD("request_token", "audience"), &BlaziumLauncher::request_token);
	ClassDB::bind_method(D_METHOD("forget_tokens"), &BlaziumLauncher::forget_tokens);
	ClassDB::bind_method(D_METHOD("start_login"), &BlaziumLauncher::start_login);
	ClassDB::bind_method(D_METHOD("get_login_state"), &BlaziumLauncher::get_login_state);
	ClassDB::bind_method(D_METHOD("cancel_login"), &BlaziumLauncher::cancel_login);
	ClassDB::bind_method(D_METHOD("logout"), &BlaziumLauncher::logout);
	ClassDB::bind_method(D_METHOD("get_ownership", "edition", "listing_uid"), &BlaziumLauncher::get_ownership, DEFVAL(String()), DEFVAL(String()));
	ClassDB::bind_method(D_METHOD("get_progress"), &BlaziumLauncher::get_progress);
	ClassDB::bind_method(D_METHOD("unlock_achievement", "slug"), &BlaziumLauncher::unlock_achievement);
	ClassDB::bind_method(D_METHOD("set_stat", "slug", "value"), &BlaziumLauncher::set_stat);
	ClassDB::bind_method(D_METHOD("set_presence", "status"), &BlaziumLauncher::set_presence);
	ClassDB::bind_method(D_METHOD("get_patch_notices"), &BlaziumLauncher::get_patch_notices);
	ClassDB::bind_method(D_METHOD("server_log_on"), &BlaziumLauncher::server_log_on);
	ClassDB::bind_method(D_METHOD("server_log_off"), &BlaziumLauncher::server_log_off);
	ClassDB::bind_method(D_METHOD("get_server_id"), &BlaziumLauncher::get_server_id);
	ClassDB::bind_method(D_METHOD("server_verify_player", "server_key", "token"), &BlaziumLauncher::server_verify_player);
	ClassDB::bind_method(D_METHOD("server_get_progress", "server_key", "user_uid"), &BlaziumLauncher::server_get_progress);
	ClassDB::bind_method(D_METHOD("server_unlock_achievement", "server_key", "user_uid", "slug"), &BlaziumLauncher::server_unlock_achievement);
	ClassDB::bind_method(D_METHOD("server_set_stat", "server_key", "user_uid", "slug", "value"), &BlaziumLauncher::server_set_stat);

	ADD_SIGNAL(MethodInfo("connection_changed", PropertyInfo(Variant::BOOL, "connected")));
	ADD_SIGNAL(MethodInfo("user_changed", PropertyInfo(Variant::BOOL, "logged_on")));
}
