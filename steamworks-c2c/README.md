## Steamworks Cabinet-to-Cabinet matching

A mod for playing Cabinet-to-Cabinet matching over Steam networking.

### Compatibility

To join a lobby, your game version and options must match that of the host.

- CHUNITHM X-VERSE-X
- CHUNITHM Mate

## Installation

1. Download the [latest release] of steamworks-c2c.zip
2. Extract `steamworks_c2c.dll`, `steam_api.dll` and `steam_appid.txt` to your game
folder, where `chusanApp.exe` is (usually the `bin` folder).
3. Update your `start.bat` or `launch.bat` options:

```batchfile
inject_x86.exe -k chusanhook_x86.dll [...] -k steamworks_c2c.dll chusanApp.exe
```

4. If the mod loaded successfully, the in-game overlay can be opened with the Insert
key by default.

[latest release]: https://github.com/beer-psi/chunithm-mods/releases/latest

## Configuration

The key used to open the in-game overlay is configurable. In `segatools.ini`:

```ini
[steamworks]
; This takes one of the virtual-key code values.
; See the Microsoft documentation on Virtual-Key codes for possible values.
; https://learn.microsoft.com/en-us/windows/win32/inputdev/virtual-key-codes
overlay=0x2D

; Additionally log to this file. By default, only logs to segatools console.
logfile=

; Time in seconds to wait when connecting to a cabinet-to-cabinet session.
; The game defaults to 1 second, which can cause issues when doing matches
; over long distances. The mod bumps this up to 10s by default.
connect_timeout=10
```

## Troubleshooting

The mod will output info messages to the console by default. The log level can
be increased by editing `start.bat`/`launch.bat` to add a line before `inject_x86.exe`:

```batchfile
set SPDLOG_LEVEL=steamworks-c2c=debug
```

The `debug` log level will show additional debug logs. The `trace` log level will additionally
log all socket operations done by the game, useful for troubleshooting networking.
