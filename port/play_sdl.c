/* Egg Island Tri - Copyright (C) 2026 DavLink
 * SPDX-License-Identifier: GPL-3.0-or-later */
/* Egg Island Tri - SDL2 front end: launcher and pause menu (menu.c), keyboard + gamepad, remappable keys, audio,
 * save states, rewind.
 *
 *   egg_tri [ROM]
 *
 * It opens on the launcher: pick the ROM once (file dialog or drag and drop; remembered in egg_tri.ini), change
 * settings, Play / Continue from the save state. Esc during play pauses and opens the same menu over the frozen
 * picture (gamepad: Guide, or Back + Start).
 * Settings and key bindings live in egg_tri.cfg next to the program; the launcher rewrites it when something changes.
 * Default keys: WASD / arrows move, L = A (jump), K = B (attack), Enter = Start, Right Shift = Select.
 * Hotkeys: F5 save state, F9 load state, F2 reset, F6 FPS counter, F7 8-sprite limit, F8 widescreen, F11 fullscreen,
 *   Backspace (hold) rewind, Tab (hold) fast forward.
 * With the whole world map (Enhancements, worldmap.c) an island's map is shown as a part of the world; Start there moves the
 *   camera over it, Start or B goes back.
 * Gamepad: D-pad / left stick, A or B = jump, X or Y = attack, Start, Back = Select, LB rewind, RB save, R3 load.
 * Where the menu can't be drawn (no text renderer) it starts the game directly and Esc quits.
 * Built with -DRECOMP it uses the recompiled core; otherwise the interpreter. */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "nes.h"
#include "menu.h"
#include "desktop_icon.h"
#include "rewind.h"
#include "worldmap.h"
#include "update.h"
#ifdef RECOMP
void recomp_install(void);
#endif

#ifndef EGG_VERSION
#define EGG_VERSION "dev"
#endif
#define SAMPLE_RATE 44100
#define FRAME_TIME  (1.0 / 60.0988)          /* NTSC */
#define STICK_DEAD  16000
#define TITLE       "Egg Island Tri"

static NES nes;
static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *tex;
static SDL_AudioDeviceID dev;
static int audio_started;

/* scale 3, windowed, sharp, vsync, sound 100 %, no sprite flicker, rewind on, no FPS, English, no widescreen (F8: auto), no scroll glitches,
 * the NES's island map */
static const Settings default_settings = { 3, 0, 0, 1, 1, 100, 0, 1, 0, 0, 0, 1, 2, 0 };
static Settings set, applied;                /* wanted, and what the window/NES currently have */
static char cfg_path[1100], ini_path[1100], rom[1024], rom_err[200], state_path[1100], state_time[64];
static int rom_ok, has_state;

/* ---- bindings ----------------------------------------------------------------------------------------- */

enum { BTN_A, BTN_B, BTN_SELECT, BTN_START, BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT, BTN_COUNT };
static const char *btn_names[BTN_COUNT] = { "a", "b", "select", "start", "up", "down", "left", "right" };
static const SDL_Keycode default_keymap[BTN_COUNT] = { SDLK_l, SDLK_k, SDLK_RSHIFT, SDLK_RETURN,
                                                       SDLK_w, SDLK_s, SDLK_a, SDLK_d };
static SDL_Keycode keymap[BTN_COUNT];
/* gamepad: the face buttons are fixed (A or B jumps, X or Y attacks); the rest keeps these */
static const int default_padmap[BTN_COUNT] = { -1, -1,
                                               SDL_CONTROLLER_BUTTON_BACK, SDL_CONTROLLER_BUTTON_START,
                                               SDL_CONTROLLER_BUTTON_DPAD_UP, SDL_CONTROLLER_BUTTON_DPAD_DOWN,
                                               SDL_CONTROLLER_BUTTON_DPAD_LEFT, SDL_CONTROLLER_BUTTON_DPAD_RIGHT };
static int padmap[BTN_COUNT];
static const char *hk_names[HK_COUNT] = { "pause", "save_state", "load_state", "reset", "widescreen", "sprite_flicker", "fps",
                                          "fullscreen", "rewind", "fast_forward" };
static const SDL_Keycode default_hotkeys[HK_COUNT] = { SDLK_ESCAPE, SDLK_F5, SDLK_F9, SDLK_F2, SDLK_F8, SDLK_F7, SDLK_F6,
                                                       SDLK_F11, SDLK_BACKSPACE, SDLK_TAB };
static const int default_hotpad[HK_COUNT] = { -1, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, SDL_CONTROLLER_BUTTON_RIGHTSTICK,
                                              -1, -1, -1, -1, -1, SDL_CONTROLLER_BUTTON_LEFTSHOULDER, -1 };
static SDL_Keycode hotkeys[HK_COUNT];
static int hotpad[HK_COUNT];
static void default_bindings(void) {
    memcpy(keymap, default_keymap, sizeof keymap);
    memcpy(padmap, default_padmap, sizeof padmap);
    memcpy(hotkeys, default_hotkeys, sizeof hotkeys);
    memcpy(hotpad, default_hotpad, sizeof hotpad);
}

