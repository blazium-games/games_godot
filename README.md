# Blazium Games for Godot, native extension

Crash reports for games made with standard [Godot](https://godotengine.org) 4.3 and newer. When your game crashes, this GDExtension saves a minidump and sends it to your game's page on [Blazium Games](https://blazium.games) at the next start. You need no server of your own and no custom build of Godot.

| | Windows x86_64 | Linux x86_64 | Linux arm64 | macOS |
| --- | --- | --- | --- | --- |
| Crashes, on every thread | yes | yes | yes | yes |
| Frozen games | yes | yes | yes | no |
| Launcher and dedicated servers | yes | yes | no | no |

On Linux it needs glibc 2.35 or newer (Ubuntu 22.04, Debian 12). There is no version for Android, iOS and the web yet. Every change is tested with games that the official Godot 4.3 and 4.8 exported, on each system of the table (macOS on Apple silicon).

## Which package do I need?

Each [release](https://github.com/blazium-games/games_godot/releases) has two:

- **`blazium_games_godot-<version>.zip`**: this extension together with the [Blazium Games addon](https://github.com/blazium-games/games_plugin). The addon has sign-in, lobbies, analytics, script errors, bug reports, remote config and a ready consent window. Take this one for a new project.
- **`blazium_games_native-<version>.zip`**: only this extension. Take it when you have the addon already, or need only crash reports.

The extension does not replace the addon. It lies in its own folder, `addons/blazium_games_native`, and changes nothing in a project that uses the addon.

[Blazium Engine](https://blazium.app), powered by Godot, reports crashes by itself. There the extension stays quiet, so a project can move between the two.

## Set up

1. Unpack the ZIP into your project folder and restart the editor.
2. Open **Project > Project Settings > Blazium > Game** and set **Game UID**. It is on your game's page on blazium.games.
3. Ask the player, and save the answer:

   ```gdscript
   BlaziumCrash.set_consent(true) # Or false. Do this once, after the player chose.
   ```

   With the addon, use its consent window or `$BlaziumGames.set_consent(...)` instead. The extension reads the same answer.
4. Export the game, start it, and crash it on purpose:

   ```gdscript
   BlaziumCrash.induce_crash()
   ```

5. Start the game again. The report is sent, and you find it under **Crashes** of your game.

It is off in the editor and in a game that you start with Play. `BlaziumCrash.get_status()` says why nothing is saved. The class is described in the editor's help (F1, `BlaziumCrash`).

On platforms without the extension, the name `BlaziumCrash` does not exist and a script that uses it does not load. If you also export for the web or a phone, write:

```gdscript
var crash = Engine.get_singleton("BlaziumCrash") if Engine.has_singleton("BlaziumCrash") else null
if crash:
    crash.set_consent(true)
```

## What a report contains

Nothing is saved or sent before the player said yes. After a no, the waiting reports are deleted.

- The minidump: the call stacks and registers of all threads, the names of the loaded libraries, and small pieces of memory around the stacks.
- The game's name, version, build ID and channel, the Godot version, the system, and the time of the crash.
- The last 64 KiB of the log. Turn it off with `include_log`.
- The language, the names of the processor, graphics card and driver, the window's size and whether it was in front. Turn it off with `include_system_info`.
- Only when you turn on `capture_context`: the scene, frame rate, memory use, and the steps and tags that you set with `add_breadcrumb()` and `set_tag()`.

User names, computer names, home folders, email and network addresses, and keys are removed from the log and from your texts before sending. The minidump is not changed, so a path inside it can contain a user name. Tell your players about crash reports in your privacy policy.

## Settings

All are under `blazium/crash/` in the project settings.

| Setting | Default | |
| --- | --- | --- |
| `enabled` | on | |
| `send` | At the Next Start | **With the Crash Window** opens the [Blazium crash window](https://github.com/blazium-games/blazium_crash_reporter) when its program `crash_reporter` lies beside the game. **Only When the Game Asks** leaves it to `send_report()` and `send_pending()`. |
| `include_log`, `log_kb` | on, 64 | |
| `include_system_info` | on | |
| `capture_context` | off | |
| `detect_freezes` | off | Saves a report when the main thread stands still for 5 seconds. |
| `max_reports`, `retain_days` | 10, 30 | What waits on the player's device. |
| `build_channel`, `contact_url`, `privacy_policy_url` | | Shown with the report. |
| `crash_window`, `endpoint` | | For special setups. |

The build ID comes from `.blazium-build.yml` beside the game, which the Blazium command line tool writes. Without that file it is `blazium/game/build_id`, and then the game's version.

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

## Launcher and dedicated servers

`BlaziumLauncher` uses the library of the [Blazium Games SDK](https://github.com/blazium-games/games_sdk), which lies in the ZIP. Every call works without the launcher too and then returns `ok = false`.

```gdscript
var answer := BlaziumLauncher.init()
if answer.ok and BlaziumLauncher.is_logged_on():
    print("Hello ", BlaziumLauncher.get_display_name())
    BlaziumLauncher.unlock_achievement("first_start")
```

A dedicated server calls `init_server(port, version)` and checks a player with `server_verify_player(server_key, token)`, where the token comes from `BlaziumLauncher.request_token("server")` in the player's game. Keep the server key on the server and out of the project. For crash reports of the server, the operator decides: call `BlaziumCrash.set_consent(true)` in the server's own script.

## Known limits

- The Windows library is not signed.
- On macOS a frozen game makes no report, because an open menu also stops the frames of a healthy game. The library has only an ad-hoc signature. Sign it together with your game.
- Godot 4.3 prints one message about a missing PDB file when it opens the editor on Windows. It is harmless.
- When Godot 4.3 opens the project for the first time, it can say that `BlaziumCrash` is unknown. Restart the editor once.
- A game with its own `MainLoop` instead of `SceneTree` saves crashes, but it must call `send_pending()` itself, and `report_sent` does not arrive.

## Build it yourself

You need Python 3, [SCons](https://scons.org) and a C++17 compiler.

```sh
git clone --recurse-submodules https://github.com/blazium-games/games_godot
cd games_godot
scons
python tools/package.py --platforms windows   # Or linux, linux-arm64, macos.
python tests/run_tests.py --godot 4.8
```

The test downloads the official Godot, exports a small game, crashes it in several ways and checks what arrives at a service on your computer. `addons/blazium_games_native/bin` then has the library for your system.

To release, write the version into `VERSION` and `CHANGELOG.md`, and push the tag `v<version>`. The workflow builds and tests everything again before it publishes.

## Help and license

Report problems at [blazium-games/support](https://github.com/blazium-games/support/issues/new/choose), and security problems as [SECURITY.md](SECURITY.md) says.

The code is under the [MIT license](LICENSE). [THIRD_PARTY.md](THIRD_PARTY.md) lists the other parts. The SDK library in the ZIP is under its own agreement and may be shipped unchanged with your game.
