/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
#ifndef CUSTOM_HOME_BG_H
#define CUSTOM_HOME_BG_H

/* Shared with stock FiiO V2.73 System Background setting:
 *   PNG (Stock V2.73): /usr/data/fiio/system_background.png  (360x360 PNG)
 *   BMP (diskOS LVGL): /usr/data/fiio/system_background.bmp  (360x360 24-bit BMP; LV_USE_LODEPNG=0)
 *   Conf             : /usr/data/fiio/system_background.conf ("%d %d\n" = <enabled 0|1> <overlay_pct 0..100>)
 */

#define HOME_BG_IMG_PATH  "/usr/data/fiio/system_background.png"
#define HOME_BG_BMP_PATH  "/usr/data/fiio/system_background.bmp"
#define HOME_BG_CONF_PATH "/usr/data/fiio/system_background.conf"
#define HOME_BG_LV_SRC    "A:/usr/data/fiio/system_background.bmp"

int custom_home_bg_read(int *enabled, int *overlay_pct);
int custom_home_bg_write(int enabled, int overlay_pct);
int custom_home_bg_enabled(void);
int custom_home_bg_overlay_pct(void);
int custom_home_bg_has_image(void);
int custom_home_bg_import(const char *src_path);
int custom_home_bg_import_ex(const char *src_path, int *out_artdec_rc);
unsigned char *custom_home_bg_render_preview(const char *src_path, int *w, int *h);
void custom_home_bg_open_picker(void);

#endif /* CUSTOM_HOME_BG_H */
