# Changelog

Egg Island Tri, the PC port of Adventure Island 3 (NES). Newest first.

## Unreleased

- **About:** the copyright line, and on Linux the Noto Sans and DejaVu Sans fonts the launcher uses.
- **License:** GPL-3.0-or-later, stated in every source file (SPDX header), the READMEs and the release readmes.

## 1.0.0 (2026-12-23)

First public release.

- **Downloads without game code:** `sh port/build.sh --release X.Y.Z` and `sh port/build_linux.sh --release X.Y.Z` build `EggIslandTri.exe` / `EggIslandTri` (and `EggIslandTri-NoMenu.exe` on Windows) on the interpreter, with no ROM involved; checked against the recompiled core (same RAM on 9000 bot frames, with and without widescreen). `sh port/get_third_party.sh` downloads SDL2, stb and the fonts.
- **Updates:** "Search updates" in the launcher checks the GitHub releases, asks before downloading, installs over the program (settings and save states are kept) and offers to restart (adapted from Egg Island; `update.c`).
- **About:** the license (GPL-3.0) and a link to Egg Island, the PC port of Adventure Island II.
- **Start with 99 lives:** a new option in the Enhancements tab, under Difficulty (off by default, saved as `max_lives=0` or `1`): a new game, and the game after a game over, start with 99 lives instead of 3. SDL2 program only; works with both cores (`optimm A A0CF` in `ws_patches.txt`; `MAX_LIVES=1` in the headless runners).
- **Keys:** the defaults are WASD, and the arrow keys always move as well. Settings files from earlier builds (`up=Up,W`) now keep W, S, A and D instead of the arrows.
- **The whole world map:** a new option in the launcher and the pause menu (Enhancements, a new tab; off by default, saved as `world_map=0` or `1`) that joins the 8 island maps into one picture. An island's map is now shown as its part of that world, so the coasts of its neighbours are visible (in widescreen it fills the whole width, with open sea beyond the first and last islands), and Start lets the camera move over the rest. Four blinking arrows show where the camera can still move (D-pad), a red one marks the player; Start or B takes the camera back to the island. The clouds, water and other animated tiles move on all the islands. A and B on the map go into the level as before; Start no longer does. The islands are placed where their coasts meet, and the coasts and trees cut at the end of a map are completed with the game's own tiles. The sea added on both sides for widescreen has pairs of the waves under the wrecked ship. The picture is made from the ROM, so no graphics are included. SDL2 program only. (`worldmap.c`, `play_sdl.c`, `menu.c`, `tools/worldmap.py`)
  - The camera keeps the player in the middle and moves with him, as far as the edges of the world allow.
  - The UFO that leaves the boss's door flies on until it is out of the picture (on the NES it ends at the edge of the island's own map). Looking around with Start, it is found at its place on the next island.
- **Widescreen, 16:9 (426x240) or Auto:** a new option in the launcher and the pause menu (General > Display, off by default, saved as `widescreen=off`, `16:9` or `auto`), which can be switched while playing (F8 turns on the last format used, Auto at first). 16:9 fills a 1920x1080 screen. Auto follows the shape of the window, also while it is resized, so that a maximized window has no bars either (272 to 470 pixels wide). (`widescreen.c`, `ws_hooks.c`, `ws_patches.txt`)
  - The extra pixels (170 in 16:9) are the real level, drawn from the ROM's map with the live colours and tiles. In most levels the camera never goes back, so they all go ahead of the player; in the free-scrolling caves and clouds they are split between both sides. The picture stops at the ends of the level.
  - The player stands at the same part of the picture as in Egg Island's widescreen (178 of 426 pixels).
  - Enemies and fruit appear beyond the wider view, stay alive while visible, and weapons reach its edges, so things show up and can be hit a little earlier than on the NES. The finish line of a level is where it always was.
  - Enemies and waves that wait for the player to come near do so at the same distance as on the NES, however wide the picture is (in wide windows the second wave of the surfing bonus left before it could be reached). (`ws_hooks.c` `ws_Distance`)
  - The score, lives, fruit and energy bar stay in the middle.
  - Enemies always have their own graphics: the game changes them by the camera's position, and enemies that were already in the wider view showed others' (the fish of area 1-4 turned into broken sea horses). The parts of an enemy in the extra columns are drawn in the right order (the vultures of area 1-6 had a wing over their face). Neither happens on the NES. Listed in the Fixes tab, always on in widescreen. (`widescreen.c`, `ws_hooks.c`)
  - Boss rooms, one-screen rooms and the title keep the original width, between black bars. So does the island map, unless the whole world map is on.
  - No sprite flicker and no slowdown while it is on. The half-drawn tiles the NES shows at the edges of the picture while scrolling are drawn complete.
- **Sharp (fill):** a new pixel scaling that fills the window or screen and keeps the pixels sharp: only the line between two pixels is blended. The old Sharp is now Sharp (integer) and still leaves borders when the picture doesn't fit exactly. (`play_sdl.c` `scaled_picture`)
- **Launcher and pause menu** (adapted from Egg Island): choose the ROM once, Play or Continue from the save state, window size, pixel scaling, VSync, sound, volume, FPS counter, sprite flicker, rewind, remappable keys with the same defaults as Egg Island (hold Backspace to rewind, F8 widescreen) plus Tab to fast forward, English and Spanish. The keyboard starts on the main button. Every option in the General and Fixes tabs has an (i) that explains it. (`menu.c`, `play_sdl.c`)
- **Linux build:** `port/build_linux.sh` makes a 64-bit program with SDL2 built in (glibc 2.27 or newer). The ROM is picked with zenity or kdialog. (`port/linux/Dockerfile`)
- **Fixes tab and no scroll glitches:** a new Fixes tab in the launcher and the pause menu, with **No sprite flicker** (moved from General) and the new **No scroll glitches**, on by default (saved as `fix_scroll_glitches=`). While scrolling, above all up and down, the NES shows half-drawn tiles in the rows at the top and bottom and at the sides of the picture; now the level's real tiles are drawn there. Only the picture changes, not the game; boss rooms are left as they are. Widescreen always uses both. (`widescreen.c` `ws_fix_line`, `menu.c` `tab_fixes`)
- **New launcher background:** the beach at night with the UFO and the moon; the launcher and the pause menu take its colours: navy panels, the gold of the UFO's light for what is chosen, and a palm green Play button. When a file is not the right ROM, the whole message is shown, also in Spanish. (`assets/background.png`, `menu.c`)
- **Program icon:** the Windows `.exe` files show the egg logo. On Linux, the program gives its own file the egg icon in the file manager (GNOME Files) when it starts, and the new option **Add icon to desktop** (General tab, Linux only) puts a shortcut with the egg on the desktop and in the applications menu; turning it off removes them. Its explanation says exactly what it creates, runs and deletes. (`egg.rc`, `desktop_icon.c`)
- **The window keeps its centre** when widescreen or the window size changes, and stays inside the screen. (`play_sdl.c` `keep_centre`)
- **For developers:** `WIDE=1|2` in `headless` runs in widescreen, saves wide pictures and checks them against the PPU; `tools/routine_test.c` tests single game routines; `tools/unnamed_routines.py` lists the routines still without a name.

Still to check before a release: the Windows build with these changes, sound and a gamepad on real hardware, and a full game in widescreen by hand.
