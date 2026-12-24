/* Egg Island Tri - Copyright (C) 2026 DavLink
 * SPDX-License-Identifier: GPL-3.0-or-later */
/* Egg Island Tri - the world map (see worldmap.h).
 *
 * The world is put together once from the user's ROM: the island maps are zones $58-$5F, decoded as the game does
 * (descriptor table 0B $A043; layout -> screens -> 4x4-tile blocks + an attribute per block). places[] and patches[] are
 * the same tables as in tools/worldmap.py, which explains them; they hold positions and tile numbers of the port's own,
 * no game graphics. Each frame the visible tiles are drawn with the state of the running game: its background animation
 * (CHR bank R0, $24 / $28 every 16 frames, the same on the 8 islands) and the step of its palette fade.
 *
 * Objects: the NES hides the pieces of a sprite outside its 256 columns, and the script of the UFO (type $C5, object 3)
 * ends there when it flies off (the player reached the boss's door). The hidden pieces are drawn here from the same
 * metasprites, and the UFO goes on flying the same way until it is out of the picture. From then on it waits at its place on
 * the next island, as it will when the player gets there; seen with the view that Start opens.
 *
 * Game addresses: $70 = mode (1 = map, $0A = fades), $71 = substate (11 = waits for A, B or Start), $D2 = zone, object 2 =
 * the player on the map (X $0632, Y $0662; checked at runtime on the 8 islands). Object s: state $05E0+s (bit 0 = active,
 * bits 4-5 = hidden), frame $0610+s, type $06A0+s, X $0620+s:$0630+s, Y $0650+s:$0660+s; $32 = sprite set. */
#include "worldmap.h"
#include <math.h>

int worldmap_on;

enum { P_A = 0x01, P_B = 0x02, P_START = 0x08, P_UP = 0x10, P_DOWN = 0x20, P_LEFT = 0x40, P_RIGHT = 0x80 };
enum { ISLANDS = 8, FIRST_ZONE = 0x58, TILES_W = 32, TILES_H = 30, SPEED = 4 };

extern const uint32_t nes_palette_rgb[64];

/* ---- the picture -------------------------------------------------------------------------------------- */

static const uint8_t places[ISLANDS][2] = {{0, 36}, {28, 36}, {60, 36}, {88, 36}, {96, 8}, {64, 4}, {32, 0}, {0, 0}};   /* tiles */
static const uint8_t order[ISLANDS] = {7, 6, 5, 0, 1, 2, 3, 4};       /* a later island covers an earlier one */

static const struct { uint8_t island; int8_t col, row; const char *tiles; } patches[] = {
    /* the clouds of island 8 end in the sea on its left */
    {7, -4, 0, "jkjl"}, {7, -1, 1, "j"},
    /* north coast of islands 1 and 2, with the top of the cave and of the trees */
    {0, 25, 33, "(---------)"},
    {0, 17, 34, "(--)..(-g0123gggefg-)"},
    {0, 12, 35, "(----gggg--ggg4567ggahibgg-)"},
    /* north coast of islands 2 to 4, up to the west coast of island 5 */
    {2, 95, 30, "("},
    {2, 94, 31, "(g"},
    {2, 93, 32, "(ab"},
    {2, 92, 33, "(gcd"}, {2, 67, 33, "(---)"},
    {2, 91, 34, "(gefg"}, {2, 65, 34, "(-ggefg-)"}, {2, 59, 34, "(-)"},
    {2, 56, 35, "(--ggg---gggahibgg-)"}, {2, 80, 35, "(----------gahib"},
    {2, 76, 36, "----gggg"},
    /* between islands 2 and 3: half a palm grove, the end of another one, the east coast of the falls */
    {2, 60, 40, "ab"}, {2, 60, 41, "cd"}, {2, 60, 42, "gg"}, {2, 60, 43, "gg"},
    {1, 59, 44, "p"}, {1, 59, 45, "q"}, {1, 59, 46, "r"}, {1, 59, 47, "s"},
    {1, 60, 56, "]"}, {1, 60, 57, "]"}, {1, 60, 58, "]"}, {1, 60, 59, "]"}, {1, 59, 60, "uv"}, {1, 59, 61, "xy"},
};
static const struct { char letter; uint8_t tile, pal; } letters[] = {
    {'(', 0x04, 0}, {'-', 0x05, 0}, {')', 0x06, 0}, {'g', 0x02, 0}, {']', 0x0E, 0},      /* coast, grass */
    {'a', 0x18, 1}, {'b', 0x19, 1}, {'c', 0x1A, 1}, {'d', 0x1B, 1},                      /* small tree */
    {'e', 0x1C, 1}, {'f', 0x1D, 1}, {'h', 0x1E, 1}, {'i', 0x1F, 1},                      /* large tree */
    {'0', 0x3F, 0}, {'1', 0x24, 0}, {'2', 0x25, 0}, {'3', 0x26, 0},                      /* cave */
    {'4', 0x27, 0}, {'5', 0x28, 0}, {'6', 0x29, 0}, {'7', 0x2A, 0},
    {'p', 0x80, 1}, {'q', 0x85, 1}, {'r', 0x9C, 0}, {'s', 0xA0, 0},                      /* palms, right end */
    {'j', 0x4A, 2}, {'k', 0x4B, 2}, {'l', 0x4C, 2},                                      /* clouds, lower edge */
    {'u', 0x09, 0}, {'v', 0x0B, 0}, {'x', 0x0A, 0}, {'y', 0x0C, 0},                      /* cliff */
};
/* The sea added on both sides of the world, and only that, gets waves like the ones under the ship of island 4: a line
 * of 4 tiles and another below it, 2 to the right. A pair every 6 rows, in turn nearer to and further from
 * the world. */
