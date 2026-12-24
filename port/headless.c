/* Egg Island Tri - Copyright (C) 2026 DavLink
 * SPDX-License-Identifier: GPL-3.0-or-later */
/* headless: runs the game without a window, for tests and comparisons.
 *   headless ROM FRAMES OUT.ppm        (writes the final picture to OUT.ppm; use /dev/null if not needed)
 * Environment variables:
 *   INPUT="frame:hex[t],..."  joypad script: from that frame on the pad is hex ($4016 order: A=01 B=02 Select=04
 *                             Start=08 Up=10 Down=20 Left=40 Right=80); with "t" only for 4 frames
 *   BOT=1        plays by itself from the game mode ($70): Start on title/item select, map right + A, level run + jump
 *   BOT=2        "skilled" bot: like BOT=1, but in levels it jumps with pseudo-random timing (seeded) and, if the player
 *                dies or stalls, rolls back (ring of states) and retries with another seed. Does not modify the game.
 *   INVULN=1     (test only, with BOT=2) keeps the energy ($0390) full so it never runs out
 *   CHEAT=n      (test only, with BOT=2; 1 = invincible, 2 = float, 3 = both) INVULN + invincibility ($E5 = 1, the flag a script
 *                item sets: touching enemies destroys them, $AC45; NOT $07D4, which is the knock-back timer) + "float":
 *                when the player falls below the visible screen he is put back at the last safe height. In boss rooms
 *                progress is measured by the boss HP ($05D0), so stall rollbacks do not undo the damage.
 *                Bit 4 (CHEAT=5): if an area makes no progress for 15000 frames, force the end-of-area tally (level substate 9,
 *                $F688); the game itself then goes to the map or the boss room. In boss rooms it sets the boss to 1 HP instead,
 *                so the next axe defeats it normally. Each skip is printed ("skip").
 *   SAVE_ZONE=zz SAVE_PATH=f  saves a state (nes_save_state format, the same as F5/F9) the first time zone zz (hex, $D2)
 *                is played, then exits; e.g. SAVE_ZONE=18 = entering the level 1 boss room
 *   SAVE_TYPE=tt with SAVE_ZONE: wait until an object of type tt (hex) is active (e.g. B8 = final boss form 2)
 *   LOAD_PATH=f  loads that state before the first frame
 *   PROGRESS=1   prints a line on every change of game mode or zone (island, area, lives, score)
 *   WARPX=x[,y]  test only: moves the player (and the camera) once when play starts
 *   WATCH=addr   (interpreter only) prints every write to RAM address addr (hex) with the PC and the mapped banks
 *   HASH=1       prints "frame hash" of RAM after each frame (to compare interpreter and recompiled core)
 *   SHOTS=N      every N frames saves OUT.ppm_NNNNN.ppm, .ram and .vram, and prints mode/zone/X
 *   FIX=1        repairs the scroll glitches at the edges of the picture (2: also the self-check of WIDE=2)
 *   SPRITES=1    sprites keep the graphics they appeared with, as in widescreen; at the end prints the sprite lines that changed, by zone
 *   WIDE=1       widescreen: OUT.ppm and SHOTS also as _wide.ppm (426x240; WS=n: n more pixels on each side, 8-107); at the end prints how much of the NES
 *                picture the map lookup reproduces (WIDE=2: by zone, column and line)
 *   TRACE_IRQ=1  prints every change of $5D/$5F (IRQ latch and phase)
 *   MAX_LIVES=1, TITLE_AFTER_ENDING=1  enhancements: start with 99 lives; Start on the last screen of the ending -> title
 *   FBDUMP=f     (recompiled core only) dumps "bank pc count" of what fell back to the interpreter → tools/fb_to_entries.py */
#include "nes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static NES nes;
static uint32_t wide_buf[WS_WIDTH_MAX * 240];
static void write_wide(const char *base) {
    char p[700]; snprintf(p, sizeof p, "%s_wide.ppm", base);
    FILE *f = fopen(p, "wb"); if (!f) return;
    fprintf(f, "P6\n%d 240\n255\n", ws_width());
    for (int i = 0; i < ws_width() * 240; i++) { uint8_t c[3] = { (uint8_t)(wide_buf[i] >> 16), (uint8_t)(wide_buf[i] >> 8), (uint8_t)wide_buf[i] }; fwrite(c, 1, 3, f); }
    fclose(f);
}
#ifdef RECOMP
void recomp_install(void);
extern unsigned long long recomp_fallback_ram, recomp_fallback_rom;
extern uint32_t recomp_fb_count[16][0x8000];
#endif

