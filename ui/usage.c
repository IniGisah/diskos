/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Battery & usage: a 24-hour dial (midnight at the top, hours clockwise).
 *   outer band - battery level (empty at inner edge, full at outer), line + soft fill; green = charging
 *   amber ring - screen on        accent ring - playing
 *   centre     - charge now, time-left estimate from recent drain, and day totals
 * The recorder runs inside the UI: one sample a minute (battery %, charging, screen on at any point in that
 * minute, playing at any point), kept in RAM for 7 days and saved to /usr/data/usage.bin every 10 minutes
 * (and before an auto power-off). Nothing is recorded while the clock is not set. */
#include "screens.h"
#include "theme.h"
#include "theme_kit.h"
#include "charger_i2c.h"
#include "usage_logic.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#ifndef USAGE_FILE
#define USAGE_FILE "/usr/data/usage.bin"
#endif
#define US_CAP   (7 * 1440)
#define FL_CHG   1
#define FL_SCR   2
#define FL_PLAY  4

static usmp_t g_s[US_CAP];                 /* ring, oldest at g_head when full */
static int g_head, g_n;
static int g_batt = -1, g_chg;
static uint32_t g_cur_min;                 /* minute being accumulated */
static uint8_t g_acc;                      /* flags seen during it */
static int g_unsaved;

static usmp_t *at(int i){ return &g_s[(g_head + i) % US_CAP]; }   /* i = 0 oldest .. g_n-1 newest */
static void push(uint32_t t, int pct, uint8_t fl){
    usmp_t s = { t, (uint8_t)pct, fl, 0 };
    if(g_n < US_CAP){ g_s[(g_head + g_n) % US_CAP] = s; g_n++; }
    else { g_s[g_head] = s; g_head = (g_head + 1) % US_CAP; }
}

static int g_loaded;
static void load(void){
    FILE *f = fopen(USAGE_FILE, "rb"); if(!f) return;
    uint32_t hdr[2];
    if(fread(hdr, sizeof hdr, 1, f) == 1 && hdr[0] == 0x31475355u){
        uint32_t n = hdr[1] > US_CAP ? US_CAP : hdr[1];
        if(hdr[1] > US_CAP) fseek(f, (long)(hdr[1] - US_CAP) * (long)sizeof(usmp_t), SEEK_CUR);
        usmp_t s;
        for(uint32_t i = 0; i < n && fread(&s, sizeof s, 1, f) == 1; i++){
            if(s.pct <= 100) push(s.t, s.pct, s.fl);
        }
    }
    fclose(f);
}

static void ensure_loaded(void){
    if(!g_loaded){
        g_loaded = 1;
        load();
        if(g_batt < 0 && g_n > 0){
            g_batt = at(g_n - 1)->pct;
            g_chg = (at(g_n - 1)->fl & FL_CHG) != 0;
        }
    }
}

void usage_save(void){
    ensure_loaded();
    char tmp[128]; snprintf(tmp, sizeof tmp, "%s.tmp", USAGE_FILE);
    FILE *f = fopen(tmp, "wb"); if(!f) return;
    uint32_t hdr[2] = { 0x31475355u /* "USG1" */, (uint32_t)g_n };
    int ok = fwrite(hdr, sizeof hdr, 1, f) == 1;

    if(ok && g_n > 0){
        int first_slice = US_CAP - g_head;
        if(first_slice > g_n) first_slice = g_n;
        ok = (fwrite(&g_s[g_head], sizeof(usmp_t), first_slice, f) == (size_t)first_slice);

        int second_slice = g_n - first_slice;
        if(ok && second_slice > 0){
            ok = (fwrite(&g_s[0], sizeof(usmp_t), second_slice, f) == (size_t)second_slice);
        }
    }
    if(fflush(f) != 0) ok = 0;
    fsync(fileno(f));
    if(fclose(f) != 0) ok = 0;
    if(ok) rename(tmp, USAGE_FILE); else unlink(tmp);
    g_unsaved = 0;
}

void usage_note_battery(int pct, int charging){
    if(pct >= 0 && pct <= 100){
        g_batt = pct;
        g_chg = charging ? 1 : 0;
    }
}

