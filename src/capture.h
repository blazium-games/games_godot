#pragma once

#include <cstdint>

// Writes a minidump when the game crashes. Taken from modules/crash_reporter of Blazium Engine.
// Everything a crash needs is copied into fixed memory before it happens: the crash handler
// allocates nothing and never calls the engine.

void capture_start(bool p_register_handlers);
void capture_stop();
void capture_set_dump_path(const char *p_utf8_path);
void capture_cache_identity(const char *p_app_id, const char *p_app_name, const char *p_app_version, const char *p_engine_version, const char *p_engine_hash, const char *p_os, const char *p_arch, const char *p_build_channel, const char *p_contact_url, const char *p_build_id, bool p_platform_upload);
// More JSON fields for "metadata". Starts with a comma, or is empty.
void capture_cache_run_flags(const char *p_json);
void capture_cache_context(const char *p_json, const char *p_hang);
void capture_cache_player(const char *p_install_id, const char *p_play_session_id);
void capture_cache_spawn(const char *p_reporter_utf8, const char *p_game_utf8, bool p_spawn_on_crash);
void capture_cache_language(const char *p_locale);
void capture_set_log(const char *p_path, int p_bytes);
// A file that says "this run is open". A crash that was saved removes it, so that the
// next start does not count the same end a second time.
void capture_set_run_file(const char *p_path);
void capture_watchdog_enable(bool p_enable);
void capture_write_hang();
