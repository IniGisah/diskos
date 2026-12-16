/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* AutoEQ EqualizerAPO .txt parser, mq_player PEQ formatters, and atomic per-device EQ store.
 * AutoEQ parsing conventions adapted from olegantonyan/discfw (GPL-3.0-or-later). */
#include "autoeq.h"
#include <ctype.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#ifndef AUTOEQ_MAP_PATH
#define AUTOEQ_MAP_PATH "/usr/data/diskos_bt_eq.conf"
#endif

#define MAP_MAX_ENTRIES 64

static const int STD_FREQS[AUTOEQ_MAX_BANDS] = {
    32, 64, 125, 250, 500, 1000, 2000, 4000, 8000, 16000
};

static double clamp_d(double v, double lo, double hi){
    return v < lo ? lo : (v > hi ? hi : v);
}

static int parse_double_tok(const char *s, double *out){
    if(!s || !*s) return 0;
    const char *d = s + (*s == '+' || *s == '-');
    if(!((*d >= '0' && *d <= '9') || (*d == '.' && d[1] >= '0' && d[1] <= '9'))) return 0;
    char *end = NULL;
    double v = strtod(*s == '+' ? s + 1 : s, &end);
    if(end == s || !isfinite(v)) return 0;
    *out = v;
    return 1;
}