enum { WAVE = 4, WAVE_SHIFT = 2, WAVES_Y = 6, WAVES_TOP = 2, SHIP_ISLAND = 3 };

typedef struct { uint8_t colour[4][4]; uint8_t chr[2]; int bank, attr, blocks, screen; } Island;
typedef struct { uint8_t island, tile, pal; } Cell;
static Island info[ISLANDS];
enum { PAD = WORLDMAP_PAD / 8 };             /* columns before column 0 of the tables */
static Cell cells[WORLDMAP_H_PX / 8][WORLDMAP_FULL_W / 8];

static uint8_t rd(NES *n, int bank, int addr) { return n->prg[(bank * 0x2000u + (addr & 0x1FFF)) % n->prg_size]; }
static int rd16(NES *n, int bank, int addr) { return rd(n, bank, addr) | rd(n, bank, addr + 1) << 8; }

static Island island_info(NES *n, int i) {
    Island m;
    int d = rd16(n, 0x0B, 0xA043 + 2 * (FIRST_ZONE + i));             /* zone descriptor */
    int b = m.bank = rd(n, 0x0B, d + 1);
    int set = rd(n, 0x0B, d + 2), layout = rd16(n, b, rd16(n, b, 0x8020) + 2 * rd(n, 0x0B, d + 3));
    int screens = rd16(n, b, rd16(n, b, 0x8022) + 2 * rd(n, 0x0B, d + 4));
    m.attr = rd16(n, b, 0x8010 + 2 * set);
    m.blocks = rd16(n, b, 0x8018 + 2 * set);
    m.screen = screens + rd(n, b, layout) * 64;                       /* the map is a single screen */
    m.chr[0] = rd(n, 0x0B, d + 12) & 0xFE; m.chr[1] = rd(n, 0x0B, d + 13) & 0xFE;
    int pal = rd16(n, 6, rd16(n, 6, 0x801A) + 2 * rd(n, 0x0B, d + 10));
    for (int p = 0; p < 4; p++)
        for (int c = 0; c < 4; c++) m.colour[p][c] = c ? rd(n, 6, pal + 3 * p + c - 1) & 0x3F : 0x0F;
    return m;
}
static int plain_sea(int r, int c) {         /* tile 1 is a plain colour; outside the world there is only sea */
    if (r < 0 || c < 0 || r >= WORLDMAP_H_PX / 8 || c >= WORLDMAP_FULL_W / 8) return 1;
    Cell t = cells[r][c];
    return t.tile == 1 && info[t.island].colour[t.pal][1] == info[0].colour[0][1];
}
static void add_waves(void) {
    for (int k = 0, r = WAVES_TOP; r + 1 < WORLDMAP_H_PX / 8; k++, r += WAVES_Y)
        for (int side = 0; side < 2; side++) {
            int c = (side ? PAD + WORLDMAP_W / 8 : 0) + (k % 2 ? 8 : 4) - side * 4, free = 1;
            for (int l = 0; l < 2; l++)
                for (int y = -1; y <= 1; y++)
                    for (int x = -1; x <= WAVE; x++) free &= plain_sea(r + l + y, c + l * WAVE_SHIFT + x);
            for (int x = 0; free && x < WAVE; x++)
                cells[r][c + x] = cells[r + 1][c + WAVE_SHIFT + x] = (Cell){SHIP_ISLAND, x % 2 ? 0x62 : 0x63, 2};
        }
}
/* needs a loaded ROM; the front end only accepts one game, so once is enough */
static void build(NES *n) {
    static int built;
    if (built) return;
    built = 1;
    for (int i = 0; i < ISLANDS; i++) info[i] = island_info(n, i);
    for (int r = 0; r < WORLDMAP_H_PX / 8; r++)
        for (int c = 0; c < WORLDMAP_FULL_W / 8; c++) cells[r][c] = (Cell){0, 1, 0};                      /* open sea */
    for (int k = 0; k < ISLANDS; k++) {
        int i = order[k];
        const Island *m = &info[i];
        for (int r = 0; r < TILES_H; r++)
            for (int c = 0; c < TILES_W; c++) {
                uint8_t block = rd(n, m->bank, m->screen + r / 4 * 8 + c / 4);
                uint8_t tile = rd(n, m->bank, m->blocks + block * 16 + r % 4 * 4 + c % 4);
                uint8_t attr = rd(n, m->bank, m->attr + block);
                cells[places[i][1] + r][PAD + places[i][0] + c] = (Cell){(uint8_t)i, tile, attr >> ((r & 2) * 2 + (c & 2)) & 3};
            }
    }
    for (size_t p = 0; p < sizeof patches / sizeof patches[0]; p++)
        for (int x = 0; patches[p].tiles[x]; x++)
            for (size_t l = 0; l < sizeof letters / sizeof letters[0]; l++)
                if (letters[l].letter == patches[p].tiles[x])
                    cells[patches[p].row][PAD + patches[p].col + x] = (Cell){patches[p].island, letters[l].tile, letters[l].pal};
    add_waves();
}

