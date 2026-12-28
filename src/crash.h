#pragma once

#include "http_upload.h"

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/classes/thread.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include <atomic>
#include <thread>

// Saves a report when the game crashes and sends it to Blazium Games at the next start.
// Nothing is saved or sent before the player said yes to crash reports.
// A project for a school, or a session of a child. It sends nothing in the background.
bool is_restricted_session();

class BlaziumCrash : public godot::Object {
	GDCLASS(BlaziumCrash, godot::Object)

public:
	enum Status {
		STATUS_OFF, // Turned off in the project settings.
		STATUS_EDITOR, // Off in the editor and in a game that the editor plays.
		STATUS_NOT_SET_UP, // The project has no game UID.
		STATUS_NO_CONSENT, // The player did not say yes.
		STATUS_ENGINE, // Blazium Engine reports crashes by itself.
		STATUS_ACTIVE,
	};
	enum SendMode {
		SEND_AT_NEXT_START,
		SEND_WITH_CRASH_WINDOW,
		SEND_WHEN_ASKED,
	};
	enum CrashKind {
		CRASH_MAIN_THREAD,
		CRASH_OTHER_THREAD,
		CRASH_ABORT,
		CRASH_ENGINE_ABORT,
	};

	static BlaziumCrash *get_singleton() { return singleton; }
	static void register_settings();

	BlaziumCrash();
	~BlaziumCrash();

	void start();
	void shutdown();

	Status get_status() const { return status; }
	bool is_active() const { return status == STATUS_ACTIVE; }
	godot::Error configure(const godot::String &p_game_uid, const godot::String &p_build_id);
	godot::String get_game_uid() const { return game_uid; }
	godot::String get_build_id() const { return build_id; }

	bool has_consent() const { return crashes_allowed; }
	godot::Error set_consent(bool p_accepted);
	void reload_consent();

	godot::Array get_pending_reports() const;
	godot::Array get_freeze_reports() const;
	godot::Error send_report(const godot::String &p_id);
	godot::Error send_pending();
	bool is_sending() const { return sending; }
	void cancel_sending();
	godot::Error discard_report(const godot::String &p_id);
	void clear_reports();
	godot::Error open_crash_window(const godot::String &p_id);

	void add_breadcrumb(const godot::String &p_message);
	void set_tag(const godot::String &p_name, const godot::String &p_value);
	void set_player_ids(const godot::String &p_install_id, const godot::String &p_play_session_id);
	void set_run_file(const godot::String &p_path);
	void induce_crash(CrashKind p_kind);

protected:
	static void _bind_methods();

private:
	static BlaziumCrash *singleton;

	Status status = STATUS_OFF;
	bool started = false;
	bool stopped = false;
	bool attached = false;
	bool capturing = false;
	bool crashes_allowed = false;
	bool usage_allowed = false;
	bool restricted = false;
	godot::String consent_text;
	uint64_t consent_checked_ms = 0;

	godot::String game_uid;
	godot::String build_id;
	godot::String endpoint;
	godot::String directory;
	godot::String configured_game_uid;
	godot::String configured_build_id;
	godot::String install_id;
	godot::String play_session_id;
	godot::String language;

	godot::Dictionary context;
	godot::Array breadcrumbs;
	godot::Dictionary tags;
	bool capture_context = false;
	bool system_sampled = false;
	uint64_t sampled_ms = 0;
	int frames = 0;
	int startup_frames = 0;

	std::thread watchdog;
	std::atomic<bool> watchdog_stop{ false };
	std::atomic<uint64_t> heartbeat{ 0 };
	int slow_start_frames = 2;

	bool sending = false;
	godot::PackedStringArray queue;
	godot::Ref<godot::Thread> thread;
	std::atomic<bool> cancel{ false };
	std::atomic<bool> finished{ false };
	godot::String job_id;
	UploadTask job;
	UploadResult job_result;

	void _update();
	void _read_consent();
	void _start_capture();
	void _stop_capture();
	void _sample_early();
	void _apply_player_ids();
	void _attach();
	void _detach();
	void _process_frame();
	void _publish_context();
	void _sample_context(uint64_t p_now);
	void _look_for_reports();
	void _watch();
	void _stop_watchdog();
	void _send_worker();
	void _finish_sending();
	void _send_next();
	godot::Error _prepare_job(const godot::String &p_id);
	godot::String _crash_window_path() const;
	godot::Dictionary _find_report(const godot::String &p_id) const;
	bool _can_call(const char *p_method) const;
};

VARIANT_ENUM_CAST(BlaziumCrash::Status);
VARIANT_ENUM_CAST(BlaziumCrash::SendMode);
VARIANT_ENUM_CAST(BlaziumCrash::CrashKind);
