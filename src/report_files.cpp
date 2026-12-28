#include "report_files.h"

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/time.hpp>

#include <algorithm>
#include <vector>

using namespace godot;

namespace ReportFiles {

static const char *const PARTS[] = { ".dmp", ".json", ".log", ".player", ".state" };

String read_text(const String &p_path) {
	return FileAccess::file_exists(p_path) ? FileAccess::get_file_as_string(p_path) : String();
}

bool write_text(const String &p_path, const String &p_text) {
	const Ref<FileAccess> file = FileAccess::open(p_path, FileAccess::WRITE);
	if (file.is_null()) {
		return false;
	}
	file->store_string(p_text);
	return file->get_error() == OK;
}

Dictionary read_json(const String &p_path) {
	const String text = read_text(p_path);
	if (text.is_empty()) {
		return Dictionary();
	}
	// JSON::parse_string prints an error for a file that is still being written.
	Ref<JSON> json;
	json.instantiate();
	return json->parse(text) == OK && json->get_data().get_type() == Variant::DICTIONARY ? Dictionary(json->get_data()) : Dictionary();
}

bool write_json(const String &p_path, const Dictionary &p_data) {
	return write_text(p_path, JSON::stringify(p_data, "\t", false));
}

PackedByteArray read_tail(const String &p_path, int64_t p_max_bytes) {
	const Ref<FileAccess> file = FileAccess::file_exists(p_path) ? FileAccess::open(p_path, FileAccess::READ) : Ref<FileAccess>();
	if (file.is_null()) {
		return PackedByteArray();
	}
	const int64_t length = int64_t(file->get_length());
	const int64_t start = MAX(length - p_max_bytes, int64_t(0));
	file->seek(start);
	return file->get_buffer(length - start);
}

bool is_valid_id(const String &p_id) {
	if (p_id.length() < 16 || p_id.length() > 64) {
		return false;
	}
	for (int i = 0; i < p_id.length(); i++) {
		const char32_t c = p_id[i];
		if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_')) {
			return false;
		}
	}
	return true;
}

// The header of a dump is written last, and the details after the dump. Without both nobody
// can read the report, or tell a freeze from a crash.
static bool _is_finished(const String &p_dump, const Dictionary &p_report) {
	const Dictionary details = p_report.get("metadata", Dictionary());
	if (String(details.get("kind", String())).is_empty()) {
		return false;
	}
	const Ref<FileAccess> file = FileAccess::open(p_dump, FileAccess::READ);
	return file.is_valid() && file->get_length() >= 4 && file->get_32() != 0;
}

struct Entry {
	String id;
	uint64_t modified = 0;
	bool operator<(const Entry &p_other) const {
		return modified != p_other.modified ? modified > p_other.modified : id > p_other.id;
	}
};

static std::vector<Entry> _entries(const String &p_dir) {
	std::vector<Entry> entries;
	if (!DirAccess::dir_exists_absolute(p_dir)) {
		return entries;
	}
	const PackedStringArray names = DirAccess::get_files_at(p_dir);
	for (int i = 0; i < names.size(); i++) {
		if (names[i].get_extension() == "dmp" && is_valid_id(names[i].get_basename())) {
			entries.push_back({ names[i].get_basename(), FileAccess::get_modified_time(p_dir.path_join(names[i])) });
		}
	}
	std::sort(entries.begin(), entries.end());
	return entries;
}

Array list(const String &p_dir) {
	Array rows;
	for (const Entry &entry : _entries(p_dir)) {
		const String base = p_dir.path_join(entry.id);
		const Dictionary report = read_json(base + String(".json"));
		const String state = read_text(base + String(".state"));
		if (state.get_slice("\n", 0) == "submitted" || !_is_finished(base + String(".dmp"), report)) {
			continue;
		}
		Dictionary row;
		row["id"] = entry.id;
		row["path"] = base + String(".dmp");
		row["kind"] = Dictionary(report["metadata"]).get("kind", String());
		row["state"] = state.is_empty() ? String("pending") : state.get_slice("\n", 0).strip_edges();
		row["reason"] = state.get_slice_count("\n") > 1 ? state.get_slice("\n", 1).strip_edges() : String();
		row["report"] = report;
		rows.push_back(row);
	}
	return rows;
}

void discard(const String &p_dir, const String &p_id) {
	for (const char *part : PARTS) {
		const String path = p_dir.path_join(p_id + String(part));
		if (FileAccess::file_exists(path)) {
			DirAccess::remove_absolute(path);
		}
	}
}

// By its parts and not by the dump, so that nothing of a half written report stays.
void discard_all(const String &p_dir) {
	if (!DirAccess::dir_exists_absolute(p_dir)) {
		return;
	}
	const PackedStringArray names = DirAccess::get_files_at(p_dir);
	for (int i = 0; i < names.size(); i++) {
		for (const char *part : PARTS) {
			if (names[i].ends_with(part) && is_valid_id(names[i].get_basename())) {
				DirAccess::remove_absolute(p_dir.path_join(names[i]));
			}
		}
	}
}

void prune(const String &p_dir, int p_max_reports, int p_retain_days) {
	const uint64_t now = uint64_t(Time::get_singleton()->get_unix_time_from_system());
	int kept = 0;
	for (const Entry &entry : _entries(p_dir)) {
		const String base = p_dir.path_join(entry.id);
		const uint64_t age = now > entry.modified ? now - entry.modified : 0;
		if (!_is_finished(base + String(".dmp"), read_json(base + String(".json")))) {
			// Another copy of the game may be writing it right now.
			if (age > 60) {
				discard(p_dir, entry.id);
			}
			continue;
		}
		const bool sent = read_text(base + String(".state")).get_slice("\n", 0) == "submitted";
		if (sent || age > uint64_t(p_retain_days) * 86400 || kept >= p_max_reports) {
			discard(p_dir, entry.id);
			continue;
		}
		kept++;
	}
}

void set_state(const String &p_dir, const String &p_id, const String &p_state, const String &p_reason) {
	write_text(p_dir.path_join(p_id + String(".state")), p_reason.is_empty() ? p_state : p_state + String("\n") + p_reason.replace("\n", " "));
}

} // namespace ReportFiles
