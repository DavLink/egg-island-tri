/* Egg Island Tri - Copyright (C) 2026 DavLink
 * SPDX-License-Identifier: GPL-3.0-or-later */
/* Widescreen (port option, off by default): a picture of up to 470x240 (426x240 is 16:9) instead
 * of 256x240.
 *
 * The NES only holds the 256-pixel view in its nametables, so the extra columns are drawn by the port straight from
 * the level data, with the same lookup as the game (bank E $C873/$C843): layout -> screen -> 32x32 block -> tile.
 * Palettes and pattern tables come from the live PPU/MMC3 state, so colours, fades and tile animations match.
 *
 * Where the extra columns go (ws_view): in most zones the camera only moves right ($7D bit 0 clear, bank D $A3B4) and
 * the player can't walk back past its left edge, so all of them go to the right, ahead of the player. Free-scrolling
 * zones ($7D = 1) get half on each side. The view never leaves the level: at its end the picture stops and the NES
 * picture slides to the right inside it. Boss rooms and one-screen rooms stay 256 wide between black bars.
 *
 * The same lookup repairs the edges of the picture while scrolling, also without widescreen (ws_fix_line).
 *
 *   ws_line            called by the frame loop after each line: ws_fix_line and ws_render_line
 *   ws_render_line     one line, right after the PPU drew it (it uses the scroll of that very line)
 *   ws_render_objects  objects outside the NES picture, after the last visible line
 *   ws_view            the view for a camera position; the gameplay patches (ws_hooks.c) use the same one */
#include "nes.h"
#include <string.h>

extern const uint32_t nes_palette_rgb[64];

#define NO_ENTRY 0xFF                 /* outside the level: black */
#define FIRST_BOSS_ZONE 0x18
#define LAST_BOSS_ZONE  0x1F
#define HUD_FIRST 1                   /* OAM entries of the HUD: sprites $0750-$075B (12-15 are used by the game) */
#define HUD_LAST  12

int opt_max_lives;
int opt_title_after_ending;
int ws_spawn_extra;                   /* 0 = original game: every widescreen patch is off */
int ws_check;
int ws_fix_edges;                     /* ws_fix_line is on */
long long ws_col_bad[256], ws_col_n[256], ws_row_bad[240], ws_row_n[240], ws_zone_bad[256], ws_zone_n[256];
long long ws_frames_level[256], ws_frames_other[256];   /* self-check: frames with / without a level shown, by zone */

static int margin = WS_MARGIN_16_9;  /* extra pixels on each side of the NES picture, or twice as many on one */
int ws_width(void) { return 256 + 2 * margin; }

/* ---- the view ----------------------------------------------------------------------------------------- */

static int word(const uint8_t *r, int a) { return r[a] | r[a + 1] << 8; }

/* RAM (or its zero page) -> how many of the extra pixels are left of the NES picture (*left) and right of it.
 * Returns 0 where the picture stays as on the NES (black bars). */
int ws_view(const uint8_t *r, int cam, int *left, int *right) {
    int level = (r[0x8E] + 1) * 256, zone = r[0xD2];
    *left = *right = 0;
    if (r[0x70] == 0) return 0;                               /* title: its map holds scenery not meant to be seen */
    if (level < ws_width() || zone >= 0x60 || (zone >= FIRST_BOSS_ZONE && zone <= LAST_BOSS_ZONE)) return 0;
    int v = (r[0x7D] & 1) ? cam - margin : cam;
    if (v > level - ws_width()) v = level - ws_width();
    if (v < 0) v = 0;
    int l = cam - v;
    if (l < 0 || l > 2 * margin) return 0;                 /* camera outside the level: not a level */
    *left = l; *right = 2 * margin - l;
    return 1;
}

/* ---- map lookup --------------------------------------------------------------------------------------- */

static uint8_t level_zp[256];         /* zero page of the level on screen: map pointers, camera */
static const uint8_t *R = level_zp;

static uint8_t lvl(NES *n, int addr) { return n->prg[(R[0xC8] * 8192u + (addr & 0x1FFF)) % n->prg_size]; }

