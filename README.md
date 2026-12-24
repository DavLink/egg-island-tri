<p align="center">
  <img src="port/assets/egg.png" height="64" alt="">&nbsp;&nbsp;<img src="port/assets/wordmark.png" height="52" alt="Egg Island Tri">
</p>
<p align="center">
  <a href="https://github.com/DavLink/egg-island-tri/releases/latest"><img src="https://img.shields.io/github/v/release/DavLink/egg-island-tri?label=version&color=dcfce7&labelColor=166534" alt="Latest version"></a>
</p>

**A PC port of the NES game *Adventure Island 3*.** It plays exactly like the original and adds widescreen, a launcher with settings, save states, rewind, gamepad support and optional enhancements, such as the whole world map.

<p align="center">
  <a href="https://youtu.be/mnk7VuBR3G4"><img src="https://img.youtube.com/vi/mnk7VuBR3G4/maxresdefault.jpg" width="640" alt="Egg Island Tri trailer"></a>
</p>

> **No game data is included.** This repository and the downloads contain no ROM, graphics, music, levels or game code. You need your own legally obtained *Adventure Island 3* (NES, USA) ROM.

## Status

**Playable from start to finish:** all 8 islands, every boss and the ending, in the original 4:3 view and in widescreen.

## Download and play

1. Download `EggIslandTri-<version>-windows-x64.zip` from [Releases](../../releases/latest) and unzip it anywhere.
2. Start **`EggIslandTri.exe`**.
3. The first time, choose your ROM, or drop it on the window. It's remembered in `egg_tri.ini`.
4. Press **Play**. **Esc** pauses and opens the menu.

`EggIslandTri-NoMenu.exe` is a single-file alternative: no launcher, no gamepad, no other files needed.

### Linux

Download `EggIslandTri-<version>-linux-x64.tar.gz`, extract it and run `./EggIslandTri`. SDL2 is built in; it runs on any 64-bit x86 distro with glibc 2.27 or newer (Ubuntu 18.04 / Debian 10 / Fedora 28 and later), on X11 or Wayland.

- Choose the ROM with **Choose…** (needs `zenity` or `kdialog`), by dropping it on the window, or with `./EggIslandTri path/to/rom.nes`.
- **General > Add icon to desktop** puts a shortcut with the egg icon on your desktop and in the applications menu.

## Features

- **Faithful.** With the extras off, the game runs exactly as on the console.
- **Widescreen (F8): 16:9 (426×240) or Auto.** The extra columns are the real level, drawn from the game's own map. Auto follows the shape of the window, so a maximized window or a fullscreen has no bars. Enemies still wait for you at the NES's distance, and each one keeps its own graphics. Boss rooms keep the original width.
- **The whole world map** (optional). The 8 island maps join into one world: the neighbouring coasts are visible, and Start lets you look around it.
- **Launcher and pause menu.** All the settings in one place; they apply immediately and are saved. English and Spanish.
- **Save states.** F5 saves, F9 loads (RB / R3 on a gamepad).
- **Rewind.** Hold Backspace, or LB on a gamepad, to go back up to 20 seconds.
- **Fast forward.** Hold Tab.
- **No sprite flicker** and **no scroll glitches** at the picture's edges (each can be turned off).
- **Sharp pixels at any size:** pixel scaling sharp (integer), sharp (fill), smooth or stretch.
- **Gamepad and key remapping.**
- **Updates from the launcher.**

## Settings

The launcher and the Esc menu have the same tabs:

| Tab | What's there |
|---|---|
| **General** | Widescreen (off / 16:9 / Auto), window size, pixel scaling, VSync, sound, volume, FPS counter, rewind |
| **Enhancements** | Optional changes, all off by default. **Whole world map:** the islands as one world; Start on the map looks around it. **Start with 99 lives:** on a new game and after a game over. |
| **Controls** | Remap the NES buttons and every hotkey, on the keyboard and the gamepad |
| **Fixes** | **No sprite flicker** (no 8-sprites-per-line limit) and **No scroll glitches** (complete tiles at the edges while scrolling). Always on in widescreen. |
| **About** | Credits, licenses and the Ko-fi link |

**Search updates** in the launcher checks the latest GitHub release, asks, then downloads and installs it (settings and save states are kept) and offers a restart.

Settings are saved in `egg_tri.cfg`, next to the program.

## Controls

| Key | Action |
|---|---|
| W A S D / arrows | D-pad (the arrows always work) |
| L | A (jump) |
| K | B (attack) |
| Enter | Start |
| Right Shift | Select |
| F5 / F9 | Save / load state |
| Backspace (hold) | Rewind |
| Tab (hold) | Fast forward |
| F8 | Widescreen on/off |
| F6 | FPS counter |
| F7 | Sprite flicker on/off |
| F11 | Fullscreen |
| F2 | Reset |
| Esc | Pause menu |

**Gamepad:** D-pad or left stick, A/B jump, X/Y attack, Start, Back = Select. LB rewind, RB save state, R3 load state. Guide, or Back + Start, pauses.

## Building from source

Python 3, `curl` and `tar`; [zig](https://ziglang.org/) 0.17 for Windows, Docker for Linux. No ROM is needed for the release builds:

```
sh port/get_third_party.sh
sh port/build.sh --release 1.0.0
sh port/build_linux.sh --release 1.0.0
```

The releases run the game's code from your ROM on the included 6502 interpreter.

## See also

**[Egg Island](https://github.com/DavLink/egg-island)**: the PC port of *Adventure Island II*, with the same launcher and widescreen.

## AI disclosure

Egg Island Tri was made with the help of AI tools (Claude and Opencode) and builds on existing NES porting tools.

I played the whole game, start to finish, with keyboard and gamepad. The two cores (recompiled code and the
reference 6502 interpreter) are also compared frame by frame, and a test bot plays through all 8 islands to the ending.

If something behaves differently from the original, please open an issue.

## Credits

Egg Island Tri — Copyright (C) 2026 **DavLink**. If you enjoy it, you can support it on [Ko-fi](https://ko-fi.com/davlink).

*Adventure Island 3* was made by Hudson Soft (1992). Egg Island Tri is an unofficial fan project, not affiliated with or endorsed by the rights holders; all trademarks belong to their owners.

## License

Egg Island Tri's own code is licensed under the **GNU GPL version 3 or later** ([LICENSE](LICENSE)). It grants no rights to *Adventure Island 3* or any part of it. It uses:
- [SDL2](https://www.libsdl.org/) (zlib license)
- [stb_image and stb_truetype](https://github.com/nothings/stb) (public domain / MIT)
- [Noto Sans](https://fonts.google.com/noto/specimen/Noto+Sans) (SIL Open Font License 1.1) and [DejaVu Sans](https://dejavu-fonts.github.io/) (free license), built into the Linux version
