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
