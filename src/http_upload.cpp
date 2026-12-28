// Follows modules/crash_reporter of Blazium Engine (MIT, see THIRD_PARTY.md).

#include "http_upload.h"

#include <godot_cpp/classes/http_client.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/tls_options.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

static const int LONGEST_WAIT_SEC = 120;
static const int MAX_ANSWER_BYTES = 256 * 1024;

struct Address {
	bool tls = false;
	String host;
	int port = 0;
	String path;
};

static bool _parse(const String &p_url, Address &r_address) {
	String rest;
	if (p_url.begins_with("https://")) {
		r_address.tls = true;
		rest = p_url.substr(8);
	} else if (p_url.begins_with("http://")) {
		rest = p_url.substr(7);
	} else {
		return false;
	}
	const int slash = rest.find("/");
	const String authority = slash < 0 ? rest : rest.substr(0, slash);
	r_address.path = slash < 0 ? String("/") : rest.substr(slash).get_slice("#", 0);
	const int colon = authority.rfind(":");
	r_address.host = colon < 0 ? authority : authority.substr(0, colon);
	r_address.port = colon < 0 ? (r_address.tls ? 443 : 80) : int(authority.substr(colon + 1).to_int());
	return !r_address.host.is_empty() && !authority.contains("@") && r_address.port > 0 && r_address.port < 65536;
}

bool is_safe_endpoint(const String &p_url) {
	Address address;
	return _parse(p_url, address) && (address.tls || address.host == "127.0.0.1" || address.host == "localhost");
}

bool UploadResult::is_refused() const {
	return error != OK && (code == 400 || code == 413 || code == 415 || code == 422);
}

static bool _may_retry(const UploadResult &p_result) {
	if (p_result.error == OK || p_result.error == ERR_SKIP || p_result.error == ERR_INVALID_PARAMETER) {
		return false;
	}
	return p_result.code == 0 || p_result.code == 408 || p_result.code == 429 || p_result.code >= 500;
}

static UploadResult _failure(Error p_error, const String &p_message) {
	UploadResult result;
	result.error = p_error;
	result.message = p_message;
	return result;
}

static UploadResult _exchange(HTTPClient::Method p_method, const String &p_url, const PackedStringArray &p_headers, const PackedByteArray &p_body, int p_timeout_sec, const std::atomic<bool> &p_cancel, String *r_answer) {
	Address address;
	if (!is_safe_endpoint(p_url) || !_parse(p_url, address)) {
		return _failure(ERR_INVALID_PARAMETER, "The address is not allowed.");
	}
	Ref<HTTPClient> client;
	client.instantiate();
	// The loops below wait for the network, so the time limit and a cancel also work while sending.
	client->set_blocking_mode(false);
	if (client->connect_to_host(address.host, address.port, address.tls ? TLSOptions::client() : Ref<TLSOptions>()) != OK) {
		return _failure(ERR_CANT_CONNECT, "Unable to connect.");
	}
	const uint64_t end = Time::get_singleton()->get_ticks_msec() + uint64_t(MAX(p_timeout_sec, 1)) * 1000;
	UploadResult stopped;
	const auto stop = [&]() {
		if (p_cancel.load()) {
			stopped = _failure(ERR_SKIP, "Cancelled.");
			return true;
		}
		if (Time::get_singleton()->get_ticks_msec() > end) {
			stopped = _failure(ERR_TIMEOUT, "The service did not answer in time.");
			return true;
		}
		client->poll();
		OS::get_singleton()->delay_usec(1000);
		return false;
	};
	while (client->get_status() == HTTPClient::STATUS_RESOLVING || client->get_status() == HTTPClient::STATUS_CONNECTING) {
		if (stop()) {
			return stopped;
		}
	}
	if (client->get_status() != HTTPClient::STATUS_CONNECTED) {
		return _failure(ERR_CANT_CONNECT, "Unable to connect.");
	}
	if (client->request_raw(p_method, address.path, p_headers, p_body) != OK) {
		return _failure(ERR_CANT_CONNECT, "The request could not be sent.");
	}
	while (client->get_status() == HTTPClient::STATUS_REQUESTING) {
		if (stop()) {
			return stopped;
		}
	}
	UploadResult result;
	result.code = client->has_response() ? client->get_response_code() : 0;
	const bool good = result.code >= 200 && result.code < 300;
	if (r_answer) {
		PackedByteArray answer;
		while (client->get_status() == HTTPClient::STATUS_BODY && answer.size() < MAX_ANSWER_BYTES) {
			const PackedByteArray chunk = client->read_response_body_chunk();
			if (chunk.is_empty()) {
				if (stop()) {
					break;
				}
			} else {
				answer.append_array(chunk);
			}
		}
		*r_answer = answer.get_string_from_utf8();
	}
	if (good) {
		result.error = OK;
		return result;
	}
	result.error = FAILED;
	result.message = result.code ? String("HTTP ") + String::num_int64(result.code) : String("The connection was lost.");
	if (r_answer && result.code) {
		// The reason of the service, for example a build ID that it does not know.
		Ref<JSON> json;
		json.instantiate();
		if (json->parse(*r_answer) == OK && json->get_data().get_type() == Variant::DICTIONARY) {
			const Variant error = Dictionary(json->get_data()).get("error", Variant());
			const String reason = error.get_type() == Variant::DICTIONARY ? String(Dictionary(error).get("message", String())) : String();
			if (!reason.is_empty()) {
				result.message += ": " + reason.left(200);
			}
		}
	}
	const PackedStringArray headers = client->get_response_headers();
	for (int i = 0; i < headers.size(); i++) {
		if (headers[i].to_lower().begins_with("retry-after:")) {
			result.retry_after_sec = int(MAX(headers[i].substr(12).strip_edges().to_int(), int64_t(0)));
		}
	}
	return result;
}