/* tile and attribute byte at world tile (col, row); 0 outside the map. Rows count 32 per screen, 30-31 unseen. */
static int map_tile(NES *n, int col, int row, uint8_t *tile, uint8_t *attr) {
    int w = R[0x8E] + 1, h = R[0x8F] + 1;
    if (col < 0 || row < 0 || col >= w * 32 || row >= h * 32) return 0;
    uint8_t screen = lvl(n, word(R, 0xB6) + (row >> 5) * w + (col >> 5));
    uint8_t block = lvl(n, word(R, 0x90) + screen * 64 + ((row >> 2) & 7) * 8 + ((col >> 2) & 7));
    *tile = lvl(n, word(R, 0xC6) + block * 16 + (row & 3) * 4 + (col & 3));
    *attr = lvl(n, word(R, 0xC2) + block);
    return 1;
}

/* background palette entry (0-15) at world x and display line y (240 per screen); NO_ENTRY outside the level */
static uint8_t map_entry(NES *n, int x, int y) {
    int ymax = (R[0x8F] + 1) * 240 - 1;
    uint8_t tile, attr;
    if (y < 0) y = 0;
    if (y > ymax) y = ymax;                                    /* overhang of a few lines: repeat the edge */
    if (x < 0) return NO_ENTRY;
    int yw = y / 240 * 256 + y % 240, col = x >> 3, row = yw >> 3;
    if (!map_tile(n, col, row, &tile, &attr)) return NO_ENTRY;
    int pal = attr >> (((row & 2) ? 4 : 0) + ((col & 2) ? 2 : 0)) & 3;
    int a = ((n->ppuctrl & 0x10) ? 0x1000 : 0) + tile * 16 + (yw & 7), bit = 7 - (x & 7);
    int c = (ppu_peek(n, (uint16_t)a) >> bit & 1) | (ppu_peek(n, (uint16_t)(a + 8)) >> bit & 1) << 1;
    return (uint8_t)(c ? pal * 4 + c : 0);
}

/* Is the level of this zero page the one in the nametables? Compared by sampling tiles of the visible area, so
 * loading, fades, rooms, the demo and screens that are not levels need no list of game modes. */
static int level_on_screen(NES *n, const uint8_t *zp) {
    const uint8_t *keep = R;
    int same = 0, total = 0, col0 = word(zp, 0xB2) >> 3, y0 = zp[0xB5] * 240 + zp[0xB4];
    R = zp;
    for (int sy = 36; sy < 224; sy += 20)
        for (int c = 2; c < 31; c += 3) {
            uint8_t tile, attr;
            int y = y0 + sy, row = y / 240 * 32 + y % 240 / 8;
            total++;
            if (map_tile(n, col0 + c, row, &tile, &attr))
                same += tile == ppu_peek(n, (uint16_t)(0x2000 | ((col0 + c) & 32) << 5 | (row & 31) << 5 | ((col0 + c) & 31)));
        }
    R = keep;
    return same * 100 >= total * 70;
}

/* ---- one line ----------------------------------------------------------------------------------------- */

static int shown;                     /* the frame being drawn shows a level with extra columns */
static int fixable;                   /* the frame being drawn shows a level whose edges can be repaired */
static int off = WS_MARGIN_16_9;           /* where the NES picture starts in the wide one */
static uint8_t opaque[240][WS_WIDTH_MAX]; /* background pixels that hide sprites of low priority */
static uint8_t covered[240][WS_WIDTH_MAX];/* HUD pixels: nothing is drawn over them */
static uint8_t sprites_on[240];

static uint32_t rgb(NES *n, int entry) { return nes_palette_rgb[ppu_peek(n, (uint16_t)(0x3F00 + entry)) & 0x3F]; }
static int wrap(int v, int m) { v = (v % m + m) % m; return v >= m / 2 ? v - m : v; }

