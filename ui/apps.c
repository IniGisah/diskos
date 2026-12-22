/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
#include "screens.h"
#include "touch_scroll.h"
#include "theme.h"
#include "theme_kit.h"
#include "anim.h"
#include "webui.h"
#include "fwcaps.h"
#include "thirdparty_apps.h"
#include "custom_saver_apply.h"
#include "sdio.h"
#include "ui_dialog.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <unistd.h>

/* Homebrew app launcher. Lists /usr/data/apps/<name>/ entries; each may carry an
 * app.conf ("name=...", "exec=..."), else defaults to dir name + .../app. Tapping
 * a row asks main.c to fork/exec it (app owns fb0 + touch while running).
 * On V2.73+, also lists third-party apps registered in /usr/data/fiio/third_party_apps.json
 * and launches them cleanly via /run/fiio-apps/launch (fiio_init.sh handover). */

#define APPS_DIR      "/usr/data/apps"
#define MAX_APPS      24
#define APP_ICON_PX   48
#define MAX_APP_ICONS (TP_APPS_MAX + MAX_APPS)

LV_FONT_DECLARE(font_icons_28)          /* FontAwesome 28px: play-mode + app-tile glyphs */
#define LFM_ICON "\xEF\x88\x82"         /* f202 lastfm    -> Last.fm */
/* Settings/File reuse LV_SYMBOL_SETTINGS (f013) / LV_SYMBOL_FILE (f15b), now in this font */

typedef struct { char name[320]; char exec[320]; char icon[320]; } app_t;
typedef struct {
    uint8_t       *px;
    lv_image_dsc_t dsc;
} app_icon_t;
static app_t g_apps[MAX_APPS];
static int g_napps;
static tp_app_t g_tp_apps[TP_APPS_MAX];
static int g_ntp_apps;
static app_icon_t g_icons[MAX_APP_ICONS];
static int g_nicons;
static int g_tp_uninst_idx = -1;
static ui_dialog_t g_tp_dlg;
static lv_obj_t *g_list;

extern void ui_power_beams_end(void);
extern void ui_toast(const char *msg);

static void tp_dlg_close(void){
    if(g_tp_dlg.scrim) lv_obj_delete(g_tp_dlg.scrim);
    memset(&g_tp_dlg, 0, sizeof g_tp_dlg);
    g_tp_uninst_idx = -1;
}

static void tp_uninst_cancel_cb(lv_event_t *e){
    (void)e;
    tp_dlg_close();
}

static void tp_uninst_confirm_cb(lv_event_t *e){
    (void)e;
    int i = g_tp_uninst_idx;
    tp_dlg_close();
    if(i >= 0 && i < g_ntp_apps){
        if(tp_apps_uninstall(g_tp_apps[i].path) == 0) ui_toast("App removed");
        else ui_toast("Failed to remove app");
        apps_reload();
    }
}

static void tp_app_row_cb(lv_event_t *e){
    lv_event_code_t code = lv_event_get_code(e);
    int i = (int)(uintptr_t)lv_event_get_user_data(e);
    if(i < 0 || i >= g_ntp_apps) return;
    if(code == LV_EVENT_LONG_PRESSED){
        tp_dlg_close();
        g_tp_uninst_idx = i;
        ui_dialog_cfg_t cfg = { .width = 292, .margin = 6, .scrim = 1, .actions = 2, .fit_width = 1 };
        g_tp_dlg = ui_dialog_create(lv_layer_top(), &cfg);
        lv_obj_t *t = ui_dialog_label(&g_tp_dlg, g_tp_apps[i].name);
        lv_obj_set_style_text_font(t, TF(UI_16), 0);
        lv_obj_set_style_text_color(t, TC(TEXT_PRIMARY), 0);
        lv_obj_t *b = ui_dialog_label(&g_tp_dlg, "Remove from Apps list? Files on the SD card stay untouched.");
        lv_obj_set_style_text_font(b, TF(UI_14), 0);
        lv_obj_set_style_text_color(b, TC(TEXT_MUTED), 0);
        ui_dialog_button(&g_tp_dlg, "Cancel", THEME_CLR_SURFACE_PRESSED, tp_uninst_cancel_cb, "apps.tp_cancel");
        ui_dialog_button(&g_tp_dlg, "Remove", THEME_CLR_ACCENT_EMPHASIS, tp_uninst_confirm_cb, "apps.tp_remove");
        ui_dialog_finalize(&g_tp_dlg);
        return;
    }
    if(code != LV_EVENT_SHORT_CLICKED) return;
    if(getenv("DISKOS_APP_MODE")){
        ui_toast("Return to stock UI to launch apps");
        return;
    }
    char err[128];
    ui_power_beams_end();
    sync();
    if(tp_app_write_launch_request(&g_tp_apps[i], err, sizeof err) != 0){
        ui_toast(err[0] ? err : "Launch failed");
        return;
    }
    ui_toast("Launching app...");
}

