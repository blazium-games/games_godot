class_name BlaziumGameServer
extends Node
## Checks on your own server who a player is. It works on every system, also where the native library
## has no version. Keep the server key on the server, and never put it into the game.

const API := "https://api.blazium.online/api/v1"

## Only for tests with a service of your own.
var api := API


## Asks who sent this token. The player's game gets it with request_scoped_token("server") or
## BlaziumLauncher.request_token("server"), and it works once.
## Returns {"ok": true, "user_uid", "game_uid"} or {"ok": false, "code", "error"}.
func verify_player(server_key: String, token: String) -> Dictionary:
	if OS.has_feature("web"):
		return _error("NOT_SUPPORTED", "A browser game cannot check players.")
	if server_key.strip_edges() == "" or token.strip_edges() == "":
		return _error("bad_request", "A server key and a token are needed.")
	for text in [server_key, token]:
		if text.contains("\n") or text.contains("\r"):
			return _error("bad_request", "The server key or the token has a line break.")
	if not is_inside_tree():
		return _error("bad_request", "Add the node to the scene first.")
	var http := HTTPRequest.new()
	http.timeout = 15.0
	http.max_redirects = 0
	add_child(http)
	var headers := PackedStringArray(["Content-Type: application/json", "Accept: application/json", "X-Server-Key: " + server_key])
	if http.request(api + "/server/verify-player", headers, HTTPClient.METHOD_POST, JSON.stringify({"token": token})) != OK:
		http.queue_free()
		return _error("service_unavailable", "The Blazium service could not be reached.")
	var answer: Array = await http.request_completed
	http.queue_free()
	if answer[0] != HTTPRequest.RESULT_SUCCESS:
		return _error("service_unavailable", "The Blazium service could not be reached.")
	var status: int = answer[1]
	var json := JSON.new()
	var body := {}
	if json.parse((answer[3] as PackedByteArray).get_string_from_utf8()) == OK and json.data is Dictionary:
		body = json.data
	var data: Dictionary = body["data"] if body.get("data") is Dictionary else body
	var user := str(data.get("user_uid", ""))
	if status < 200 or status >= 300 or user == "":
		var message := str(body.get("message", ""))
		return _error("already_used" if status == 409 else "refused", message if message != "" else "The token was refused.")
	return {"ok": true, "user_uid": user, "game_uid": str(data.get("game_uid", ""))}


func _error(code: String, message: String) -> Dictionary:
	return {"ok": false, "code": code, "error": message}