/* The game's fades change the brightness (high digit) of its colours: fading in, step k allows up to k (-1 = black);
 * fading out, step k takes k away, and what would go below 0 is black. */
typedef struct { int in, k; } Fade;
static uint8_t faded(uint8_t c, Fade f) {
    int hi = c >> 4;
    if ((c & 0x0F) >= 0x0D) return 0x0F;
    if (f.in) { if (f.k < 0) return 0x0F; if (hi > f.k) hi = f.k; }
    else if ((hi -= f.k) < 0) return 0x0F;
    return (uint8_t)(hi << 4 | (c & 0x0F));
}
/* the step the PPU's palette shows of this island's colours; 0 = these are not its colours */
static int find_fade(NES *n, int island, Fade *f) {
    for (int t = 0; t < 8; t++) {
        *f = t < 4 ? (Fade){0, t} : (Fade){1, 6 - t};                /* full colours first; the last one is black */
        int same = 1;
        for (int e = 0; e < 16 && same; e++)
            if (e & 3) same = (n->palette[e] & 0x3F) == faded(info[island].colour[e >> 2][e & 3], *f);
        if (same) return 1;
    }
    return 0;
}
/* a w x h part of the world from (x0, y0); x0 from -WORLDMAP_PAD */
static void draw_area(NES *n, uint32_t *out, int x0, int y0, int w, int h, int r0, Fade f) {
    uint32_t rgb[ISLANDS][4][4];
    for (int i = 0; i < ISLANDS * 16; i++)
        rgb[i >> 4][i >> 2 & 3][i & 3] = nes_palette_rgb[faded(info[i >> 4].colour[i >> 2 & 3][i & 3], f)];
    for (int y = 0; y < h; y++)
        for (int c = (x0 + WORLDMAP_PAD) / 8 - PAD; c * 8 < x0 + w; c++) {
            Cell t = cells[(y0 + y) >> 3][PAD + c];
            int bank = t.tile & 0x80 ? info[t.island].chr[1] : r0;
            const uint8_t *g = &n->chr[(bank * 0x400u + (t.tile & 0x7F) * 16 + ((y0 + y) & 7)) % n->chr_size];
            for (int b = 0; b < 8; b++) {
                int x = c * 8 + b - x0;
                if (x >= 0 && x < w) out[y * w + x] = rgb[t.island][t.pal][(g[0] >> (7 - b) & 1) | (g[8] >> (7 - b) & 1) << 1];
            }
        }
}
void worldmap_picture(NES *n, uint32_t *out) {
    build(n);
    draw_area(n, out, -WORLDMAP_PAD, 0, WORLDMAP_FULL_W, WORLDMAP_H_PX, info[0].chr[0], (Fade){0, 0});
}

