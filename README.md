# Egg Island Tri

A PC port of **Adventure Island 3** (NES, Hudson Soft, 1992) for Windows and Linux: widescreen (16:9 or as wide as the
window), a launcher with every setting, gamepad support, save states, rewind, fast forward and optional enhancements.

**No game code or data is included.** You need your own dump of the cartridge (Adventure Island 3, NES, USA): the
program checks it by the CRC32 of its PRG data (`06B0556C`) and runs the game's code from it.
This is an unofficial fan project, not affiliated with or endorsed by the rights holders.

## Download
Get the latest version from [Releases](https://github.com/DavLink/egg-island-tri/releases/latest):
- **Windows:** `EggIslandTri-X.Y.Z-windows-x64.zip`. Unzip it anywhere and start `EggIslandTri.exe`.
- **Linux:** `EggIslandTri-X.Y.Z-linux-x64.tar.gz` (x86-64, glibc 2.27 or newer). Extract it and start `./EggIslandTri`.

The first time, choose your ROM in the launcher (or drop the `.nes` on the window). **Search updates** in the launcher
installs new versions when you want.

## Features
- **Widescreen:** 16:9 (426x240), or Auto, which follows the shape of the window. The extra columns are the real level;
  enemies appear and react at the NES's distances. Off, the game runs exactly as on the console.
- **Launcher and pause menu:** window size, pixel scaling (sharp, sharp fill, smooth, stretch), VSync, sound, FPS counter,
  rewind, remappable keys and gamepad hotkeys, English and Spanish.
- **Enhancements** (all off by default): the whole world map (the 8 islands joined into one, Start looks around it);
  start with 99 lives.
- **Fixes:** no sprite flicker, no half-drawn tiles at the picture's edges while scrolling.

## Controls (defaults)
W A S D or the arrows move · L jump (A) · K attack (B) · Enter Start · Right Shift Select · Esc pause menu ·
F5 / F9 save / load state · F2 reset · F6 FPS · F7 sprite limit · F8 widescreen · F11 fullscreen ·
Backspace (hold) rewind · Tab (hold) fast forward.
Gamepad: D-pad or stick, A/B jump, X/Y attack, Start, Back = Select, LB rewind, RB save state, R3 load state.

## Building from source
Requirements: Python 3, `curl` and `tar`; [zig](https://ziglang.org/) 0.17 for Windows; Docker for Linux.

```
sh port/get_third_party.sh            # SDL2, stb and fonts into port/third_party/
sh port/build.sh --release 1.0.0      # Windows release: port/dist/EggIslandTri-1.0.0-windows-x64.zip (no ROM needed)
sh port/build_linux.sh --release 1.0.0
```

The releases run the game on the included 6502 interpreter. `sh port/build.sh path/to/your.nes` also builds the
development programs, which recompile the ROM's code to C on your machine (`port/recomp.py` → `port/gen/`): that code
is generated from the game, so keep it to yourself.

## Layout
- `port/`: runtime (`cpu.c`, `nes.c`, `apu.c`), widescreen (`widescreen.c`, `ws_hooks.c`, `ws_patches.txt`), front ends
  (`play_sdl.c` + `menu.c`, `play_win32.c`), world map (`worldmap.c`), updater (`update.c`), static recompiler
  (`recomp.py`), test runner (`headless.c`).
- `tools/`: the 6502 disassembler and entry points the recompiler uses.

## See also
[Egg Island](https://github.com/DavLink/egg-island): the PC port of Adventure Island II, by the same author.

## Credits and license
Egg Island Tri by DavLink · Support: [ko-fi.com/davlink](https://ko-fi.com/davlink).
Licensed under the GNU GPL version 3 (`LICENSE`). Adventure Island 3 © Hudson Soft; all trademarks belong to their owners.