static char *trim_ws(char *s){
    while(*s == ' ' || *s == '\t') s++;
    size_t n = strlen(s);
    while(n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r')) s[--n] = 0;
    return s;
}

enum { FLT_UNSUP = 0, FLT_PEAK = 1, FLT_SHELF = 2 };

static int classify_filter_type(const char *t){
    static const struct { const char *name; int kind; } types[] = {
        { "PK", FLT_PEAK }, { "PEQ", FLT_PEAK }, { "MODAL", FLT_PEAK },
        { "LS", FLT_SHELF }, { "LSC", FLT_SHELF }, { "LSQ", FLT_SHELF }, { "LOWSHELF", FLT_SHELF },
        { "HS", FLT_SHELF }, { "HSC", FLT_SHELF }, { "HSQ", FLT_SHELF }, { "HIGHSHELF", FLT_SHELF },
    };
    for(size_t i = 0; i < sizeof(types) / sizeof(types[0]); i++){
        if(!strcasecmp(t, types[i].name)) return types[i].kind;
    }
    return FLT_UNSUP;
}

static int parse_filter_line(char *rest, autoeq_band_t *b, int *kind_out){
    char *save = NULL, *tok, *key = NULL;
    int idx = 0, have_fc = 0, is_on = 0, kind = FLT_UNSUP;
    double fc = 0.0, gain = 0.0, q = 0.707, v = 0.0;

    for(tok = strtok_r(rest, " \t", &save); tok; tok = strtok_r(NULL, " \t", &save), idx++){
        if(idx == 0){
            if(!strcasecmp(tok, "OFF")) return 0;
            if(strcasecmp(tok, "ON") != 0) return -1;
            is_on = 1;
        } else if(idx == 1){
            kind = classify_filter_type(tok);
            if(kind == FLT_UNSUP) return 0;
        } else if(key){
            if(parse_double_tok(tok, &v)){
                if(!strcasecmp(key, "Fc")){ fc = v; have_fc = 1; }
                else if(!strcasecmp(key, "Gain")){ gain = v; }
                else if(!strcasecmp(key, "Q")){ if(v > 0.0) q = v; }
            }
            key = NULL;
        } else if(!strcasecmp(tok, "Fc") || !strcasecmp(tok, "Gain") || !strcasecmp(tok, "Q")){
            key = tok;
        }
    }
    if(!is_on || !have_fc || fc <= 0.0) return -1;

    b->freq_hz = (int)llround(clamp_d(fc, 20.0, 20000.0));
    b->gain_db = clamp_d(gain, -12.0, 12.0);
    b->q       = clamp_d(q, 0.1, 20.0);
    b->is_shelf = (kind == FLT_SHELF) ? 1 : 0;
    *kind_out = kind;
    return 1;
}

int autoeq_parse(const char *text, int include_shelves, autoeq_preset_t *out){
    if(!text || !out) return -1;
    memset(out, 0, sizeof(*out));

    int have_preamp = 0;
    const char *p = text;
    char line[512];

    while(*p){
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        if(len >= sizeof(line)) len = sizeof(line) - 1;
        memcpy(line, p, len);
        line[len] = 0;
        p = nl ? nl + 1 : p + len;

        char *s = trim_ws(line);
        if(!s[0] || s[0] == '#') continue;

        if(!strncasecmp(s, "Preamp:", 7)){
            double v = 0.0;
            char *val = trim_ws(s + 7);
            char *save = NULL, *tok = strtok_r(val, " \t", &save);
            if(tok && parse_double_tok(tok, &v)){
                out->preamp_db = clamp_d(v, -12.0, 12.0);
                have_preamp = 1;
            }
            continue;
        }

        if(!strncasecmp(s, "Filter", 6)){
            char *colon = strchr(s + 6, ':');
            if(!colon) continue;
            int valid_hdr = 1;
            for(const char *q = s + 6; q < colon; q++){
                if(!(*q >= '0' && *q <= '9') && *q != ' ' && *q != '\t'){ valid_hdr = 0; break; }
            }
            if(!valid_hdr) continue;

            autoeq_band_t b;
            int kind = FLT_UNSUP;
            if(parse_filter_line(colon + 1, &b, &kind) == 1){
                if(kind == FLT_SHELF){
                    out->shelf_count++;
                    if(!include_shelves) continue;
                }
                if(out->count < AUTOEQ_MAX_BANDS){
                    out->bands[out->count++] = b;
                } else {
                    out->truncated_count++;
                }
            }
        }
    }

    if(out->count == 0 && out->shelf_count == 0 && (!have_preamp || fabs(out->preamp_db) < 0.05)){
        return -1;
    }
    return 0;
}

static void band_values(int pos, const autoeq_preset_t *p, int *freq, double *gain, double *q){
    if(p && pos >= 0 && pos < p->count){
        *freq = p->bands[pos].freq_hz;
        *gain = clamp_d(p->bands[pos].gain_db, -12.0, 12.0);
        *q    = clamp_d(p->bands[pos].q, 0.1, 20.0);
    } else {
        *freq = STD_FREQS[(pos >= 0 && pos < AUTOEQ_MAX_BANDS) ? pos : 0];
        *gain = 0.0;
        *q    = 0.70;
    }
}

int autoeq_format_peq_json(const autoeq_preset_t *p, char *buf, size_t cap){
    if(!buf || cap < 64) return -1;
    size_t n = 0;
    int w = snprintf(buf, cap, "[");
    if(w < 0 || (size_t)w >= cap) return -1;
    n = (size_t)w;

    for(int i = 0; i < AUTOEQ_MAX_BANDS; i++){
        int freq;
        double gain, q;
        band_values(i, p, &freq, &gain, &q);
        w = snprintf(buf + n, cap - n,
            "%s{\"filterType\":0,\"frequency\":%d,\"position\":%d,\"gain\":\"%.1f\",\"qValue\":\"%.2f\"}",
            i ? "," : "", freq, i, gain, q);
        if(w < 0 || n + (size_t)w >= cap) return -1;
        n += (size_t)w;
    }
    w = snprintf(buf + n, cap - n, "]");
    if(w < 0 || n + (size_t)w >= cap) return -1;
    return 0;
}

int autoeq_format_band_frame(int pos, const autoeq_band_t *b, char *buf, size_t cap){
    if(!buf || cap < 32 || pos < 0 || pos >= AUTOEQ_MAX_BANDS) return -1;
    int freq = b ? (int)clamp_d((double)b->freq_hz, 20.0, 20000.0) : STD_FREQS[pos];
    double gain = b ? clamp_d(b->gain_db, -12.0, 12.0) : 0.0;
    double q = b ? clamp_d(b->q, 0.1, 20.0) : 0.70;

    char json[160];
    int jn = snprintf(json, sizeof(json),
        "[{\"filterType\":0,\"frequency\":%d,\"position\":%d,\"gain\":\"%.1f\",\"qValue\":\"%.2f\"}]",
        freq, pos, gain, q);
    if(jn < 0 || (size_t)jn >= sizeof(json)) return -1;

    int fw = snprintf(buf, cap, "0678%04X0001%s", (unsigned)(jn + 12), json);
    return (fw < 0 || (size_t)fw >= cap) ? -1 : 0;
}

int autoeq_format_master_frame(double preamp_db, char *buf, size_t cap){
    if(!buf || cap < 13) return -1;
    int tenths = (int)llround(clamp_d(preamp_db, -12.0, 12.0) * 10.0);
    int fw = snprintf(buf, cap, "0630000C%04X", (unsigned)tenths & 0xffffu);
    return (fw < 0 || (size_t)fw >= cap) ? -1 : 0;
}

int autoeq_norm_mac(const char *mac, char out[13]){
    if(!mac || !out) return -1;
    int n = 0;
    for(const char *p = mac; *p; p++){
        if(*p == ':' || *p == '-') continue;
        char c = (char)toupper((unsigned char)*p);
        if(!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F'))) return -1;
        if(n >= 12) return -1;
        out[n++] = c;
    }
    if(n != 12) return -1;
    out[12] = 0;
    return 0;
}

static int normalize_store_key(const char *key, char out[24]){
    if(!key || !*key) return -1;
    if(!strcasecmp(key, "WIRED")){
        snprintf(out, 24, "WIRED");
        return 0;
    }
    if(!strcasecmp(key, "WIRED_35")){
        snprintf(out, 24, "WIRED_35");
        return 0;
    }
    if(!strcasecmp(key, "WIRED_44")){
        snprintf(out, 24, "WIRED_44");
        return 0;
    }
    char mac[13];
    if(autoeq_norm_mac(key, mac) == 0){
        snprintf(out, 24, "BT_%s", mac);
        return 0;
    }
    return -1;
}

typedef struct {
    char k[24];
    char v[AUTOEQ_NAME_MAX];
} map_entry_t;

static int map_load(map_entry_t *entries, int cap){
    FILE *f = fopen(AUTOEQ_MAP_PATH, "r");
    if(!f) return 0;
    int n = 0;
    char line[128];
    while(n < cap && fgets(line, sizeof(line), f)){
        line[strcspn(line, "\r\n")] = 0;
        char *eq = strchr(line, '=');
        if(!eq || eq == line) continue;
        *eq = 0;
        if(strlen(line) >= sizeof(entries[n].k)) continue;
        memcpy(entries[n].k, line, strlen(line) + 1);
        snprintf(entries[n].v, sizeof(entries[n].v), "%s", eq + 1);
        n++;
    }
    fclose(f);
    return n;
}

static int map_save(const map_entry_t *entries, int n){
    char tmp[256];
    snprintf(tmp, sizeof(tmp), "%s.tmp", AUTOEQ_MAP_PATH);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if(fd < 0) return -1;
    FILE *f = fdopen(fd, "w");
    if(!f){ close(fd); unlink(tmp); return -1; }
    int ok = 1;
    for(int i = 0; i < n; i++){
        if(fprintf(f, "%s=%s\n", entries[i].k, entries[i].v) < 0){ ok = 0; break; }
    }
    if(fflush(f) != 0) ok = 0;
    if(fsync(fileno(f)) != 0) ok = 0;
    if(fclose(f) != 0) ok = 0;
    if(!ok || rename(tmp, AUTOEQ_MAP_PATH) != 0){ unlink(tmp); return -1; }
    return 0;
}

static int map_find(const map_entry_t *entries, int n, const char *k){
    for(int i = 0; i < n; i++){
        if(!strcmp(entries[i].k, k)) return i;
    }
    return -1;
}

static int map_put_str(const char *k, const char *v){
    map_entry_t entries[MAP_MAX_ENTRIES];
    int n = map_load(entries, MAP_MAX_ENTRIES);
    int idx = map_find(entries, n, k);
    if(!v || !*v){
        if(idx < 0) return 0;
        for(int i = idx; i + 1 < n; i++) entries[i] = entries[i + 1];
        return map_save(entries, n - 1);
    }
    if(idx >= 0){
        snprintf(entries[idx].v, sizeof(entries[idx].v), "%s", v);
    } else {
        if(n >= MAP_MAX_ENTRIES){
            /* Evict oldest entry if full. */
            for(int i = 0; i + 1 < n; i++) entries[i] = entries[i + 1];
            n--;
        }
        snprintf(entries[n].k, sizeof(entries[n].k), "%s", k);
        snprintf(entries[n].v, sizeof(entries[n].v), "%s", v);
        n++;
    }
    return map_save(entries, n);
}

int autoeq_map_get(const char *key){
    char sk[24];
    if(normalize_store_key(key, sk) != 0) return -1;
    map_entry_t entries[MAP_MAX_ENTRIES];
    int n = map_load(entries, MAP_MAX_ENTRIES);
    int idx = map_find(entries, n, sk);
    if(idx < 0) return -1;
    char *end = NULL;
    long v = strtol(entries[idx].v, &end, 10);
    if(end == entries[idx].v || *end != 0 || v < 0 || v > 20) return -1;
    return (int)v;
}

int autoeq_map_set(const char *key, int preset){
    char sk[24];
    if(normalize_store_key(key, sk) != 0 || preset < 0 || preset > 20) return -1;
    char val[16];
    snprintf(val, sizeof(val), "%d", preset);
    return map_put_str(sk, val);
}

int autoeq_slot_name_get(int slot_11_20, char *out, size_t cap){
    if(!out || cap == 0) return -1;
    out[0] = 0;
    if(slot_11_20 < 11 || slot_11_20 > 20) return -1;
    char sk[24];
    snprintf(sk, sizeof(sk), "SLOT%d", slot_11_20 - 10);
    map_entry_t entries[MAP_MAX_ENTRIES];
    int n = map_load(entries, MAP_MAX_ENTRIES);
    int idx = map_find(entries, n, sk);
    if(idx < 0 || !entries[idx].v[0]) return -1;
    snprintf(out, cap, "%s", entries[idx].v);
    return 0;
}

int autoeq_slot_name_set(int slot_11_20, const char *name){
    if(slot_11_20 < 11 || slot_11_20 > 20) return -1;
    char sk[24];
    snprintf(sk, sizeof(sk), "SLOT%d", slot_11_20 - 10);
    if(!name || !*name) return map_put_str(sk, NULL);
    char clean[AUTOEQ_NAME_MAX];
    size_t j = 0;
    for(const char *p = name; *p && j + 1 < sizeof(clean); p++){
        char c = (*p == '\n' || *p == '\r' || *p == '=') ? ' ' : *p;
        clean[j++] = c;
    }
    clean[j] = 0;
    return map_put_str(sk, clean);
}

void autoeq_display_name_from_filename(const char *filename, char *out, size_t cap){
    if(!out || cap == 0) return;
    out[0] = 0;
    if(!filename || !*filename) return;
    const char *base = strrchr(filename, '/');
    base = base ? base + 1 : filename;
    snprintf(out, cap, "%s", base);
    size_t n = strlen(out);
    if(n > 4 && !strcasecmp(out + n - 4, ".txt")){ n -= 4; out[n] = 0; }
    static const char *const SUFFIXES[] = {
        " ParametricEQ", " FixedBandEQ", " GraphicEQ", "_ParametricEQ", "_FixedBandEQ"
    };
    for(size_t i = 0; i < sizeof(SUFFIXES) / sizeof(SUFFIXES[0]); i++){
        size_t sl = strlen(SUFFIXES[i]);
        if(n > sl && !strcasecmp(out + n - sl, SUFFIXES[i])){
            n -= sl;
            out[n] = 0;
            break;
        }
    }
}