static uint8_t read_gamepad(SDL_GameController *gc) {
    uint8_t b = 0;
    if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_A) || SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_B))
        b |= 1 << BTN_A;
    if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_X) || SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_Y))
        b |= 1 << BTN_B;
    for (int i = BTN_SELECT; i < BTN_COUNT; i++)
        if (padmap[i] >= 0 && SDL_GameControllerGetButton(gc, (SDL_GameControllerButton)padmap[i])) b |= 1 << i;
    int x = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTX);
    int y = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTY);
    if (x < -STICK_DEAD) b |= 1 << BTN_LEFT;
    if (x > STICK_DEAD) b |= 1 << BTN_RIGHT;
    if (y < -STICK_DEAD) b |= 1 << BTN_UP;
    if (y > STICK_DEAD) b |= 1 << BTN_DOWN;
    return b;
}
static uint8_t read_pad(SDL_GameController *gc) {   /* $4016 order: A B Select Start Up Down Left Right */
    const Uint8 *ks = SDL_GetKeyboardState(NULL);
    uint8_t b = 0;
    for (int i = 0; i < BTN_COUNT; i++)
        if (keymap[i] != SDLK_UNKNOWN && ks[SDL_GetScancodeFromKey(keymap[i])]) b |= 1 << i;
    if (ks[SDL_SCANCODE_UP]) b |= 1 << BTN_UP;       /* the arrow keys always work as a second D-pad */
    if (ks[SDL_SCANCODE_DOWN]) b |= 1 << BTN_DOWN;
    if (ks[SDL_SCANCODE_LEFT]) b |= 1 << BTN_LEFT;
    if (ks[SDL_SCANCODE_RIGHT]) b |= 1 << BTN_RIGHT;
    if (gc) b |= read_gamepad(gc);
    if ((b & 0x30) == 0x30) b &= ~0x30;              /* no opposite directions at once */
    if ((b & 0xC0) == 0xC0) b &= ~0xC0;
    return b;
}
static int hotkey_held(SDL_GameController *gc, int hk) {
    const Uint8 *ks = SDL_GetKeyboardState(NULL);
    if (hotkeys[hk] != SDLK_UNKNOWN && ks[SDL_GetScancodeFromKey(hotkeys[hk])]) return 1;
    return gc && hotpad[hk] >= 0 && SDL_GameControllerGetButton(gc, (SDL_GameControllerButton)hotpad[hk]);
}

/* ---- settings file ------------------------------------------------------------------------------------ */

