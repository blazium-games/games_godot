#include "launcher.h"

#include "crash.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/time.hpp>

#include <cstdint>
#include <cstring>

#if defined(_WIN32)
#include <windows.h>
#elif defined(__linux__)
#include <dlfcn.h>
#endif

using namespace godot;

// The struct of blazium_ownership.h.
struct BlaziumOwnership {
	int owned;
	int owns_edition;
	int listing_owned;
	int64_t exp;
	char user[128];
	char game[128];
	char sku[128];
	char edition[128];
	char listing[128];
};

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
	F(const char *, BlaziumAPI_CreateLobby, (const char *)) \
	F(const char *, BlaziumAPI_JoinLobby, (const char *)) \
	F(const char *, BlaziumAPI_LobbyStatus, (const char *)) \
	F(const char *, BlaziumAPI_LobbySeat, ()) \
	F(const char *, BlaziumAPI_LeaveLobby, ()) \
	F(const char *, BlaziumAPI_FetchIce, (const char *)) \
	F(const char *, BlaziumAPI_RestoreSession, (const char *)) \
	F(const char *, BlaziumAPI_SignInWithSteamTicket, (const char *)) \
	F(const char *, BlaziumAPI_ReportInGameBug, (const char *, const char *, const char *, const char *, const char *, const char *, const char *)) \
	F(const char *, BlaziumAPI_SaveBugReport, (const char *, const char *, const char *, const char *, const char *, const char *, const char *)) \
	F(const char *, BlaziumAPI_SavedBugReports, ()) \
	F(const char *, BlaziumAPI_ClearSavedBugReports, ()) \
	F(const char *, BlaziumAPI_BugNotices, ()) \
	F(const char *, BlaziumAPI_AckBugNotices, (const char *)) \
	F(const char *, BlaziumAPI_AckPatchNotices, (const char *)) \
	F(const char *, BlaziumAPI_RecordEvent, (const char *)) \
	F(const char *, BlaziumAPI_RecordStandardEvents, (const char *, const char *)) \
	F(const char *, BlaziumAPI_TransferItem, (const char *, int64_t, int64_t, const char *, const char *)) \
	F(const char *, BlaziumAPI_SocketItem, (const char *, const char *, int64_t, const char *)) \
	F(const char *, BlaziumAPI_UnsocketItem, (const char *, const char *)) \
	F(const char *, BlaziumAPI_SetItemStats, (const char *, const char *, const char *)) \
	F(const char *, BlaziumAPI_UseItem, (const char *, const char *)) \
	F(const char *, BlaziumAPI_TrackEvent, (const char *, const char *)) \
	F(const char *, BlaziumAPI_LevelStart, (const char *, const char *)) \
	F(const char *, BlaziumAPI_LevelComplete, (const char *, const char *)) \
	F(const char *, BlaziumAPI_LevelFail, (const char *, const char *)) \
	F(const char *, BlaziumAPI_CurrencyEarned, (const char *, double, const char *)) \
	F(const char *, BlaziumAPI_CurrencySpent, (const char *, double, const char *)) \
	F(const char *, BlaziumAPI_ItemAcquired, (const char *, const char *)) \
	F(const char *, BlaziumAPI_ItemUsed, (const char *, const char *)) \
	F(const char *, BlaziumAPI_Purchase, (const char *, int64_t, const char *, const char *)) \
	F(const char *, BlaziumAPI_AdEvent, (const char *, const char *, const char *)) \
	F(const char *, BlaziumAPI_ErrorEvent, (const char *, const char *, const char *)) \
	F(const char *, BlaziumAPI_Screen, (const char *, const char *)) \
	F(const char *, BlaziumAPI_SetGlobalFields, (const char *)) \
	F(const char *, BlaziumAPI_SetPlayerGroup, (const char *, const char *)) \
	F(const char *, BlaziumAPI_StartSession, ()) \
	F(const char *, BlaziumAPI_EndSession, ()) \
	F(const char *, BlaziumAPI_SetConsent, (const char *)) \
	F(const char *, BlaziumAPI_SetConsentForText, (const char *, int32_t)) \
	F(const char *, BlaziumAPI_FlushEvents, ()) \
	F(const char *, BlaziumAPI_ResetInstallId, ()) \
	F(const char *, BlaziumAPI_DeleteMyData, ()) \
	F(const char *, BlaziumAPI_FetchRemoteConfig, ()) \
	F(const char *, BlaziumAPI_RemoteConfig, ()) \
	F(const char *, BlaziumAPI_SetScene, (const char *)) \
	F(const char *, BlaziumGameServer_RecordEvent, (const char *, const char *, const char *)) \
	F(const char *, BlaziumAPI_ExportSession, ()) \
	F(const char *, BlaziumAPI_GetSteamId, ()) \
	F(const char *, BlaziumAPI_GetSteamExpires, ()) \
	F(const char *, BlaziumAPI_SetUserDir, (const char *)) \
	F(const char *, BlaziumAPI_HoldSavedBugReports, (int32_t)) \
	F(int, blazium_ownership_verify, (const char *, const char *, const char *, const char *, int64_t, BlaziumOwnership *)) \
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
#define JSON_TEXT(m_value) UTF8(JSON::stringify(m_value))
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
	if (mode == MODE_NONE && api.BlaziumAPI_HoldSavedBugReports) {
		// Before the start, because the library sends waiting reports there. It remembers the last value, so it needs the 0 too.
		api.BlaziumAPI_HoldSavedBugReports(is_restricted_session() ? 1 : 0);
	}
	char message[1024] = {};
	const int result = mode == MODE_CLIENT ? 0 : api.BlaziumAPI_InitFlat(message);
	message[sizeof(message) - 1] = 0;
	if (result == 0 && api.BlaziumAPI_SetUserDir) {
		// The launcher takes the picture of a bug report only from this folder.
		api.BlaziumAPI_SetUserDir(UTF8(OS::get_singleton()->get_user_data_dir()));
	}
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
	const Callable callback = Callable(this, "_process_frame");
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

