# Newtonica Recomp

An unofficial native PC port of **Newtonica** (Field System, 2008), one of the first games on the
iPhone App Store. The original is a 32-bit iPhone OS 2 app and no longer runs on any current iPhone.

This port rebuilds the game's logic in C++ from the original binary and runs it on SDL3 and OpenGL,
with a launcher in the game's own style. **No game files are included:** you need your own copy of the
app (`.ipa` or `newtonica.app`). The art, sound and data tables are read from it on first start.

![Launcher](docs/images/launcher-home.png)

| | |
|---|---|
| ![Gameplay in HD](docs/images/gameplay-hd.png) | ![Audio settings](docs/images/launcher-audio.png) |

## Features
- **Faithful game logic.** Every class and method of the original is reconstructed with the same order
  of operations, constants and float precision. Original quirks are kept; fixes are optional.
- **HD rendering.** The original OpenGL ES 1.1 scene drawn at your screen's resolution with
  anti-aliasing, or at the original 320×480 if you prefer.
- **Windowed, borderless or exclusive fullscreen**, monitor choice, star-field or blurred borders,
  portrait and both landscape layouts (the game rotates its HUD like on the iPhone).
- **Controls:** mouse as your finger, wheel for pinch-zoom, keyboard, touchscreens, and gamepads
  (right stick spins the core, left stick + A taps, triggers zoom, optional motion tilt and rumble).
- **Launcher:** first-run wizard that finds, verifies and imports your copy; display, audio and control
  settings with a live test area; enhancements and accessibility options (all off by default);
  save management (high scores, the suspended game, backups, import from an old iPhone backup or
  from touchHLE); desktop and Start-menu shortcuts.
- **Saves are byte-compatible with the iPhone version** (`newtonica102.dat`).

## Getting started
1. Download a release zip, or build it yourself (below).
2. Start `NewtonicaLauncher.exe`. The wizard asks for your `.ipa` (or the `newtonica.app` folder, or a
   folder containing either), checks it against known file hashes and imports it.
   App Store (encrypted) copies work: only pictures, sounds and data tables are used.
3. Press **play**. You can also start `newtonica.exe` directly; it imports a copy it finds next to it.

## Controls
| Action | Mouse / keyboard | Gamepad |
|---|---|---|
| Touch (buttons, the space chick) | left click | left stick moves the finger, **A** touches |
| Spin the core | drag | right stick: hold to spin, flick to fling |
| Pinch (camera zoom) | mouse wheel, `+` / `-` | triggers |
| Turn the phone (portrait / landscape layouts) | `Q` / `E` | shoulder buttons, or tilt the pad (motion tilt, opt-in) |
| Fullscreen | `F11`, `Alt+Enter` | |
| Screenshot | `F12` | |

## Building (Windows, MSYS2)
```sh
pacman -S --needed mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja mingw-w64-x86_64-sdl3
cmake -S port -B port/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build port/build
```
No game files are needed to build. Details, options and packaging: [docs/BUILD_WINDOWS.md](docs/BUILD_WINDOWS.md).

## Data folder
`%APPDATA%\NewtonicaRecomp\`, or a `data\` folder next to the program when a file named `portable.txt`
is there: `config.json` (settings, see [docs/SETTINGS.md](docs/SETTINGS.md)), `Documents\newtonica102.dat`
(the save), backups, logs, screenshots and the imported game files.

## How it works
- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md): the reconstruction process (Ghidra, the binary's debug
  map and Objective-C metadata), the iPhone API stand-ins, rendering, the run loop.
- [docs/TESTING.md](docs/TESTING.md): test hooks, self-tests and the comparison with the original running
  in the touchHLE emulator.

## Legal
Newtonica, its name, art, sound and design belong to **Field System Inc.** This is an unofficial,
non-commercial preservation project, not affiliated with or endorsed by Field System. It contains no
game files; everything the game needs is read from a copy you own. The project's own code is under the
MIT licence ([LICENSE](LICENSE)); third-party components are listed in
[THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md).
