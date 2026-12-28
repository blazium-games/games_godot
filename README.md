# Blazium Games for Godot

The [Blazium Games](https://blazium.games) SDK for games made with standard [Godot](https://godotengine.org) 4.1 to 4.8. This GDExtension reports crashes with a minidump, connects your game with the Blazium launcher and your dedicated server with Blazium Games, and brings tools for Luau server scripts into the editor. Together with the Blazium Games addon, which lies in the same ZIP, it also has sign-in, lobbies, the Scripted API, analytics, remote config, bug reports and more. You need no server of your own for crash reports and no custom build of Godot.

[All features, compared with the plugins for Unity, Unreal and Defold](docs/FEATURES.md)

| | Windows x86_64 | Linux x86_64 | Linux arm64 | macOS | Android | iOS (Godot 4.2+) |
| --- | --- | --- | --- | --- | --- | --- |
| Crashes, on every thread | yes | yes | yes | yes | yes | yes |
| Frozen games | yes | yes | yes | no | no | no |
| `BlaziumLauncher` | yes | yes | no | no | no | no |
| The addon and `BlaziumGameServer` | yes | yes | yes | yes | yes | yes |
| The Luau tools in the editor | yes | yes | yes | yes | | |

On Linux it needs glibc 2.35 or newer (Ubuntu 22.04, Debian 12). On Android it has versions for arm64, arm32 and x86_64. The library has no version for the web. The addon works there.

## Which versions of Godot?

One library serves all of them. Every change is tested with games that the official Godot exported, with its release and its debug template: the newest release of each version from 4.1 to 4.8 on every system of the table (macOS on Apple silicon), and every other release from 4.1 on with Linux x86_64. That is each of the 22 releases. The newest release of each version is also tested in an Android emulator, and from 4.2 on in the iPhone simulator. No test ran on a real phone yet, so try a crash on yours before you publish. Godot 4.1 has no official build for Linux arm64.

- **Godot 4.0 does not work.** Godot changed the interface for extensions in 4.1, and 4.0 cannot load an extension that is made for the new one.
- **Godot 3 does not work.** It has another system (GDNative) and another script language version.
- **On iOS the extension needs Godot 4.2 or newer.** Godot 4.1 cannot load a library that is a part of an iOS app, so an iOS game made with it can only use the addon.
- **In Godot 4.1 and 4.2** the addon does not keep a player signed in after the game ends, because these versions cannot reach the password store of the system. The player signs in again. The help pages of `BlaziumCrash` and `BlaziumLauncher` are missing in the editor too.

## Which package do I need?

Each [release](https://github.com/blazium-games/games_godot/releases) has two:

- **`blazium_games_godot-<version>.zip`**: this extension together with the [Blazium Games addon](https://github.com/blazium-games/games_plugin). The addon has sign-in, lobbies, analytics, script errors, bug reports, remote config and a ready consent window. Take this one for a new project.
- **`blazium_games_native-<version>.zip`**: only this extension. Take it when you have the addon already, or need only crash reports.

Lobby chat uses the bundled addon. `BlaziumLauncher` has no chat send method. With an addon that provides the `chat_rejected` signal, a refused message emits `BlaziumLobby.chat_rejected(code, message)` and then the existing `lobby_failed(message)` for compatibility. Show the refusal once and keep the player in the lobby. On older addons, only show a join error while a join is pending.

The extension does not replace the addon. It lies in its own folder, `addons/blazium_games_native`, and changes nothing in a project that uses the addon.

[Blazium Engine](https://blazium.app), powered by Godot, reports crashes by itself. There the extension stays quiet, so a project can move between the two.

## Set up

1. Unpack the ZIP into your project folder and restart the editor.
2. Open **Project > Project Settings > Blazium > Game** and set **Game UID**. It is on your game's page on blazium.games.
3. Upload a build, so that Blazium Games knows its build ID. See **The build ID** below.
4. Ask the player, and save the answer:

   ```gdscript
   BlaziumCrash.set_consent(true) # Or false. Do this once, after the player chose.
   ```

   With the addon, use its consent window or `$BlaziumGames.set_consent(...)` instead. The extension reads the same answer.
5. Export the game, start it, and crash it on purpose:

   ```gdscript
   BlaziumCrash.induce_crash()
   ```

6. Start the game again. The report is sent, and you find it under **Crashes** of your game.

It is off in the editor and in a game that you start with Play. `BlaziumCrash.get_status()` says why nothing is saved. The class is described in the editor's help (F1, `BlaziumCrash`).

On platforms without the extension, the name `BlaziumCrash` does not exist and a script that uses it does not load. If you also export for the web, or for iOS with Godot 4.1, write:

```gdscript
var crash = Engine.get_singleton("BlaziumCrash") if Engine.has_singleton("BlaziumCrash") else null
if crash:
    crash.set_consent(true)
```

### Android and iOS

- Set `blazium/game/build_id` in the project settings, or call `BlaziumCrash.configure("", build_id)`. A phone has no `.blazium-build.yml` beside the game.
- Godot writes a log only on computers. Turn on **Debug > File Logging > Enable File Logging** to have the log in the reports from phones.
- On Android, turn on the permission **Internet** in the export preset.
- On iOS the library becomes a part of your app. Its functions, and those of Godot, get their names from the symbols of your app (`dSYM`).

## What a report contains

Nothing is saved or sent before the player said yes. After a no, the waiting reports are deleted.

- The minidump: the call stacks and registers of all threads, the names of the loaded libraries, and small pieces of memory around the stacks. Turn it off with `include_dump`; the dump then stays on the device until the report is sent, and the report has no call stack.
- The game's name, version, build ID and channel, the Godot version, the system, and the time of the crash.
- The last 64 KiB of the log. Turn it off with `include_log`.
- The names of the processor, graphics card and driver. Turn it off with `include_system_info`.
- Only when you turn on `capture_context`: the scene, frame rate, memory use, and the steps and tags that you set with `add_breadcrumb()` and `set_tag()`.

User names, computer names, home folders, email and network addresses, and keys are removed from the log and from your texts before sending. The minidump is not changed, so a path inside it can contain a user name. Tell your players about crash reports in your privacy policy.

## Settings

All are under `blazium/crash/` in the project settings.

| Setting | Default | |
| --- | --- | --- |
| `enabled` | on | |
| `send` | At the Next Start | **With the Crash Window** opens the [Blazium crash window](https://github.com/blazium-games/blazium_crash_reporter) when its program `crash_reporter` lies beside the game. **Only When the Game Asks** leaves it to `send_report()` and `send_pending()`. |
| `include_dump` | on | Without it, reports never use the crash window. |
| `include_log`, `log_kb` | on, 64 | |
| `include_system_info` | on | |
| `capture_context` | off | |
| `detect_freezes` | off | Saves a report when the main thread stands still for 5 seconds. |
| `max_reports`, `retain_days` | 10, 30 | What waits on the player's device. |
| `build_channel`, `contact_url`, `privacy_policy_url` | | Shown with the report. |
| `crash_window`, `endpoint` | | For special setups. |

**The build ID** has to be the ID of a build that you uploaded to Blazium Games. The service refuses a report with another one: `HTTP 403: Unknown build id for this app`. The report then stays on the player's device for the next try. The ID comes from `.blazium-build.yml` beside the game, which the Blazium command line tool writes, or from `blazium/game/build_id` in the project settings, or from `BlaziumCrash.configure()`. Without any of them the game's version is sent, which the service does not know.

### Frozen games

A report about a freeze is never sent by itself. Ask the player at the next start:

```gdscript
func _ready() -> void:
    BlaziumCrash.freeze_report_ready.connect(_on_freeze_report_ready)

func _on_freeze_report_ready(id: String) -> void:
    if await ask_player("The game froze last time. Send a report?"): # Your own window.
        BlaziumCrash.send_report(id)
    else:
        BlaziumCrash.discard_report(id)
```

## Names of functions in the call stack

- **This extension and your own extensions:** upload the symbols with your build. Those of this extension are in `blazium_games_native-<version>-symbols.zip`.
- **Godot itself:** the official export templates have no public symbols, so their part of the stack shows addresses. To see names there, [compile your own templates](https://docs.godotengine.org/en/stable/contributing/development/compiling/index.html) with `debug_symbols=yes` and upload their symbols.
- **GDScript:** an error in a script does not crash the game, so it makes no minidump. The addon reports script errors with `report_errors`.

Lines of `print()` that Godot had not written to the log file yet are missing after a crash. Turn on **Application > Run > Flush stdout on Print** when you need the last lines.

## Luau: Scripted API and scripted lobbies

Turn on **Blazium Luau Tools** in **Project > Project Settings > Plugins**. **Project > Tools > Blazium Luau** then makes the first scripts, tests them, shows their logs and publishes them. The script editor colors `.luau` files, and the types for your code editor lie in `res://blazium/types`.

The menu runs [chauffeur](https://docs.blazium.games/docs/cli), the command line tool of Blazium Games. Set its path in **Editor Settings > Blazium > Luau** if it is not in your `PATH`. Its key comes from your system (`BLAZIUM_ACCESS_TOKEN` and `BLAZIUM_SECRET_KEY`), and the plugin does not read or save it. Publishing always asks first. A test of the Scripted API needs the program that chauffeur calls the games_sapi binary; without it, chauffeur says so.

The game calls your functions with the `BlaziumSapi` node of the addon.

## Launcher and dedicated servers

`BlaziumLauncher` uses the library of the [Blazium Games SDK](https://github.com/blazium-games/games_sdk), which lies in the ZIP. Every call works without the launcher too and then returns `ok = false`.

```gdscript
var answer := BlaziumLauncher.init()
if answer.ok and BlaziumLauncher.is_logged_on():
    print("Hello ", BlaziumLauncher.get_display_name())
    BlaziumLauncher.unlock_achievement("first_start")
```

Its calls cover sign-in, achievements, stats, items, lobbies, ICE servers, bug reports, analytics, consent and remote config. The addon has them too and needs no launcher, so use the addon first, and use one of the two for each feature: events that you send through both count twice.

A dedicated server checks who a player is with `BlaziumGameServer`. It works on every system:

```gdscript
var server := BlaziumGameServer.new()
add_child(server)
var player := await server.verify_player(server_key, token_from_the_player)
if player.ok:
    print("This is ", player.user_uid)
```

The token comes from `request_scoped_token("server")` of the addon, or `BlaziumLauncher.request_token("server")`, in the player's game, and works once. Keep the server key on the server and out of the project. With `BlaziumLauncher.init_server(port, version)` the server can also give achievements and stats. For crash reports of the server, the operator decides: call `BlaziumCrash.set_consent(true)` in the server's own script.

## Known limits

- The Windows library is not signed.
- On macOS a frozen game makes no report, because an open menu also stops the frames of a healthy game. The library has only an ad-hoc signature. Sign it together with your game.
- On Android and iOS a frozen game makes no report, because the system stops the frames of a game in the background.
- Godot 4.1 and 4.2 print a message about `editor_help_load_xml_from_utf8_chars` at the start. It is harmless.
- Godot 4.3 and older print one message about a missing PDB file when it opens the editor on Windows. It is harmless.
- When Godot 4.1 to 4.3 opens the project for the first time, it can say that `BlaziumCrash` is unknown. Restart the editor once.
- A game with its own `MainLoop` instead of `SceneTree` saves crashes, but it must call `send_pending()` itself, and `report_sent` does not arrive.

## Build it yourself

You need Python 3, [SCons](https://scons.org) and a C++17 compiler.

```sh
git clone --recurse-submodules https://github.com/blazium-games/games_godot
cd games_godot
scons
python tools/package.py --platforms windows   # Or linux, linux-arm64, macos, android, ios.
python tests/run_tests.py --godot 4.8
```

The test downloads the official Godot, exports a small game, crashes it in several ways and checks what arrives at a service on your computer. `addons/blazium_games_native/bin` then has the library for your system. For Android, run `scons platform=android arch=arm64` with `ANDROID_HOME` set. For iOS, run `sh tools/build_ios.sh` on a Mac.

To release, write the version into `VERSION` and `CHANGELOG.md`, and push the tag `v<version>`. The workflow builds and tests everything again before it publishes.

## Help and license

Report problems at [blazium-games/support](https://github.com/blazium-games/support/issues/new/choose), and security problems as [SECURITY.md](SECURITY.md) says.

The code is under the [MIT license](LICENSE). [THIRD_PARTY.md](THIRD_PARTY.md) lists the other parts. The SDK library in the ZIP is under its own agreement and may be shipped unchanged with your game.
