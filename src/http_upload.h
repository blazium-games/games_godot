#pragma once

#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include <atomic>

struct UploadResult {
	godot::Error error = godot::FAILED;
	int code = 0;
	int retry_after_sec = 0;
	godot::String message;
	godot::String support_code;

	// The service looked at the report and will never take it.
	bool is_refused() const;
};

struct UploadTask {
	godot::String endpoint;
	godot::String app_id;
	godot::String build_id;
	godot::String user_agent;
	godot::PackedByteArray report; // JSON
	godot::PackedByteArray dump;
	godot::PackedByteArray log;
	int timeout_sec = 30;
	int retries = 3;
};

// Creates the report, then stores each file at the address from the answer. Runs on its own
// thread and touches no node. A repeated report keeps its ID, so it never counts twice.
UploadResult upload_report(const UploadTask &p_task, const std::atomic<bool> &p_cancel);

// https, or this computer for tests.
bool is_safe_endpoint(const godot::String &p_url);
