/* Egg Island Tri - Copyright (C) 2026 DavLink
 * SPDX-License-Identifier: GPL-3.0-or-later */
/* Widescreen hooks (port code). recomp.py and gen/ws_table.c insert calls to these at the game addresses listed in
 * ws_patches.txt, so that the game spawns, keeps and moves objects across the wider view. Nothing here contains or
 * reimplements game code: a hook looks at RAM and returns 0 (run the game's code as is) or the address to go on at.
 * Except the first ones they only run with widescreen on, and where the view has no extra columns (boss rooms) they return 0. */
#include "nes.h"

/* the graphics of each object (widescreen.c): the bank of the place in the spawn list (bank E $DA10, X = its slot) or, if
 * a script made it (bank C $B367, X = its slot, $50 = the parent's), its parent's */
void ws_Spawned(NES *n) {
    int s = n->x & 15;
    if (!n->is_shadow) n->ws_obj_build[s].r4 = (uint8_t)ws_bank_at(n, n->ram[0x620 + s] << 8 | n->ram[0x630 + s]);
}
void ws_SpawnedBy(NES *n) {
    if (!n->is_shadow) n->ws_obj_build[n->x & 15].r4 = n->ws_obj_build[n->ram[0x50] & 15].r4;
}

static int extra(NES *n, int *left, int *right) {
    return ws_view(n->ram, n->ram[0xB2] | n->ram[0xB3] << 8, left, right);
}
int ws_ext_left(NES *n)  { int l = 0, r = 0; if (ws_spawn_extra) extra(n, &l, &r); return l; }
int ws_ext_right(NES *n) { int l = 0, r = 0; if (ws_spawn_extra) extra(n, &l, &r); return r; }

/* bank D $A36D: the screen X the player reaches before the camera follows, $60. The wide view starts at the
 * camera too, so there it is further on: the player stands at the same part of the picture as in the wide picture of
 * Egg Island (AI2), 160 of 384 (178 of 426). */
int ws_follow_x(NES *n) {
    int l, r;
    return ws_spawn_extra && extra(n, &l, &r) ? (160 * ws_width() + 192) / 384 : 0x60;
}

/* bank D $A3E0, player walking left where the camera does not follow him back: he stops at screen X $10 ($05F0). At the
 * end of a level the wide view stops while the camera goes on, so that place is up to 2 * margin px inside the picture,
 * an invisible wall. Scroll the camera back instead, as free-scrolling zones do ($AC < 0, bank D $A3D6), at most to the
 * left edge of the view: the picture stays still and the game's own check stops him there. Not while the game locks
 * scrolling to the left ($C0 & $0A, as at $A3BA). */
void ws_LeftEdge(NES *n) {
    int l, r, x = n->ram[0x5F0];
    if (x >= 0x10 || (n->ram[0xC0] & 0x0A) || !extra(n, &l, &r) || l <= 0) return;
    int k = 0x10 - x < l ? 0x10 - x : l;
    n->ram[0xAC] = (uint8_t)-k;
    n->ram[0x5F0] = (uint8_t)(x + k);
}

/* bank E $CF49 $CF55 $CF5F $CBF0, end of a level: the player is on the last screen and A = his screen X, compared with
 * the finish line. On the NES the camera is at its end by then; here it is still behind, which would put the line up
 * to 128 px early (170 in 16:9). His X within the last screen ($0630) is what the NES would have in A. */
void ws_FinishX(NES *n) {
    int l, r;
    if (extra(n, &l, &r)) n->a = n->ram[0x630];
}

/* screen X of object s without the wrap at 256 (world X $0620:$0630 - camera $B3:$B2) */
static int obj_x(NES *n, int s) {
    return (int16_t)(uint16_t)((n->ram[0x620 + s] << 8 | n->ram[0x630 + s]) - (n->ram[0xB3] << 8 | n->ram[0xB2]));
}

/* bank F $E8C4, sprite builder, X = slot, after its "active and not hidden" tests: remember the object as drawn.
 * Objects far outside the NES picture skip the builder ($E8A8 = its RTS): all their pieces would be hidden, but they
 * still take OAM entries, and with more objects alive they would run past the end of the OAM page. */
uint16_t ws_DrawObject(NES *n) {
    int s = n->x & 15, x = n->ram[0x5F0 + s];
    if (n->ram[0x5E0 + s] & 0xC0) {                            /* off the NES picture: the distance needs its high byte */
        x = obj_x(n, s);
        x += (int8_t)(uint8_t)(n->ram[0x5F0 + s] - x);         /* the camera may have moved since $05F0 was set */
    }                                                          /* else $05F0 is it (the energy bar has no world X) */
    if (!n->is_shadow) {
        struct WsObj *o = &n->ws_obj_build[s];
        o->x = (int16_t)x;
        o->y = n->ram[0x600 + s]; o->frame = n->ram[0x610 + s]; o->flags = n->ram[0x5E0 + s];
        o->frameset = n->ram[0x32];
        o->drawn = (uint8_t)(17 + (n->ram[0x0D] & 63));        /* its first OAM entry ($0244 + 4 * $0D) */
    }
    return ws_far_outside(x) ? 0xE8A8 : 0;
}
int ws_far_outside(int x) { return ws_spawn_extra && (x < -64 || x >= 256 + 64); }

