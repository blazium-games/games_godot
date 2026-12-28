# Features, compared with the other plugins

What a game made with Godot gets from `blazium_games_godot-<version>.zip`, next to the Blazium Games plugins for [Unity](https://github.com/blazium-games/games_unity), [Unreal](https://github.com/blazium-games/games_unreal) and [Defold](https://github.com/blazium-games/games_defold). The ZIP has two parts:

- **Addon**: the scripts in `addons/blazium_games`. They work on every system that Godot exports to, with and without the launcher.
- **Extension**: `addons/blazium_games_native`, with `BlaziumCrash`, `BlaziumLauncher`, `BlaziumGameServer` and the Luau tools. `BlaziumLauncher` has the calls of the [SDK library](https://github.com/blazium-games/games_sdk) and needs Windows or Linux on x86_64.

| Feature | Godot | Where in Godot | Unity | Unreal | Defold |
| --- | --- | --- | --- | --- | --- |
| Sign-in with the launcher | yes | Addon, `BlaziumLauncher` | yes | yes | yes |
| Sign-in in the browser, without the launcher | yes | Addon, `BlaziumLauncher` | yes | yes | yes |
| Sign-in with Steam | yes | Addon, `BlaziumLauncher` | yes | yes | yes |
| Tokens for your server, the Scripted API and lobbies | yes | Addon, `BlaziumLauncher` | yes | yes | yes |
| Lobbies: create, join, leave, seat | yes | Addon, `BlaziumLauncher` | yes | yes | yes |
| Lobbies: list, chat, ready, kick, start, actions of your lobby script | yes | Addon | in the browser | in the browser | yes |
| ICE servers for connections between players | yes | Addon, `BlaziumLauncher` | yes | yes | yes |
| Scripted API: call your Luau functions | yes | Addon | yes | yes | yes |
| Luau: write, color, test and publish server scripts in the editor | yes | Extension | no | no | no |
| Achievements and stats | yes | Addon, `BlaziumLauncher` | yes | yes | yes |
| Items: transfer, sockets, stats, use | yes | Addon, `BlaziumLauncher` | yes | yes | yes |
| Presence, patch notices, ownership | yes | Addon, `BlaziumLauncher` | yes | yes | yes |
| Analytics: levels, currency, items, purchases, ads, sessions | yes | Addon, `BlaziumLauncher` | yes | yes | yes |
| Performance numbers | yes | Addon | yes | yes | no |
| Remote config and experiments | yes | Addon, `BlaziumLauncher` | yes | yes | no |
| Test mode for events | yes | Addon | yes | yes | yes |
| Consent for each kind of data | yes | Addon, `BlaziumCrash`, `BlaziumLauncher` | yes | yes | yes |
| Ready consent window | yes | Addon | no | no | yes |
| Bug reports with a ready form | yes | Addon, `BlaziumLauncher` | yes | yes | yes |
| Errors in scripts | yes | Addon | yes | no | no |
| **Crashes with a minidump** | yes | `BlaziumCrash` | no | no | no |
| Frozen games | Windows, Linux | `BlaziumCrash` | no | no | no |
| Dedicated server: check a player | yes | `BlaziumGameServer`, `BlaziumLauncher` | yes | yes | no |
| Dedicated server: achievements, stats, events | yes | Addon, `BlaziumLauncher` | yes | yes | yes |
| Mods | yes | Addon | no | no | no |

"No" means that the plugin has no call of its own for it. It does not mean that the platform lacks it.

## Luau

Luau is the language of the scripts that run on Blazium's servers: [Scripted API](https://docs.blazium.games/docs/scriptable) functions and scripted lobbies. No plugin runs Luau inside the game, and this one does not either. Your game calls the scripts through the addon, and the editor tools help you write and publish them.