/* ---- opening, closing, camera ------------------------------------------------------------------------- */

static enum { CLOSED, OPEN, GOING_BACK } view;
static int cam_x, cam_y, view_w = 256;
static unsigned ticks;                       /* frames since it opened: blinking */
static uint8_t last_pad = 0xFF, blocked;     /* blocked: held buttons hidden from the game until released */

static int island_of(NES *n) { return n->ram[0xD2] - FIRST_ZONE; }
static int map_waits(NES *n) {
    return n->ram[0x70] == 1 && n->ram[0x71] == 11 && island_of(n) >= 0 && island_of(n) < ISLANDS;
}
static int limit(int v, int min, int max) { return v < min ? min : v > max ? max : v; }
/* The middle 256 columns stay on the islands, as on a 4:3 picture; the extra ones may show the sea around them. */
static int min_x(void) { return -(view_w - 256) / 2; }
static int max_x(void) { return WORLDMAP_W - 256 + min_x(); }
static void clamp_camera(void) { cam_x = limit(cam_x, min_x(), max_x()); cam_y = limit(cam_y, 0, WORLDMAP_H_PX - 240); }
/* The player on the island's map. The map fades in before the game makes him: until then the place where it will put
 * him, bank D $BC38 (4 bytes per island: X and Y high, X, Y; $FE not 0 = he comes from the island before) or $BBA8 (X, Y
 * of each place). */
typedef struct { int x, y; } Point;
static Point position(uint8_t xh, uint8_t xl, uint8_t yh, uint8_t yl) {      /* Y counts screens of 240 lines */
    return (Point){(int8_t)xh * 256 + xl, (int8_t)yh * 240 + yl};
}
static Point find_walker(NES *n) {
    const uint8_t *m = n->ram;
    int i = island_of(n);
    if ((m[0x5E2] & 1) && m[0x6A2] == 0xC6)
        return position(m[0x622], m[0x632], m[0x652], m[0x662]);
    int a = m[0xFE] ? 0xBC38 + 4 * i : 0xBBA8 + 16 * i + 2 * (m[0xD1] & 7);
    if (!m[0xFE]) return (Point){rd(n, 0x0D, a), rd(n, 0x0D, a + 1)};
    return position(rd(n, 0x0D, a), rd(n, 0x0D, a + 2), rd(n, 0x0D, a + 1), rd(n, 0x0D, a + 3));
}
/* where the camera has the player in the middle, or as near as the edges of the world allow */
static int home_x(NES *n) {
    Point p = find_walker(n);
    return limit(places[island_of(n)][0] * 8 + p.x - view_w / 2, min_x(), max_x());
}
static int home_y(NES *n) {
    Point p = find_walker(n);
    return limit(places[island_of(n)][1] * 8 + p.y - 12 - 120, 0, WORLDMAP_H_PX - 240);        /* p.y = his feet */
}
static int towards(int v, int to) {
    int d = to - v, step = (d < 0 ? -d : d) / 6 + 4;
    return d > step ? v + step : d < -step ? v - step : to;
}

int worldmap_is_open(void) { return view != CLOSED; }
void worldmap_hold(void) { last_pad = 0xFF; }

/* ---- the UFO after the game has let it go --------------------------------------------------------------- */

enum { UFO = 3, UFO_TYPE = 0xC5, DOOR = 5, DOOR_TYPE = 0xD0, PAST = 32 };    /* its lights change every 8 frames: 32 repeat exactly */
#define UFO_SPEED 3.0                                /* pixels per frame, to the next island */
enum { UFO_LIGHTS_1 = 0xEC, UFO_LIGHTS_2 = 0xEF, UFO_SHADOW = 0xF0 };        /* frames */
typedef struct { int x, y; uint8_t frame; } Spot;
/* where it waits on each island (checked against the objects of the running game by worldmap_test.c) */
static const uint8_t ufo_place[ISLANDS][2] = { {152, 56}, {216, 80}, {208, 144}, {232, 104}, {120, 64}, {48, 104}, {24, 184}, {144, 88} };
static Spot past[PAST + 1];                          /* its last frames, the newest at the end */
static int seen, away, away_island;                  /* frames in past[] (consecutive); frames since it was let go, 0 = not flying */
static int going;                                    /* on its way to the next island inside the picture, at (go_x, go_y) of the world */
static double go_x, go_y;