void usage_tick(int screen_on, int playing){
    ensure_loaded();
    time_t now = time(NULL);
    if(now < (time_t)USAGE_VALID_EPOCH) return;            /* clock not set yet: record nothing */
    int ma = charger_last_ma();
    int chg_now = g_chg || (ma != CHARGER_MA_UNAVAILABLE && ma >= 15);
    uint8_t cur_fl = (chg_now ? FL_CHG : 0) | (screen_on ? FL_SCR : 0) | (playing ? FL_PLAY : 0);
    uint32_t m = (uint32_t)(now / 60);
    uint32_t mt = m * 60u;
    if(g_batt >= 0){
        if(g_n > 0 && at(g_n - 1)->t == mt){
            at(g_n - 1)->pct = (uint8_t)g_batt;
            at(g_n - 1)->fl |= cur_fl;
            g_cur_min = m;
            g_acc = at(g_n - 1)->fl;
            return;
        }
        if(!g_cur_min || m != g_cur_min){
            push(mt, g_batt, cur_fl);
            g_cur_min = m;
            g_acc = cur_fl;
            g_unsaved++;
            int threshold = (chg_now || screen_on) ? 10 : 15;
            if(g_unsaved >= threshold) usage_save();
            return;
        }
    }
    g_acc |= cur_fl;
}

/* ================================ the screen ================================ */
#define CX 180
#define CY 180
#define R0 118
#define R1 168
#define RS 106
#define RP 96

static lv_obj_t *g_root, *g_canvas, *g_pct, *g_sub, *g_title, *g_leg_s, *g_leg_p, *g_prev, *g_next;
static lv_obj_t *g_hours[4];
static uint8_t *g_buf;
static int g_day;                                           /* 0 = last 24 h, 1 = yesterday, ... */
static lv_timer_t *g_tmr;

static float ang_of(uint32_t t){
    time_t tt = (time_t)t; struct tm lt; localtime_r(&tt, &lt);
    float frac = (lt.tm_hour * 60 + lt.tm_min) / 1440.0f;
    return -90.0f + frac * 360.0f;
}

static lv_point_precise_t pol(float r, float a){
    float rad = a * 3.14159265f / 180.0f;
    lv_point_precise_t p = { (lv_value_precise_t)(CX + r * cosf(rad)), (lv_value_precise_t)(CY + r * sinf(rad)) };
    return p;
}

static void arc(lv_layer_t *L, float r, int w, float a0, float a1, lv_color_t c, lv_opa_t opa){
    lv_draw_arc_dsc_t d; lv_draw_arc_dsc_init(&d);
    d.center.x = CX; d.center.y = CY; d.radius = (uint16_t)r; d.width = (uint16_t)w;
    while(a0 < 0){ a0 += 360.0f; a1 += 360.0f; }
    d.start_angle = (lv_value_precise_t)a0; d.end_angle = (lv_value_precise_t)a1;
    d.color = c; d.opa = opa; d.rounded = 0;
    lv_draw_arc(L, &d);
}

static void line(lv_layer_t *L, lv_point_precise_t a, lv_point_precise_t b, int w, lv_color_t c, lv_opa_t opa){
    lv_draw_line_dsc_t d; lv_draw_line_dsc_init(&d);
    d.p1 = a; d.p2 = b; d.width = (int32_t)w; d.color = c; d.opa = opa; d.round_start = d.round_end = 1;
    lv_draw_line(L, &d);
}

static void fmt_dur(char *b, size_t n, int mins){
    if(mins < 60) snprintf(b, n, "%d min", mins);
    else snprintf(b, n, "%d h %02d m", mins / 60, mins % 60);
}

static int tod_min(uint32_t t){
    time_t tt = (time_t)t; struct tm lt; localtime_r(&tt, &lt);
    return lt.tm_hour * 60 + lt.tm_min;
}

static inline uint32_t blend_rgb(uint32_t c1, uint32_t c2, int weight_c2_256){
    uint32_t r1 = (c1 >> 16) & 0xFF, g1 = (c1 >> 8) & 0xFF, b1 = c1 & 0xFF;
    uint32_t r2 = (c2 >> 16) & 0xFF, g2 = (c2 >> 8) & 0xFF, b2 = c2 & 0xFF;
    uint32_t r = (r1 * (256 - weight_c2_256) + r2 * weight_c2_256) >> 8;
    uint32_t g = (g1 * (256 - weight_c2_256) + g2 * weight_c2_256) >> 8;
    uint32_t b = (b1 * (256 - weight_c2_256) + b2 * weight_c2_256) >> 8;
    return (r << 16) | (g << 8) | b;
}

