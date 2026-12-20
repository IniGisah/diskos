/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
#include "screens.h"
#include "theme.h"
#include "theme_kit.h"
#include "anim.h"
#include "webui.h"
#include "fwcaps.h"
#include "thirdparty_apps.h"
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

#define APPS_DIR "/usr/data/apps"
#define MAX_APPS 24

LV_FONT_DECLARE(font_icons_28)          /* FontAwesome 28px: play-mode + app-tile glyphs */
#define LFM_ICON "\xEF\x88\x82"         /* f202 lastfm    -> Last.fm */
/* Settings/File reuse LV_SYMBOL_SETTINGS (f013) / LV_SYMBOL_FILE (f15b), now in this font */

typedef struct { char name[320]; char exec[320]; } app_t;
static app_t g_apps[MAX_APPS];
static int g_napps;
static tp_app_t g_tp_apps[TP_APPS_MAX];
static int g_ntp_apps;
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
    if(code != LV_EVENT_CLICKED) return;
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
        char conf[320]; snprintf(conf, sizeof conf, APPS_DIR "/%s/app.conf", de->d_name);
        FILE *f = fopen(conf, "r");
        if(f){
            char line[320];
            while(fgets(line, sizeof line, f)){
                char *nl = strpbrk(line, "\r\n"); if(nl) *nl = 0;   /* strip CRLF too (Windows-edited app.conf) */
                if(!strncmp(line, "name=", 5)) snprintf(a->name, sizeof a->name, "%s", line+5);
                else if(!strncmp(line, "exec=", 5)) snprintf(a->exec, sizeof a->exec, "%s", line+5);
            }
            fclose(f);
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
    ui_on(r, tp_app_row_cb, LV_EVENT_CLICKED, (void*)(uintptr_t)idx, "apps.tp", UI_CORE);
    ui_on(r, tp_app_row_cb, LV_EVENT_LONG_PRESSED, (void*)(uintptr_t)idx, "apps.tp_lp", UI_CORE);
    lv_obj_t *ic = lv_label_create(r);
    lv_label_set_text(ic, LV_SYMBOL_PLAY);
    lv_obj_set_style_text_font(ic, TF(ICON_28), 0);
    lv_obj_set_style_text_color(ic, TC(ACCENT_PRIMARY), 0);
    lv_obj_align(ic, LV_ALIGN_TOP_MID, 0, 22);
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
    lv_obj_clean(g_list);
    scan_apps();
    g_ntp_apps = fw_has_third_party_apps() ? tp_apps_load(g_tp_apps, TP_APPS_MAX) : 0;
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
    for(int i=0;i<g_napps;i++) make_tile(LV_SYMBOL_FILE, TF(ICON_28), g_apps[i].name, app_row_cb, (void*)(uintptr_t)i);
    /* built-in: Settings */
    make_tile(LV_SYMBOL_SETTINGS, TF(ICON_28), "Settings", settings_row_cb, NULL);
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

    apps_reload();
}

lv_obj_t *apps_scroller(void){ return g_list; }
