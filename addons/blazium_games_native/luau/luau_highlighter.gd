@tool
extends EditorSyntaxHighlighter
## Colors for Luau in the script editor.

var colors := preload("luau_colors.gd").new()
# For each line, if it starts inside of a --[[ comment ]].
var _inside: Array[bool] = []
var _version := -1


func _get_name() -> String:
	return "Luau"


func _get_supported_languages() -> PackedStringArray:
	return PackedStringArray(["luau", "lua"])


func _get_line_syntax_highlighting(line: int) -> Dictionary:
	var edit := get_text_edit()
	if edit == null:
		return {}
	if edit.get_version() != _version:
		_version = edit.get_version()
		_inside = colors.comment_lines(edit.text)
	return colors.color_line(edit.get_line(line), line < _inside.size() and _inside[line])
