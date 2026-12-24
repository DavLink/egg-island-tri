/* Egg Island Tri - Copyright (C) 2026 DavLink
 * SPDX-License-Identifier: GPL-3.0-or-later */
/* Egg Island Tri - NES hardware runtime: the machine state and the interfaces between its parts.
 *
 *   cpu.c         6502 interpreter (the reference CPU; the recompiled code falls back to it)
 *   nes.c         memory map, MMC3 mapper, scanline PPU, frame loop, save states
 *   apu.c         sound
 *   widescreen.c  the extra columns left and right of the picture (port option)
 *   ws_hooks.c    widescreen hooks at game addresses (see ws_patches.txt)
 *
 * The ROM is loaded at runtime from the user's file; nothing from the game is compiled in. */
#ifndef NES_H
#define NES_H
#include <stdint.h>
#include <stddef.h>
#include "apu.h"

/* widescreen: pixels added on each side of the NES picture. More than 107 would not fit the 8-bit operands of the
 * spawn and despawn patches (ws_patches.txt). */
#define WS_MARGIN_16_9     85   /* 426x240 */
#define WS_MARGIN_MIN      8
#define WS_MARGIN_MAX      107  /* 470x240 */
#define WS_OVERCLOCK_LINES 80   /* widescreen: extra CPU scanlines per frame (more objects are alive at once) */
#define WS_WIDTH_MAX (256 + 2 * WS_MARGIN_MAX)

/* The field order and types are part of the save-state format: add new fields only at the end. */
typedef struct {
    /* ---- CPU ---- */
    uint8_t a, x, y, s, p;
    uint16_t pc;
    uint64_t cycles;
    int nmi_pending;
    /* ---- memory ---- */
    uint8_t ram[0x800];
    uint8_t *prg; size_t prg_size;          /* PRG-ROM (from the user's file) */
    uint8_t *chr; size_t chr_size;          /* CHR-ROM (from the user's file) */
    uint8_t prg_ram[0x2000];
    /* ---- MMC3 mapper ---- */
    uint8_t bank_select, regs[8], mirroring, irq_latch, irq_counter, irq_enabled, irq_reload;
    int irq_pending;
    /* ---- PPU ---- */
    uint8_t ppuctrl, ppumask, ppustatus, oamaddr, ppudata_buf;
    uint16_t v, t;                          /* current / temporary VRAM address ("loopy" registers) */
    uint8_t fine_x, w;                      /* fine X scroll, first/second write toggle */
    uint8_t vram[0x800], palette[32], oam[256];
    int scanline; uint64_t frame;
    uint64_t dot_base;       /* PPU dots elapsed at the start of the current frame (absolute timeline) */
    uint64_t nmi_cycle;      /* earliest cycle at which the next NMI can be taken */
    uint64_t io_safe_cycle;  /* during vblank: last cycle before rendering resumes (0 while rendering) */
    /* ---- input ---- */
    uint8_t pad[2], pad_shift[2], strobe;
    /* ---- options (not part of the emulated machine) ---- */
    uint8_t opt_no_sprite_limit;            /* draw all sprites on a line instead of the NES limit of 8 */
    uint8_t is_shadow;                      /* oracle copy of the machine: no audio, no hooks */

    /* ==== everything above is the machine state copied by the oracle (offsetof(NES, apu)) ==== */

    APU apu;
    uint32_t framebuffer[256 * 240];
    uint8_t line_sprite[256];       /* 1 where the line just rendered shows a sprite pixel */
    uint16_t line_scroll_x[240];    /* PPU horizontal scroll (0-511) used for each line */

    /* ---- widescreen (port option) ---- */
    int ws_margin;                  /* extra pixels on each side, 0 = off */
    uint32_t *ws_fb;                /* (256 + 2*margin) x 240, filled line by line while the PPU renders */
    /* objects as the game's sprite builder (bank F $E8C4) saw them: build = since the last OAM DMA,
     * shown = the ones that built the sprites the PPU shows now */
    /* drawn = first OAM entry, 0 = not drawn; r4 = CHR bank R4 it was made for, 0 = not known (ws_sprite_banks) */
    struct WsObj { int16_t x; uint8_t y, frame, flags, frameset, drawn, r4; } ws_obj_build[16], ws_obj_shown[16];
    /* not used; they keep the size of the structure, which older save states depend on */
    uint8_t ws_unused1[2]; uint16_t ws_unused2; uint8_t ws_unused3[4]; int32_t ws_unused4; int ws_unused5;
    uint8_t ws_unused6[3]; uint16_t ws_unused7;
    uint8_t ws_snap[0x800];         /* RAM at the last OAM DMA: what the sprites on screen were built from */
} NES;

