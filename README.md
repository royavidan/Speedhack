# Speedhack

A lightweight Windows C speedhack suite supporting both 32-bit (`x86`) and 64-bit (`x64`) processes, consisting of a time-hooking DLL, a CLI DLL injector/ejector, and a background system-tray controller with global hotkeys.

## Features

- **32-bit & 64-bit Process Support**: Automatically detects the architecture of the active foreground window and injects the matching DLL.
- **Smooth Time Continuity Across Unload**: Preserves accumulated time offsets in a process-local persistent stub (`PersistentState`) when the DLL is ejected (`FreeLibrary`), preventing sudden time jumps.
- **Hooked Windows Time APIs**:
  - `GetTickCount`
  - `GetTickCount64`
  - `QueryPerformanceCounter`
  - `GetSystemTime`
  - `GetDoubleClickTime` (for making sure that double clicking won't require the user to press twice as fast).
- **Global Hotkey Controller**: Runs quietly in the system tray and cleanly ejects all injected DLLs on exit.
- **Optional On-Screen Overlay**: Configurable semi-transparent status badge (disabled by default).

## Prerequisites

- **Windows** (x64 recommended for building both 32-bit and 64-bit targets)
- **MinGW-w64 / GCC**:
  - `gcc` (32-bit / `-m32` capable)
  - `x86_64-w64-mingw32-gcc` (64-bit)
  - `llvm-windres` (for compiling `MainApp/resource.rc`)
  - `mingw32-make`

## Building

From the repository root:

```bash
# Build all release and debug targets
mingw32-make all

# Build only release binaries
mingw32-make release

# Build only debug binaries (*-debug.exe / *-debug.dll)
mingw32-make debug

# Build individual components
mingw32-make dll
mingw32-make injector
mingw32-make app

# Clean build artifacts
mingw32-make clean
```

### Build Outputs

| Component | Release Binaries | Debug Binaries |
| --- | --- | --- |
| **SpeedhackDLL** | `SpeedhackDLL/speedhack32.dll`, `SpeedhackDLL/speedhack64.dll` | `SpeedhackDLL/speedhack32-debug.dll`, `SpeedhackDLL/speedhack64-debug.dll` |
| **Injector** | `Injector/injector32.exe`, `Injector/injector64.exe` | `Injector/injector32-debug.exe`, `Injector/injector64-debug.exe` |
| **MainApp** | `MainApp/speedhack.exe` | `MainApp/speedhack-debug.exe` |

#### Configuration (`speedhack.properties`)

All action hotkeys and runtime settings are configured in `speedhack.properties`:

| Property | Default | Description |
| --- | --- | --- |
| `key.toggle.inject` | `F20` | Hotkey to toggle speedhack injection on the active foreground process |
| `key.speed.up` | `F21` | Hotkey to increase speed of the injected foreground process |
| `key.speed.down` | `F22` | Hotkey to decrease speed of the injected foreground process |
| `key.agy.shortcut` | `F19` | Hotkey to send `Enter` + `Ctrl+K` to a running `agy.exe` in the background |
| `speed.step` | `0.25` | Speed increment/decrement amount for `key.speed.up` / `key.speed.down` |
| `initial.speed` | `2.0` | Initial speed multiplier applied right after injecting into a process |
| `overlay.enabled` | `false` | Enable or disable on-screen overlay alerts |
| `overlay.duration.ms` | `2000` | Overlay fade-out duration in milliseconds (`100`–`60000`) |
| `overlay.alpha` | `220` | Maximum overlay opacity (`1`–`255`) |
| `overlay.width` | `340` | Overlay width in pixels (`80`–`2000`) |
| `overlay.height` | `64` | Overlay height in pixels (`24`–`500`) |
| `overlay.top.offset` | `28` | Distance from top of monitor in pixels (`0`–`2000`) |
| `agy.hotkey.enabled` | `true` | Enable or disable the `key.agy.shortcut` action |
| `debounce.ms` | `180` | Minimum interval in milliseconds between repeated hotkey triggers |
| `poll.interval.ms` | `25` | Hotkey polling timer interval in milliseconds (`5`–`1000`) |

Hotkey values support function keys (`F1`–`F24`), letters/digits (`A`–`Z`, `0`–`9`), named keys (`INSERT`, `DELETE`, `HOME`, `END`, `PAGEUP`, `PAGEDOWN`, `UP`, `DOWN`, `LEFT`, `RIGHT`, `SPACE`, `TAB`, `ENTER`, `ESC`, `PAUSE`, `NUMPAD0`–`NUMPAD9`, `PLUS`, `MINUS`, etc.), optional modifiers (`CTRL+`, `ALT+`, `SHIFT+`, `WIN+`), or numeric Windows virtual-key codes (`0x..` or decimal `1`–`254`).

#### Command-Line Overrides

```text
speedhack.exe [--overlay | --no-overlay] [--speed-step <value> | --speed-step=<value>]
```

- `--overlay` / `--overlay=true` / `--overlay=1` / `--overlay=on`: Override `overlay.enabled` to `true`.
- `--no-overlay` / `--overlay=false` / `--overlay=0` / `--overlay=off`: Override `overlay.enabled` to `false`.
- `--speed-step <value>` / `--speed-step=<value>`: Override `speed.step`.

### Standalone Injector (`Injector/injector{32,64}.exe`)

The injector can also be invoked directly from the command line:

```bash
# Inject into a target PID (returns the loaded module handle as the exit code)
injector64.exe <PID>

# Eject a previously injected DLL by its module handle
injector64.exe <PID> <HMODULE>
```

## Disclaimer

This software is intended for educational purposes, debugging, and single-player experimentation. Do not use it to gain an unfair advantage in multiplayer games or violate any software's terms of service.

## License

This project is licensed under the MIT License — see [LICENSE.md](LICENSE.md) for details.