static void apps_icons_free(void){
    for(int i = 0; i < g_nicons; i++){
        lv_image_cache_drop(&g_icons[i].dsc);
        free(g_icons[i].px);
        g_icons[i].px = NULL;
    }
    g_nicons = 0;
}

static uint8_t *apps_icon_scale(const uint8_t *src, int sw, int sh, int *out_w, int *out_h){
    if(!src || sw <= 0 || sh <= 0 || !out_w || !out_h) return NULL;
    if(sw <= APP_ICON_PX && sh <= APP_ICON_PX){
        size_t bytes = (size_t)sw * (size_t)sh * 4u;
        uint8_t *dst = malloc(bytes);
        if(!dst) return NULL;
        memcpy(dst, src, bytes);
        *out_w = sw;
        *out_h = sh;
        return dst;
    }
    int dw, dh;
    if(sw >= sh){
        dw = APP_ICON_PX;
        dh = (sh * APP_ICON_PX + sw / 2) / sw;
    } else {
        dh = APP_ICON_PX;
        dw = (sw * APP_ICON_PX + sh / 2) / sh;
    }
    if(dw < 1) dw = 1;
    if(dh < 1) dh = 1;

    uint8_t *dst = malloc((size_t)dw * (size_t)dh * 4u);
    if(!dst) return NULL;
    for(int dy = 0; dy < dh; dy++){
        int y0 = (dy * sh) / dh;
        int y1 = ((dy + 1) * sh) / dh;
        if(y1 <= y0) y1 = y0 + 1;
        if(y1 > sh) y1 = sh;
        for(int dx = 0; dx < dw; dx++){
            int x0 = (dx * sw) / dw;
            int x1 = ((dx + 1) * sw) / dw;
            if(x1 <= x0) x1 = x0 + 1;
            if(x1 > sw) x1 = sw;
            uint64_t sum_b = 0, sum_g = 0, sum_r = 0, sum_a = 0, cnt = 0;
            for(int sy = y0; sy < y1; sy++){
                const uint8_t *row = src + (size_t)sy * (size_t)sw * 4u;
                for(int sx = x0; sx < x1; sx++){
                    const uint8_t *p = row + (size_t)sx * 4u;
                    uint64_t a = p[3];
                    sum_b += (uint64_t)p[0] * a;
                    sum_g += (uint64_t)p[1] * a;
                    sum_r += (uint64_t)p[2] * a;
                    sum_a += a;
                    cnt++;
                }
            }
            uint8_t *out = dst + ((size_t)dy * (size_t)dw + (size_t)dx) * 4u;
            if(sum_a > 0){
                out[0] = (uint8_t)((sum_b + sum_a / 2u) / sum_a);
                out[1] = (uint8_t)((sum_g + sum_a / 2u) / sum_a);
                out[2] = (uint8_t)((sum_r + sum_a / 2u) / sum_a);
            } else {
                out[0] = 0;
                out[1] = 0;
                out[2] = 0;
            }
            out[3] = cnt > 0 ? (uint8_t)((sum_a + cnt / 2u) / cnt) : 0;
        }
    }
    *out_w = dw;
    *out_h = dh;
    return dst;
}

