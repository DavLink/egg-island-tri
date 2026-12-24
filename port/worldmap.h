/* Egg Island Tri - Copyright (C) 2026 DavLink
 * SPDX-License-Identifier: GPL-3.0-or-later */
/* Egg Island Tri - the world map: the 8 island maps joined into one picture. An island's map is always shown as its part
 * of the world, and Start lets the camera move over the rest.
 * No SDL here: the front end passes the joypad through worldmap_input and shows worldmap_draw while worldmap_shown. */
#ifndef WORLDMAP_H
#define WORLDMAP_H
#include "nes.h"

#define WORLDMAP_W 1024                      /* the islands, side by side */
#define WORLDMAP_PAD 112                     /* open sea left and right of them, for widescreen */
#define WORLDMAP_FULL_W (WORLDMAP_W + 2 * WORLDMAP_PAD)
#define WORLDMAP_H_PX 528

extern int worldmap_on;                      /* the option; 0 (default) = the map and Start are the NES's */

/* Once per frame, before nes_run_frame: opens and closes the view, moves its camera, and returns the joypad the game
 * may see (nothing while the view is open). The game goes on running behind it, waiting for A or B. */
uint8_t worldmap_input(NES *n, uint8_t pad);
void worldmap_after_frame(NES *n);           /* once per frame, after nes_run_frame: the UFO that left its island */
int  worldmap_is_open(void);                 /* 1 also while the camera goes back to the island */
void worldmap_close(void);                   /* at once: before a rewind, a reset or a loaded state */
void worldmap_hold(void);                    /* after a pause: the buttons held now don't count as new */
int  worldmap_shown(NES *n);                 /* 1 = the game is showing an island's map (fades included) */
void worldmap_draw(NES *n, uint32_t *out, int width);     /* width x 240 pixels; width up to WS_WIDTH_MAX */
void worldmap_picture(NES *n, uint32_t *out);  /* tests: WORLDMAP_FULL_W x WORLDMAP_H_PX, no sprites or arrows, first animation step */
#endif
