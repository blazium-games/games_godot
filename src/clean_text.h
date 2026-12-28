#pragma once

#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

// Takes names of people and computers, keys, addresses and codes out of a text before it is
// kept or sent. The same rules as in Blazium Engine. The service cleans once more on arrival.
namespace CleanText {

godot::String text(const godot::String &p_text);
// The value of a named field. A field such as "password" keeps nothing.
godot::String field(const godot::String &p_name, const godot::String &p_value);
godot::Variant value(const godot::Variant &p_value, int p_depth = 0);
// Empty when the text could not be cleaned. Uncleaned text is never sent.
godot::PackedByteArray log(const godot::PackedByteArray &p_data);
// Frees what the engine owns, before the extension is unloaded.
void release();

} // namespace CleanText