/* bank E $D9A7, before the spawn list: the game changes R4 (list at $B1:$B0) only while there is something left to spawn
 * and a free slot. Here the list ends earlier, and the last change was lost: do it whenever the camera gets there. */
void ws_BankChange(NES *n) {
    int p = n->ram[0xB0] | n->ram[0xB1] << 8;
    const uint8_t *e = &n->prg[7 * 0x2000 + (p & 0x1FFF)];
    if (!e[0] || e[0] != n->ram[0xB3]) return;
    n->ram[0x7E4] = e[1];
    p += 2; n->ram[0xB0] = (uint8_t)p; n->ram[0xB1] = (uint8_t)(p >> 8);
}

/* Player weapons vanish at screen X < lo or >= 256 - rm; here at the same distance from the edges of the wide view.
 * The game tests the low byte only, so past 255 it wraps round and the weapon would vanish there. */
static uint16_t weapon(NES *n, int lo, int rm, uint16_t gone, uint16_t stay) {
    int l, r, x = obj_x(n, n->x & 15);
    if (!extra(n, &l, &r)) return 0;
    return x < lo - l || x >= 256 + r - rm ? gone : stay;
}
uint16_t ws_Weapon1(NES *n) { return weapon(n, 0x08, 8, 0xB449, 0xB478); }   /* bank D $B46D */
uint16_t ws_Weapon2(NES *n) { return weapon(n, 0x08, 8, 0xB449, 0xB4F0); }   /* $B4DF */
uint16_t ws_Weapon3(NES *n) { return weapon(n, 0x10, 8, 0xB5A9, 0xB596); }   /* $B58B: turns back */
uint16_t ws_Weapon4(NES *n) { return weapon(n, 0x08, 0, 0xB449, 0xB674); }   /* $B66A */
uint16_t ws_Weapon5(NES *n) { return weapon(n, 0x08, 0, 0xB68D, 0xB6A0); }   /* $B699 */

/* bank E $D35D, distance and direction between two objects, $01:$00 = distance in X: it looks them up in a table of
 * 32 columns of 8 px. From 256 px on it would read the next row, where the first columns mean "very near": scripts that
 * wait for the player (op $0F: the waves of the surfing bonus, many enemies) went off as soon as they appeared. */
void ws_Distance(NES *n) {
    if (n->ram[0x01]) { n->ram[0x01] = 0; n->ram[0x00] = 0xFF; }
}

/* bank A $A9E5, last substate ($12) of the ending: the final screen, where the NES stays for good. With the option, Start (newly pressed,
 * $65 bit 4) goes on at the game's own RESET code (bank F $E010), which sets up everything again: the title screen. */
uint16_t ws_EndingStart(NES *n) {
    return opt_title_after_ending && (n->ram[0x65] & 0x10) ? 0xE010 : 0;
}

/* bank C $B365, spawn helper ($B360) after the search for a free slot (bank F $F095) found none: the game returns with
 * X = $10 instead of the parent's slot ($50), so the script op that called it moves the script pointer of a slot that
 * does not exist and asks for the next instruction, which is the same spawn again: the game hangs. On the NES the 12
 * slots are seldom all busy; with the wider view they are (zone $44, a bubble maker leaving the water). Give X back and,
 * when the op was called by the script interpreter ($B637 on the stack under its return), end this object's turn
 * there: the pointer does not move and the same spawn is tried again next frame. */
uint16_t ws_SpawnFull(NES *n) {
    if (!(n->p & 0x01)) return 0;                              /* carry clear: a slot was found */
    n->x = n->ram[0x50];
    if ((n->ram[0x100 + (uint8_t)(n->s + 3)] | n->ram[0x100 + (uint8_t)(n->s + 4)] << 8) == 0xB637) n->s += 2;
    return 0xB3A8;                                             /* its RTS: into the interpreter, which sees $E2 = 0 */
}

/* bank C $A3E1 (script op $09) and $AB15 (op $53): wait until the object is off screen. It still is on screen while
 * the wide view shows it: keep waiting (their RTS). */
static int in_view(NES *n) {
    int l, r, s = n->x & 15, x = obj_x(n, s);
    return extra(n, &l, &r) && !(n->ram[0x5E0 + s] & 0x10) && (x < 0 || x >= 256) && x > -l - 16 && x < 256 + r;
}
uint16_t ws_WaitOffLeft(NES *n) { return in_view(n) ? 0xA3F2 : 0; }
uint16_t ws_WaitOff(NES *n)     { return in_view(n) ? 0xAB1F : 0; }