static int object_active(NES *n, int s) { return (n->ram[0x5E0 + s] & 1) && !(n->ram[0x5E0 + s] & 0x30); }
static Spot object_spot(NES *n, int s) {
    Point p = position(n->ram[0x620 + s], n->ram[0x630 + s], n->ram[0x650 + s], n->ram[0x660 + s]);
    return (Spot){p.x, p.y, n->ram[0x610 + s]};
}
/* flying on, on the island's map: the last 32 frames again and again, each time as far on as they had gone */
static Spot ufo_spot(void) {
    int k = 1 + (away - 1) % PAST, times = (away - 1) / PAST + 1;
    return (Spot){past[k].x + times * (past[PAST].x - past[0].x), past[k].y + times * (past[PAST].y - past[0].y), past[k].frame};
}
static uint8_t ufo_lights(NES *n) { return n->frame & 8 ? UFO_LIGHTS_2 : UFO_LIGHTS_1; }
/* waiting on an island, in the world: 8 pixels down and up again in 68 frames, as the game's script moves it */
static Spot ufo_waiting(NES *n, int island, Spot *shadow) {
    int t = (int)(n->frame % 68), down = t / 4 <= 8 ? t / 4 : 16 - t / 4;
    int x = places[island][0] * 8 + ufo_place[island][0], y = places[island][1] * 8 + ufo_place[island][1];
    if (shadow) *shadow = (Spot){x, y, (uint8_t)(UFO_SHADOW + (t < 12 || t >= 60 ? 2 : t >= 28 && t < 44 ? 0 : 1))};
    return (Spot){x, y + down, ufo_lights(n)};
}
/* the island's boss door is open and its UFO has gone: it is on the next one */
static int ufo_moved_on(NES *n, int island) {
    return island >= 0 && island < ISLANDS - 1 && !away && !going && !object_active(n, UFO) && object_active(n, DOOR)
        && n->ram[0x6A0 + DOOR] == DOOR_TYPE + island;
}
static int in_picture(NES *n, int x, int y) {        /* any of the UFO at (x, y) of the world */
    int left = view == CLOSED ? home_x(n) : cam_x, top = view == CLOSED ? home_y(n) : cam_y;
    return x + 16 > left && x - 16 < left + view_w && y - 8 > top && y - 48 < top + 240;
}
void worldmap_after_frame(NES *n) {
    int mode = n->ram[0x70], i = island_of(n);
    if (!worldmap_on || (mode != 1 && mode != 0x0A) || i < 0 || i >= ISLANDS) { seen = away = going = 0; return; }
    if (object_active(n, UFO) && n->ram[0x6A0 + UFO] == UFO_TYPE) {
        away = going = 0;
        for (int k = 0; k < PAST; k++) past[k] = past[k + 1];
        past[PAST] = object_spot(n, UFO);
        if (seen <= PAST) seen++;
        return;
    }
    if (seen) {
        if (seen > PAST && mode == 1 && (past[PAST].x != past[0].x || past[PAST].y != past[0].y)) { away = 1; away_island = i; }
        seen = 0;
        return;
    }
    if ((away || going) && (i != away_island || i == ISLANDS - 1)) away = going = 0;
    if (away) {
        Spot s = ufo_spot();
        go_x = places[i][0] * 8 + s.x; go_y = places[i][1] * 8 + s.y;
        Spot to = ufo_waiting(n, i + 1, NULL);
        if (view == CLOSED && in_picture(n, (int)go_x, (int)go_y) && !in_picture(n, to.x, to.y)) { away++; return; }
        away = 0; going = 1;                         /* out of the picture, its next place is in it, or the player looks around */
    }
    if (going) {
        Spot to = ufo_waiting(n, i + 1, NULL);
        double dx = to.x - go_x, dy = to.y - go_y, d = sqrt(dx * dx + dy * dy);
        if (d <= UFO_SPEED || (!in_picture(n, (int)go_x, (int)go_y) && !in_picture(n, to.x, to.y))) going = 0;
        else { go_x += dx * UFO_SPEED / d; go_y += dy * UFO_SPEED / d; }
    }
}

