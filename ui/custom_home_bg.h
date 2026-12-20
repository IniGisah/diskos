/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
#ifndef CUSTOM_HOME_BG_H
#define CUSTOM_HOME_BG_H

/* Shared with stock FiiO V2.73 System Background setting:
 *   Image: /usr/data/fiio/system_background.png (360x360 PNG)
 *   Conf : /usr/data/fiio/system_background.conf ("%d %d\n" = <enabled 0|1> <overlay_pct 0..100>)
 */

#define HOME_BG_IMG_PATH  "/usr/data/fiio/system_background.png"
#define HOME_BG_CONF_PATH "/usr/data/fiio/system_background.conf"
#define HOME_BG_LV_SRC    "A:/usr/data/fiio/system_background.png"

int custom_home_bg_read(int *enabled, int *overlay_pct);
int custom_home_bg_write(int enabled, int overlay_pct);
int custom_home_bg_enabled(void);
int custom_home_bg_overlay_pct(void);
int custom_home_bg_has_image(void);
int custom_home_bg_import(const char *src_path);
void custom_home_bg_open_picker(void);

#endif /* CUSTOM_HOME_BG_H */