static UploadResult _exchange_with_retries(HTTPClient::Method p_method, const String &p_url, const PackedStringArray &p_headers, const PackedByteArray &p_body, const UploadTask &p_task, const std::atomic<bool> &p_cancel, String *r_answer) {
	for (int attempt = 0;; attempt++) {
		UploadResult result = _exchange(p_method, p_url, p_headers, p_body, p_task.timeout_sec, p_cancel, r_answer);
		// A longer wait is for the next start, and not for a running game.
		if (!_may_retry(result) || attempt >= p_task.retries || result.retry_after_sec > LONGEST_WAIT_SEC) {
			return result;
		}
		const int wait_sec = MAX(MIN(5 << MIN(attempt, 5), LONGEST_WAIT_SEC), result.retry_after_sec);
		for (int tick = 0; tick < wait_sec * 20; tick++) {
			if (p_cancel.load()) {
				return _failure(ERR_SKIP, "Cancelled.");
			}
			OS::get_singleton()->delay_usec(50000);
		}
	}
}

UploadResult upload_report(const UploadTask &p_task, const std::atomic<bool> &p_cancel) {
	PackedStringArray headers;
	headers.push_back("Content-Type: application/json");
	headers.push_back("Accept: application/json");
	headers.push_back("User-Agent: " + p_task.user_agent);
	headers.push_back("X-App-Id: " + p_task.app_id);
	headers.push_back("X-Build-Id: " + p_task.build_id);
	String answer;
	UploadResult result = _exchange_with_retries(HTTPClient::METHOD_POST, p_task.endpoint, headers, p_task.report, p_task, p_cancel, &answer);
	if (result.error != OK) {
		return result;
	}

	// Without a readable answer nobody knows where the files go. They stay on the device: the
	// next try sends the same ID and gets addresses for what is missing.
	const Variant parsed = JSON::parse_string(answer);
	const Dictionary root = parsed.get_type() == Variant::DICTIONARY ? Dictionary(parsed) : Dictionary();
	const Variant uploads_field = root.get("uploads", Variant());
	const Variant accepted = root.get("ok", false);
	if (accepted.get_type() != Variant::BOOL || !bool(accepted) || uploads_field.get_type() != Variant::DICTIONARY) {
		result.error = ERR_PARSE_ERROR;
		result.message = "The service did not confirm the report.";
		return result;
	}
	result.support_code = root.get("support_code", String());
	const Dictionary uploads = uploads_field;
	// The answer to a repeated report leaves out the files that have arrived, and a setup test
	// takes no files. Any other missing address means that a file is not stored.
	const bool settled = !root.has("uploads_refused") && (bool(root.get("repeated", false)) || String(root.get("origin", String())) == "test");
	const struct {
		const char *name;
		const PackedByteArray &bytes;
		const char *type;
	} files[] = {
		{ "dump", p_task.dump, "application/octet-stream" },
		{ "log", p_task.log, "text/plain; charset=utf-8" },
	};
	for (const auto &file : files) {
		if (file.bytes.is_empty() || (settled && !uploads.has(file.name))) {
			continue;
		}
		const Variant entry = uploads.get(file.name, Variant());
		const String url = entry.get_type() == Variant::DICTIONARY ? String(Dictionary(entry).get("url", String())) : String();
		if (url.is_empty()) {
			result.error = ERR_UNAVAILABLE;
			result.message = String("The service gave no upload address for the ") + file.name + ".";
			return result;
		}
		PackedStringArray put_headers;
		put_headers.push_back(String("Content-Type: ") + file.type);
		put_headers.push_back("User-Agent: " + p_task.user_agent);
		const UploadResult put = _exchange_with_retries(HTTPClient::METHOD_PUT, url, put_headers, file.bytes, p_task, p_cancel, nullptr);
		if (put.error != OK) {
			return put;
		}
	}
	return result;
}