extern int nes_watch_addr;
extern void (*nes_watch_fn)(NES *n, uint16_t addr, uint8_t v);
static void watch_print(NES *n, uint16_t addr, uint8_t v) {
    fprintf(stderr, "f%llu write $%04X = %02X (old %02X) at PC $%04X  R6=%02X R7=%02X mode=%X\n", (unsigned long long)n->frame, addr, v,
            n->ram[addr & 0x7FF], n->pc, n->regs[6], n->regs[7], n->ram[0x70]);
}
static int last5d = -1, last5f = -1;
static void trace_irq(NES *n) {
    if (n->ram[0x5D] == last5d && n->ram[0x5F] == last5f) return;
    last5d = n->ram[0x5D]; last5f = n->ram[0x5F];
    fprintf(stderr, "f%llu $5D=%02X $5F=%02X $58C=%02X R6=%02X\n",
            (unsigned long long)n->frame, last5d, last5f, n->ram[0x58C], n->regs[6]);
}

/* INPUT: the last event whose frame has arrived wins; a "t" lasts only 4 frames */
static int script_pad(const char *sc, long i) {
    int cur = -1;
    const char *p = sc;
    while (*p) {
        char *e;
        long f = strtol(p, &e, 10);
        if (*e != ':') break;
        int v = (int)strtol(e + 1, &e, 16);
        int tap = *e == 't';
        if (tap) e++;
        if (i >= f && (!tap || i < f + 4)) cur = v;
        else if (tap && i >= f + 4 && cur < 0) cur = 0;   /* an expired tap does not cancel what was being held */
        p = *e == ',' ? e + 1 : e;
    }
    return cur;
}

static uint8_t bot_pad(long i) {
    uint8_t mode = nes.ram[0x70];               /* game mode (verified: dispatch $F0ED) */
    long t = i % 120;
    if (mode == 0x00 || mode == 0x04) return (i % 60) < 4 ? 0x08 : 0;          /* title, item select: Start */
    if (mode == 0x01) {                                                       /* map: try each direction in turn, then A */
        static const uint8_t dirs[4] = {0x80, 0x40, 0x10, 0x20};
        long k = (i / 120) % 8;
        return t < 4 ? dirs[k % 4] : (t >= 60 && t < 64) ? 0x01 : 0;
    }
    if (mode == 0x02) return 0x80 | ((i % 40) < 15 ? 0x01 : 0);                /* level: run + jump */
    return 0;
}

/* ---- BOT=2 ------------------------------------------------------------------------------------------- */
#define RING 720                                   /* 12 s of states, one per frame */
static uint8_t *ring; static size_t snap_sz; static long ring_n;   /* ring_n = states stored in total */
static uint32_t seed = 1;
static uint32_t rnd(void) { seed = seed * 1103515245u + 12345u; return seed >> 16; }
static long jump_left, jump_wait, pause_left; static uint8_t run_b = 0x02;                  /* jump frames left / frames until the next jump */
static long fails, best_x, stuck;                  /* consecutive retries, best X reached, frames without progress */
static long rollbacks, deaths, fail_x = -1000;
static long ring_x[RING];                          /* player X in each stored state */
static uint8_t prev_mode, prev_sub;
static int cheat, cheat_e5, hidden_done[8], secret_up; static long safe_y = -1; static uint8_t boss_hp = 0xFF;
static int save_type_ok(void) {                   /* SAVE_TYPE: an active object of that type must exist */
    const char *e = getenv("SAVE_TYPE"); if (!e) return 1;
    uint8_t t = (uint8_t)strtol(e, 0, 16);
    for (int x = 0; x < 16; x++) if (nes.ram[0x5E0 + x] && nes.ram[0x6A0 + x] == t) return 1;
    return 0;
}
static long zone_best = -1, zone_stall; static int zone_cur = -1, boss_weak, forced_end; long skips;
static long player_x(void) { return nes.ram[0x620] << 8 | nes.ram[0x630]; }
/* progress metric: X in horizontal zones; in vertical zones ($7D = 1, e.g. $26) going up = lower world Y */
static long progress_metric(void) {
    if (nes.ram[0x7D] == 1) return 0x10000L - (nes.ram[0x650] << 8 | nes.ram[0x660]);
    return player_x();
}
static long vdir_left;                              /* vertical zones: frames left in the current horizontal direction */
static uint8_t vdir = 0x80;
/* playing: level (mode 2, substate 4) or bonus sub-zone (mode 9, substate 3: observed in zone $52) */
static int playing(void) { return (nes.ram[0x70] == 0x02 && nes.ram[0x71] == 0x04) || (nes.ram[0x70] == 0x09 && nes.ram[0x71] == 0x03) ||
                                 nes.ram[0x70] == 0x08; }   /* mode 8 = secret room (zone $2B on island 1); energy drains there */