static void begin_frame(NES *n) {
    static int title;                 /* on the title screen (mode $70 = 0) or in the fade ($0A) out of it */
    int left, right, mode = n->ws_snap[0x70];
    if (mode == 0) title = 1;
    else if (mode != 0x0A) title = 0;
    /* the snapshot was taken at the start of the NMI that set this frame's scroll from that very camera */
    int live = level_on_screen(n, n->ws_snap);
    if (live) {
        /* in the fade ($0A) out of a level the game already has the next zone in $D2 (a boss room: no extra columns)
         * while its map (bank $C8, size $8E/$8F) is still the old one, on screen: keep the zone of that one */
        uint8_t z = level_zp[0xD2];
        int same_map = level_zp[0xC8] == n->ws_snap[0xC8] && level_zp[0x8E] == n->ws_snap[0x8E] && level_zp[0x8F] == n->ws_snap[0x8F];
        memcpy(level_zp, n->ws_snap, sizeof level_zp);
        if (n->ws_snap[0x70] == 0x0A && same_map) level_zp[0xD2] = z;
    }
    /* leaving a level the game switches to the next one before fading out: the old one is still on screen */
    int ok = (n->ppumask & 0x08) && (live || level_on_screen(n, level_zp));
    int cam = word(R, 0xB2), dx = wrap(n->line_scroll_x[0] - cam, 512);
    if (dx >= -16 && dx <= 16) cam += dx;
    shown = ok && !title && ws_view(R, cam, &left, &right);
    off = shown ? left : margin;
    int zone = R[0xD2];
    fixable = ok && !title && zone < 0x60 && !(zone >= FIRST_BOSS_ZONE && zone <= LAST_BOSS_ZONE);
    if (ws_check && (n->ppumask & 0x08)) (ok ? ws_frames_level : ws_frames_other)[n->ws_snap[0xD2]]++;
}

/* Pixels of the NES picture the game has not finished drawing (a TV hid most of them): the blanked or old column on
 * the left, the columns not loaded yet on the right ($9A/$9B = the next one, bank E $C50C) and, in levels that scroll
 * vertically, the rows being replaced at the top and bottom. They are taken from the map like the extra columns. */
static int stale(int line, int x, int x0) {
    return x < 8 || x >= 256 - (x0 & 7) || (x0 + x) >> 3 >= word(R, 0x9A) - 1
        || (R[0x8F] && (line < 16 || line >= 224));
}

static void self_check(NES *n, int line, int x0, int y) {     /* the same lookup must reproduce the PPU's picture */
    for (int x = 0; x < 256; x++) {
        uint8_t e = map_entry(n, x0 + x, y);
        if (e == NO_ENTRY || stale(line, x, x0)) continue;
        int bad = rgb(n, e) != rgb(n, ppu_line_bg[x]);
        ws_col_n[x]++; ws_col_bad[x] += bad;
        ws_row_n[line]++; ws_row_bad[line] += bad;
        ws_zone_n[R[0xD2]]++; ws_zone_bad[R[0xD2]] += bad;
    }
}

/* Level position of a line: world x of its first pixel (*x0) and y. Returns 0 if the line is not part of the level. */
static int level_line(NES *n, int line, int *x0, int *y) {
    int cam = word(R, 0xB2), wy = R[0xB5] * 240 + R[0xB4] + line;
    int dx = wrap(n->line_scroll_x[line] - cam, 512);
    int dy = wrap(((n->v >> 5) & 31) * 8 + (n->v >> 12 & 7) - wy % 240, 240);
    if (dy < -16 || dy > 16) dy = 0;
    *x0 = cam + dx; *y = wy + dy;
    return (n->ppumask & 0x08) && dx >= -64 && dx <= 64;
}

/* The NES picture without its scroll glitches: the unfinished background at the edges (stale) taken from the map. */
static void ws_fix_line(NES *n, int line) {
    uint32_t *row = n->framebuffer + line * 256;
    int x0, y;
    if (!fixable || !level_line(n, line, &x0, &y)) return;
    if (ws_check && !n->ws_fb) self_check(n, line, x0, y);
    int rows = R[0x8F] && (line < 16 || line >= 224);
    for (int x = 0; x < 256; x++) {
        if (x == 8 && !rows) x = 232;                          /* only the edges: the rest is as the PPU drew it */
        if (n->line_sprite[x] || !stale(line, x, x0)) continue;
        uint8_t e = map_entry(n, x0 + x, y);
        if (e != NO_ENTRY) row[x] = rgb(n, e);
    }
}