Dictionary BlaziumLauncher::create_lobby(const String &p_lobby_type) {
	CALL(MODE_CLIENT, BlaziumAPI_CreateLobby, UTF8(p_lobby_type));
}

Dictionary BlaziumLauncher::join_lobby(const String &p_lobby_id) {
	CALL(MODE_CLIENT, BlaziumAPI_JoinLobby, UTF8(p_lobby_id));
}

Dictionary BlaziumLauncher::get_lobby_status(const String &p_lobby_id) {
	CALL(MODE_CLIENT, BlaziumAPI_LobbyStatus, UTF8(p_lobby_id));
}

Dictionary BlaziumLauncher::get_lobby_seat() {
	CALL(MODE_CLIENT, BlaziumAPI_LobbySeat);
}

Dictionary BlaziumLauncher::leave_lobby() {
	CALL(MODE_CLIENT, BlaziumAPI_LeaveLobby);
}

Dictionary BlaziumLauncher::fetch_ice(const String &p_session_id) {
	CALL(MODE_CLIENT, BlaziumAPI_FetchIce, UTF8(p_session_id));
}

Dictionary BlaziumLauncher::restore_session(const String &p_token) {
	CALL(MODE_CLIENT, BlaziumAPI_RestoreSession, UTF8(p_token));
}

Dictionary BlaziumLauncher::sign_in_with_steam_ticket(const String &p_ticket) {
	CALL(MODE_CLIENT, BlaziumAPI_SignInWithSteamTicket, UTF8(p_ticket));
}

Dictionary BlaziumLauncher::report_bug(const String &p_message, const String &p_client_version, const String &p_os_name, const String &p_arch, const String &p_log_text, const String &p_build_id, const String &p_screenshot_path) {
	CALL(MODE_CLIENT, BlaziumAPI_ReportInGameBug, UTF8(p_message), UTF8(p_client_version), UTF8(p_os_name), UTF8(p_arch), UTF8(p_log_text), UTF8(p_build_id), UTF8(p_screenshot_path));
}

Dictionary BlaziumLauncher::save_bug_report(const String &p_message, const String &p_client_version, const String &p_os_name, const String &p_arch, const String &p_log_text, const String &p_build_id, const String &p_screenshot_path) {
	if (mode == MODE_CLIENT && is_restricted_session()) {
		return _error("restricted", "A session of a school or a child keeps no bug reports.");
	}
	CALL(MODE_CLIENT, BlaziumAPI_SaveBugReport, UTF8(p_message), UTF8(p_client_version), UTF8(p_os_name), UTF8(p_arch), UTF8(p_log_text), UTF8(p_build_id), UTF8(p_screenshot_path));
}