static uint8_t bot2_pad(long i) {
    uint8_t mode = nes.ram[0x70];
    if (mode == 0x09) return 0x80;                 /* vertical bonus sub-zone: leave by walking off the edge */
    if (mode != 0x02 && mode != 0x03 && mode != 0x05 && mode != 0x06 && mode != 0x08) return bot_pad(i);   /* modes 3 (ending), 5/6 (walk screens), 8 (secret room): played like a level */
    uint8_t fire = (i % 32) < 30 ? 0x02 : 0x00;   /* B held to run, released 2 of every 32 frames so each new press fires */
    uint8_t dir = 0x80;                            /* right */
    if (stuck > 120 && nes.ram[0x5F0] >= 0xC0) {  /* blocked at the right edge (boss room): walk towards the nearest enemy and face it */
        int px = nes.ram[0x5F0], best = 999;
        for (int x = 4; x < 16; x++) {
            if (!nes.ram[0x5E0 + x]) continue;
            int d = nes.ram[0x5F0 + x] - px;
            if ((d < 0 ? -d : d) < (best < 0 ? -best : best)) best = d;
        }
        if (best != 999) dir = best < -8 ? 0x40 : best > 8 ? 0x80 : ((i / 16) & 1 ? 0x40 : 0x80);
    }
    if ((nes.ram[0x7D] == 1 && nes.ram[0x5F0] < 0xC0) || mode == 0x05 || mode == 0x06) {
        /* vertical zone, or a mode 5/6 screen (e.g. zone $29, the keeper of the three eggs): wander left/right with frequent jumps */
        if (--vdir_left <= 0) { vdir = (rnd() & 1) ? 0x80 : 0x40; vdir_left = 20 + rnd() % 100; }
        dir = vdir;
    }
    if (secret_up) return 0x10;                    /* test only: hold Up on the secret door */
    if (pause_left > 0) { pause_left--; return 0; }   /* stand still: shifts the timing relative to the enemies */
    if (jump_left > 0) { jump_left--; return dir | fire | 0x01; }
    if (--jump_wait <= 0) { jump_left = 4 + rnd() % 28; jump_wait = 6 + rnd() % 60; }
    return dir | fire;                             /* direction + B in taps */
}
static void bot2_rollback(long min_back, long target_x) {
    long back = min_back;                          /* rolls back at least min_back frames and until behind target_x */
    while (back < ring_n - 1 && back < RING - 1 && ring_x[(ring_n - 1 - back) % RING] > target_x) back++;
    if (back > ring_n - 1) back = ring_n - 1;
    if (back < 1) return;
    ring_n -= back;
    nes_restore(&nes, ring + (size_t)((ring_n - 1) % RING) * snap_sz);
    seed = seed * 7 + 13 + (uint32_t)fails; jump_left = 0; jump_wait = 1 + rnd() % 30;
    run_b = (rnd() & 3) ? 0x02 : 0x00;
    pause_left = (rnd() % 3 == 0) ? 5 + rnd() % 70 : 0;
    stuck = 0; rollbacks++;
}
/* after each frame: stores the state and decides whether to roll back */
static void bot2_after_frame(void) {
    uint8_t mode = nes.ram[0x70];
    if ((getenv("INVULN") || cheat) && playing() && nes.ram[0x390] < 0x0C) nes.ram[0x390] = 0x0F;   /* test only */
    if ((cheat & 8) && nes.ram[0x70] == 0x01 && prev_mode != 0x01 && nes.ram[0x38A] == 5 && !hidden_done[nes.ram[0xD0] & 7]) {
        hidden_done[nes.ram[0xD0] & 7] = 1; nes.ram[0x3D2] = 1;    /* test only: take the hidden-area route of this island */
        fprintf(stderr, "hidden route: island %d\n", nes.ram[0xD0] + 1);
    }
    {   static int warped; static long wx = -2;            /* test only: WARPX=x[,y] moves the player once when play starts */
        if (wx == -2) { const char *e = getenv("WARPX"); wx = e ? atol(e) : -1; }
        if (wx >= 0 && !warped && playing()) { const char *e = strchr(getenv("WARPX"), ',');
            nes.ram[0x620] = (uint8_t)(wx >> 8); nes.ram[0x630] = (uint8_t)wx;
            if (e) { long wy = atol(e + 1); nes.ram[0x650] = (uint8_t)(wy >> 8); nes.ram[0x660] = (uint8_t)wy; }
            { long cx = wx - 96; if (cx < 0) cx = 0; nes.ram[0xB2] = (uint8_t)cx; nes.ram[0xB3] = (uint8_t)(cx >> 8); }   /* camera X */
            if (e) { long cy = atol(e + 1) - 160; if (cy < 0) cy = 0; nes.ram[0xB4] = (uint8_t)cy; nes.ram[0xB5] = (uint8_t)(cy >> 8); }
            warped = 1; fprintf(stderr, "warp: x=%ld\n", wx); } }
    secret_up = 0;
    if ((cheat & 16) && nes.ram[0x70] == 0x02)    /* test only: secret exit (type $83 → $87) */
        for (int x = 4; x < 16; x++) {
            if (!nes.ram[0x5E0 + x]) continue;
            uint8_t ty = nes.ram[0x6A0 + x];             /* $83 breakable; $7B/$7C invisible eggs → $7D/$7E eggs → keys $57/$15 */
            static uint8_t egg_done[256];                 /* a hidden egg respawns when a bonus stage returns to the level: open it once */
            int egg = ty == 0x7A || ty == 0x80 || ty == 0x7B || ty == 0x7C || ty == 0x7D || ty == 0x7E;
            if (egg && egg_done[nes.ram[0xD2]]) continue;
            if ((ty == 0x83 || egg) && !(nes.ram[0x740 + x] & 0x80)) {
                nes.ram[0x740 + x] |= 0x80; nes.ram[0x6E0 + x] = 7;
                if (ty == 0x7D || ty == 0x7E || ty == 0x80) egg_done[nes.ram[0xD2]] = 1;
                fprintf(stderr, "secret: object $%02X in zone %02X defeated\n", ty, nes.ram[0xD2]);
            }
            if (ty == 0x87) {                             /* door ($FB: hold Up, $AE72): walk onto it; keys are picked up by walking */
                secret_up = 1;
                nes.ram[0x620] = nes.ram[0x620 + x]; nes.ram[0x630] = nes.ram[0x630 + x];
                nes.ram[0x650] = nes.ram[0x650 + x]; nes.ram[0x660] = nes.ram[0x660 + x];
            }
        }
    /* outside levels the forced flag must go: with $E5 = 1 a contact destroys the object instead of running its reaction,
       and the ending scenes (mode 3) advance only when the player touches an object that sets $76 ($ACC4/$ACCE) */
    if (cheat_e5 && !playing()) { nes.ram[0xE5] = 0; cheat_e5 = 0; }
    if (cheat && playing()) {                       /* test only: invincibility + float */
        if (cheat & 1) nes.ram[0xE5] = 1;          /* invincibility flag set by a script item: touching enemies destroys them ($AC45) */
        cheat_e5 = 1;
        long y = nes.ram[0x650] << 8 | nes.ram[0x660], cam = nes.ram[0xB5] << 8 | nes.ram[0xB4];
        if (y - cam < 0xC0 && y - cam > 0x10) safe_y = y;
        else if ((cheat & 2) && y - cam >= 0xC8 && safe_y >= 0) { nes.ram[0x650] = (uint8_t)(safe_y >> 8); nes.ram[0x660] = (uint8_t)safe_y; }
    }
    if (cheat && playing() && nes.ram[0xD2] >= 0x18 && nes.ram[0xD2] < 0x20) {   /* boss room: progress = boss HP going down */
        for (int x = 4; x < 16; x++)
            if (nes.ram[0x5E0 + x] && nes.ram[0x6A0 + x] >= 0xB0 && nes.ram[0x6A0 + x] <= 0xB8) {
                if (nes.ram[0x5D0 + x] < boss_hp) { boss_hp = nes.ram[0x5D0 + x]; stuck = 0; best_x = progress_metric(); }
            }
    } else boss_hp = 0xFF;
    /* death: transition to mode 7, or entering level substate 8 (death animation, $F5BA) */
    int died = ((prev_mode == 0x02 || prev_mode == 0x09) && mode == 0x0A && nes.ram[0x8C] == 0x07) ||
               (prev_mode == 0x02 && mode == 0x02 && prev_sub != 0x08 && nes.ram[0x71] == 0x08);
    /* progress is only measured while playing (e.g. not during the end-of-zone tally) */
    if ((cheat & 4) && nes.ram[0x70] == 0x02) {      /* test only: skip an area that makes no progress for 15000 frames */
        if (nes.ram[0xD2] != zone_cur) { zone_cur = nes.ram[0xD2]; zone_best = -1; zone_stall = 0; boss_weak = 0; }
        if (boss_weak)                                  /* every frame: boss at 1 HP, hittable (bit 4), harmless (bit 5 off) */
            for (int x = 4; x < 16; x++)
                if (nes.ram[0x5E0 + x] && nes.ram[0x6A0 + x] >= 0xB0 && nes.ram[0x6A0 + x] <= 0xB8 && !(nes.ram[0x740 + x] & 0x80)) {
                    if (nes.ram[0x5D0 + x] > 1) nes.ram[0x5D0 + x] = 1;
                    nes.ram[0x740 + x] = (uint8_t)((nes.ram[0x740 + x] | 0x10) & ~0x20);
                }
        /* the tally ($F69A) waits for sound channel 0 ($0527) to finish; a forced end interrupts the looping level music, so free it */
        if (forced_end) { if (nes.ram[0x71] == 0x09) nes.ram[0x527] = 0; else forced_end = 0; }
        long m = progress_metric();
        if (nes.ram[0x71] == 0x04 && m > zone_best) { zone_best = m; zone_stall = 0; }
        else if (nes.ram[0x71] == 0x04 && ++zone_stall > 15000 && nes.ram[0xD2] >= 0x18 && nes.ram[0xD2] < 0x20) {
            if (!boss_weak) { fprintf(stderr, "skip: boss of zone %02X weakened\n", nes.ram[0xD2]); skips++; }
            boss_weak = 1; zone_stall = 0;              /* boss room: keep the boss at 1 HP so the next axe defeats it normally */
        }
        else if (nes.ram[0x71] == 0x04 && zone_stall > 15000 && nes.ram[0xD2] < 0x58) {
            fprintf(stderr, "skip: zone %02X (island %d area %d) forced to its end\n", nes.ram[0xD2], nes.ram[0xD0] + 1, nes.ram[0xD1] + 1);
            nes.ram[0x71] = 0x09; nes.ram[0x390] = 1; zone_stall = 0; skips++; forced_end = 1;
        }
    }
    if (playing()) { long x = progress_metric(); if (x > best_x) { best_x = x; stuck = 0; } else stuck++; }
    else stuck = 0;
    if (died || stuck > 1800) {
        if (died) deaths++;
        long x = progress_metric();
        fails = (x > fail_x - 0x60 && x < fail_x + 0x60) ? fails + 1 : 1;   /* consecutive failures at the same spot */
        fail_x = x;
        long f = fails < 12 ? fails : 12;
        bot2_rollback(30 + 20 * f, x - 0x20 * f);
        prev_mode = nes.ram[0x70]; prev_sub = nes.ram[0x71];
        return;
    }
    if (mode != 0x02 && mode != 0x09 && mode != 0x0A) best_x = 0;
    if (mode != prev_mode && (mode == 0x02 || mode == 0x09) && prev_mode == 0x0A) best_x = 0;   /* zona nueva */
    prev_mode = mode; prev_sub = nes.ram[0x71];
    ring_x[ring_n % RING] = (mode == 0x02 || mode == 0x09) ? progress_metric() : -1;
    nes_snapshot(&nes, ring + (size_t)(ring_n % RING) * snap_sz); ring_n++;
}

