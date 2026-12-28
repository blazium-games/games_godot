#pragma once

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/variant/dictionary.hpp>

// The Blazium launcher and dedicated servers, through the SDK library that lies beside the game
// (blazium_api64.dll or libblazium_api.so). Without the library every call answers with an error,
// so a game needs no other code for computers that do not have it.
class BlaziumLauncher : public godot::Object {
	GDCLASS(BlaziumLauncher, godot::Object)

public:
	static BlaziumLauncher *get_singleton() { return singleton; }

	BlaziumLauncher();
	~BlaziumLauncher();

	bool is_available();
	bool is_running() const { return mode != MODE_NONE; }

	godot::Dictionary init();
	godot::Dictionary init_server(int p_game_port, const godot::String &p_version);
	void shutdown();

	bool is_logged_on() const;
	godot::String get_user_uid() const;
	godot::String get_username() const;
	godot::String get_display_name() const;
	godot::String get_avatar_url() const;
	godot::String get_game_uid() const;
	godot::Dictionary request_token(const godot::String &p_audience);
	void forget_tokens();
	godot::Dictionary start_login();
	godot::Dictionary get_login_state();
	godot::Dictionary cancel_login();
	godot::Dictionary logout();
	godot::Dictionary get_ownership(const godot::String &p_edition, const godot::String &p_listing_uid);
	godot::Dictionary get_progress();
	godot::Dictionary unlock_achievement(const godot::String &p_slug);
	godot::Dictionary set_stat(const godot::String &p_slug, int64_t p_value);
	godot::Dictionary set_presence(const godot::String &p_status);
	godot::Dictionary get_patch_notices();

	bool server_log_on();
	void server_log_off();
	godot::String get_server_id() const;
	godot::Dictionary server_verify_player(const godot::String &p_server_key, const godot::String &p_token);
	godot::Dictionary server_get_progress(const godot::String &p_server_key, const godot::String &p_user_uid);
	godot::Dictionary server_unlock_achievement(const godot::String &p_server_key, const godot::String &p_user_uid, const godot::String &p_slug);
	godot::Dictionary server_set_stat(const godot::String &p_server_key, const godot::String &p_user_uid, const godot::String &p_slug, int64_t p_value);

	godot::Dictionary create_lobby(const godot::String &p_lobby_type);
	godot::Dictionary join_lobby(const godot::String &p_lobby_id);
	godot::Dictionary get_lobby_status(const godot::String &p_lobby_id);
	godot::Dictionary get_lobby_seat();
	godot::Dictionary leave_lobby();
	godot::Dictionary fetch_ice(const godot::String &p_session_id);
	godot::Dictionary restore_session(const godot::String &p_token);
	godot::Dictionary sign_in_with_steam_ticket(const godot::String &p_ticket);
	godot::Dictionary report_bug(const godot::String &p_message, const godot::String &p_client_version, const godot::String &p_os_name, const godot::String &p_arch, const godot::String &p_log_text, const godot::String &p_build_id, const godot::String &p_screenshot_path);
	godot::Dictionary save_bug_report(const godot::String &p_message, const godot::String &p_client_version, const godot::String &p_os_name, const godot::String &p_arch, const godot::String &p_log_text, const godot::String &p_build_id, const godot::String &p_screenshot_path);
	godot::Dictionary get_saved_bug_reports();
	godot::Dictionary clear_saved_bug_reports();
	godot::Dictionary get_bug_notices();
	godot::Dictionary ack_bug_notices(const godot::Array &p_uids);
	godot::Dictionary ack_patch_notices(const godot::Array &p_uids);
	godot::Dictionary record_event(const godot::String &p_event_name);
	godot::Dictionary record_standard_events(const godot::String &p_build_id, const godot::String &p_device_uid);
	godot::Dictionary transfer_item(const godot::Array &p_item_ids, int64_t p_itemdef_id, int64_t p_count, const godot::String &p_direction, const godot::String &p_request_id);
	godot::Dictionary socket_item(const godot::String &p_parent_id, const godot::String &p_child_id, int64_t p_index, const godot::String &p_request_id);
	godot::Dictionary unsocket_item(const godot::String &p_child_id, const godot::String &p_request_id);
	godot::Dictionary set_item_stats(const godot::String &p_item_id, const godot::Dictionary &p_stats, const godot::String &p_request_id);
	godot::Dictionary use_item(const godot::String &p_item_id, const godot::String &p_request_id);
	godot::Dictionary track_event(const godot::String &p_event_name, const godot::Dictionary &p_fields);
	godot::Dictionary level_start(const godot::String &p_level, const godot::Dictionary &p_fields);
	godot::Dictionary level_complete(const godot::String &p_level, const godot::Dictionary &p_fields);
	godot::Dictionary level_fail(const godot::String &p_level, const godot::Dictionary &p_fields);
	godot::Dictionary currency_earned(const godot::String &p_currency, double p_amount, const godot::Dictionary &p_fields);
	godot::Dictionary currency_spent(const godot::String &p_currency, double p_amount, const godot::Dictionary &p_fields);
	godot::Dictionary item_acquired(const godot::String &p_item_id, const godot::Dictionary &p_fields);
	godot::Dictionary item_used(const godot::String &p_item_id, const godot::Dictionary &p_fields);
	godot::Dictionary purchase(const godot::String &p_currency, int64_t p_amount_cents, const godot::String &p_item_id, const godot::Dictionary &p_fields);
	godot::Dictionary ad_event(const godot::String &p_action, const godot::String &p_ad_type, const godot::Dictionary &p_fields);
	godot::Dictionary error_event(const godot::String &p_severity, const godot::String &p_message, const godot::Dictionary &p_fields);
	godot::Dictionary screen(const godot::String &p_screen_name, const godot::Dictionary &p_fields);
	godot::Dictionary set_global_fields(const godot::Dictionary &p_fields);
	godot::Dictionary set_player_group(const godot::String &p_group, const godot::String &p_value);
	godot::Dictionary start_session();
	godot::Dictionary end_session();
	godot::Dictionary set_consent(const godot::Dictionary &p_choices);
	godot::Dictionary set_consent_for_text(const godot::Dictionary &p_choices, int64_t p_text);
	godot::Dictionary flush_events();
	godot::Dictionary reset_install_id();
	godot::Dictionary delete_my_data();
	godot::Dictionary fetch_remote_config();
	godot::Dictionary get_remote_config();
	godot::Dictionary set_scene(const godot::String &p_scene_name);
	godot::Dictionary server_record_event(const godot::String &p_server_key, const godot::String &p_user_uid, const godot::String &p_event_name);
	godot::String export_session() const;
	godot::String get_steam_id() const;
	godot::String get_steam_expires() const;
	godot::Dictionary server_verify_ownership(const godot::String &p_server_key, const godot::Dictionary &p_ownership, const godot::String &p_user_uid, const godot::String &p_game_uid);

protected:
	static void _bind_methods();

private:
	enum Mode {
		MODE_NONE,
		MODE_CLIENT,
		MODE_SERVER,
	};
	static BlaziumLauncher *singleton;
	Mode mode = MODE_NONE;
	bool searched = false;

	static void _on_connection(int p_connected);
	static void _on_user(int p_logged_on);
	void _process_frame();
	void _follow_frames(bool p_enabled);
	godot::Dictionary _started(int p_result, const char *p_message, Mode p_mode);
};