static const lv_image_dsc_t *apps_icon_load(const char *path){
    if(!path || !path[0] || g_nicons >= MAX_APP_ICONS) return NULL;
    int sw = 0, sh = 0;
    unsigned char *raw = NULL;
    if(strncmp(path, "/tmp/sdcard/", 12) == 0){
        if(sd_io_begin()){
            raw = custom_still_load(path, &sw, &sh);
            sd_io_end();
        }
    } else {
        raw = custom_still_load(path, &sw, &sh);
    }
    if(!raw || sw <= 0 || sh <= 0){
        if(raw) custom_still_free(raw);
        return NULL;
    }
    int dw = 0, dh = 0;
    uint8_t *scaled = apps_icon_scale(raw, sw, sh, &dw, &dh);
    custom_still_free(raw);
    if(!scaled) return NULL;

    app_icon_t *slot = &g_icons[g_nicons++];
    slot->px = scaled;
    slot->dsc = (lv_image_dsc_t){
        .header = {
            .magic = LV_IMAGE_HEADER_MAGIC,
            .cf = LV_COLOR_FORMAT_ARGB8888,
            .w = (uint32_t)dw,
            .h = (uint32_t)dh,
            .stride = (uint32_t)dw * 4u,
        },
        .data_size = (uint32_t)dw * (uint32_t)dh * 4u,
        .data = scaled,
    };
    return &slot->dsc;
}