void worldmap_close(void) { view = CLOSED; seen = away = going = 0; worldmap_hold(); }

uint8_t worldmap_input(NES *n, uint8_t pad) {
    if (!worldmap_on) { view = CLOSED; last_pad = 0xFF; blocked &= pad; return pad & ~blocked; }
    uint8_t pressed = pad & ~last_pad;
    last_pad = pad;
    blocked &= pad;
    if (!map_waits(n)) view = CLOSED;                                /* a state was loaded, the game was reset */
    if (view == CLOSED) {
        if (n->ram[0x70] == 1) blocked |= pad & P_START;             /* on the map only A and B go into the level */
        if (!map_waits(n) || !(pressed & P_START)) return pad & ~blocked;
        cam_x = home_x(n); cam_y = home_y(n);
        ticks = 0;
        view = OPEN;
    } else if (view == GOING_BACK) {
        cam_x = towards(cam_x, home_x(n)); cam_y = towards(cam_y, home_y(n));
        if (pressed & P_START) { view = OPEN; ticks = 0; }
        else if (cam_x == home_x(n) && cam_y == home_y(n)) { view = CLOSED; blocked = pad; }
    } else if (pressed & (P_START | P_B)) view = GOING_BACK;
    else {
        cam_x += ((pad & P_RIGHT) ? SPEED : 0) - ((pad & P_LEFT) ? SPEED : 0);
        cam_y += ((pad & P_DOWN) ? SPEED : 0) - ((pad & P_UP) ? SPEED : 0);
        clamp_camera();
        ticks++;
    }
    return 0;
}

/* ---- drawing ------------------------------------------------------------------------------------------ */

static uint32_t *dst;
static void plot(int x, int y, uint32_t c) { if (x >= 0 && x < view_w && y >= 0 && y < 240) dst[y * view_w + x] = c; }

/* an arrow head of 23 x 13 pixels with a dark outline, its middle at (cx, cy) */
static void arrow(int cx, int cy, uint8_t dir, uint32_t fill) {
    for (int r = 0; r <= 12; r++)
        for (int k = -r; k <= r; k++) {
            if (k < -11 || k > 11) continue;
            uint32_t c = r == 12 || r == 11 || k <= 1 - r || k >= r - 1 ? nes_palette_rgb[0x0F] : fill;
            int a = r - 6;                                           /* along the arrow, from its point */
            if (dir == P_UP) plot(cx + k, cy + a, c);
            else if (dir == P_DOWN) plot(cx + k, cy - a, c);
            else if (dir == P_LEFT) plot(cx + a, cy + k, c);
            else plot(cx - a, cy + k, c);
        }
}
/* one sprite of the PPU, 8 pixels wide */
static void sprite(NES *n, int left, int top, uint8_t tile, uint8_t attr) {
    int h = (n->ppuctrl & 0x20) ? 16 : 8;
    for (int y = 0; y < h; y++) {
        int row = (attr & 0x80) ? h - 1 - y : y;
        int a = h == 16 ? ((tile & 1) ? 0x1000 : 0) + (tile & 0xFE) * 16 + (row & 8) * 2 + (row & 7)
                        : ((n->ppuctrl & 0x08) ? 0x1000 : 0) + tile * 16 + row;
        uint8_t lo = ppu_peek(n, (uint16_t)a), hi = ppu_peek(n, (uint16_t)(a + 8));
        for (int x = 0; x < 8; x++) {
            int bit = (attr & 0x40) ? x : 7 - x, c = (lo >> bit & 1) | (hi >> bit & 1) << 1;
            if (c) plot(left + x, top + y, nes_palette_rgb[ppu_peek(n, (uint16_t)(0x3F10 + (attr & 3) * 4 + c)) & 0x3F]);
        }
    }
}
/* the sprites of the island's map (player, UFO, door), from the PPU: the game goes on moving them */
static void sprites(NES *n, int left, int top) {
    if (!(n->ppumask & 0x10)) return;
    for (int i = 63; i >= 0; i--) {                                  /* lower OAM index wins */
        const uint8_t *o = &n->oam[i * 4];
        if (o[0] < 239) sprite(n, left + o[3], top + o[0] + 1, o[1], o[2]);
    }
}
/* The pieces of a metasprite, as the game's sprite builder reads them (bank F $E8A9; the same data as widescreen.c). Only
 * the ones it hides, outside the island's 256 columns; hidden_only = 0 draws them all. */
