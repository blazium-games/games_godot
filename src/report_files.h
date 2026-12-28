#pragma once

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/string.hpp>

// The reports that wait on this device. One crash is <id>.dmp with <id>.json, and optionally
// <id>.log, <id>.player and <id>.state. The Blazium crash window reads the same files.
namespace ReportFiles {

godot::String read_text(const godot::String &p_path);
bool write_text(const godot::String &p_path, const godot::String &p_text);
godot::Dictionary read_json(const godot::String &p_path);
bool write_json(const godot::String &p_path, const godot::Dictionary &p_data);
godot::PackedByteArray read_tail(const godot::String &p_path, int64_t p_max_bytes);

// Rows with id, path, kind, state, reason and report. The newest first.
godot::Array list(const godot::String &p_dir);
void discard(const godot::String &p_dir, const godot::String &p_id);
void discard_all(const godot::String &p_dir);
void prune(const godot::String &p_dir, int p_max_reports, int p_retain_days);
void set_state(const godot::String &p_dir, const godot::String &p_id, const godot::String &p_state, const godot::String &p_reason = godot::String());
bool is_valid_id(const godot::String &p_id);

} // namespace ReportFiles
