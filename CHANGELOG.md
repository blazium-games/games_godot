# Changelog

## 0.4.0

- The ZIP with the addon has version 1.17.0 of the addon. When the lobby server refuses a chat message, `BlaziumLobby` has the new signal `chat_rejected(code, message)`. `lobby_failed` still follows with the same text, so an old game works as before. The player stays in the lobby.
- The extension itself did not change.

## 0.3.0

- The ZIP with the addon has version 1.16.0 of the addon. Lobbies work in a browser, and a browser game no longer needs the autoload `BlaziumBridge`.
- **Check this before you update a browser game without that autoload.** Calls that failed with `NO_HOST` before now take effect. `unlock_achievement`, `set_stat`, `set_presence` and `transfer_item` write to the account of the signed-in player, `start_login()` opens the sign-in window, `logout()` signs the player out of the play page, and `report_bug` sends the report. The [notes of the addon](https://github.com/blazium-games/games_plugin/releases/tag/v1.16.0) have the full list.
- The extension itself did not change.

## 0.2.1

- In a school project or a session of a child, bug reports that wait from an earlier session stay on the device, and `BlaziumLauncher.save_bug_report()` keeps no new ones. The SDK library has version 2.4.16.

## 0.2.0

- `BlaziumCrash` also works on iOS, with Godot 4.2 and newer. It saves a minidump when the game crashes on an iPhone or iPad and sends the report at the next start, after the player agreed.
- A crash report on macOS and iOS stays complete when the system does not let the library read one of the threads, for example under Rosetta.

## 0.1.2

- The ZIP with the addon has version 1.14.0 of the addon.
- A player who agreed to crash reports in a window of the addon that named no crash dump is asked again before the extension sends one.

## 0.1.1

- The ZIP with the addon has version 1.13.0 of the addon. It runs in Godot 4.1 and 4.2 without changes, and it counts the first session of a new player in a game with its own consent screen.

## 0.1.0

The first version.

- `BlaziumCrash` saves a minidump when a game made with Godot 4.1 to 4.8 crashes, on Windows x86_64, Linux x86_64 and arm64, macOS and Android. It sends the report to Blazium Games at the next start, after the player agreed.
- Reports about a frozen game on Windows and Linux. They are sent only when the player asks for it.
- `BlaziumLauncher` connects a game with the Blazium launcher, and a dedicated server with Blazium Games, on Windows and Linux x86_64.
- `BlaziumLauncher` has every call of the SDK library.
- `BlaziumGameServer` checks on your own server who a player is, on every system.
- Tools for Luau in the editor: make, test and publish Scripted API and lobby scripts, with colors in the script editor.
- One library for Godot 4.1 to 4.8. The ZIP with the addon has changes that make the addon run in Godot 4.1 and 4.2.