static const char *filter_names[4] = { "sharp", "stretch", "smooth", "sharp_fill" };
static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static const char *wide_names[3] = { "off", "16:9", "auto" };
/* by name; numbers are from development builds: 0 off, 1 16:10 (gone, auto gives the same there), 2 16:9, 3 auto */
static int parse_wide(const char *v) {
    for (int i = 0; i < 3; i++) if (!SDL_strcasecmp(v, wide_names[i])) return i;
    int n = atoi(v);
    return n == 2 ? 1 : n == 1 || n == 3 ? 2 : 0;
}
static void parse_setting(const char *k, const char *v) {
    int n = atoi(v);
    for (int i = 0; i < BTN_COUNT; i++)
        if (!SDL_strcasecmp(k, btn_names[i])) {
            char first[64];                          /* older configs: "a=L" or "a=L,Space": keep the first, */
            const char *p = v;                       /* skipping the arrows ("up=Up,W"): they always work anyway */
            for (;;) {
                snprintf(first, sizeof first, "%s", p);
                first[strcspn(first, ",")] = 0;
                SDL_Keycode t = SDL_GetKeyFromName(first);
                if ((t != SDLK_UP && t != SDLK_DOWN && t != SDLK_LEFT && t != SDLK_RIGHT) || !strchr(p, ',')) break;
                p = strchr(p, ',') + 1;
            }
            SDL_Keycode key = !SDL_strcasecmp(first, "none") ? SDLK_UNKNOWN : SDL_GetKeyFromName(first);
            if (key != SDLK_UNKNOWN || !SDL_strcasecmp(first, "none")) keymap[i] = key;
            return;
        }
    if (!SDL_strncasecmp(k, "pad_", 4) || !SDL_strncasecmp(k, "key_", 4)) {   /* hotkeys */
        int pad = (k[0] | 32) == 'p';
        int b = !SDL_strcasecmp(v, "none") ? -1 : SDL_GameControllerGetButtonFromString(v);
        if (!PAD_FREE(b)) b = -1;                    /* only LB, RB, L3 and R3 can be assigned */
        SDL_Keycode key = !SDL_strcasecmp(v, "none") ? SDLK_UNKNOWN : SDL_GetKeyFromName(v);
        for (int i = 1; i < HK_COUNT; i++)           /* not HK_PAUSE: fixed (Esc / Guide) */
            if (!SDL_strcasecmp(k + 4, hk_names[i])) {
                if (pad) { if (HK_HAS_PAD(i)) hotpad[i] = b; }
                else if (key != SDLK_UNKNOWN || !SDL_strcasecmp(v, "none")) hotkeys[i] = key;
            }
        return;
    }
    if (!SDL_strcasecmp(k, "scale")) set.scale = clamp(n, 2, 4);
    else if (!SDL_strcasecmp(k, "fullscreen")) set.fullscreen = n != 0;
    else if (!SDL_strcasecmp(k, "widescreen")) { set.widescreen = parse_wide(v); if (set.widescreen) set.last_wide = set.widescreen; }
    else if (!SDL_strcasecmp(k, "widescreen_hotkey")) { if (parse_wide(v)) set.last_wide = parse_wide(v); }
    else if (!SDL_strcasecmp(k, "fix_scroll_glitches")) set.fix_scroll = n != 0;
    else if (!SDL_strcasecmp(k, "world_map")) set.world_map = n != 0;
    else if (!SDL_strcasecmp(k, "max_lives")) set.max_lives = n != 0;
    else if (!SDL_strcasecmp(k, "title_after_ending")) set.title_after_ending = n != 0;
    else if (!SDL_strcasecmp(k, "vsync")) set.vsync = n != 0;
    else if (!SDL_strcasecmp(k, "sound")) set.sound = n != 0;
    else if (!SDL_strcasecmp(k, "volume")) set.volume = clamp(n, 0, 100);
    else if (!SDL_strcasecmp(k, "sprite_flicker") || !SDL_strcasecmp(k, "sprite_limit")) set.flicker = n != 0;
    else if (!SDL_strcasecmp(k, "rewind")) set.rewind = n != 0;
    else if (!SDL_strcasecmp(k, "show_fps")) set.show_fps = n != 0;
    else if (!SDL_strcasecmp(k, "language")) set.lang = !SDL_strcasecmp(v, "es");
    else if (!SDL_strcasecmp(k, "filter")) {
        for (int i = 0; i < 4; i++) if (!SDL_strcasecmp(v, filter_names[i])) set.filter = i;
    }   /* unknown lines (old "fast=Tab" ...) are ignored */
}
static void load_config(void) {
    FILE *f = fopen(cfg_path, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '=');
        line[strcspn(line, "\r\n")] = 0;
        if (!eq || line[0] == '#') continue;
        *eq = 0;
        parse_setting(line, eq + 1);
    }
    fclose(f);
}
static void save_config(void) {
    FILE *f = fopen(cfg_path, "w");
    if (!f) return;
    fprintf(f, "# Egg Island Tri settings, rewritten by the launcher. Key names as SDL understands them "
               "(W, Return, Right Shift, Space, ...).\n");
    for (int i = 0; i < BTN_COUNT; i++)
        fprintf(f, "%s=%s\n", btn_names[i], keymap[i] == SDLK_UNKNOWN ? "none" : SDL_GetKeyName(keymap[i]));
    fprintf(f, "# hotkeys (none = no binding); pause is always Esc / Guide; gamepad: LB RB L3 R3 only\n");
    for (int i = 1; i < HK_COUNT; i++) {
        const char *b = hotpad[i] >= 0 ? SDL_GameControllerGetStringForButton((SDL_GameControllerButton)hotpad[i]) : NULL;
        fprintf(f, "key_%s=%s\n", hk_names[i], hotkeys[i] == SDLK_UNKNOWN ? "none" : SDL_GetKeyName(hotkeys[i]));
        if (HK_HAS_PAD(i)) fprintf(f, "pad_%s=%s\n", hk_names[i], b ? b : "none");
    }
    fprintf(f, "scale=%d\nfullscreen=%d\nfilter=%s\nvsync=%d\nsound=%d\nvolume=%d\nsprite_flicker=%d\n"
               "rewind=%d\nshow_fps=%d\nlanguage=%s\nwidescreen=%s\nwidescreen_hotkey=%s\nfix_scroll_glitches=%d\nworld_map=%d\nmax_lives=%d\ntitle_after_ending=%d\n", set.scale, set.fullscreen, filter_names[set.filter], set.vsync,
            set.sound, set.volume, set.flicker, set.rewind, set.show_fps, set.lang ? "es" : "en", wide_names[set.widescreen],
            wide_names[set.last_wide], set.fix_scroll, set.world_map, set.max_lives, set.title_after_ending);
    fclose(f);
}

/* ---- window and settings ------------------------------------------------------------------------------ */

static uint32_t wide_line_buf[WS_WIDTH_MAX * 240];
static int margin_now;                               /* extra pixels on each side of the picture in use */
static int picture_width(void) { return 256 + 2 * margin_now; }
/* the margin of the chosen format; "auto" sizes the window as 16:9 and then follows the shape it really has */
static int format_margin(void) { return set.widescreen ? WS_MARGIN_16_9 : 0; }
static int wanted_margin(void) {
    int W, H;
    if (set.widescreen != 2 || SDL_GetRendererOutputSize(ren, &W, &H) || W <= 0 || H <= 0) return format_margin();
    double s = H / 240.0;                            /* the scale that fills the height */
    if (set.filter == 0 && s >= 1) s = (int)((H + 2) / 240);
    return clamp((int)((W / s - 256) / 2 + 0.5), WS_MARGIN_MIN, WS_MARGIN_MAX);
}
/* returns 1 if the width of the picture changed */
static int update_width(void) {
    int m = wanted_margin();
    if (m == margin_now) return 0;
    margin_now = m;
    memset(wide_line_buf, 0, sizeof wide_line_buf);  /* the lines of another width would show scrambled */
    ws_enable(&nes, wide_line_buf, m);
    return 1;
}