static void fill_band(uint32_t from, uint32_t to){
    static int16_t lvl[1440]; static uint8_t chg[1440];
    for(int i = 0; i < 1440; i++) lvl[i] = -1;
    for(int i = 0; i < g_n; i++){
        const usmp_t *s = at(i);
        if(s->t < from || s->t > to) continue;
        int m = tod_min(s->t); lvl[m] = s->pct; chg[m] = (s->fl & FL_CHG) != 0;
    }
    lv_draw_buf_t *db = lv_canvas_get_draw_buf(g_canvas); if(!db) return;
    uint8_t *px = db->data; uint32_t stride = db->header.stride;

    uint32_t bg_rgb  = theme_rgb(THEME_CLR_CANVAS);
    uint32_t chg_rgb = 0xFF000000u | blend_rgb(bg_rgb, theme_rgb(THEME_CLR_STATUS_SUCCESS), 80);
    uint32_t bat_rgb = 0xFF000000u | blend_rgb(bg_rgb, theme_rgb(THEME_CLR_CONTROL_TRACK_STRONG), 150);

    for(int y = CY - R1; y <= CY + R1; y++){
        uint32_t *row = (uint32_t *)(px + (size_t)y * stride);
        int dy = y - CY;
        for(int x = CX - R1; x <= CX + R1; x++){
            int dx = x - CX; int d2 = dx * dx + dy * dy;
            if(d2 < R0 * R0 || d2 > R1 * R1) continue;
            float a = atan2f((float)dx, (float)-dy);                 /* 0 at the top, clockwise */
            if(a < 0) a += 2 * 3.14159265f;
            int m = (int)(a / (2 * 3.14159265f) * 1440.0f); if(m > 1439) m = 1439;
            if(lvl[m] < 0) continue;
            float r = R0 + (R1 - R0) * lvl[m] / 100.0f;
            if(d2 > r * r) continue;
            row[x] = chg[m] ? chg_rgb : bat_rgb;
        }
    }
}

