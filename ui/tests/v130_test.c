/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Host test for v1.3.0 cherry-picks: theme_auto_variant_at() and #46 semicolon genre token logic. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

static int fails = 0;
#define CHECK(c,m) do{ if(!(c)){ printf("  FAIL: %s\n", m); fails++; } }while(0)

/* Match ui/theme.h & ui/theme.c:theme_auto_variant_at() */
#define THEME_AUTO_LIGHT_FROM 7
#define THEME_AUTO_LIGHT_UNTIL 19
#define THEME_AUTO_CLOCK_SET (1704067200L - 86400L)
static int theme_auto_variant_at(time_t now, int last){
    if(now < THEME_AUTO_CLOCK_SET) return last ? 1 : 0;
    struct tm lt;
    if(!localtime_r(&now, &lt)) return last ? 1 : 0;
    return lt.tm_hour >= THEME_AUTO_LIGHT_FROM && lt.tm_hour < THEME_AUTO_LIGHT_UNTIL;
}

/* Match ui/musicdb.c #46 semicolon genre token helpers */
#define MDB_STR 160
static int genre_space(unsigned char c){ return c==' ' || c=='\t' || c=='\r' || c=='\n' || c=='\v' || c=='\f'; }
typedef struct { const char *p; } mdb_genre_iter;
static int mdb_genre_next(mdb_genre_iter *it, const char **tok, int *len){
    while(it->p && *it->p){
        const char *s = it->p, *semi = strchr(s, ';');
        const char *e = semi ? semi : s + strlen(s);
        it->p = semi ? semi + 1 : NULL;
        while(s < e && genre_space((unsigned char)*s)) s++;
        while(e > s && genre_space((unsigned char)e[-1])) e--;
        if(e > s){ *tok = s; *len = (int)(e - s); return 1; }
    }
    return 0;
}
static int genre_has(const char *field, const char *key){
    size_t kl = key ? strlen(key) : 0;
    if(!kl || !field) return 0;
    mdb_genre_iter it = { field }; const char *t; int n;
    while(mdb_genre_next(&it, &t, &n)) if((size_t)n == kl && !strncasecmp(t, key, kl)) return 1;
    return 0;
}
static int genre_fit(char out[MDB_STR], const char *raw){
    if(!raw) raw = "";
    while(genre_space((unsigned char)*raw)) raw++;
    const char *end = raw + strlen(raw), *semi = strchr(raw, ';');
    while(end > raw && genre_space((unsigned char)end[-1])) end--;
    size_t n = (size_t)(end - raw);
    int whole = !semi && n < MDB_STR;
    if(n >= MDB_STR && semi){
        n = 0;
        for(const char *p = semi;; p = strchr(p + 1, ';')){
            const char *q = p ? p : end;
            while(q > raw && genre_space((unsigned char)q[-1])) q--;
            if(q - raw >= MDB_STR) break;
            n = (size_t)(q - raw);
            if(!p) break;
        }
    } else if(n >= MDB_STR){
        n = MDB_STR - 1;
        while(n && ((unsigned char)raw[n] & 0xC0) == 0x80) n--;
    }
    memcpy(out, raw, n);
    out[n] = 0;
    return whole;
}

static time_t utc_time(int y, int mo, int d, int h, int mi){
    struct tm t = {0};
    t.tm_year = y - 1900; t.tm_mon = mo - 1; t.tm_mday = d;
    t.tm_hour = h; t.tm_min = mi; t.tm_isdst = 0;
    return mktime(&t);
}

int main(void){
    setenv("TZ", "UTC", 1); tzset();

    /* 1. theme_auto_variant_at() */
    CHECK(theme_auto_variant_at(1000, 0) == 0, "unset clock preserves dark");
    CHECK(theme_auto_variant_at(1000, 1) == 1, "unset clock preserves light");
    CHECK(theme_auto_variant_at(utc_time(2026, 6, 15, 6, 59), 1) == 0, "06:59 is dark");
    CHECK(theme_auto_variant_at(utc_time(2026, 6, 15, 7, 0), 0) == 1, "07:00 is light");
    CHECK(theme_auto_variant_at(utc_time(2026, 6, 15, 18, 59), 0) == 1, "18:59 is light");
    CHECK(theme_auto_variant_at(utc_time(2026, 6, 15, 19, 0), 1) == 0, "19:00 is dark");

    /* 2. #46 semicolon genre parsing */
    CHECK(genre_has("Rock; Pop", "rock"), "case-insensitive first token");
    CHECK(genre_has("Rock; Pop", "Pop"), "trimmed second token");
    CHECK(!genre_has("Rock; Pop", "Jazz"), "absent token");
    CHECK(genre_has("Pop/Funk", "Pop/Funk"), "slash not split");
    CHECK(!genre_has("Pop/Funk", "Pop"), "slash kept whole");
    CHECK(genre_has("Drum & Bass", "drum & bass"), "ampersand not split");
    CHECK(genre_has(" ; ; Indie ; ", "indie"), "empty tokens skipped");
    CHECK(!genre_has("Rock; Pop", ""), "empty key matches nothing");

    char out[MDB_STR];
    CHECK(genre_fit(out, "  Jazz  ") == 1 && !strcmp(out, "Jazz"), "single genre is whole");
    CHECK(genre_fit(out, "Rock; Pop") == 0 && !strcmp(out, "Rock; Pop"), "multi genre is not whole");

    char long_multi[240];
    memset(long_multi, 'A', 120);
    strcpy(long_multi + 120, "; SecondLongToken");
    memset(long_multi + 137, 'B', 70);
    long_multi[207] = 0;
    CHECK(genre_fit(out, long_multi) == 0 && strlen(out) == 120, "long multi truncates on token boundary");

    /* 3. local-RTC to UTC conversion and kernel tz_minuteswest (ui/main.c rtc_load_fast) */
    time_t utc_ref = utc_time(2026, 12, 29, 15, 6);
    struct tm rt;
    memset(&rt, 0, sizeof rt);
    rt.tm_year = 2026 - 1900; rt.tm_mon = 12 - 1; rt.tm_mday = 29;
    rt.tm_hour = 15; rt.tm_min = 6; rt.tm_sec = 0; rt.tm_isdst = -1;

    setenv("TZ", "WIB-7", 1); tzset();
    struct tm wib = rt;
    time_t t_wib = mktime(&wib);
    CHECK(t_wib == utc_ref - 25200, "WIB-7 15:06 local is 08:06 UTC (-25200s vs UTC)");
    CHECK(-(int)(wib.tm_gmtoff / 60) == -420, "WIB-7 tz_minuteswest is -420");

    setenv("TZ", "EST5", 1); tzset();
    struct tm est = rt;
    time_t t_est = mktime(&est);
    CHECK(t_est == utc_ref + 18000, "EST5 15:06 local is 20:06 UTC (+18000s vs UTC)");
    CHECK(-(int)(est.tm_gmtoff / 60) == 300, "EST5 tz_minuteswest is +300");

    setenv("TZ", "UTC", 1); tzset();

    if(fails){ printf("v130_test: %d FAIL\n", fails); return 1; }
    printf("v130_test: PASS\n");
    return 0;
}