/* one axis of the window's new position: same centre as before, but inside the usable part of the display
 * (lo..lo+len, less the frame); a window that doesn't fit starts at the top left so its title bar can be reached */
static int keep_centre(int pos, int old, int now, int lo, int len, int frame_lo, int frame_hi) {
    int p = pos + (old - now) / 2, max = lo + len - frame_hi - now;
    if (p > max) p = max;
    return p < lo + frame_lo ? lo + frame_lo : p;
}
/* window size for the scale setting; on a scaled (high-DPI) display the nearest whole multiple in real pixels */
static void size_window(void) {
    int ow, oh, ww, wh;
    SDL_GetRendererOutputSize(ren, &ow, &oh);
    SDL_GetWindowSize(win, &ww, &wh);
    double r = ww > 0 ? (double)ow / ww : 1.0;
    int k = (int)(set.scale * r + 0.5);
    if (k < 1) k = 1;
    int nw = (int)((256 + 2 * format_margin()) * k / r + 0.5), nh = (int)(240 * k / r + 0.5), x, y;
    int top = 0, left = 0, bottom = 0, right = 0;
    SDL_Rect area;
    SDL_GetWindowPosition(win, &x, &y);
    SDL_GetWindowBordersSize(win, &top, &left, &bottom, &right);   /* stays 0 where it is not known */
    int known = !SDL_GetDisplayUsableBounds(SDL_GetWindowDisplayIndex(win), &area);
    SDL_SetWindowSize(win, nw, nh);
    if (known) SDL_SetWindowPosition(win, keep_centre(x, ww, nw, area.x, area.w, left, right),
                                     keep_centre(y, wh, nh, area.y, area.h, top, bottom));
}
static void apply_rewind(void) {                     /* the history only exists while the option is on */
    if (!set.rewind) rewind_free();
    else if (rewind_init()) set.rewind = 0;
}
static void apply_settings(void) {
    Settings o = applied;
    update_width();
    nes.opt_no_sprite_limit = set.widescreen || !set.flicker;     /* flicker would cut objects at the picture's edge */
    ws_set_fix(&nes, set.widescreen || set.fix_scroll);
    worldmap_on = set.world_map;
    opt_max_lives = set.max_lives;
    opt_title_after_ending = set.title_after_ending;
    apply_rewind();
    if (set.fullscreen != o.fullscreen) SDL_SetWindowFullscreen(win, set.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    if (!set.fullscreen && (set.scale != o.scale || set.fullscreen != o.fullscreen || set.widescreen != o.widescreen)) size_window();
    if (set.filter != o.filter) SDL_SetTextureScaleMode(tex, set.filter == 2 ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
    if (set.vsync != o.vsync) SDL_RenderSetVSync(ren, set.vsync);
    applied = set;
}
static void settings_changed(void) { apply_settings(); save_config(); }

/* ---- the ROM and the save state ----------------------------------------------------------------------- */

static void refresh_state_info(void) {
    struct stat st;
    has_state = rom_ok && !stat(state_path, &st);
    if (has_state) strftime(state_time, sizeof state_time, "%d %b, %H:%M", localtime(&st.st_mtime));
}
static int try_rom(const char *path) {
    char p[1024];
    snprintf(p, sizeof p, "%s", path);
    free(nes.prg); free(nes.chr);
    nes.prg = nes.chr = NULL;
    rom_ok = 0;
    if (nes_load(&nes, p)) { snprintf(rom_err, sizeof rom_err, "Not an MMC3 NES ROM"); return 0; }
    if (!nes_is_expected_game(&nes)) { snprintf(rom_err, sizeof rom_err, "That ROM is not Adventure Island 3 (NES)"); return 0; }
    snprintf(rom, sizeof rom, "%s", p);
    snprintf(state_path, sizeof state_path, "%s.state", rom);
    rom_err[0] = 0;
    rom_ok = 1;
    rom_path_remember(ini_path, rom);
    refresh_state_info();
    return 1;
}
/* a file picked in the launcher: if it's wrong, keep the previous ROM but show why the file was refused */
static void choose_rom(const char *path) {
    char prev[1024], err[200];
    snprintf(prev, sizeof prev, "%s", rom_ok ? rom : "");
    if (try_rom(path) || !prev[0]) return;
    snprintf(err, sizeof err, "%s", rom_err);
    try_rom(prev);
    snprintf(rom_err, sizeof rom_err, "%s", err);
}

#ifdef _WIN32
#include <windows.h>
#include <commdlg.h>
static int pick_rom(char *path, int size) {
    OPENFILENAMEA o;
    memset(&o, 0, sizeof o);
    path[0] = 0;
    o.lStructSize = sizeof o;
    o.lpstrFilter = "NES ROM (*.nes)\0*.nes\0All files\0*.*\0";
    o.lpstrFile = path; o.nMaxFile = (DWORD)size;
    o.lpstrTitle = "Egg Island Tri - choose your Adventure Island 3 (NES) ROM";
    o.Flags = OFN_FILEMUSTEXIST;
    return GetOpenFileNameA(&o);
}
#else
/* SDL2 has no file dialog: ask zenity (GTK) or kdialog (KDE) if installed; else drag and drop or the argument.
 * Fixed commands, nothing from the user goes into them. */
static int pick_rom(char *path, int size) {
    static const char *const tools[] = { "zenity", "kdialog" };
    static const char *const cmds[] = {
        "zenity --file-selection --title='Egg Island Tri - choose your Adventure Island 3 (NES) ROM' "
        "--file-filter='NES ROM (*.nes) | *.nes *.NES' --file-filter='All files | *' 2>/dev/null",
        "kdialog --title 'Egg Island Tri - choose your Adventure Island 3 (NES) ROM' "
        "--getopenfilename . 'NES ROM (*.nes *.NES)' 2>/dev/null",
    };
    path[0] = 0;
    for (int i = 0; i < 2; i++) {
        char probe[64];
        snprintf(probe, sizeof probe, "command -v %s >/dev/null 2>&1", tools[i]);
        if (system(probe) != 0) continue;
        FILE *p = popen(cmds[i], "r");
        if (!p) continue;
        if (!fgets(path, size, p)) path[0] = 0;
        pclose(p);
        path[strcspn(path, "\r\n")] = 0;
        return path[0] != 0;                         /* the dialog was shown: cancel means no ROM */
    }
    return 0;
}
#endif

/* ---- output ------------------------------------------------------------------------------------------- */

static SDL_Rect picture_rect(void) {
    int W, H;
    SDL_GetRendererOutputSize(ren, &W, &H);
    SDL_Rect d;
    int w = picture_width();
    int k = (W + 2) / w < (H + 2) / 240 ? (W + 2) / w : (H + 2) / 240;
    if (set.filter == 0 && k >= 1) { d.w = w * k; d.h = 240 * k; }    /* sharp: whole multiples only */
    else {
        double s = (double)W / w < (double)H / 240 ? (double)W / w : (double)H / 240;
        d.w = (int)(w * s + 0.5); d.h = (int)(240 * s + 0.5);
        if (W - d.w <= s + 1) d.w = W;                           /* less than a pixel of the picture: no hairline borders */
        if (H - d.h <= s + 1) d.h = H;
    }
    d.x = (W - d.w) / 2; d.y = (H - d.h) / 2;
    return d;
}

static int use_menu, fps_shown;
static Uint64 fps_t0;
static char fps_text[32];
static SDL_Rect texture_rect(void) { SDL_Rect r = { 0, 0, picture_width(), 240 }; return r; }
static void upload_picture(void) {
    static uint32_t map[WS_WIDTH_MAX * 240];
    SDL_Rect src = texture_rect();
    if (worldmap_shown(&nes)) {                     /* an island's map: always as a part of the world */
        worldmap_draw(&nes, map, picture_width());
        SDL_UpdateTexture(tex, &src, map, picture_width() * 4);
    } else if (set.widescreen) SDL_UpdateTexture(tex, &src, wide_line_buf, picture_width() * 4);
    else SDL_UpdateTexture(tex, &src, nes.framebuffer, 256 * 4);
}
/* What to draw into dst: the picture, or for "sharp (fill)" the picture enlarged to the next whole multiple with hard
 * pixels, which linear filtering then shrinks to dst: only the borders between pixels are blended. */
static SDL_Texture *scaled_picture(SDL_Rect *src, const SDL_Rect *dst) {
    static SDL_Texture *big;
    static int bw, bh;
    int w = picture_width(), k = (dst->h + 239) / 240;
    if ((dst->w + w - 1) / w > k) k = (dst->w + w - 1) / w;
    *src = texture_rect();
    if (set.filter != 3 || (dst->w == w * k && dst->h == 240 * k)) return tex;
    if (!big || bw != w * k || bh != 240 * k) {
        if (big) SDL_DestroyTexture(big);
        bw = w * k; bh = 240 * k;
        big = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, bw, bh);
        if (big) SDL_SetTextureScaleMode(big, SDL_ScaleModeLinear);
    }
    if (!big || SDL_SetRenderTarget(ren, big)) return tex;       /* no render targets here: like "stretch" */
    SDL_RenderCopy(ren, tex, src, NULL);
    SDL_SetRenderTarget(ren, NULL);
    src->w = bw; src->h = bh;
    return big;
}
static void present_game(void) {
    SDL_Rect src, dst = picture_rect();
    upload_picture();
    SDL_Texture *pic = scaled_picture(&src, &dst);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    SDL_RenderCopy(ren, pic, &src, &dst);
    if (set.show_fps) {
        Uint64 now = SDL_GetPerformanceCounter(), f = SDL_GetPerformanceFrequency();
        if (!fps_t0) { fps_t0 = now; fps_shown = 0; }
        fps_shown++;
        if (now - fps_t0 >= f) {
            snprintf(fps_text, sizeof fps_text, "%.0f fps", fps_shown / ((double)(now - fps_t0) / f));
            fps_shown = 0; fps_t0 = now;
        }
        if (fps_text[0]) {
            if (use_menu) menu_draw_osd(ren, dst.x + 8, dst.y + 8, fps_text);
            else SDL_SetWindowTitle(win, fps_text);
        }
    } else { fps_t0 = 0; fps_text[0] = 0; }
    SDL_RenderPresent(ren);
}

static void queue_audio(void) {
    if (!dev) return;
    if (!set.sound) { SDL_ClearQueuedAudio(dev); return; }
    if (SDL_GetQueuedAudioSize(dev) < SAMPLE_RATE / 4 * 2) {         /* keep < 250 ms queued */
        static int16_t scaled[sizeof nes.apu.buf / sizeof nes.apu.buf[0]];
        for (int i = 0; i < nes.apu.buf_len; i++) scaled[i] = (int16_t)(nes.apu.buf[i] * set.volume / 100);
        SDL_QueueAudio(dev, scaled, (Uint32)nes.apu.buf_len * 2);
    }
    /* playback starts once ~3 frames are queued: no underrun crackle at start */
    if (!audio_started && SDL_GetQueuedAudioSize(dev) >= 3 * 735 * 2) { SDL_PauseAudioDevice(dev, 0); audio_started = 1; }
}
static void audio_stop(void) {
    if (dev) { SDL_PauseAudioDevice(dev, 1); SDL_ClearQueuedAudio(dev); }
    audio_started = 0;
}

/* ---- modes -------------------------------------------------------------------------------------------- */

enum { M_LAUNCHER, M_PLAY, M_PAUSE };
static int mode;

static void start_game(int from_state) {
    audio_stop();
    rewind_clear();
    worldmap_close();
    nes_reset(&nes);
    if (from_state && nes_load_state(&nes, state_path)) SDL_SetWindowTitle(win, TITLE " - no saved state");
    else SDL_SetWindowTitle(win, TITLE);
    mode = M_PLAY;
}
static void pause_game(void) {
    if (dev) SDL_PauseAudioDevice(dev, 1);
    refresh_state_info();
    menu_open(1);
    mode = M_PAUSE;
}
static void resume_game(void) {
    if (dev && audio_started) SDL_PauseAudioDevice(dev, 0);
    worldmap_hold();
    mode = M_PLAY;
}
static void save_state(void) {
    SDL_SetWindowTitle(win, nes_save_state(&nes, state_path) ? TITLE " - save failed" : TITLE " - state saved");
    refresh_state_info();
}
static int load_state(void) {
    int bad = nes_load_state(&nes, state_path);
    if (!bad) { rewind_clear(); worldmap_close(); }
    SDL_SetWindowTitle(win, bad ? TITLE " - no saved state" : TITLE " - state loaded");
    return !bad;
}

/* The format changed in the pause menu: show the frozen moment in it. Two frames ahead (the second has the objects
 * outside the NES picture) and back again, so the game stays where it was. */
static void redraw_paused(void) {
    uint8_t *snap = malloc(nes_snapshot_size());
    if (!snap) return;
    nes_snapshot(&nes, snap);
    for (int i = 0; i < 2; i++) nes_run_frame(&nes);
    nes_restore(&nes, snap);
    nes.apu.buf_len = 0;
    free(snap);
    upload_picture();
}

static int desktop_icon = -1;                        /* MenuModel.desktop_icon */
static void refresh_desktop_icon(void) { if (desktop_icon_available()) desktop_icon = desktop_icon_get(); }

/* returns 0 to quit */
static int do_action(MenuAction a) {
    char p[1024];
    switch (a) {
    case MA_NONE: break;
    case MA_PLAY: if (rom_ok) start_game(0); break;
    case MA_CONTINUE: if (rom_ok && has_state) start_game(1); break;
    case MA_CHOOSE_ROM: if (pick_rom(p, sizeof p)) choose_rom(p); break;
    case MA_EXIT: return 0;
    case MA_RESUME: resume_game(); break;
    case MA_SAVE_STATE: save_state(); break;
    case MA_LOAD_STATE: if (load_state()) { audio_stop(); resume_game(); } break;
    case MA_RESET_GAME: start_game(0); break;
    case MA_QUIT_TO_LAUNCHER: audio_stop(); rewind_clear(); menu_open(0); mode = M_LAUNCHER; refresh_state_info();
                              SDL_SetWindowTitle(win, TITLE); break;
    case MA_SETTINGS: settings_changed(); break;
    case MA_KEYS: save_config(); break;
    case MA_RESET_KEYS: default_bindings(); save_config(); break;
    case MA_SEARCH_UPDATES: update_start(EGG_VERSION); break;
    case MA_INSTALL_UPDATE: update_install(); break;
    case MA_RESTART: if (update_restart()) return 0; break;
    case MA_DESKTOP_ICON:
        if (!desktop_icon_set(desktop_icon != 1))
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, TITLE, set.lang ? "No se pudo cambiar el icono del escritorio."
                                     : "The desktop icon could not be changed.", win);
        refresh_desktop_icon();
        break;
    case MA_RESET_SETTINGS: set = default_settings; settings_changed(); break;
    }
    return 1;
}