Dictionary BlaziumLauncher::get_saved_bug_reports() {
	CALL(MODE_CLIENT, BlaziumAPI_SavedBugReports);
}

Dictionary BlaziumLauncher::clear_saved_bug_reports() {
	CALL(MODE_CLIENT, BlaziumAPI_ClearSavedBugReports);
}

Dictionary BlaziumLauncher::get_bug_notices() {
	CALL(MODE_CLIENT, BlaziumAPI_BugNotices);
}

Dictionary BlaziumLauncher::ack_bug_notices(const Array &p_uids) {
	CALL(MODE_CLIENT, BlaziumAPI_AckBugNotices, JSON_TEXT(p_uids));
}

Dictionary BlaziumLauncher::ack_patch_notices(const Array &p_uids) {
	CALL(MODE_CLIENT, BlaziumAPI_AckPatchNotices, JSON_TEXT(p_uids));
}

Dictionary BlaziumLauncher::record_event(const String &p_event_name) {
	CALL(MODE_CLIENT, BlaziumAPI_RecordEvent, UTF8(p_event_name));
}

Dictionary BlaziumLauncher::record_standard_events(const String &p_build_id, const String &p_device_uid) {
	CALL(MODE_CLIENT, BlaziumAPI_RecordStandardEvents, UTF8(p_build_id), UTF8(p_device_uid));
}

Dictionary BlaziumLauncher::transfer_item(const Array &p_item_ids, int64_t p_itemdef_id, int64_t p_count, const String &p_direction, const String &p_request_id) {
	CALL(MODE_CLIENT, BlaziumAPI_TransferItem, JSON_TEXT(p_item_ids), p_itemdef_id, p_count, UTF8(p_direction), UTF8(p_request_id));
}

Dictionary BlaziumLauncher::socket_item(const String &p_parent_id, const String &p_child_id, int64_t p_index, const String &p_request_id) {
	CALL(MODE_CLIENT, BlaziumAPI_SocketItem, UTF8(p_parent_id), UTF8(p_child_id), p_index, UTF8(p_request_id));
}

Dictionary BlaziumLauncher::unsocket_item(const String &p_child_id, const String &p_request_id) {
	CALL(MODE_CLIENT, BlaziumAPI_UnsocketItem, UTF8(p_child_id), UTF8(p_request_id));
}

Dictionary BlaziumLauncher::set_item_stats(const String &p_item_id, const Dictionary &p_stats, const String &p_request_id) {
	CALL(MODE_CLIENT, BlaziumAPI_SetItemStats, UTF8(p_item_id), JSON_TEXT(p_stats), UTF8(p_request_id));
}

Dictionary BlaziumLauncher::use_item(const String &p_item_id, const String &p_request_id) {
	CALL(MODE_CLIENT, BlaziumAPI_UseItem, UTF8(p_item_id), UTF8(p_request_id));
}

Dictionary BlaziumLauncher::track_event(const String &p_event_name, const Dictionary &p_fields) {
	CALL(MODE_CLIENT, BlaziumAPI_TrackEvent, UTF8(p_event_name), JSON_TEXT(p_fields));
}

Dictionary BlaziumLauncher::level_start(const String &p_level, const Dictionary &p_fields) {
	CALL(MODE_CLIENT, BlaziumAPI_LevelStart, UTF8(p_level), JSON_TEXT(p_fields));
}

Dictionary BlaziumLauncher::level_complete(const String &p_level, const Dictionary &p_fields) {
	CALL(MODE_CLIENT, BlaziumAPI_LevelComplete, UTF8(p_level), JSON_TEXT(p_fields));
}

Dictionary BlaziumLauncher::level_fail(const String &p_level, const Dictionary &p_fields) {
	CALL(MODE_CLIENT, BlaziumAPI_LevelFail, UTF8(p_level), JSON_TEXT(p_fields));
}

Dictionary BlaziumLauncher::currency_earned(const String &p_currency, double p_amount, const Dictionary &p_fields) {
	CALL(MODE_CLIENT, BlaziumAPI_CurrencyEarned, UTF8(p_currency), p_amount, JSON_TEXT(p_fields));
}

