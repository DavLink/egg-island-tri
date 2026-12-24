/* Egg Island Tri - Copyright (C) 2026 DavLink
 * SPDX-License-Identifier: GPL-3.0-or-later */
/* Linux: "Add icon to desktop" in the launcher (desktop_icon.c). */
#ifndef DESKTOP_ICON_H
#define DESKTOP_ICON_H
int desktop_icon_available(void);   /* 0 on other systems and in builds without the pictures */
int desktop_icon_get(void);         /* 1 if the shortcut exists and starts this very program */
int desktop_icon_set(int on);       /* adds or removes it; 0 if it could not be written */
int desktop_icon_file(void);        /* gives the program file its icon in the file manager */
#endif