/* One step back. The ring stores the state after each frame (s1..sk) and each state carries that frame's joypad:
 * drop sk, read the joypad of s(k-1), restore s(k-2) and replay frame k-1 with it. That redraws its picture and
 * stores it again; the state equals the original. */
static void rewind_step(void) {
    if (rewind_available() < 3) return;
    rewind_pop(&nes); rewind_pop(&nes);
    uint8_t p = nes.pad[0];
    rewind_pop(&nes);
    rewind_push(&nes);                               /* pop removed it too: s(k-2) must stay in the ring */
    nes.pad[0] = p; nes_run_frame(&nes); nes.apu.buf_len = 0;
    rewind_push(&nes);
}

/* a hotkey pressed while playing; returns 0 to quit */
static int do_hotkey(int hk) {
    switch (hk) {
    case HK_PAUSE: if (!use_menu) return 0; pause_game(); break;
    case HK_RESET: nes_reset(&nes); rewind_clear(); worldmap_close(); break;
    case HK_SAVE: save_state(); break;
    case HK_LOAD: load_state(); break;
    case HK_WIDESCREEN:
        set.widescreen = set.widescreen ? 0 : set.last_wide; settings_changed();
        SDL_SetWindowTitle(win, set.widescreen == 2 ? TITLE " - widescreen auto" : set.widescreen ? TITLE " - widescreen 16:9"
                                                    : TITLE " - widescreen off");
        break;
    case HK_FLICKER:
        if (set.widescreen) break;                   /* widescreen always draws every sprite */
        set.flicker ^= 1; settings_changed();
        SDL_SetWindowTitle(win, set.flicker ? TITLE " - sprite limit on (original)" : TITLE " - sprite limit off");
        break;
    case HK_FPS: set.show_fps ^= 1; settings_changed(); if (!set.show_fps) SDL_SetWindowTitle(win, TITLE); break;
    case HK_FULLSCREEN: set.fullscreen ^= 1; settings_changed(); break;
    }
    return 1;
}
static int handle_key(SDL_Keycode key) {             /* Esc always pauses; rewind and fast forward are held */
    if (key == SDLK_ESCAPE) return do_hotkey(HK_PAUSE);
    for (int i = 1; i < HK_REWIND; i++)
        if (hotkeys[i] != SDLK_UNKNOWN && key == hotkeys[i]) return do_hotkey(i);
    return 1;
}
static int handle_pad(int b) {
    for (int i = 1; i < HK_REWIND; i++)
        if (hotpad[i] >= 0 && b == hotpad[i]) return do_hotkey(i);
    return 1;
}