Dictionary BlaziumLauncher::currency_spent(const String &p_currency, double p_amount, const Dictionary &p_fields) {
	CALL(MODE_CLIENT, BlaziumAPI_CurrencySpent, UTF8(p_currency), p_amount, JSON_TEXT(p_fields));
}

Dictionary BlaziumLauncher::item_acquired(const String &p_item_id, const Dictionary &p_fields) {
	CALL(MODE_CLIENT, BlaziumAPI_ItemAcquired, UTF8(p_item_id), JSON_TEXT(p_fields));
}

Dictionary BlaziumLauncher::item_used(const String &p_item_id, const Dictionary &p_fields) {
	CALL(MODE_CLIENT, BlaziumAPI_ItemUsed, UTF8(p_item_id), JSON_TEXT(p_fields));
}

Dictionary BlaziumLauncher::purchase(const String &p_currency, int64_t p_amount_cents, const String &p_item_id, const Dictionary &p_fields) {
	CALL(MODE_CLIENT, BlaziumAPI_Purchase, UTF8(p_currency), p_amount_cents, UTF8(p_item_id), JSON_TEXT(p_fields));
}

Dictionary BlaziumLauncher::ad_event(const String &p_action, const String &p_ad_type, const Dictionary &p_fields) {
	CALL(MODE_CLIENT, BlaziumAPI_AdEvent, UTF8(p_action), UTF8(p_ad_type), JSON_TEXT(p_fields));
}

Dictionary BlaziumLauncher::error_event(const String &p_severity, const String &p_message, const Dictionary &p_fields) {
	CALL(MODE_CLIENT, BlaziumAPI_ErrorEvent, UTF8(p_severity), UTF8(p_message), JSON_TEXT(p_fields));
}

Dictionary BlaziumLauncher::screen(const String &p_screen_name, const Dictionary &p_fields) {
	CALL(MODE_CLIENT, BlaziumAPI_Screen, UTF8(p_screen_name), JSON_TEXT(p_fields));
}

Dictionary BlaziumLauncher::set_global_fields(const Dictionary &p_fields) {
	CALL(MODE_CLIENT, BlaziumAPI_SetGlobalFields, JSON_TEXT(p_fields));
}

Dictionary BlaziumLauncher::set_player_group(const String &p_group, const String &p_value) {
	CALL(MODE_CLIENT, BlaziumAPI_SetPlayerGroup, UTF8(p_group), UTF8(p_value));
}

Dictionary BlaziumLauncher::start_session() {
	CALL(MODE_CLIENT, BlaziumAPI_StartSession);
}

Dictionary BlaziumLauncher::end_session() {
	CALL(MODE_CLIENT, BlaziumAPI_EndSession);
}

Dictionary BlaziumLauncher::set_consent(const Dictionary &p_choices) {
	CALL(MODE_CLIENT, BlaziumAPI_SetConsent, JSON_TEXT(p_choices));
}

Dictionary BlaziumLauncher::set_consent_for_text(const Dictionary &p_choices, int64_t p_text) {
	CALL(MODE_CLIENT, BlaziumAPI_SetConsentForText, JSON_TEXT(p_choices), int32_t(p_text));
}

Dictionary BlaziumLauncher::flush_events() {
	CALL(MODE_CLIENT, BlaziumAPI_FlushEvents);
}

Dictionary BlaziumLauncher::reset_install_id() {
	CALL(MODE_CLIENT, BlaziumAPI_ResetInstallId);
}

Dictionary BlaziumLauncher::delete_my_data() {
	CALL(MODE_CLIENT, BlaziumAPI_DeleteMyData);
}

Dictionary BlaziumLauncher::fetch_remote_config() {
	CALL(MODE_CLIENT, BlaziumAPI_FetchRemoteConfig);
}

Dictionary BlaziumLauncher::get_remote_config() {
	CALL(MODE_CLIENT, BlaziumAPI_RemoteConfig);
}

Dictionary BlaziumLauncher::set_scene(const String &p_scene_name) {
	CALL(MODE_CLIENT, BlaziumAPI_SetScene, UTF8(p_scene_name));
}

Dictionary BlaziumLauncher::server_record_event(const String &p_server_key, const String &p_user_uid, const String &p_event_name) {
	CALL(MODE_SERVER, BlaziumGameServer_RecordEvent, UTF8(p_server_key), UTF8(p_user_uid), UTF8(p_event_name));
}