static void ws_render_line(NES *n, int line) {
    int width = ws_width();
    uint32_t *row = n->ws_fb + line * width;
    int rendering = n->ppumask & 0x18;
    memset(row, 0, width * sizeof *row);
    memset(opaque[line], 0, width); memset(covered[line], 0, width);
    sprites_on[line] = (n->ppumask & 0x10) != 0;
    if (!rendering || !shown) {
        memcpy(row + off, &n->framebuffer[line * 256], 256 * sizeof *row);
        return;
    }
    int x0, y, playfield = level_line(n, line, &x0, &y);
    if (playfield && ws_check) self_check(n, line, x0, y);
    for (int c = 0; c < width; c++) {
        int x = c - off;
        uint8_t e = NO_ENTRY;
        if (x >= 0 && x < 256) {
            if (playfield && !ppu_line_sprite[x] && stale(line, x, x0)) e = map_entry(n, x0 + x, y);
            if (e == NO_ENTRY) e = ppu_line_pixel[x];
            opaque[line][c] = ppu_line_bg[x] != 0;
        } else if (playfield) {
            e = map_entry(n, x0 + x, y);
            opaque[line][c] = e != NO_ENTRY && e != 0;
        }
        if (e != NO_ENTRY) row[c] = rgb(n, e);
    }
    for (int x = 0; x < 256; x++)                             /* the HUD stays in the middle of the wide picture */
        if (ppu_line_hud[x]) { row[margin + x] = rgb(n, ppu_line_hud[x]); covered[line][margin + x] = 1; }
}

/* Called by the frame loop right after the PPU drew 'line' (n->v is still that line's address). */
void ws_line(NES *n, int line) {
    if (line == 0) begin_frame(n);
    if (ws_fix_edges && (n->ppumask & 0x18)) ws_fix_line(n, line);
    if (n->ws_fb) ws_render_line(n, line);
}

void ws_set_fix(NES *n, int on) {
    if (on && !ws_fix_edges && !n->ws_margin) memcpy(n->ws_snap, n->ram, sizeof n->ws_snap);
    ws_fix_edges = on;
}

/* Per mille of playfield background pixels where the map lookup gives the PPU's colour; -1 if none was compared. */
int ws_selftest(NES *n) {
    long long bad = 0, all = 0;
    (void)n;
    for (int i = 0; i < 256; i++) { bad += ws_col_bad[i]; all += ws_col_n[i]; }
    return all ? (int)((all - bad) * 1000 / all) : -1;
}

/* ---- objects outside the NES picture --------------------------------------------------------------------
 * The game's sprite builder (bank F $E8A9) hides every 8-pixel piece whose X is outside 0..255. Here they are drawn
 * from the same metasprite data: frame < $80 -> bank 7 table w($8006), $80-$BF -> bank 6 w($8006), >= $C0 -> bank 6
 * w($8006 + 2 * set). Data: count, then per piece Y (bit 0 = keep the attribute, signed Y / 2), tile, [attribute], X. */
static uint8_t rom(NES *n, int bank, int a) { return n->prg[bank * 0x2000 + (a & 0x1FFF)]; }
static int romw(NES *n, int bank, int a) { return rom(n, bank, a) | rom(n, bank, a + 1) << 8; }

/* Sprite tiles of bank R4 change along a level (bank E $D9B9: list of (camera screen, bank) at $B0 in bank 7). An
 * object standing beyond the screen where the next change happens was made for the next bank. */
enum { NEW_BANK = 32 };              /* objects up to 32 px before that screen's end are made for the new bank (all zones checked) */
static int next_r4(NES *n, int world_x) {
    int p = word(R, 0xB0), found = -1;
    for (int i = 0; i < 8; i++, p += 2) {
        int screen = rom(n, 7, p);
        if (!screen || world_x < (screen + 1) * 256 - NEW_BANK) break;
        if (screen > R[0xB3]) found = rom(n, 7, p + 1);
    }
    return found;
}

/* ---- the graphics of each object ----------------------------------------------------------------------
 * The game changes R4 for all objects at once, when the camera reaches a screen; on the NES the others are out of the
 * picture by then. In widescreen they are not, and would show other enemies' tiles (fish drawn as sea horses). So each object keeps the bank of the place where it
 * appeared (ws_hooks.c: from the spawn list, or its parent's), and its sprites are drawn from that one. */
