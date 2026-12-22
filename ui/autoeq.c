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
    char norm[32];
    size_t i = 0;
    for(; s[i] && i + 1 < sizeof(norm); i++){
        norm[i] = (s[i] == ',') ? '.' : s[i];
    }
    norm[i] = 0;
    const char *d = norm + (norm[0] == '+' || norm[0] == '-');
    if(!((*d >= '0' && *d <= '9') || (*d == '.' && d[1] >= '0' && d[1] <= '9'))) return 0;
    char *end = NULL;
    double v = strtod(norm[0] == '+' ? norm + 1 : norm, &end);
    if(end == (norm[0] == '+' ? norm + 1 : norm) || !isfinite(v)) return 0;
    *out = v;
    return 1;
}

static int parse_freq_tok(const char *s, double *out){
    if(!s || !*s) return 0;
    char norm[32];
    size_t i = 0;
    for(; s[i] && i + 1 < sizeof(norm); i++){
        norm[i] = (s[i] == ',') ? '.' : s[i];
    }
    norm[i] = 0;
    const char *start = (norm[0] == '+') ? norm + 1 : norm;
    const char *d = (norm[0] == '+' || norm[0] == '-') ? norm + 1 : norm;
    if(!((*d >= '0' && *d <= '9') || (*d == '.' && d[1] >= '0' && d[1] <= '9'))) return 0;
    char *end = NULL;
    double v = strtod(start, &end);
    if(end == start || !isfinite(v)) return 0;
    if(!strncasecmp(end, "kHz", 3) || (!strcasecmp(end, "k"))) v *= 1000.0;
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
        { "PKQ", FLT_PEAK }, { "BELL", FLT_PEAK }, { "PEAKING", FLT_PEAK },
        { "LS", FLT_SHELF }, { "LSC", FLT_SHELF }, { "LSQ", FLT_SHELF }, { "LOWSHELF", FLT_SHELF },
        { "LS_Q", FLT_SHELF }, { "LSC_Q", FLT_SHELF }, { "LSF", FLT_SHELF }, { "LOW_SHELF", FLT_SHELF },
        { "HS", FLT_SHELF }, { "HSC", FLT_SHELF }, { "HSQ", FLT_SHELF }, { "HIGHSHELF", FLT_SHELF },
        { "HS_Q", FLT_SHELF }, { "HSC_Q", FLT_SHELF }, { "HSF", FLT_SHELF }, { "HIGH_SHELF", FLT_SHELF },
    };
    for(size_t i = 0; i < sizeof(types) / sizeof(types[0]); i++){
        if(!strcasecmp(t, types[i].name)) return types[i].kind;
    }
    return FLT_UNSUP;
}

static void apply_filter_kv(const char *key, const char *val,
                            int *have_fc, double *fc, double *gain, double *q,
                            int *last_was_fc){
    double v = 0.0;
    *last_was_fc = 0;
    if(!strcasecmp(key, "Fc")){
        if(parse_freq_tok(val, &v)){ *fc = v; *have_fc = 1; *last_was_fc = 1; }
    } else if(!strcasecmp(key, "Gain")){
        if(parse_double_tok(val, &v)) *gain = v;
    } else if(!strcasecmp(key, "Q")){
        if(parse_double_tok(val, &v) && v > 0.0) *q = v;
    }
}