String BlaziumLauncher::export_session() const {
	USER_TEXT(BlaziumAPI_ExportSession);
}

String BlaziumLauncher::get_steam_id() const {
	USER_TEXT(BlaziumAPI_GetSteamId);
}

String BlaziumLauncher::get_steam_expires() const {
	USER_TEXT(BlaziumAPI_GetSteamExpires);
}

Dictionary BlaziumLauncher::server_verify_ownership(const String &p_server_key, const Dictionary &p_ownership, const String &p_user_uid, const String &p_game_uid) {
	if (!is_available() || !api.blazium_ownership_verify) {
		return _error("no_library", "The Blazium library is not beside the game, or this system has none.");
	}
	BlaziumOwnership ownership = {};
	const int64_t now = int64_t(Time::get_singleton()->get_unix_time_from_system());
	if (api.blazium_ownership_verify(JSON_TEXT(p_ownership), UTF8(p_server_key), UTF8(p_user_uid), UTF8(p_game_uid), now, &ownership) != 1) {
		return _error("not_valid", "The statement is not from Blazium, is for another player or game, or is too old.");
	}
	Dictionary answer;
	answer["ok"] = true;
	answer["owned"] = ownership.owned == 1;
	answer["owns_edition"] = ownership.owns_edition == 1;
	answer["listing_owned"] = ownership.listing_owned == 1;
	answer["edition"] = String::utf8(ownership.edition);
	answer["listing_uid"] = String::utf8(ownership.listing);
	answer["expires_at"] = ownership.exp;
	return answer;
}