static void draw(void){
    if(!g_canvas) return;
    time_t now = time(NULL);
    uint32_t from = 0, to = 0;
    int max_day = 0, clock_ok = 0, is_live_24h = 0;
    if(g_day < 0) g_day = 0;
    usage_resolve_window(now, g_s, g_head, g_n, US_CAP, g_day,
                         &from, &to, &max_day, &clock_ok, &is_live_24h);
    if(g_day > max_day) g_day = max_day;
    lv_canvas_fill_bg(g_canvas, TC(CANVAS), LV_OPA_COVER);
    fill_band(from, to);

    lv_layer_t L; lv_canvas_init_layer(g_canvas, &L);

    lv_color_t c_grid  = TC(BORDER_STRONG);
    lv_color_t c_faint = TC(BORDER);
    lv_color_t c_track = TC(CONTROL_TRACK);
    lv_color_t c_white = TC(TEXT_PRIMARY);
    lv_color_t c_green = TC(STATUS_SUCCESS);
    lv_color_t c_amber = TC(STATUS_WARNING);
    lv_color_t c_play  = ui_current_accent();

    for(int k = 0; k <= 4; k++){
        arc(&L, R0 + (R1 - R0) * k / 4.0f, 1, 0, 360, k % 4 ? c_faint : c_grid, k % 4 ? LV_OPA_50 : LV_OPA_COVER);
    }
    arc(&L, RS, 5, 0, 360, c_track, LV_OPA_40);
    arc(&L, RP, 5, 0, 360, c_track, LV_OPA_40);

    for(int h = 0; h < 24; h++){                            /* hour ticks, longer every 6 h */
        float a = -90.0f + h * 15.0f;
        int major = (h % 6 == 0);
        line(&L, pol(R1 + 2, a), pol(major ? R1 + 9 : R1 + 5, a), major ? 2 : 1, major ? TC(TEXT_SECONDARY) : TC(TEXT_MUTED), LV_OPA_COVER);
    }

    /* samples in the window, oldest first */
    int first = -1, last = -1, scr = 0, play = 0;
    for(int i = 0; i < g_n; i++){
        uint32_t t = at(i)->t;
        if(t >= from && t <= to){ if(first < 0) first = i; last = i; }
    }
    if(first >= 0){
        const usmp_t *p = NULL; float pa = 0, pr = 0;
        int run_s = -1, run_p = -1; float sa0 = 0, pa0 = 0; uint32_t prev_t = 0;
        for(int i = first; i <= last; i++){
            const usmp_t *s = at(i);
            if(s->t < from || s->t > to) continue;
            float a = ang_of(s->t), r = R0 + (R1 - R0) * s->pct / 100.0f;
            int contiguous = p && s->t - prev_t <= 180 && s->t > prev_t;
            if(p && !contiguous){
                if(run_s >= 0){ float a1 = pa + 0.25f; if(a1 < sa0) a1 += 360.0f; arc(&L, RS, 5, sa0, a1, c_amber, LV_OPA_COVER); run_s = -1; }
                if(run_p >= 0){ float a1 = pa + 0.25f; if(a1 < pa0) a1 += 360.0f; arc(&L, RP, 5, pa0, a1, c_play, LV_OPA_COVER); run_p = -1; }
            }
            if(s->fl & FL_SCR) scr++;
            if(s->fl & FL_PLAY) play++;
            if(contiguous){
                float a0 = pa, a1 = a; if(a1 < a0) a1 += 360.0f;          /* across midnight */
                if(a1 - a0 < 5.0f) line(&L, pol(pr, a0), pol(r, a1), 2, (s->fl & FL_CHG) ? c_green : c_white, LV_OPA_COVER);
            }
            /* screen / playing runs -> arcs */
            if((s->fl & FL_SCR) && run_s < 0){ run_s = i; sa0 = a; }
            if(!(s->fl & FL_SCR) && run_s >= 0){ float a1 = a; if(a1 < sa0) a1 += 360.0f; arc(&L, RS, 5, sa0, a1, c_amber, LV_OPA_COVER); run_s = -1; }
            if((s->fl & FL_PLAY) && run_p < 0){ run_p = i; pa0 = a; }
            if(!(s->fl & FL_PLAY) && run_p >= 0){ float a1 = a; if(a1 < pa0) a1 += 360.0f; arc(&L, RP, 5, pa0, a1, c_play, LV_OPA_COVER); run_p = -1; }
            p = s; pa = a; pr = r; prev_t = s->t;
        }
        if(run_s >= 0){ float a1 = pa + 0.25f; if(a1 < sa0) a1 += 360.0f; arc(&L, RS, 5, sa0, a1, c_amber, LV_OPA_COVER); }
        if(run_p >= 0){ float a1 = pa + 0.25f; if(a1 < pa0) a1 += 360.0f; arc(&L, RP, 5, pa0, a1, c_play, LV_OPA_COVER); }
        if(is_live_24h && p){                               /* now: a hairline and a dot on the line */
            line(&L, pol(R0 - 2, pa), pol(R1 + 10, pa), 1, TC(TEXT_MUTED), LV_OPA_COVER);
            lv_draw_rect_dsc_t dd; lv_draw_rect_dsc_init(&dd);
            dd.bg_color = TC(TEXT_PRIMARY); dd.radius = LV_RADIUS_CIRCLE; dd.border_color = TC(CANVAS); dd.border_width = 2;
            lv_point_precise_t c = pol(pr, pa);
            lv_area_t ar = { (int32_t)c.x - 5, (int32_t)c.y - 5, (int32_t)c.x + 5, (int32_t)c.y + 5 };
            lv_draw_rect(&L, &dd, &ar);
        }
    }
    lv_canvas_finish_layer(g_canvas, &L);

    /* the centre */
    char t[48];
    if(is_live_24h){
        snprintf(t, sizeof t, "LAST 24 H");
    } else if(from > 0){
        uint32_t yest = clock_ok ? (usage_local_midnight((uint32_t)now) - 86400u) : 0u;
        if(yest && from == yest){
            snprintf(t, sizeof t, "YESTERDAY");
        } else {
            time_t f = (time_t)from; struct tm lt; localtime_r(&f, &lt);
            strftime(t, sizeof t, "%a %d %b", &lt);
            for(char *c = t; *c; c++) if(*c >= 'a' && *c <= 'z') *c -= 32;
        }
    } else {
        snprintf(t, sizeof t, "LAST 24 H");
    }
    lv_label_set_text(g_title, t);
    char b[64], d1[24], d2[24];
    int ma = charger_last_ma();
    int held = charger_held_reason();
    int is_chg = g_chg || (ma != CHARGER_MA_UNAVAILABLE && ma >= 15);
    if(first < 0){
        if(g_day == 0 && g_batt >= 0){
            snprintf(b, sizeof b, "%d%%", g_batt);
            lv_label_set_text(g_pct, b);
            if(!clock_ok){
                if(ma != CHARGER_MA_UNAVAILABLE) snprintf(b, sizeof b, "Clock unset · %+d mA", ma);
                else snprintf(b, sizeof b, "Set Date & Time");
            } else if(held == CHARGER_HELD_LIMIT){
                if(ma != CHARGER_MA_UNAVAILABLE) snprintf(b, sizeof b, "Limit %d%% (%+d mA)", charger_limit_pct(), ma);
                else snprintf(b, sizeof b, "Limit %d%%", charger_limit_pct());
            } else if(held == CHARGER_HELD_TEMP){
                snprintf(b, sizeof b, "Charging paused (warm)");
            } else if(is_chg){
                if(ma != CHARGER_MA_UNAVAILABLE) snprintf(b, sizeof b, "Charging (%+d mA)", ma);
                else snprintf(b, sizeof b, "Charging");
            } else if(ma != CHARGER_MA_UNAVAILABLE){
                snprintf(b, sizeof b, "%+d mA", ma);
            } else {
                snprintf(b, sizeof b, "Recording started");
            }
            lv_label_set_text(g_sub, b);
        } else {
            lv_label_set_text(g_pct, "-");
            lv_label_set_text(g_sub, "No data for this day");
        }
        lv_obj_add_flag(g_leg_s, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(g_leg_p, LV_OBJ_FLAG_HIDDEN);
    } else {
        const usmp_t *s_last = at(last), *s_first = at(first);
        if(is_live_24h){
            snprintf(b, sizeof b, "%d%%", g_batt >= 0 ? g_batt : s_last->pct); lv_label_set_text(g_pct, b);
            if(held == CHARGER_HELD_LIMIT){
                if(ma != CHARGER_MA_UNAVAILABLE) snprintf(b, sizeof b, "Limit %d%% (%+d mA)", charger_limit_pct(), ma);
                else snprintf(b, sizeof b, "Limit %d%%", charger_limit_pct());
                lv_label_set_text(g_sub, b);
            } else if(held == CHARGER_HELD_TEMP){
                lv_label_set_text(g_sub, "Charging paused (warm)");
            } else if(is_chg){
                if(ma != CHARGER_MA_UNAVAILABLE) snprintf(b, sizeof b, "Charging (%+d mA)", ma);
                else snprintf(b, sizeof b, "Charging");
                lv_label_set_text(g_sub, b);
            } else {                                             /* drain over last 3 h of battery-only samples */
                int j = last; uint32_t lim = s_last->t > 3 * 3600 ? s_last->t - 3 * 3600 : 0;
                while(j > first && !(at(j - 1)->fl & FL_CHG) && at(j - 1)->t >= lim) j--;
                float mins = (s_last->t - at(j)->t) / 60.0f, drop = (float)at(j)->pct - s_last->pct;
                if(mins >= 30 && drop >= 1){
                    float left_h = s_last->pct / (drop / mins) / 60.0f;
                    if(ma != CHARGER_MA_UNAVAILABLE){
                        if(left_h >= 48) snprintf(b, sizeof b, "%+d mA · ~%d d left", ma, (int)(left_h / 24 + 0.5f));
                        else snprintf(b, sizeof b, "%+d mA · ~%d h left", ma, (int)(left_h + 0.5f));
                    } else {
                        if(left_h >= 48) snprintf(b, sizeof b, "about %d days left at this pace", (int)(left_h / 24 + 0.5f));
                        else snprintf(b, sizeof b, "about %d h left at this pace", (int)(left_h + 0.5f));
                    }
                } else {
                    if(ma != CHARGER_MA_UNAVAILABLE) snprintf(b, sizeof b, "%+d mA", ma);
                    else snprintf(b, sizeof b, mins >= 30 ? "Barely draining" : "Estimating...");
                }
                lv_label_set_text(g_sub, b);
            }
        } else if(!clock_ok && g_day == 0 && g_batt >= 0){
            snprintf(b, sizeof b, "%d%%", g_batt); lv_label_set_text(g_pct, b);
            if(held == CHARGER_HELD_LIMIT){
                if(ma != CHARGER_MA_UNAVAILABLE) snprintf(b, sizeof b, "Clock unset · Lim %d%% %+dmA", charger_limit_pct(), ma);
                else snprintf(b, sizeof b, "Clock unset · Limit %d%%", charger_limit_pct());
            } else if(is_chg && ma != CHARGER_MA_UNAVAILABLE){
                snprintf(b, sizeof b, "Clock unset · Chg %+d mA", ma);
            } else if(ma != CHARGER_MA_UNAVAILABLE){
                snprintf(b, sizeof b, "Clock unset · %+d mA", ma);
            } else {
                snprintf(b, sizeof b, "Set Date & Time");
            }
            lv_label_set_text(g_sub, b);
        } else {
            int used = (int)s_first->pct - (int)s_last->pct;
            snprintf(b, sizeof b, "%d%%", s_last->pct); lv_label_set_text(g_pct, b);
            if(used > 0) snprintf(b, sizeof b, "%d%% used that day", used); else snprintf(b, sizeof b, "end of the day");
            lv_label_set_text(g_sub, b);
        }
        fmt_dur(d1, sizeof d1, scr); fmt_dur(d2, sizeof d2, play);
        snprintf(b, sizeof b, "Screen on  %s", d1); lv_label_set_text(lv_obj_get_child(g_leg_s, 1), b);
        snprintf(b, sizeof b, "Playing  %s", d2);   lv_label_set_text(lv_obj_get_child(g_leg_p, 1), b);
        lv_obj_set_style_bg_color(lv_obj_get_child(g_leg_s, 0), TC(STATUS_WARNING), 0);
        lv_obj_set_style_bg_color(lv_obj_get_child(g_leg_p, 0), ui_current_accent(), 0);
        lv_obj_remove_flag(g_leg_s, LV_OBJ_FLAG_HIDDEN); lv_obj_remove_flag(g_leg_p, LV_OBJ_FLAG_HIDDEN);
    }

    int show_prev = (g_day < max_day);
    int show_next = (g_day > 0);

    if(show_prev) lv_obj_remove_flag(g_prev, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(g_prev, LV_OBJ_FLAG_HIDDEN);

    if(show_next) lv_obj_remove_flag(g_next, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(g_next, LV_OBJ_FLAG_HIDDEN);

    if(show_prev && show_next){
        lv_obj_align(g_prev, LV_ALIGN_TOP_MID, -22, 226);
        lv_obj_align(g_next, LV_ALIGN_TOP_MID, 22, 226);
    } else if(show_prev){
        lv_obj_align(g_prev, LV_ALIGN_TOP_MID, 0, 226);
    } else if(show_next){
        lv_obj_align(g_next, LV_ALIGN_TOP_MID, 0, 226);
    }
}

static void prev_cb(lv_event_t *e){
    if(lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    if(g_day + 1 < USAGE_MAX_SAVED_DAYS){ g_day++; draw(); }
}

static void next_cb(lv_event_t *e){
    if(lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    if(g_day > 0){ g_day--; draw(); }
}

static void us_tick_cb(lv_timer_t *t){
    (void)t;
    if(screen_current() == SCR_USAGE && g_day == 0) draw();
}

static lv_obj_t *legend(lv_obj_t *root, theme_color_role_t col_role, int use_accent, int y){
    lv_obj_t *row = lv_obj_create(root);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, 170, 16);
    lv_obj_align(row, LV_ALIGN_TOP_MID, 8, y);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *d = lv_obj_create(row);
    lv_obj_remove_style_all(d); lv_obj_set_size(d, 7, 7);
    lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(d, use_accent ? ui_current_accent() : theme_color(col_role), 0);
    lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
    lv_obj_align(d, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_clear_flag(d, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *l = lv_label_create(row);
    lv_obj_set_style_text_font(l, TF(UI_12), 0);
    lv_obj_set_style_text_color(l, TC(TEXT_SECONDARY), 0);
    lv_obj_align(l, LV_ALIGN_LEFT_MID, 13, 0);
    return row;
}

static lv_obj_t *chev(lv_obj_t *root, const char *sym, lv_event_cb_t cb){
    lv_obj_t *b = lv_button_create(root);
    lv_obj_remove_style_all(b);
    lv_obj_set_size(b, 34, 28);
    lv_obj_set_style_radius(b, 14, 0);
    lv_obj_set_style_bg_color(b, TC(SURFACE), 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(b, TC(SURFACE_RAISED), LV_STATE_PRESSED);
    lv_obj_set_ext_click_area(b, 6);
    lv_obj_clear_flag(b, LV_OBJ_FLAG_SCROLLABLE);
    ui_on(b, cb, LV_EVENT_CLICKED, NULL, "usage.chev", UI_CORE);

    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, sym);
    lv_obj_set_style_text_font(l, TF(UI_14), 0);
    lv_obj_set_style_text_color(l, TC(TEXT_SECONDARY), 0);
    lv_obj_center(l);
    return b;
}

void usage_create(lv_obj_t *root){
    ensure_loaded();
    g_root = root;
    theme_screen_bg(root);
    lv_obj_clear_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    g_buf = malloc(LV_CANVAS_BUF_SIZE(360, 360, 32, LV_DRAW_BUF_STRIDE_ALIGN));
    if(g_buf){
        g_canvas = lv_canvas_create(root);
        lv_canvas_set_buffer(g_canvas, g_buf, 360, 360, LV_COLOR_FORMAT_XRGB8888);
        lv_obj_set_pos(g_canvas, 0, 0);
        lv_obj_clear_flag(g_canvas, LV_OBJ_FLAG_CLICKABLE);
    }
    static const char *const H[4] = { "0", "6", "12", "18" };
    for(int k = 0; k < 4; k += 2){
        g_hours[k] = lv_label_create(root);
        lv_label_set_text(g_hours[k], H[k]);
        lv_obj_set_style_text_font(g_hours[k], TF(UI_12), 0);
        lv_obj_set_style_text_color(g_hours[k], TC(TEXT_MUTED), 0);
        float a = (-90.0f + k * 90.0f) * 3.14159265f / 180.0f;
        lv_obj_align(g_hours[k], LV_ALIGN_CENTER, (int32_t)(84 * cosf(a)), (int32_t)(84 * sinf(a)));
    }
    g_title = lv_label_create(root);
    lv_obj_set_style_text_font(g_title, TF(UI_12), 0);
    lv_obj_set_style_text_color(g_title, TC(TEXT_MUTED), 0);
    lv_obj_align(g_title, LV_ALIGN_TOP_MID, 0, 114);

    g_pct = lv_label_create(root);
    lv_obj_set_style_text_font(g_pct, TF(UI_28), 0);
    lv_obj_set_style_text_color(g_pct, TC(TEXT_PRIMARY), 0);
    lv_obj_align(g_pct, LV_ALIGN_TOP_MID, 0, 130);

    g_sub = lv_label_create(root);
    lv_label_set_long_mode(g_sub, LV_LABEL_LONG_DOT);
    lv_obj_set_width(g_sub, 170);
    lv_obj_set_style_text_align(g_sub, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(g_sub, TF(UI_12), 0);
    lv_obj_set_style_text_color(g_sub, TC(TEXT_SECONDARY), 0);
    lv_obj_align(g_sub, LV_ALIGN_TOP_MID, 0, 166);

    g_leg_s = legend(root, THEME_CLR_STATUS_WARNING, 0, 188);
    g_leg_p = legend(root, THEME_CLR_ACCENT_PRIMARY, 1, 205);

    g_prev = chev(root, LV_SYMBOL_LEFT, prev_cb);
    g_next = chev(root, LV_SYMBOL_RIGHT, next_cb);

    if(!g_tmr){
        g_tmr = lv_timer_create(us_tick_cb, 5000, NULL);
        if(g_tmr && screen_current() != SCR_USAGE) lv_timer_pause(g_tmr);
    }
}

void usage_poll_sync(int lit){
    if(!g_tmr) return;
    if(lit && screen_current() == SCR_USAGE){
        if(lv_timer_get_paused(g_tmr)) lv_timer_resume(g_tmr);
    } else {
        lv_timer_pause(g_tmr);
    }
}

void usage_refresh(void){
    ensure_loaded();
    g_day = 0;
    draw();
}
