# Changelog

## 0.1.0

The first version.

- `BlaziumCrash` saves a minidump when a game made with Godot 4.3 or newer crashes, on Windows x86_64, Linux x86_64 and arm64, and macOS. It sends the report to Blazium Games at the next start, after the player agreed.
- Reports about a frozen game on Windows and Linux. They are sent only when the player asks for it.
- `BlaziumLauncher` connects a game with the Blazium launcher, and a dedicated server with Blazium Games, on Windows and Linux x86_64.