void BlaziumLauncher::_bind_methods() {
	ClassDB::bind_method(D_METHOD("_process_frame"), &BlaziumLauncher::_process_frame);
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
	ClassDB::bind_method(D_METHOD("create_lobby", "lobby_type"), &BlaziumLauncher::create_lobby);
	ClassDB::bind_method(D_METHOD("join_lobby", "lobby_id"), &BlaziumLauncher::join_lobby);
	ClassDB::bind_method(D_METHOD("get_lobby_status", "lobby_id"), &BlaziumLauncher::get_lobby_status);
	ClassDB::bind_method(D_METHOD("get_lobby_seat"), &BlaziumLauncher::get_lobby_seat);
	ClassDB::bind_method(D_METHOD("leave_lobby"), &BlaziumLauncher::leave_lobby);
	ClassDB::bind_method(D_METHOD("fetch_ice", "session_id"), &BlaziumLauncher::fetch_ice);
	ClassDB::bind_method(D_METHOD("restore_session", "token"), &BlaziumLauncher::restore_session);
	ClassDB::bind_method(D_METHOD("sign_in_with_steam_ticket", "ticket"), &BlaziumLauncher::sign_in_with_steam_ticket);
	ClassDB::bind_method(D_METHOD("report_bug", "message", "client_version", "os_name", "arch", "log_text", "build_id", "screenshot_path"), &BlaziumLauncher::report_bug, DEFVAL(String()), DEFVAL(String()), DEFVAL(String()), DEFVAL(String()), DEFVAL(String()), DEFVAL(String()));
	ClassDB::bind_method(D_METHOD("save_bug_report", "message", "client_version", "os_name", "arch", "log_text", "build_id", "screenshot_path"), &BlaziumLauncher::save_bug_report, DEFVAL(String()), DEFVAL(String()), DEFVAL(String()), DEFVAL(String()), DEFVAL(String()), DEFVAL(String()));
	ClassDB::bind_method(D_METHOD("get_saved_bug_reports"), &BlaziumLauncher::get_saved_bug_reports);
	ClassDB::bind_method(D_METHOD("clear_saved_bug_reports"), &BlaziumLauncher::clear_saved_bug_reports);
	ClassDB::bind_method(D_METHOD("get_bug_notices"), &BlaziumLauncher::get_bug_notices);
	ClassDB::bind_method(D_METHOD("ack_bug_notices", "uids"), &BlaziumLauncher::ack_bug_notices);
	ClassDB::bind_method(D_METHOD("ack_patch_notices", "uids"), &BlaziumLauncher::ack_patch_notices);
	ClassDB::bind_method(D_METHOD("record_event", "event_name"), &BlaziumLauncher::record_event);
	ClassDB::bind_method(D_METHOD("record_standard_events", "build_id", "device_uid"), &BlaziumLauncher::record_standard_events, DEFVAL(String()));
	ClassDB::bind_method(D_METHOD("transfer_item", "item_ids", "itemdef_id", "count", "direction", "request_id"), &BlaziumLauncher::transfer_item);
	ClassDB::bind_method(D_METHOD("socket_item", "parent_id", "child_id", "index", "request_id"), &BlaziumLauncher::socket_item);
	ClassDB::bind_method(D_METHOD("unsocket_item", "child_id", "request_id"), &BlaziumLauncher::unsocket_item);
	ClassDB::bind_method(D_METHOD("set_item_stats", "item_id", "stats", "request_id"), &BlaziumLauncher::set_item_stats);
	ClassDB::bind_method(D_METHOD("use_item", "item_id", "request_id"), &BlaziumLauncher::use_item);
	ClassDB::bind_method(D_METHOD("track_event", "event_name", "fields"), &BlaziumLauncher::track_event, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("level_start", "level", "fields"), &BlaziumLauncher::level_start, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("level_complete", "level", "fields"), &BlaziumLauncher::level_complete, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("level_fail", "level", "fields"), &BlaziumLauncher::level_fail, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("currency_earned", "currency", "amount", "fields"), &BlaziumLauncher::currency_earned, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("currency_spent", "currency", "amount", "fields"), &BlaziumLauncher::currency_spent, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("item_acquired", "item_id", "fields"), &BlaziumLauncher::item_acquired, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("item_used", "item_id", "fields"), &BlaziumLauncher::item_used, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("purchase", "currency", "amount_cents", "item_id", "fields"), &BlaziumLauncher::purchase, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("ad_event", "action", "ad_type", "fields"), &BlaziumLauncher::ad_event, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("error_event", "severity", "message", "fields"), &BlaziumLauncher::error_event, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("screen", "screen_name", "fields"), &BlaziumLauncher::screen, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("set_global_fields", "fields"), &BlaziumLauncher::set_global_fields);
	ClassDB::bind_method(D_METHOD("set_player_group", "group", "value"), &BlaziumLauncher::set_player_group);
	ClassDB::bind_method(D_METHOD("start_session"), &BlaziumLauncher::start_session);
	ClassDB::bind_method(D_METHOD("end_session"), &BlaziumLauncher::end_session);
	ClassDB::bind_method(D_METHOD("set_consent", "choices"), &BlaziumLauncher::set_consent);
	ClassDB::bind_method(D_METHOD("set_consent_for_text", "choices", "text"), &BlaziumLauncher::set_consent_for_text);
	ClassDB::bind_method(D_METHOD("flush_events"), &BlaziumLauncher::flush_events);
	ClassDB::bind_method(D_METHOD("reset_install_id"), &BlaziumLauncher::reset_install_id);
	ClassDB::bind_method(D_METHOD("delete_my_data"), &BlaziumLauncher::delete_my_data);
	ClassDB::bind_method(D_METHOD("fetch_remote_config"), &BlaziumLauncher::fetch_remote_config);
	ClassDB::bind_method(D_METHOD("get_remote_config"), &BlaziumLauncher::get_remote_config);
	ClassDB::bind_method(D_METHOD("set_scene", "scene_name"), &BlaziumLauncher::set_scene);
	ClassDB::bind_method(D_METHOD("server_record_event", "server_key", "user_uid", "event_name"), &BlaziumLauncher::server_record_event);
	ClassDB::bind_method(D_METHOD("export_session"), &BlaziumLauncher::export_session);
	ClassDB::bind_method(D_METHOD("get_steam_id"), &BlaziumLauncher::get_steam_id);
	ClassDB::bind_method(D_METHOD("get_steam_expires"), &BlaziumLauncher::get_steam_expires);
	ClassDB::bind_method(D_METHOD("server_verify_ownership", "server_key", "ownership", "user_uid", "game_uid"), &BlaziumLauncher::server_verify_ownership);

	ADD_SIGNAL(MethodInfo("connection_changed", PropertyInfo(Variant::BOOL, "connected")));
	ADD_SIGNAL(MethodInfo("user_changed", PropertyInfo(Variant::BOOL, "logged_on")));
}
