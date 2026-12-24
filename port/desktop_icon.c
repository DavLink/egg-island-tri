/* Egg Island Tri - Copyright (C) 2026 DavLink
 * SPDX-License-Identifier: GPL-3.0-or-later */
/* The egg icon on a Linux desktop. A Linux program can't carry an icon inside, the desktop gets it from files of
 * the user (no root needed), all written here:
 *   <data>/icons/hicolor/256x256/apps/egg-island-tri.png   the picture (embedded in the program)
 *   <data>/applications/egg_tri.desktop                    applications menu; also gives the dock its icon
 *   <Desktop folder>/egg_tri.desktop                       the shortcut on the desktop
 * The option adds and removes the last two. The program file itself always gets the picture as its custom icon
 * (GNOME Files), each time it starts, so it follows the file when it is moved. <data> is $XDG_DATA_HOME or ~/.local/share. */
#include "desktop_icon.h"
#if defined(__linux__) && defined(EGG_IMAGES)
#include <fcntl.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern const unsigned char egg_img_icon[], egg_img_icon_end[];
extern char **environ;
#define PATHLEN 2048
static char prog[PATHLEN], data_dir[PATHLEN], picture[PATHLEN + 80], menu_entry[PATHLEN + 80], shortcut[PATHLEN + 80];

/* runs a tool without a shell; a missing tool is not an error (it only means a desktop without that feature) */
static void run(const char *const *argv) {
    posix_spawn_file_actions_t fa;
    pid_t pid;
    int st;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
    if (posix_spawnp(&pid, argv[0], &fa, NULL, (char *const *)argv, environ) == 0) waitpid(pid, &st, 0);
    posix_spawn_file_actions_destroy(&fa);
}

static int find_paths(void) {
    const char *home = getenv("HOME"), *data = getenv("XDG_DATA_HOME"), *image = getenv("APPIMAGE");
    char desk[PATHLEN] = "";
    struct stat st;
    if (!home || home[0] != '/') return 0;
    if (image && image[0] == '/') snprintf(prog, sizeof prog, "%s", image);
    else {
        ssize_t n = readlink("/proc/self/exe", prog, sizeof prog - 1);
        if (n <= 0 || n >= (ssize_t)sizeof prog - 1) return 0;
        prog[n] = 0;
    }
    if (data && data[0] == '/') snprintf(data_dir, sizeof data_dir, "%s", data);
    else if (snprintf(data_dir, sizeof data_dir, "%s/.local/share", home) >= (int)sizeof data_dir) return 0;
    snprintf(picture, sizeof picture, "%s/icons/hicolor/256x256/apps/egg-island-tri.png", data_dir);
    snprintf(menu_entry, sizeof menu_entry, "%s/applications/egg_tri.desktop", data_dir);
    /* the Desktop folder has a translated name; xdg-user-dir knows it (the home folder means there is none) */
    FILE *p = popen("xdg-user-dir DESKTOP 2>/dev/null", "r");
    if (p) { if (!fgets(desk, sizeof desk, p)) desk[0] = 0; pclose(p); }
    desk[strcspn(desk, "\n")] = 0;
    if (desk[0] != '/' && snprintf(desk, sizeof desk, "%s/Desktop", home) >= (int)sizeof desk) desk[0] = 0;
    size_t n = strlen(desk);
    while (n > 1 && desk[n - 1] == '/') desk[--n] = 0;
    shortcut[0] = 0;
    if (desk[0] && strcmp(desk, home) && !stat(desk, &st) && S_ISDIR(st.st_mode))
        snprintf(shortcut, sizeof shortcut, "%s/egg_tri.desktop", desk);
    return 1;
}

/* the entry's text; 0 if the desktop could not start this path */
static int entry_text(char *out, size_t size) {
    char cmd[PATHLEN * 4 + 1];
    size_t n = 0;
    for (const char *c = prog; *c; c++) {
        if (*c == '%' || (unsigned char)*c < 32) return 0;         /* GLib refuses programs with a % in the path */
        if (*c == '\\') { memcpy(cmd + n, "\\\\\\\\", 4); n += 4; }  /* quoted argument inside an escaped string */
        else { if (strchr("\"`$", *c)) { cmd[n++] = '\\'; cmd[n++] = '\\'; } cmd[n++] = *c; }
    }
    cmd[n] = 0;
    return snprintf(out, size, "[Desktop Entry]\nType=Application\nName=Egg Island Tri\n"
                    "Comment=PC port of Adventure Island 3\nExec=\"%s\"\nIcon=%s\nTerminal=false\n"
                    "Categories=Game;\nStartupWMClass=egg_tri\n", cmd, picture) < (int)size;
}

static void make_parents(const char *file) {
    char d[PATHLEN + 80];
    snprintf(d, sizeof d, "%s", file);
    for (char *c = d + 1; *c; c++) if (*c == '/') { *c = 0; mkdir(d, 0755); *c = '/'; }
}
static int write_file(const char *path, const void *buf, size_t n) {
    make_parents(path);
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    int ok = fwrite(buf, 1, n, f) == n;
    return (fclose(f) == 0) && ok;
}
static int same_file(const char *path, const char *text) {
    char buf[PATHLEN * 8];
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = 0;
    return !strcmp(buf, text);
}

int desktop_icon_available(void) { return 1; }

int desktop_icon_get(void) {
    char text[PATHLEN * 8];
    return find_paths() && entry_text(text, sizeof text) && same_file(shortcut[0] ? shortcut : menu_entry, text);
}

int desktop_icon_file(void) {
    char uri[(PATHLEN + 80) * 3 + 8] = "file://";
    struct stat st;
    size_t size = (size_t)(egg_img_icon_end - egg_img_icon), n = strlen(uri);
    if (!find_paths()) return 0;
    if ((stat(picture, &st) || (size_t)st.st_size != size) && !write_file(picture, egg_img_icon, size)) return 0;
    for (const char *c = picture; *c; c++)
        if (strchr("%#? ", *c)) n += (size_t)sprintf(uri + n, "%%%02X", (unsigned char)*c); else uri[n++] = *c;
    uri[n] = 0;
    run((const char *const[]){ "gio", "set", prog, "metadata::custom-icon", uri, NULL });
    return 1;
}

int desktop_icon_set(int on) {
    char text[PATHLEN * 8];
    int ok = 1;
    if (!find_paths()) return 0;
    if (on) {
        if (!entry_text(text, sizeof text)) return 0;
        ok = write_file(picture, egg_img_icon, (size_t)(egg_img_icon_end - egg_img_icon)) &&
             write_file(menu_entry, text, strlen(text)) && (!shortcut[0] || write_file(shortcut, text, strlen(text)));
        if (!ok) { desktop_icon_set(0); return 0; }
        if (shortcut[0]) {                       /* GNOME starts it only if it is trusted and executable */
            run((const char *const[]){ "gio", "set", shortcut, "metadata::trusted", "true", NULL });
            chmod(shortcut, 0755);
        }
    } else {
        if (shortcut[0]) unlink(shortcut);
        unlink(menu_entry);
        ok = access(menu_entry, F_OK) != 0 && (!shortcut[0] || access(shortcut, F_OK) != 0);
    }
    char apps[PATHLEN + 80];
    snprintf(apps, sizeof apps, "%s/applications", data_dir);
    run((const char *const[]){ "update-desktop-database", "-q", apps, NULL });
    return ok;
}
#else
int desktop_icon_available(void) { return 0; }
int desktop_icon_get(void) { return 0; }
int desktop_icon_set(int on) { (void)on; return 0; }
int desktop_icon_file(void) { return 0; }
#endif
