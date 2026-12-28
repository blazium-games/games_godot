@tool
extends RefCounted
## Finds the colors for the text of a Luau script.

const KEYWORDS := ["and", "break", "continue", "do", "else", "elseif", "end", "export", "false", "for", "function", "if", "in", "local", "nil", "not", "or", "repeat", "return", "self", "then", "true", "type", "until", "while"]
const SERVER_NAMES := ["api", "board", "config", "data", "items", "lobby", "log", "progress", "sapi", "secrets", "std", "system", "t", "webhook"]

var _tokens := RegEx.new()
var colors := {}


func _init() -> void:
	_tokens.compile("(?<comment>--\\[\\[.*?(\\]\\]|$)|--.*$)|(?<text>\"(\\\\.|[^\"\\\\])*(\"|$)|'(\\\\.|[^'\\\\])*('|$)|`(\\\\.|[^`\\\\])*(`|$))|(?<number>\\b(0[xX][0-9a-fA-F_]+|0[bB][01_]+|[0-9][0-9_]*(\\.[0-9_]+)?([eE][+-]?[0-9]+)?)\\b)|(?<word>[A-Za-z_][A-Za-z0-9_]*)(?<call>\\s*\\()?")


func set_colors(settings: Object) -> void:
	for name in ["text_color", "keyword_color", "comment_color", "string_color", "number_color", "function_color", "base_type_color", "symbol_color"]:
		var value = settings.get("text_editor/theme/highlighting/" + name)
		colors[name] = value if value is Color else Color.WHITE


## For each line, if it starts inside of a comment of more than one line.
func comment_lines(text: String) -> Array[bool]:
	var result: Array[bool] = []
	var inside := false
	for line in text.split("\n"):
		result.append(inside)
		if inside:
			inside = not line.contains("]]")
		else:
			var at := line.find("--[[")
			inside = at >= 0 and line.find("]]", at) < 0
	return result


func color_line(text: String, inside: bool = false) -> Dictionary:
	var result := {}
	var start := 0
	if inside:
		result[0] = {"color": colors.get("comment_color", Color.GRAY)}
		start = text.find("]]")
		if start < 0:
			return result
		start += 2
		result[start] = {"color": colors.get("symbol_color", Color.WHITE)}
	else:
		result[0] = {"color": colors.get("symbol_color", Color.WHITE)}
	for found in _tokens.search_all(text, start):
		var kind := "text_color"
		if found.get_start("comment") >= 0:
			kind = "comment_color"
		elif found.get_start("text") >= 0:
			kind = "string_color"
		elif found.get_start("number") >= 0:
			kind = "number_color"
		elif found.get_string("word") in KEYWORDS:
			kind = "keyword_color"
		elif found.get_string("word") in SERVER_NAMES:
			kind = "base_type_color"
		elif found.get_start("call") >= 0:
			kind = "function_color"
		var end := found.get_end("word") if found.get_start("word") >= 0 else found.get_end()
		result[found.get_start()] = {"color": colors.get(kind, Color.WHITE)}
		if end < text.length():
			result[end] = {"color": colors.get("symbol_color", Color.WHITE)}
	return result
