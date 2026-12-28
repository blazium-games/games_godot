// Taken from modules/crash_reporter of Blazium Engine (MIT, see THIRD_PARTY.md).

#include "clean_text.h"

#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/reg_ex.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include <mutex>
#include <vector>

#ifndef _WIN32
#include <unistd.h>
#endif

using namespace godot;

namespace CleanText {

// The engine does not hand out its tables for single letters.
static char32_t lower_char(char32_t p_char) {
	return p_char < 128 ? (p_char >= 'A' && p_char <= 'Z' ? p_char + 32 : p_char) : String::chr(p_char).to_lower()[0];
}

static char32_t upper_char(char32_t p_char) {
	return p_char < 128 ? (p_char >= 'a' && p_char <= 'z' ? p_char - 32 : p_char) : String::chr(p_char).to_upper()[0];
}

static bool is_space(char32_t p_char) {
	return p_char <= ' ' || p_char == 0xa0 || p_char == 0x2028 || p_char == 0x2029;
}

struct RedactRule {
	const char *pattern;
	const char *replacement;
};

// The service has the same rules and cleans once more on arrival.
// Each one keeps what is useful for finding the fault, such as the path below a home folder.
static const RedactRule redact_rules[] = {
	{ R"(eyJ[A-Za-z0-9_\-]{8,}\.[A-Za-z0-9_\-]{8,}(?:\.[A-Za-z0-9_\-]*)?)", "<redacted>" },
	{ R"(\b(?:bgames|bgs|upl)_[A-Za-z0-9_\-]{8,})", "<redacted>" },
	// A name and password in an address, before the email rule sees the part after the colon.
	{ R"((?i)([a-z][a-z0-9+.\-]*://)[^/\s:@]*:[^/\s@]+@)", "$1<redacted>@" },
	{ R"re((?i)[?&](?:t|s|token|key|code)=[^&\s"'#]+)re", "<redacted>" },
	{ R"(\b7656119\d{10}\b)", "<redacted>" },
	{ R"re((?i)"?discord_id"?\s*[:=]\s*"?[^"\s,&]+)re", "<redacted>" },
	{ R"((?i)(authorization\s*:\s*(?:basic|digest)\s+)\S+)", "$1<redacted>" },
	{ R"((?i)bearer\s+[A-Za-z0-9._\-+/=]{8,})", "<redacted>" },
	{ R"((?i)(?:api[_-]?key|x-api-key|x-server-key|x-crash-authorization|x-ingest-secret)\s*[:=]\s*\S+)", "<redacted>" },
	{ R"((?i)(?:session|connect\.sid|auth_token|jwt)=[^;\s]+)", "<redacted>" },
	// A start option without "=", also as an item of a printed list.
	{ R"re((?i)((?:^|[^\w\-])--?(?:[a-z0-9]+[_\-])*(?:password|passwd|passphrase|pwd|secret|token|key|credentials?|cookie|otp)["']?(?:[ \t]*[=,][ \t]*|[ \t]+))(?:"[^"\r\n]*"|'[^'\r\n]*'|-?[^\s"',\-][^\s"',]*))re", "$1<redacted>" },
	{ R"re((?i)((?:password|passwd|secret)"?\s*[=:]\s*"?)[^\s"]+)re", "$1<redacted>" },
	// "Unexpected token: X" is how a parser reports an error, so a bare "token:" stays.
	{ R"re((?i)(token\s*=\s*"?)[^\s"&;]+)re", "$1<redacted>" },
	{ R"re((?i)([a-z0-9]+[_-]token"?\s*:\s*"?)[^\s"]+)re", "$1<redacted>" },
	{ R"re((?i)("token"\s*:\s*")[^"]*)re", "$1<redacted>" },
	// Codes for signing in and joining, with or without their name.
	{ R"re((?i)((?:user|lobby|join)[_-]?code"?\s*[=:]\s*"?)[a-z0-9]{4}(?:[-+ ]|%20|%2d)?[a-z0-9]{4}\b)re", "$1<redacted>" },
	{ R"((?i)(?<![\w\-])[BCDFGHJKMNPQRSTVWXZ2-9]{4}-[BCDFGHJKMNPQRSTVWXZ2-9]{4}(?![\w\-]))", "<code>" },
	{ R"([A-Za-z0-9._%+\-]+@[A-Za-z0-9.\-]+\.[A-Za-z]{2,})", "<redacted>" },
	{ R"re((?i)([a-z]:[\\/]+users[\\/]+)[^\\/\r\n"'<>|:*?]+)re", "$1<user>" },
	// The name of a folder on a Mac can have spaces. More than one word counts only when a slash follows.
	{ R"re((/(?:home|Users)/)[^/\s"':<>]+(?:(?: [^/\s"':<>]+){1,3}(?=/))?)re", "$1<user>" },
	// Numbers after "v", "version", "build", "driver" or "engine" are a version, not an address.
	{ R"re((?i)(?:\bv|version|build|driver|engine)["']?\s*[:=]?\s*["']?v?\d+(?:\.\d+)+(*SKIP)(*FAIL)|(?<![\w.\-])(?:(?:25[0-5]|2[0-4]\d|1\d\d|[1-9]?\d)\.){3}(?:25[0-5]|2[0-4]\d|1\d\d|[1-9]?\d)(?![\w\-]|\.\w))re", "<ip>" },
	// Needs a digit, and "::" or eight groups, so that class names and times stay.
	{ R"((?i)(?<![\w:.])(?=[0-9a-f:]*\d)(?:(?:[0-9a-f]{1,4}:){7}[0-9a-f]{1,4}|(?=[23]|f[c-f])(?:(?:[0-9a-f]{1,4}:){1,6}(?::[0-9a-f]{1,4}){1,6}|(?:[0-9a-f]{1,4}:){1,7}:)|:(?::[0-9a-f]{1,4}){1,7})(?![\w:]))", "<ip>" },
};

// Compiled once: a game can add a breadcrumb in every frame. The upload thread
// cleans the log at the same time as the main thread cleans tags.
static std::mutex redact_mutex;
static std::vector<Ref<RegEx>> redact_compiled;

// What this computer knows about its user. No pattern finds a name in the middle of a text.
struct KnownName {
	String name;
	const char *replacement = nullptr;
	bool only_in_paths = false; // Next to a slash. Anywhere else it is more likely an ordinary word.
};
static std::vector<String> known_homes;
static std::vector<KnownName> known_names; // The longest first, so that "sam-pc" goes before "sam".

void release() {
	std::lock_guard<std::mutex> lock(redact_mutex);
	redact_compiled.clear();
	known_homes.clear();
	known_names.clear();
}

// Accounts and computers have such names too, mostly on servers. They say nothing about a person.
static bool _is_ordinary_word(const String &p_name) {
	static const char *const words[] = { "admin", "administrator", "app", "client", "computer", "container", "data", "deck", "default", "desktop", "game", "games", "gamer", "guest", "home", "host", "laptop", "main", "node", "player", "public", "server", "steam", "system", "test", "users", "web", "windows", "worker" };
	for (const char *word : words) {
		if (p_name.nocasecmp_to(word) == 0) {
			return true;
		}
	}
	return false;
}

static void _add_known_name(const String &p_name, const char *p_replacement, bool p_only_in_paths = false) {
	const String name = p_name.strip_edges();
	// A very short name is part of too many words. The others name nobody, and stand in "/root/Main" and "user://".
	if (name.length() < 3 || name.nocasecmp_to("root") == 0 || name.nocasecmp_to("user") == 0 || name.nocasecmp_to("localhost") == 0) {
		return;
	}
	const bool only_in_paths = p_only_in_paths || _is_ordinary_word(name);
	uint32_t at = known_names.size();
	for (uint32_t i = 0; i < known_names.size(); i++) {
		if (known_names[i].name.nocasecmp_to(name) == 0) {
			known_names[i].only_in_paths = known_names[i].only_in_paths && only_in_paths;
			return;
		}
		if (at == known_names.size() && known_names[i].name.length() < name.length()) {
			at = i;
		}
	}
	known_names.insert(known_names.begin() + at, { name, p_replacement, only_in_paths });
}

static void _read_known_names() {
	OS *os = OS::get_singleton();
	for (const char *key : { "USERPROFILE", "HOME" }) {
		const String home = os->get_environment(key).strip_edges().replace("\\", "/").trim_suffix("/");
		// Not a folder right below the root, such as "/root".
		if (home.rfind("/") > 0) {
			known_homes.push_back(home);
			// A folder such as "/srv/game" belongs to a service. Any other can have the name of a person,
			// also "/var/home/jane" or "/nfs/staff/jane".
			const String above = home.get_base_dir().to_lower() + "/";
			bool of_a_service = false;
			for (const char *start : { "/srv/", "/opt/", "/var/", "/usr/", "/app/" }) {
				of_a_service = of_a_service || above.begins_with(start);
			}
			of_a_service = of_a_service && !above.contains("/users/") && !above.contains("/home/");
			_add_known_name(home.get_file(), "<user>", of_a_service);
		}
	}
	for (const char *key : { "USERNAME", "USER", "LOGNAME" }) {
		_add_known_name(os->get_environment(key), "<user>");
	}
	for (const char *key : { "COMPUTERNAME", "HOSTNAME", "USERDOMAIN" }) {
		_add_known_name(os->get_environment(key), "<computer>");
	}
#ifndef _WIN32
	char host[256] = {};
	if (gethostname(host, sizeof(host) - 1) == 0) {
		_add_known_name(String::utf8(host), "<computer>");
		_add_known_name(String::utf8(host).get_slice(".", 0), "<computer>");
	}
#endif
}

static bool _is_letter_or_digit(char32_t p_char) {
	return (p_char >= '0' && p_char <= '9') || lower_char(p_char) != upper_char(p_char);
}

static bool _is_slash(char32_t p_char) {
	return p_char == '/' || p_char == '\\';
}

// Keeps the folders above the home folder, as the rule for "Users" does.
static String _replace_home(const String &p_text, const String &p_home) {
	const int last = p_home.rfind("/") + 1;
	String out;
	int copied = 0;
	for (int start = 0; start < p_text.length(); start++) {
		int at = start;
		int name_at = start;
		bool same = true;
		for (int i = 0; i < p_home.length() && same; i++) {
			if (i == last) {
				name_at = at;
			}
			same = at < p_text.length() && (p_home[i] == '/' ? _is_slash(p_text[at]) : lower_char(p_text[at]) == lower_char(p_home[i]));
			at++;
			// A path in JSON has every backslash twice.
			while (same && p_home[i] == '/' && at < p_text.length() && _is_slash(p_text[at])) {
				at++;
			}
		}
		if (!same || (at < p_text.length() && _is_letter_or_digit(p_text[at]))) {
			continue;
		}
		out += p_text.substr(copied, name_at - copied) + "<user>";
		copied = at;
		start = at - 1;
	}
	return copied == 0 ? p_text : out + p_text.substr(copied);
}

// Whether the name from p_at to p_end stands next to a slash. A path inside the project
// holds only what the developer called it.
static bool _is_in_path(const String &p_text, int p_at, int p_end) {
	if (!(p_at > 0 && _is_slash(p_text[p_at - 1])) && !(p_end < p_text.length() && _is_slash(p_text[p_end]))) {
		return false;
	}
	int start = p_at;
	while (start > 0 && p_at - start < 1024 && !is_space(p_text[start - 1]) && p_text[start - 1] != '"' && p_text[start - 1] != '\'' && p_text[start - 1] != '(' && p_text[start - 1] != '[' && p_text[start - 1] != ',' && p_text[start - 1] != ';') {
		start--;
	}
	return p_text.substr(start, 6) != "res://";
}

static String _replace_name(const String &p_text, const KnownName &p_known) {
	const int length = p_known.name.length();
	String out;
	int copied = 0;
	for (int at = p_text.findn(p_known.name); at >= 0; at = p_text.findn(p_known.name, at + 1)) {
		// Only the whole word: "sam" stays in "sample".
		if (at < copied || (at > 0 && _is_letter_or_digit(p_text[at - 1])) || (at + length < p_text.length() && _is_letter_or_digit(p_text[at + length]))) {
			continue;
		}
		if (p_known.only_in_paths && !_is_in_path(p_text, at, at + length)) {
			continue;
		}
		out += p_text.substr(copied, at - copied) + p_known.replacement;
		copied = at + length;
	}
	return copied == 0 ? p_text : out + p_text.substr(copied);
}

static bool _redact(String &r_text) {
	std::vector<Ref<RegEx>> compiled;
	std::vector<String> homes;
	std::vector<KnownName> names;
	{
		// Only the list is shared. A long log must not hold up the main thread.
		std::lock_guard<std::mutex> lock(redact_mutex);
		if (redact_compiled.empty()) {
			for (const RedactRule &rule : redact_rules) {
				Ref<RegEx> regex = RegEx::create_from_string(rule.pattern);
				if (regex.is_null() || !regex->is_valid()) {
					redact_compiled.clear();
					return false;
				}
				redact_compiled.push_back(regex);
			}
			_read_known_names();
		}
		compiled = redact_compiled;
		homes = known_homes;
		names = known_names;
	}
	for (const String &home : homes) {
		r_text = _replace_home(r_text, home);
	}
	for (uint32_t i = 0; i < compiled.size(); i++) {
		r_text = compiled[i]->sub(r_text, redact_rules[i].replacement, true);
	}
	// Last, so that a name in an email address or a token goes with all of it.
	for (const KnownName &known : names) {
		r_text = _replace_name(r_text, known);
	}
	return true;
}

String text(const String &p_text) {
	String cleaned = p_text;
	// Never keep or send unfiltered content.
	return p_text.is_empty() || _redact(cleaned) ? cleaned : String("<redacted>");
}

static bool _is_secret_key(const String &p_key) {
	static const char *const secret_keys[] = { "password", "passwd", "secret", "token", "authorization", "cookie", "webhook", "apikey", "accesskey", "privatekey", "credential", "otp", "usercode", "lobbycode", "joincode" };
	const String key = p_key.to_lower().replace("_", "").replace("-", "");
	for (const char *secret : secret_keys) {
		if (key.contains(secret)) {
			return true;
		}
	}
	return false;
}

String field(const String &p_name, const String &p_value) {
	if (p_value.is_empty()) {
		return String();
	}
	if (_is_secret_key(p_name)) {
		return "<redacted>";
	}
	// The rules see the name as well: the value of "driver_version" is no IP address.
	const String prefix = p_name + String("=");
	const String cleaned = text(prefix + p_value);
	return cleaned.begins_with(prefix) ? cleaned.substr(prefix.length()) : text(p_value);
}

Variant value(const Variant &p_value, int p_depth) {
	if (p_depth > 32) {
		return Variant();
	}
	switch (p_value.get_type()) {
		case Variant::STRING:
		case Variant::STRING_NAME:
		case Variant::NODE_PATH:
			return text(String(p_value));
		case Variant::DICTIONARY: {
			const Dictionary from = p_value;
			const Array keys = from.keys();
			Dictionary to;
			for (int i = 0; i < keys.size(); i++) {
				const String key = String(keys[i]);
				const Variant item = from[keys[i]];
				const Variant::Type type = item.get_type();
				if (type == Variant::STRING || type == Variant::STRING_NAME) {
					to[text(key)] = field(key, String(item));
				} else if (_is_secret_key(key) && type >= Variant::DICTIONARY) {
					to[text(key)] = "<redacted>";
				} else {
					to[text(key)] = value(item, p_depth + 1);
				}
			}
			return to;
		}
		case Variant::ARRAY:
		case Variant::PACKED_STRING_ARRAY: {
			const Array from = p_value;
			Array to;
			for (int i = 0; i < from.size(); i++) {
				to.push_back(value(from[i], p_depth + 1));
			}
			return to;
		}
		default:
			return p_value;
	}
}

PackedByteArray log(const PackedByteArray &p_data) {
	if (p_data.is_empty()) {
		return PackedByteArray();
	}
	String cleaned = String::utf8(reinterpret_cast<const char *>(p_data.ptr()), p_data.size());
	return _redact(cleaned) ? cleaned.to_utf8_buffer() : PackedByteArray();
}

} // namespace CleanText