int ws_fix_sprites;
long ws_sprites_fixed[0x60];
int ws_oam_r4[64];

/* The zone's banks: descriptor byte 15 (bank B, table $A043), then the change list, byte 16 (bank 7, table w($801A)). */
static int zone_banks(NES *n, int zone, int *list) {
    if (zone >= 0x60 || (zone >= FIRST_BOSS_ZONE && zone <= LAST_BOSS_ZONE)) return 0;
    int d = romw(n, 0x0B, 0xA043 + 2 * zone);
    *list = romw(n, 7, romw(n, 7, 0x801A) + 2 * rom(n, 0x0B, d + 16));
    return rom(n, 0x0B, d + 15);
}
int ws_bank_at(NES *n, int world_x) {
    int p, bank = zone_banks(n, n->ram[0xD2], &p);
    if (!bank) return 0;
    /* it comes into the NES picture when the camera is 256 px before it */
    for (int i = 0; i < 8 && rom(n, 7, p) && world_x >= (rom(n, 7, p) + 1) * 256 - NEW_BANK; i++, p += 2) bank = rom(n, 7, p + 1);
    return bank;
}
static int is_zone_bank(NES *n, int bank) {
    int p, first = zone_banks(n, n->ws_snap[0xD2], &p);
    if (!first) return 0;
    if (bank == first) return 1;
    for (int i = 0; i < 8 && rom(n, 7, p); i++, p += 2) if (rom(n, 7, p + 1) == bank) return 1;
    return 0;
}
/* the bank to draw it from, or -1: the PPU's (bank not known, or R4 has something else than the zone's banks) */
static int object_bank(NES *n, const struct WsObj *o) {
    return o->r4 && o->r4 != n->regs[4] && is_zone_bank(n, o->r4) && is_zone_bank(n, n->regs[4]) ? o->r4 : -1;
}

static void draw_tile(NES *n, uint32_t *out, int sx, int sy, int pattern, uint8_t attr, int r4) {
    for (int r = 0; r < 8; r++) {
        int py = sy + r, a = pattern + ((attr & 0x80) ? 7 - r : r);
        if (py < 0 || py >= 240 || !sprites_on[py]) continue;
        uint8_t lo, hi;
        if (r4 >= 0 && (a & 0x1C00) == 0x1800) {
            const uint8_t *chr = n->chr + (r4 * 1024u + (a & 0x3FF)) % n->chr_size;
            lo = chr[0]; hi = chr[8];
        } else { lo = ppu_peek(n, (uint16_t)a); hi = ppu_peek(n, (uint16_t)(a + 8)); }
        for (int c = 0; c < 8; c++) {
            int px = sx + c, x = px + off, bit = (attr & 0x40) ? c : 7 - c;
            int v = (lo >> bit & 1) | (hi >> bit & 1) << 1;
            if (!v || x < 0 || x >= ws_width()) continue;
            /* inside the NES picture the PPU drew it, except pieces that start left of 0 and the blanked column */
            if (px >= 0 && px < 256 && sx >= 0 && !(px < 8 && !(n->ppumask & 0x04))) continue;
            if (covered[py][x] || ((attr & 0x20) && opaque[py][x])) continue;
            out[py * ws_width() + x] = rgb(n, 0x10 + (attr & 3) * 4 + v);
        }
    }
}

static int metasprite(NES *n, const struct WsObj *o, int *bank) {
    int f = o->frame, b = *bank = f < 0x80 ? 7 : 6;
    int table = f < 0xC0 ? romw(n, b, 0x8006) : romw(n, 6, 0x8006 + 2 * o->frameset);
    return romw(n, b, table + 2 * (f < 0x80 ? f : f < 0xC0 ? f & 0x7F : f - 0xC0));
}