int main(int c, char **v) {
    if (c < 4 || nes_load(&nes, v[1])) { fprintf(stderr, "usage: headless ROM FRAMES OUT.ppm (or the ROM failed to load)\n"); return 1; }
    nes_reset(&nes);
#ifdef RECOMP
    recomp_install();
#endif
    if (getenv("TRACE_IRQ")) nmi_trace = trace_irq;
    if (getenv("WATCH")) { nes_watch_addr = (int)strtol(getenv("WATCH"), 0, 16) & 0x7FF; nes_watch_fn = watch_print; }
    if (getenv("LOAD_PATH") && nes_load_state(&nes, getenv("LOAD_PATH"))) { fprintf(stderr, "could not load the state\n"); return 1; }
    int wide = getenv("WIDE") ? atoi(getenv("WIDE")) : 0;
    if (wide) { ws_enable(&nes, wide_buf, getenv("WS") ? atoi(getenv("WS")) : WS_MARGIN_16_9); ws_check = 1; }
    if (getenv("SPRITES")) { ws_fix_sprites = 1; ws_check = 1; }
    int fix = getenv("FIX") ? atoi(getenv("FIX")) : 0;
    if (fix) { ws_set_fix(&nes, 1); if (fix > 1) ws_check = 1; }
    const char *script = getenv("INPUT");
    int progress = getenv("PROGRESS") != NULL;
    int bot = getenv("BOT") ? atoi(getenv("BOT")) : 0, hash = getenv("HASH") != NULL;
    cheat = getenv("CHEAT") ? atoi(getenv("CHEAT")) : 0;   /* 1 = invincible, 2 = float, 3 = both */
    opt_max_lives = getenv("MAX_LIVES") != NULL;   /* enhancement: start with 99 lives */
    opt_title_after_ending = getenv("TITLE_AFTER_ENDING") != NULL;   /* enhancement: Start after the credits -> title */
    if (bot == 2) { snap_sz = nes_snapshot_size(); ring = malloc(snap_sz * RING); if (!ring) return 1; }
    long shots = getenv("SHOTS") ? atol(getenv("SHOTS")) : 0;
    long frames = atol(v[2]);

    for (long i = 0; i < frames; i++) {
        nes.pad[0] = 0;
        if (script) { int p = script_pad(script, i); if (p >= 0) nes.pad[0] = (uint8_t)p; }
        if (bot == 1 && i > 300) nes.pad[0] = bot_pad(i);
        if (bot == 2 && i > 300) nes.pad[0] = bot2_pad(i);
        nes_run_frame(&nes);
        nes.apu.buf_len = 0;
        if (bot == 2) bot2_after_frame();
        if (getenv("SAVE_ZONE") && nes.ram[0x70] == 0x02 && nes.ram[0x71] == 0x04 &&
            nes.ram[0xD2] == (uint8_t)strtol(getenv("SAVE_ZONE"), 0, 16) && save_type_ok()) {
            const char *sp = getenv("SAVE_PATH") ? getenv("SAVE_PATH") : "save.state";
            int r = nes_save_state(&nes, sp);
            fprintf(stderr, "state saved to %s (frame %ld, zone %02X): %s\n", sp, i, nes.ram[0xD2], r ? "ERROR" : "ok");
            ppu_write_ppm(&nes, v[3]);
            return r;
        }
        if (shots && i % shots == 0) {
            char p[600];
            snprintf(p, sizeof p, "%s_%05ld.ppm", v[3], i); ppu_write_ppm(&nes, p);
            if (wide) { snprintf(p, sizeof p, "%s_%05ld", v[3], i); write_wide(p); }
            snprintf(p, sizeof p, "%s_%05ld.ram", v[3], i);
            FILE *rf = fopen(p, "wb");
            if (rf) { fwrite(nes.ram, 1, 0x800, rf); fclose(rf); }
            snprintf(p, sizeof p, "%s_%05ld.vram", v[3], i);   /* nametables (2 KB) + palette (32) + MMC3 registers (8) */
            rf = fopen(p, "wb");
            if (rf) { fwrite(nes.vram, 1, 0x800, rf); fwrite(nes.palette, 1, 32, rf); fwrite(nes.regs, 1, 8, rf); fclose(rf); }
            fprintf(stderr, "f%ld mode=%X zone=%02X x=%04lX deaths=%ld rollbacks=%ld\n", i, nes.ram[0x70], nes.ram[0xD2], player_x(), deaths, rollbacks);
        }
        if (hash) printf("%ld %08X\n", i, nes_ram_hash(&nes));
        if (progress) {
            static int pm = -1, pz = -1;
            if (nes.ram[0x70] != pm || nes.ram[0xD2] != pz) {
                pm = nes.ram[0x70]; pz = nes.ram[0xD2];
                fprintf(stderr, "f%ld mode=%X zone=%02X island=%d area=%d done=%d lives=%02X score=%02X%02X%02X0 deaths=%ld\n", i, pm, pz,
                        nes.ram[0xD0] + 1, nes.ram[0xD1] + 1, nes.ram[0x38A], nes.ram[0x394], nes.ram[0x393], nes.ram[0x392], nes.ram[0x391], deaths);
            }
        }
    }
    printf("pc=%04X frame=%llu expected=%d\n", nes.pc, (unsigned long long)nes.frame, nes_is_expected_game(&nes));
#ifdef RECOMP
    if (getenv("FBDUMP")) {
        FILE *f = fopen(getenv("FBDUMP"), "w");
        if (f) {
            for (int b = 0; b < 16; b++)
                for (int a = 0; a < 0x8000; a++)
                    if (recomp_fb_count[b][a]) fprintf(f, "%X %04X %u\n", b, a + 0x8000, recomp_fb_count[b][a]);
            fclose(f);
        }
    }
    fprintf(stderr, "fallback: rom=%llu ram=%llu instr\n", recomp_fallback_rom, recomp_fallback_ram);
#endif
    if (fix > 1 && !wide) wide = 2;
    if (wide) {
        extern long long ws_col_bad[256], ws_col_n[256], ws_row_bad[240], ws_row_n[240], ws_zone_bad[256], ws_zone_n[256];
        extern long long ws_frames_level[256], ws_frames_other[256];
        if (nes.ws_fb) write_wide(v[3]);
        fprintf(stderr, "widescreen self-check: %d/1000 background pixels match the PPU\n", ws_selftest(&nes));
        for (int i = 0; wide > 1 && i < 256; i++) {
            if (ws_zone_n[i] || ws_frames_other[i]) fprintf(stderr, "zone %02X miss %5.2f%%  frames %lld level, %lld other\n", i,
                ws_zone_n[i] ? 100.0 * ws_zone_bad[i] / ws_zone_n[i] : 0.0, ws_frames_level[i], ws_frames_other[i]);
        }
        for (int i = 0; wide > 1 && i < 256; i++) {
            if (ws_col_n[i] && 100 * ws_col_bad[i] > ws_col_n[i]) fprintf(stderr, "column %d miss %.2f%%\n", i, 100.0 * ws_col_bad[i] / ws_col_n[i]);
            if (i < 240 && ws_row_n[i] && 100 * ws_row_bad[i] > ws_row_n[i]) fprintf(stderr, "line %d miss %.2f%%\n", i, 100.0 * ws_row_bad[i] / ws_row_n[i]);
        }
    }
    for (int z = 0; ws_check && z < 0x60; z++)
        if (ws_sprites_fixed[z]) fprintf(stderr, "zone %02X: %ld sprite lines drawn with the graphics they appeared with\n", z, ws_sprites_fixed[z]);
    ppu_write_ppm(&nes, v[3]);
    return 0;
}