static void attach_tile_icon(lv_obj_t *r, const char *icon_path, const char *fallback_glyph,
                             const lv_font_t *fallback_font, theme_color_role_t fallback_clr){
    const lv_image_dsc_t *dsc = apps_icon_load(icon_path);
    if(dsc){
        lv_obj_t *img = lv_image_create(r);
        lv_image_set_src(img, dsc);
        lv_obj_set_style_radius(img, 10, 0);
        lv_obj_clear_flag(img, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        kit_isolate(img);
        lv_obj_align(img, LV_ALIGN_TOP_MID, 0, 14 + (APP_ICON_PX - (int)dsc->header.h) / 2);
    } else {
        lv_obj_t *ic = lv_label_create(r);
        lv_label_set_text(ic, fallback_glyph);
        lv_obj_set_style_text_font(ic, fallback_font, 0);
        lv_obj_set_style_text_color(ic, theme_color(fallback_clr), 0);
        lv_obj_align(ic, LV_ALIGN_TOP_MID, 0, 22);
    }
}

static void scan_apps(void){
    g_napps = 0;
    DIR *d = opendir(APPS_DIR);
    if(!d) return;
    struct dirent *de;
    while((de = readdir(d)) && g_napps < MAX_APPS){
        if(de->d_name[0] == '.') continue;
        app_t *a = &g_apps[g_napps];
        snprintf(a->name, sizeof a->name, "%s", de->d_name);
        snprintf(a->exec, sizeof a->exec, APPS_DIR "/%s/app", de->d_name);
        a->icon[0] = '\0';
        char conf[320]; snprintf(conf, sizeof conf, APPS_DIR "/%s/app.conf", de->d_name);
        FILE *f = fopen(conf, "r");
        if(f){
            char line[320];
            while(fgets(line, sizeof line, f)){
                char *nl = strpbrk(line, "\r\n"); if(nl) *nl = 0;   /* strip CRLF too (Windows-edited app.conf) */
                if(!strncmp(line, "name=", 5)) snprintf(a->name, sizeof a->name, "%s", line+5);
                else if(!strncmp(line, "exec=", 5)) snprintf(a->exec, sizeof a->exec, "%s", line+5);
                else if(!strncmp(line, "icon=", 5)){
                    const char *iv = line + 5;
                    int n = (iv[0] == '/')
                        ? snprintf(a->icon, sizeof a->icon, "%s", iv)
                        : (iv[0] ? snprintf(a->icon, sizeof a->icon, APPS_DIR "/%s/%s", de->d_name, iv) : 0);
                    if(n < 0 || (size_t)n >= sizeof a->icon) a->icon[0] = '\0';
                }
            }
            fclose(f);
        }
        if(!a->icon[0]){
            int n = snprintf(a->icon, sizeof a->icon, APPS_DIR "/%s/icon.png", de->d_name);
            if(n < 0 || (size_t)n >= sizeof a->icon) a->icon[0] = '\0';
        }
        g_napps++;
    }
    closedir(d);
}

static void app_row_cb(lv_event_t *e){
    if(lv_event_get_code(e)!=LV_EVENT_CLICKED) return;
    int i = (int)(uintptr_t)lv_event_get_user_data(e);
    if(i>=0 && i<g_napps) app_launch(g_apps[i].exec);
}
static void lastfm_row_cb(lv_event_t *e){ if(lv_event_get_code(e)==LV_EVENT_CLICKED) lastfm_open(); }
static void webui_row_cb(lv_event_t *e){ if(lv_event_get_code(e)==LV_EVENT_CLICKED) webui_open(); }
static void battery_row_cb(lv_event_t *e){ if(lv_event_get_code(e)==LV_EVENT_CLICKED) screen_show(SCR_USAGE); }
static void settings_row_cb(lv_event_t *e){ if(lv_event_get_code(e)==LV_EVENT_CLICKED) screen_show(SCR_SETTINGS); }

/* one app tile in the 2-wide grid (g_list is ROW_WRAP): a big glyph over a small caption */
static void make_tile(const char *icon, const lv_font_t *ifont, const char *name, lv_event_cb_t cb, void *ud){
    lv_obj_t *r = lv_button_create(g_list);
    lv_obj_remove_style_all(r);
    lv_obj_set_size(r, 128, 108);
    lv_obj_set_style_radius(r, 18, 0);
    lv_obj_set_style_bg_color(r, TC(SURFACE), 0);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(r, TC(SURFACE_PRESSED), LV_STATE_PRESSED);
    lv_obj_set_ext_click_area(r, 4);
    lv_obj_clear_flag(r, LV_OBJ_FLAG_SCROLLABLE);
    ui_on(r, cb, LV_EVENT_CLICKED, ud, "apps.cb", UI_CORE);
    lv_obj_t *ic = lv_label_create(r);
    lv_label_set_text(ic, icon);
    lv_obj_set_style_text_font(ic, ifont, 0);
    lv_obj_set_style_text_color(ic, TC(TEXT_PRIMARY), 0);
    lv_obj_align(ic, LV_ALIGN_TOP_MID, 0, 22);
    lv_obj_t *l = lv_label_create(r);
    lv_label_set_text(l, name);
    lv_obj_set_style_text_font(l, TF(UI_14), 0);
    lv_obj_set_style_text_color(l, TC(TEXT_SECONDARY), 0);
    lv_obj_align(l, LV_ALIGN_BOTTOM_MID, 0, -14);
}

static void make_app_tile(const app_t *a, int idx){
    lv_obj_t *r = lv_button_create(g_list);
    lv_obj_remove_style_all(r);
    lv_obj_set_size(r, 128, 108);
    lv_obj_set_style_radius(r, 18, 0);
    lv_obj_set_style_bg_color(r, TC(SURFACE), 0);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(r, TC(SURFACE_PRESSED), LV_STATE_PRESSED);
    lv_obj_set_ext_click_area(r, 4);
    lv_obj_clear_flag(r, LV_OBJ_FLAG_SCROLLABLE);
    ui_on(r, app_row_cb, LV_EVENT_CLICKED, (void*)(uintptr_t)idx, "apps.cb", UI_CORE);
    attach_tile_icon(r, a->icon, LV_SYMBOL_FILE, TF(ICON_28), THEME_CLR_TEXT_PRIMARY);
    lv_obj_t *l = lv_label_create(r);
    lv_label_set_text(l, a->name);
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    lv_obj_set_width(l, 112);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(l, TF(UI_14), 0);
    lv_obj_set_style_text_color(l, TC(TEXT_SECONDARY), 0);
    lv_obj_align(l, LV_ALIGN_BOTTOM_MID, 0, -14);
}

static void make_tp_tile(const tp_app_t *a, int idx){
    lv_obj_t *r = lv_button_create(g_list);
    lv_obj_remove_style_all(r);
    lv_obj_set_size(r, 128, 108);
    lv_obj_set_style_radius(r, 18, 0);
    lv_obj_set_style_bg_color(r, TC(SURFACE), 0);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(r, TC(SURFACE_PRESSED), LV_STATE_PRESSED);
    lv_obj_set_ext_click_area(r, 4);
    lv_obj_clear_flag(r, LV_OBJ_FLAG_SCROLLABLE);
    ui_on(r, tp_app_row_cb, LV_EVENT_SHORT_CLICKED, (void*)(uintptr_t)idx, "apps.tp", UI_CORE);
    ui_on(r, tp_app_row_cb, LV_EVENT_LONG_PRESSED, (void*)(uintptr_t)idx, "apps.tp_lp", UI_CORE);
    attach_tile_icon(r, a->icon, LV_SYMBOL_PLAY, TF(ICON_28), THEME_CLR_ACCENT_PRIMARY);
    lv_obj_t *l = lv_label_create(r);
    lv_label_set_text(l, a->name);
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    lv_obj_set_width(l, 112);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(l, TF(UI_14), 0);
    lv_obj_set_style_text_color(l, TC(TEXT_SECONDARY), 0);
    lv_obj_align(l, LV_ALIGN_BOTTOM_MID, 0, -14);
}

void apps_reload(void){
    if(!g_list) return;
    touch_scroll_model_reset(g_list);
    lv_obj_clean(g_list);
    apps_icons_free();
    scan_apps();
    g_ntp_apps = fw_has_third_party_apps() ? tp_apps_load(g_tp_apps, TP_APPS_MAX) : 0;
    if(g_ntp_apps > 0){
        lv_obj_t *hint = lv_label_create(g_list);
        lv_label_set_text(hint, "Long press an app to remove");
        lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(hint, 266);
        lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(hint, TF(UI_12), 0);
        lv_obj_set_style_text_color(hint, TC(TEXT_MUTED), 0);
    }
    /* Weather is not a tile here anymore - it opens by tapping the home weather glance (glance->detail). */
    /* built-in: Last.fm scrobbling (the FA lastfm brand glyph) */
    make_tile(LFM_ICON, TF(ICON_28), "Last.fm", lastfm_row_cb, NULL);
    /* built-in: Web UI Server */
    make_tile(LV_SYMBOL_WIFI, TF(ICON_28), "Web Server", webui_row_cb, NULL);
    /* built-in: Battery usage history */
    make_tile(LV_SYMBOL_BATTERY_FULL, TF(UI_28), "Battery", battery_row_cb, NULL);
    /* V2.73 third-party apps from /usr/data/fiio/third_party_apps.json */
    for(int i=0;i<g_ntp_apps;i++) make_tp_tile(&g_tp_apps[i], i);
    /* homebrew apps from /usr/data/apps */
    for(int i=0;i<g_napps;i++) make_app_tile(&g_apps[i], i);
    /* built-in: Settings */
    make_tile(LV_SYMBOL_SETTINGS, TF(ICON_28), "Settings", settings_row_cb, NULL);
}

void apps_prepare_landing(void){
    if(g_list && lv_obj_get_scroll_y(g_list)) lv_obj_scroll_to_y(g_list, 0, LV_ANIM_OFF);
}

void apps_create(lv_obj_t *root){
    lv_obj_set_style_bg_color(root, TC(CANVAS), 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);

    ui_header(root, "Apps");   /* shared standard header */

    g_list = lv_obj_create(root);
    lv_obj_remove_style_all(g_list);
    lv_obj_set_pos(g_list, 44, 70); lv_obj_set_size(g_list, 272, 256);
    lv_obj_set_style_pad_top(g_list, 4, 0);
    lv_obj_set_style_pad_bottom(g_list, 44, 0);   /* bottom tile row scrolls clear of the round bezel */
    lv_obj_set_style_bg_opa(g_list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_row(g_list, 10, 0);
    lv_obj_set_style_pad_column(g_list, 10, 0);
    lv_obj_set_flex_flow(g_list, LV_FLEX_FLOW_ROW_WRAP);   /* 2-wide tile grid (128px tiles + 10 gap) */
    lv_obj_set_flex_align(g_list, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_scroll_dir(g_list, LV_DIR_VER);
    ui_setup_scrollbar(g_list);
    touch_scroll_attach(g_list);

    apps_reload();
}

lv_obj_t *apps_scroller(void){ return g_list; }