/* ---- machine (nes.c, cpu.c) ---- */
int  nes_load(NES *n, const char *path);
void nes_reset(NES *n);
uint8_t nes_read(NES *n, uint16_t addr);
void nes_write(NES *n, uint16_t addr, uint8_t val);
void nes_run_frame(NES *n);                 /* runs CPU + PPU for one video frame (262 lines) */
int  cpu_step(NES *n);                      /* interpreter: executes one instruction, returns cycles */
void cpu_nmi(NES *n);
void cpu_irq(NES *n);
void cpu_call_interp(NES *n, uint16_t target, uint16_t jsr_site);   /* JSR + run to the RTS */
uint8_t prg_bank_of(NES *n, uint16_t addr); /* which 8 KB PRG bank is mapped at addr (>= $8000) */
void ppu_render_line(NES *n, int line);
void ppu_write_ppm(NES *n, const char *path);
uint32_t nes_ram_hash(NES *n);
uint32_t nes_live_ram_hash(NES *n);
int  nes_save_state(NES *n, const char *path);    /* 0 = ok */
int  nes_load_state(NES *n, const char *path);
size_t nes_snapshot_size(void);                 /* rewind snapshots: machine + widescreen state, no picture */
void nes_snapshot(const NES *n, uint8_t *out);
void nes_restore(NES *n, const uint8_t *in);
int  nes_is_expected_game(NES *n);                /* 1 if the loaded ROM is the game the port is made for */
int  rom_path_recall(const char *ini, char *out, int size);   /* last ROM used (egg_island.ini), 0 if none */
void rom_path_remember(const char *ini, const char *rom);

/* Executes CPU code until the given cycle count. The default is the interpreter; the recompiled build
 * replaces it. */
extern void (*cpu_run_until)(NES *n, uint64_t cycle);
void cpu_run_until_interp(NES *n, uint64_t cycle);
extern void (*nmi_trace)(NES *n);            /* optional: called at every NMI entry (verification) */

/* Extra CPU time per frame, in scanlines, run after the last visible line (the PPU is idle there), so busy
 * frames finish before the next NMI instead of slowing the game down. The APU is held still meanwhile, so
 * audio keeps its speed. 0 = original timing. */
extern int nes_overclock_lines;
extern int apu_frozen;                       /* 1 while the overclock lines run */

/* ---- widescreen (widescreen.c, ws_hooks.c) ---- */
extern int ws_spawn_extra;                   /* not 0 = widescreen on: the game patches apply */
extern int opt_max_lives;                    /* enhancement: new game and continue start with 99 lives */
extern int opt_title_after_ending;           /* enhancement: Start on the last screen of the ending -> title */
extern int ws_check;                         /* 1 = collect self-check statistics */
int  ws_view(const uint8_t *ram, int cam, int *left, int *right);   /* extra pixels on each side; 0 = none here */
int  ws_ext_left(NES *n);                    /* the same for the live camera, 0 with widescreen off */
int  ws_ext_right(NES *n);
int  ws_follow_x(NES *n);                    /* screen X at which the camera follows the player */
int  ws_is_hud(NES *n, int oam_index);               /* sprites kept in the middle of the wide picture */
void ws_line(NES *n, int line);                       /* after each rendered line: edge repair, wide picture */
extern int ws_fix_edges;                     /* the scroll glitches at the picture's edges are repaired */
void ws_set_fix(NES *n, int on);             /* turns that on or off; only the picture changes, not the game */
extern int ws_fix_sprites;                   /* the same without widescreen, where it changes nothing (a check) */
extern long ws_sprites_fixed[0x60];          /* per zone: sprite lines drawn from another bank than the PPU's (ws_check) */
extern int ws_oam_r4[64];                    /* per sprite: the CHR bank to use for $1800-$1BFF, -1 = the PPU's */
void ws_sprite_banks(NES *n);                /* before the first line of a frame: fills that table */
int  ws_far_outside(int x);                  /* object too far outside the NES picture to be built into the OAM */
int  ws_bank_at(NES *n, int world_x);        /* R4 for an object that appears there */
void ws_render_objects(NES *n, uint32_t *out);        /* objects outside 0..255 */
/* front ends: turn widescreen on/off (view, spawn distance, overclock, no sprite limit while on; turning it off
 * leaves the sprite limit to the caller); buf holds ws_width() x 240 pixels, filled line by line during each frame */
void ws_enable(NES *n, uint32_t *buf, int margin);     /* margin: 0 = off, WS_MARGIN_* */
int  ws_width(void);                          /* width of the wide picture now */
int  ws_selftest(NES *n);                    /* per mille of playfield pixels the map lookup reproduces */
uint8_t ppu_peek(NES *n, uint16_t a);        /* PPU memory read without side effects */
extern uint8_t ppu_line_bg[256], ppu_line_pixel[256], ppu_line_hud[256], ppu_line_sprite[256];

/* Widescreen patches by game address: ws_patches.txt, compiled into gen/ws_table.c by recomp.py and applied
 * by the interpreter (the recompiled code gets them inline). */
enum { WS_HOOK, WS_WSHOOK, WS_WSJUMP, WS_IMM, WS_OPTJUMP, WS_OPTIMM };
typedef struct { uint8_t bank, kind; uint16_t addr; void (*fn)(void); } WsPatch;
extern const WsPatch ws_patches[];
extern const int ws_patch_count;

/* ---- APU write logging, used by the oracle so replacement routines keep the original's audio timing ---- */
typedef struct { uint64_t cycle; uint16_t addr; uint8_t val; } ApuWrite;
typedef struct { ApuWrite w[2048]; int len; } ApuWriteLog;
extern ApuWriteLog *apu_shadow_log;   /* non-NULL: APU writes of the shadow machine are recorded here */
extern ApuWriteLog *apu_capture;      /* non-NULL: APU writes of the real machine are recorded, not applied */
#endif