static void metasprite(NES *n, int left, int top, Spot s, int hidden_only) {
    int f = s.frame, b = f < 0x80 ? 7 : 6, set = f < 0xC0 ? 0 : n->ram[0x32];
    int p = rd16(n, b, rd16(n, b, 0x8006 + 2 * set) + 2 * (f < 0x80 ? f : f < 0xC0 ? f & 0x7F : f - 0xC0));
    int count = rd(n, b, p++);
    struct { int x, y; uint8_t tile, attr; } piece[47];
    uint8_t attr = 0;
    if (count > 47) return;                                          /* more than the OAM page holds: not a metasprite */
    for (int i = 0; i < count; i++) {
        uint8_t y = rd(n, b, p++), tile = rd(n, b, p++);
        if (!(y & 1)) attr = rd(n, b, p++);
        piece[i].x = s.x + (int8_t)rd(n, b, p++); piece[i].y = s.y + ((int8_t)y >> 1) + 1;
        piece[i].tile = tile; piece[i].attr = attr;
    }
    while (count--)                                                  /* the first ones are in front, as in the OAM */
        if (!hidden_only || piece[count].x < 0 || piece[count].x > 255 || piece[count].y < 1 || piece[count].y > 239)
            sprite(n, left + piece[count].x, top + piece[count].y, piece[count].tile, piece[count].attr);
}
static void objects(NES *n, int island) {
    int left = places[island][0] * 8 - cam_x, top = places[island][1] * 8 - cam_y;
    if (!(n->ppumask & 0x10)) return;
    if (away) metasprite(n, left, top, ufo_spot(), 0);
    else if (going) metasprite(n, -cam_x, -cam_y, (Spot){(int)go_x, (int)go_y, ufo_lights(n)}, 0);
    else if (ufo_moved_on(n, island)) {
        Spot shadow, ufo = ufo_waiting(n, island + 1, &shadow);
        metasprite(n, -cam_x, -cam_y, shadow, 0);
        metasprite(n, -cam_x, -cam_y, ufo, 0);
    }
    for (int s = 15; s >= 2; s--) {
        Spot o = object_spot(n, s);
        if (object_active(n, s)) metasprite(n, left, top, o, 1);
        else if ((n->ram[0x5E0 + s] & 0x31) == 0x11 && (o.y < 0 || o.y >= 240)) metasprite(n, left, top, o, 0);    /* above or below */
    }
}
int worldmap_shown(NES *n) {
    Fade f;
    int mode = n->ram[0x70], i = island_of(n);
    if (!worldmap_on || (mode != 1 && mode != 0x0A) || i < 0 || i >= ISLANDS || !(n->ppumask & 0x08)) return 0;
    build(n);
    return (n->regs[1] & 0xFE) == info[i].chr[1] && find_fade(n, i, &f);
}
void worldmap_draw(NES *n, uint32_t *out, int width) {
    int i = island_of(n);
    Fade f;
    find_fade(n, i, &f);
    if (width != view_w) {                                           /* the format changed: same centre */
        cam_x += (view_w - width) / 2;
        view_w = width;
        clamp_camera();
    }
    if (view == CLOSED) { cam_x = home_x(n); cam_y = home_y(n); }
    dst = out;
    draw_area(n, out, cam_x, cam_y, width, 240, n->regs[0] & 0xFE, f);
    int left = places[i][0] * 8 - cam_x, top = places[i][1] * 8 - cam_y;
    objects(n, i);
    sprites(n, left, top);
    if (view != OPEN || ticks % 40 >= 26) return;
    arrow(left + n->ram[0x632], top + n->ram[0x662] - 32, P_DOWN, nes_palette_rgb[0x26]);              /* you are here */
    uint32_t c = nes_palette_rgb[0x20];
    if (cam_y > 0) arrow(width / 2, 12, P_UP, c);
    if (cam_y < WORLDMAP_H_PX - 240) arrow(width / 2, 227, P_DOWN, c);
    if (cam_x > min_x()) arrow(12, 120, P_LEFT, c);
    if (cam_x < max_x()) arrow(width - 13, 120, P_RIGHT, c);
}