static int parse_filter_line(char *rest, autoeq_band_t *b, int *kind_out){
    char *hash = strchr(rest, '#');
    if(hash) *hash = 0;

    char *save = NULL, *tok, *key = NULL;
    int idx = 0, have_fc = 0, is_on = 0, kind = FLT_UNSUP, last_was_fc = 0;
    double fc = 0.0, gain = 0.0, q = 0.707;

    for(tok = strtok_r(rest, " \t", &save); tok; tok = strtok_r(NULL, " \t", &save), idx++){
        if(idx == 0){
            if(!strcasecmp(tok, "OFF")) return 0;
            if(!strcasecmp(tok, "ON")){
                is_on = 1;
            } else {
                kind = classify_filter_type(tok);
                if(kind == FLT_UNSUP) return -1;
                is_on = 1;
                idx = 1; /* already parsed filter type */
            }
        } else if(idx == 1){
            kind = classify_filter_type(tok);
            if(kind == FLT_UNSUP) return 0;
        } else if(key){
            apply_filter_kv(key, tok, &have_fc, &fc, &gain, &q, &last_was_fc);
            key = NULL;
        } else {
            if(last_was_fc && !strcasecmp(tok, "kHz")){
                fc *= 1000.0;
                last_was_fc = 0;
                continue;
            }
            last_was_fc = 0;

            char *eq = strchr(tok, '=');
            if(eq && eq > tok){
                *eq = 0;
                if(!strcasecmp(tok, "Fc") || !strcasecmp(tok, "Gain") || !strcasecmp(tok, "Q")){
                    apply_filter_kv(tok, eq + 1, &have_fc, &fc, &gain, &q, &last_was_fc);
                    continue;
                }
                continue;
            }
            size_t tl = strlen(tok);
            if(tl > 1 && tok[tl - 1] == ':') tok[tl - 1] = 0;
            if(!strcasecmp(tok, "Fc") || !strcasecmp(tok, "Gain") || !strcasecmp(tok, "Q")){
                key = tok;
            }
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

typedef struct {
    double freq;
    double gain;
} geq_pt_t;

#define GEQ_MAX_PTS 512

static int parse_graphiceq_points(const char *start, const char *end, geq_pt_t *pts, int cap){
    int n = 0;
    const char *p = start;
    while(p < end && n < cap){
        while(p < end && (*p == ' ' || *p == '\t' || *p == ';')) p++;
        if(p >= end || *p == '#') break;

        const char *seg_end = p;
        while(seg_end < end && *seg_end != ';' && *seg_end != '#') seg_end++;

        size_t slen = (size_t)(seg_end - p);
        if(slen > 0 && slen < 96){
            char seg[96];
            memcpy(seg, p, slen);
            seg[slen] = 0;
            char *save = NULL, *t;
            int have_f = 0, have_g = 0;
            double f = 0.0, g = 0.0;
            for(t = strtok_r(seg, " \t", &save); t; t = strtok_r(NULL, " \t", &save)){
                if(!strcasecmp(t, "Hz") || !strcasecmp(t, "dB")) continue;
                if(!strcasecmp(t, "kHz")){ if(have_f) f *= 1000.0; continue; }
                double v = 0.0;
                if(!have_f){
                    if(parse_freq_tok(t, &v) && v > 0.0){ f = v; have_f = 1; }
                } else if(!have_g){
                    if(parse_double_tok(t, &v)){ g = v; have_g = 1; break; }
                }
            }
            if(have_f && have_g && isfinite(f) && f > 0.0 && isfinite(g)){
                pts[n].freq = f;
                pts[n].gain = g;
                n++;
            }
        }
        if(seg_end < end && *seg_end == '#') break;
        p = seg_end < end ? seg_end + 1 : end;
    }
    /* Insertion sort by ascending frequency */
    for(int i = 1; i < n; i++){
        geq_pt_t cur = pts[i];
        int j = i - 1;
        while(j >= 0 && pts[j].freq > cur.freq){
            pts[j + 1] = pts[j];
            j--;
        }
        pts[j + 1] = cur;
    }
    return n;
}

static double geq_interp_log(const geq_pt_t *pts, int n, double target_f){
    if(target_f <= pts[0].freq) return pts[0].gain;
    if(target_f >= pts[n - 1].freq) return pts[n - 1].gain;
    for(int i = 0; i + 1 < n; i++){
        if(target_f >= pts[i].freq && target_f <= pts[i + 1].freq){
            double lf0 = log(pts[i].freq);
            double lf1 = log(pts[i + 1].freq);
            if(lf1 <= lf0) return pts[i].gain;
            double frac = (log(target_f) - lf0) / (lf1 - lf0);
            return pts[i].gain + frac * (pts[i + 1].gain - pts[i].gain);
        }
    }
    return pts[n - 1].gain;
}

int autoeq_parse(const char *text, int include_shelves, autoeq_preset_t *out){
    if(!text || !out) return -1;
    memset(out, 0, sizeof(*out));

    const char *p = text;
    if((unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF){
        p += 3;
    }

    int have_preamp = 0;
    geq_pt_t geq_pts[GEQ_MAX_PTS];
    int geq_n = 0;
    char line[512];

    while(*p){
        const char *eol = p;
        while(*eol && *eol != '\n' && *eol != '\r') eol++;
        const char *next = eol;
        if(*next == '\r' && next[1] == '\n') next += 2;
        else if(*next == '\r' || *next == '\n') next += 1;

        const char *lp = p;
        while(lp < eol && (*lp == ' ' || *lp == '\t')) lp++;
        p = next;

        if(lp >= eol || *lp == '#') continue;

        if((size_t)(eol - lp) >= 10 && !strncasecmp(lp, "GraphicEQ:", 10)){
            int got = parse_graphiceq_points(lp + 10, eol, geq_pts, GEQ_MAX_PTS);
            if(got > 0) geq_n = got;
            continue;
        }

        size_t len = (size_t)(eol - lp);
        if(len >= sizeof(line)) len = sizeof(line) - 1;
        memcpy(line, lp, len);
        line[len] = 0;

        char *s = trim_ws(line);
        if(!s[0] || s[0] == '#') continue;

        if(!strncasecmp(s, "Preamp:", 7)){
            char *hash = strchr(s + 7, '#');
            if(hash) *hash = 0;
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

    if(out->count == 0 && out->shelf_count == 0 && geq_n > 0){
        double max_gain = geq_pts[0].gain;
        for(int i = 1; i < geq_n; i++){
            if(geq_pts[i].gain > max_gain) max_gain = geq_pts[i].gain;
        }
        if(!have_preamp && max_gain > 0.0){
            out->preamp_db = clamp_d(-max_gain, -12.0, 0.0);
            have_preamp = 1;
        }
        for(int i = 0; i < AUTOEQ_MAX_BANDS; i++){
            double g = geq_interp_log(geq_pts, geq_n, (double)STD_FREQS[i]);
            out->bands[i].freq_hz = STD_FREQS[i];
            out->bands[i].gain_db = clamp_d(g, -12.0, 12.0);
            out->bands[i].q = 1.41;
            out->bands[i].is_shelf = 0;
        }
        out->count = AUTOEQ_MAX_BANDS;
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
        " ParametricEQ", " FixedBandEQ", " GraphicEQ", "_ParametricEQ", "_FixedBandEQ", "_GraphicEQ"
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
