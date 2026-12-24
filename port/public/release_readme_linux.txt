EGG ISLAND TRI {VERSION} (LINUX)
================================

A PC port of the NES game Adventure Island 3.

You need your own Adventure Island 3 (NES, USA) ROM file. It is NOT included,
and this download contains no game code or data: the programs read your ROM
when they start and run the game's code from it.


HOW TO PLAY
-----------
1. Extract the folder anywhere and start ./EggIslandTri inside it. It opens
   on a launcher with the settings (widescreen, window size, pixel scaling,
   sound, key remapping, ...).
2. The first time, choose your ROM (Choose... opens a file dialog if zenity
   or kdialog is installed), or drop the ROM file on the window, or pass it
   on the command line:  ./EggIslandTri path/to/rom.nes
   Egg Island Tri remembers it in egg_tri.ini, next to the program.
3. Press Play. Esc pauses the game and opens the menu again.

General > "Add icon to desktop" adds a shortcut to the desktop and the
applications menu.

It runs on any 64-bit x86 Linux with glibc 2.27 or newer (Ubuntu 18.04,
Debian 10, Fedora 28 and anything newer).


CONTROLS
--------
  W A S D / arrows   D-pad (the arrows always work, whatever the mapping)
  L                  A (jump)
  K                  B (attack)
  Enter              Start
  Right Shift        Select
  F5 / F9            Save / load state (saved next to your ROM)
  F8                 Widescreen on/off
  F6                 FPS counter on/off
  F7                 Sprite flicker on/off (the original 8-per-line limit)
  F11                Fullscreen
  F2                 Reset
  Backspace (hold)   Rewind
  Tab (hold)         Fast forward
  Esc                Pause menu

Gamepad: D-pad or left stick, A/B = jump, X/Y = attack,
Start, Back = Select (fixed). LB rewind (hold), RB save state, R3 load state.
Guide, or Back + Start, always pauses.

To change keys and hotkeys, and to give hotkeys LB, RB, L3 or R3, use the
Controls tab in the launcher. Settings are saved in egg_tri.cfg.


WIDESCREEN
----------
F8 (or General > Display) shows more of the level: 16:9, or Auto, which
follows the shape of the window. Boss rooms and one-screen rooms keep the
original width. With widescreen off the game runs exactly as on the console.


ENHANCEMENTS AND FIXES
----------------------
The launcher's Enhancements tab has optional changes to the game. They are
all off by default, so the game plays as the original:
  Whole world map       the 8 island maps joined into one world; Start on
                        the map looks around it
  Start with 99 lives   on a new game and after a game over

The Fixes tab lifts the NES's limits: no sprite flicker, and no half-drawn
tiles at the edges of the picture while scrolling.


UPDATES
-------
"Search updates" in the launcher checks for a newer version on GitHub. If it
finds one, it asks before downloading anything, then installs it in the
program's folder (your settings and save states are kept) and offers to
restart. It uses curl and tar, which most Linux systems have.


CREDITS
-------
Egg Island Tri by DavLink. Adventure Island 3 was made by Hudson Soft (1992).
Support: https://ko-fi.com/davlink

Also by DavLink: Egg Island, the PC port of Adventure Island II
https://github.com/DavLink/egg-island


LEGAL
-----
Egg Island Tri is an unofficial fan project. It is not affiliated with,
endorsed by, or connected to the owners of Adventure Island 3. All
trademarks belong to their respective owners.

Egg Island Tri, Copyright (C) 2026 DavLink.
Egg Island Tri's own code is licensed under the GNU GPL version 3 or later
(LICENSE.txt). SDL2 is included under the zlib license (SDL2-LICENSE.txt),
Noto Sans under the SIL Open Font License (NotoSans-LICENSE.txt) and
DejaVu Sans under its own free license (DejaVuSans-LICENSE.txt).