int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "--file-icon")) return !desktop_icon_file();   /* build_linux.sh: no window */
    desktop_icon_file();
    if (argc > 1) snprintf(rom, sizeof rom, "%s", argv[1]);
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");   /* sharp menu text on scaled displays */
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_SCALING, "1");
    SDL_setenv("SDL_VIDEO_X11_WMCLASS", "egg_tri", 0);    /* the desktop shortcut's StartupWMClass, whatever the file is called */
    SDL_setenv("SDL_VIDEO_WAYLAND_WMCLASS", "egg_tri", 0);
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) return 1;
    char *base = SDL_GetBasePath();
    snprintf(cfg_path, sizeof cfg_path, "%segg_tri.cfg", base ? base : "");
    snprintf(ini_path, sizeof ini_path, "%segg_tri.ini", base ? base : "");
    SDL_free(base);
    set = default_settings;
    default_bindings();
    load_config();
#ifdef RECOMP
    recomp_install();
#endif

    win = SDL_CreateWindow(TITLE, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, (256 + 2 * format_margin()) * set.scale, 240 * set.scale,
                           SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (set.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    SDL_SetWindowMinimumSize(win, 512, 400);
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | (set.vsync ? SDL_RENDERER_PRESENTVSYNC : 0));
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, WS_WIDTH_MAX, 240);
    SDL_SetTextureScaleMode(tex, set.filter == 2 ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
    if (!set.fullscreen) { size_window(); SDL_SetWindowPosition(win, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED); }
    update_width();
    nes.opt_no_sprite_limit = set.widescreen || !set.flicker;
    ws_set_fix(&nes, set.widescreen || set.fix_scroll);
    worldmap_on = set.world_map;
    opt_max_lives = set.max_lives;
    opt_title_after_ending = set.title_after_ending;
    apply_rewind();
    applied = set;

    update_cleanup();
    use_menu = menu_init(ren);
    refresh_desktop_icon();
    menu_window_icon(win);
    if (rom[0] || rom_path_recall(ini_path, rom, sizeof rom)) {
        char p[1024];
        snprintf(p, sizeof p, "%s", rom);
        rom[0] = 0;
        if (!try_rom(p)) snprintf(rom_err, sizeof rom_err, "The ROM used last time is missing or changed");
    }
    if (use_menu) { menu_open(0); mode = M_LAUNCHER; }
    else {                                           /* no launcher: ask for the ROM and start */
        while (!rom_ok) {
            char p[1024];
            if (!pick_rom(p, sizeof p)) {
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, TITLE, "No ROM selected. Pass your Adventure Island 3 "
                                         "(NES) ROM as an argument.", NULL);
                return 1;
            }
            try_rom(p);
        }
        start_game(0);
    }

    SDL_AudioSpec want = {0}, have;
    want.freq = SAMPLE_RATE; want.format = AUDIO_S16SYS; want.channels = 1; want.samples = 1024;
    dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);

    SDL_GameController *gc = NULL;
    for (int i = 0; i < SDL_NumJoysticks(); i++)
        if (SDL_IsGameController(i)) { gc = SDL_GameControllerOpen(i); break; }

    Uint64 freq = SDL_GetPerformanceFrequency(), t0 = SDL_GetPerformanceCounter();
    double next = 0.0;
    int running = 1;
    while (running) {
        MenuModel mm = { mode == M_PAUSE, rom_ok, rom, rom_err[0] ? rom_err : NULL, has_state, state_time,
                         gc != NULL, EGG_VERSION, &set, keymap, padmap, hotkeys, hotpad, desktop_icon };
        SDL_Event e;
        while (running && SDL_PollEvent(&e)) {
            if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED && mode != M_PLAY)
                refresh_desktop_icon();              /* the shortcut may have been deleted by hand */
            if (e.type == SDL_QUIT) running = 0;
            else if (e.type == SDL_CONTROLLERDEVICEADDED && !gc) gc = SDL_GameControllerOpen(e.cdevice.which);
            else if (e.type == SDL_CONTROLLERDEVICEREMOVED && gc
                     && e.cdevice.which == SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(gc))) {
                SDL_GameControllerClose(gc); gc = NULL;
            } else if (e.type == SDL_DROPFILE) {
                if (mode == M_LAUNCHER) choose_rom(e.drop.file);
                SDL_free(e.drop.file);
            } else if (mode == M_PLAY) {
                if (e.type == SDL_KEYDOWN && !e.key.repeat) running = handle_key(e.key.keysym.sym);
                else if (e.type == SDL_CONTROLLERBUTTONDOWN && gc) {
                    int b = e.cbutton.button;
                    if (use_menu && (b == SDL_CONTROLLER_BUTTON_GUIDE
                        || (b == SDL_CONTROLLER_BUTTON_START && SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_BACK))
                        || (b == SDL_CONTROLLER_BUTTON_BACK && SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_START))))
                        pause_game();
                    else running = handle_pad(b);
                }
            } else {
                mm.paused = mode == M_PAUSE;
                running = do_action(menu_event(&mm, &e));
            }
        }
        if (!running) break;

        {   /* the format or the window's shape changed; in the pause menu the frozen picture has to follow */
            static int shown_width, shown_map;
            update_width();
            if (mode == M_PAUSE && shown_width && (shown_width != picture_width() || shown_map != worldmap_on)) redraw_paused();
            shown_width = picture_width(); shown_map = worldmap_on;
        }
        if (mode == M_PLAY) {
            if (set.rewind && hotkey_held(gc, HK_REWIND)) { worldmap_close(); rewind_step(); if (dev) SDL_ClearQueuedAudio(dev); }
            else {
                int fast = hotkey_held(gc, HK_FAST);
                for (int i = 0; i < (fast ? 4 : 1); i++) {
                    nes.pad[0] = worldmap_input(&nes, read_pad(gc));
                    nes_run_frame(&nes);
                    worldmap_after_frame(&nes);
                    if (set.rewind) rewind_push(&nes);
                    if (!fast) queue_audio();
                    nes.apu.buf_len = 0;
                }
            }
            present_game();
        } else {
            MenuModel m2 = { mode == M_PAUSE, rom_ok, rom, rom_err[0] ? rom_err : NULL, has_state, state_time,
                             gc != NULL, EGG_VERSION, &set, keymap, padmap, hotkeys, hotpad, desktop_icon };
            SDL_Rect src = texture_rect(), dst = picture_rect();
            SDL_Texture *pic = mode == M_PAUSE ? scaled_picture(&src, &dst) : NULL;
            MenuAction a = menu_draw(&m2, ren, pic, &src, &dst);
            SDL_RenderPresent(ren);
            running = do_action(a);
        }

        next += FRAME_TIME;                          /* pace to 60.0988 Hz */
        for (;;) {
            double t = (double)(SDL_GetPerformanceCounter() - t0) / freq;
            if (t >= next) { if (t - next > 0.25) next = t; break; }
            if (next - t > 0.002) SDL_Delay(1);
        }
    }
    save_config();
    menu_quit();
    if (gc) SDL_GameControllerClose(gc);
    if (dev) SDL_CloseAudioDevice(dev);
    SDL_Quit();
    return 0;
}