/* the HUD: its fixed sprites and object 1, the energy bar (bank F $FBEF puts it at a screen position) */
int ws_is_hud(NES *n, int i) {
    const struct WsObj *bar = &n->ws_obj_shown[1];
    int bank, p, count;
    if (!shown) return 0;
    if (i >= HUD_FIRST && i <= HUD_LAST) return 1;
    if (!bar->drawn || i < bar->drawn) return 0;
    p = metasprite(n, bar, &bank); count = rom(n, bank, p);
    return i < bar->drawn + count;
}

static void draw_object(NES *n, uint32_t *out, const struct WsObj *o) {
    struct { int x, y; uint8_t tile, attr; } piece[47];
    int bank, p = metasprite(n, o, &bank), count = rom(n, bank, p++), r4 = object_bank(n, o);
    uint8_t attr = 0;
    if (count > 47) return;                                    /* more than the OAM holds: not a metasprite */
    if (!o->r4) r4 = next_r4(n, word(R, 0xB2) + o->x);
    for (int i = 0; i < count; i++) {
        uint8_t yb = rom(n, bank, p++), tile = rom(n, bank, p++);
        if (!(yb & 1)) attr = rom(n, bank, p++) | (uint8_t)((o->flags & 4) << 3);
        piece[i].x = o->x + (int8_t)rom(n, bank, p++); piece[i].y = (uint8_t)(o->y + ((int8_t)yb >> 1)) + 1;
        piece[i].tile = tile; piece[i].attr = attr;
    }
    while (count--)                                            /* the first ones are in front, as in the OAM */
        for (int half = 0; half < 2; half++) {
            int tile = piece[count].tile, t = (tile & 0xFE) | ((piece[count].attr & 0x80) ? 1 - half : half);
            draw_tile(n, out, piece[count].x, piece[count].y + half * 8, ((tile & 1) ? 0x1000 : 0) + t * 16, piece[count].attr, r4);
        }
}

void ws_render_objects(NES *n, uint32_t *out) {
    if (!shown) return;
    for (int i = 63; i > 0; i--)                               /* the object built first is in front */
        for (int s = 15; s >= 0; s--)
            if (s != 1 && n->ws_obj_shown[s].drawn == i) draw_object(n, out, &n->ws_obj_shown[s]);
}

void ws_sprite_banks(NES *n) {
    for (int i = 0; i < 64; i++) ws_oam_r4[i] = -1;
    if (!ws_fix_sprites && !n->ws_margin) return;
    for (int s = 0; s < 16; s++) {
        const struct WsObj *o = &n->ws_obj_shown[s];
        int bank, r4 = o->drawn ? object_bank(n, o) : -1;
        /* one the builder skipped (ws_DrawObject) took no OAM entries: its first one belongs to the next object built */
        if (r4 < 0 || ws_far_outside(o->x)) continue;
        int p = metasprite(n, o, &bank), count = rom(n, bank, p);
        for (int i = o->drawn; i < o->drawn + count && i < 64; i++) ws_oam_r4[i] = r4;
    }
}

/* ---- switching it on and off -------------------------------------------------------------------------- */

void ws_enable(NES *n, uint32_t *buf, int extra) {
    int on = extra > 0;
    if (on) off = margin = extra > WS_MARGIN_MAX ? WS_MARGIN_MAX : extra;
    shown = 0;                                                 /* until the next frame has looked at the level */
    ws_spawn_extra = n->ws_margin = on ? margin : 0;
    n->ws_fb = on ? buf : NULL;
    nes_overclock_lines = on ? WS_OVERCLOCK_LINES : 0;         /* more objects are alive: extra CPU time */
    if (on) {
        n->opt_no_sprite_limit = 1;                            /* flicker would cut objects at the picture's edge */
        memcpy(n->ws_snap, n->ram, sizeof n->ws_snap);
        /* keep the bank each live object was made for: ws_Spawned records it in both modes, and without it an object
         * would take R4's graphics, those of the next part of the zone once the game changes R4 (the turtle's for an urchin) */
        for (int i = 0; i < 16; i++) {
            uint8_t r4 = n->ram[0x5E0 + i] ? n->ws_obj_build[i].r4 : 0;
            memset(&n->ws_obj_build[i], 0, sizeof n->ws_obj_build[i]);
            n->ws_obj_build[i].r4 = r4;
            n->ws_obj_shown[i] = n->ws_obj_build[i];
        }
    }
}
