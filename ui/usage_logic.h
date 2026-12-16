/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Pure calendar-day collection and window resolution for the Battery & usage screen. */
#ifndef DISKOS_USAGE_LOGIC_H
#define DISKOS_USAGE_LOGIC_H

#include <stdint.h>
#include <time.h>

#define USAGE_VALID_EPOCH    1600000000u
#define USAGE_MAX_SAVED_DAYS 32

typedef struct { uint32_t t; uint8_t pct, fl; uint16_t pad; } usmp_t;

static inline uint32_t usage_local_midnight(uint32_t t){
    time_t tt = (time_t)t;
    struct tm lt;
    localtime_r(&tt, &lt);
    lt.tm_hour = 0;
    lt.tm_min = 0;
    lt.tm_sec = 0;
    lt.tm_isdst = -1;
    time_t m = mktime(&lt);
    return m == (time_t)-1 ? 0u : (uint32_t)m;
}

static inline int usage_collect_days(const usmp_t *ring, int head, int n, int cap,
                                     uint32_t exclude_mid, uint32_t *out_mids, int max_days){
    if(!ring || n <= 0 || cap <= 0 || !out_mids || max_days <= 0) return 0;
    int cnt = 0;
    for(int i = n - 1; i >= 0 && cnt < max_days; i--){
        const usmp_t *s = &ring[(head + i) % cap];
        if(s->t < USAGE_VALID_EPOCH) continue;
        uint32_t mid = usage_local_midnight(s->t);
        if(!mid || (exclude_mid && mid == exclude_mid)) continue;
        int dup = 0;
        for(int k = 0; k < cnt; k++){
            if(out_mids[k] == mid){ dup = 1; break; }
        }
        if(!dup) out_mids[cnt++] = mid;
    }
    return cnt;
}

static inline void usage_resolve_window(time_t now, const usmp_t *ring, int head, int n, int cap,
                                        int day_idx, uint32_t *out_from, uint32_t *out_to,
                                        int *out_max_day, int *out_clock_ok, int *out_is_live_24h){
    int clock_ok = (now >= (time_t)USAGE_VALID_EPOCH) ? 1 : 0;
    if(out_clock_ok) *out_clock_ok = clock_ok;
    uint32_t mids[USAGE_MAX_SAVED_DAYS];

    if(clock_ok){
        uint32_t today_mid = usage_local_midnight((uint32_t)now);
        int n_days = usage_collect_days(ring, head, n, cap, today_mid, mids, USAGE_MAX_SAVED_DAYS);
        if(out_max_day) *out_max_day = n_days;
        if(day_idx < 0) day_idx = 0;
        if(day_idx > n_days) day_idx = n_days;
        if(day_idx == 0){
            if(out_is_live_24h) *out_is_live_24h = 1;
            uint32_t to = (uint32_t)now;
            if(out_to) *out_to = to;
            if(out_from) *out_from = (to >= 86400u - 60u) ? (to - 86400u + 60u) : 0u;
        } else {
            if(out_is_live_24h) *out_is_live_24h = 0;
            uint32_t from = mids[day_idx - 1];
            if(out_from) *out_from = from;
            if(out_to) *out_to = from + 86400u - 60u;
        }
        return;
    }

    if(out_is_live_24h) *out_is_live_24h = 0;
    int n_days = usage_collect_days(ring, head, n, cap, 0u, mids, USAGE_MAX_SAVED_DAYS);
    if(n_days > 0){
        int max_d = n_days - 1;
        if(out_max_day) *out_max_day = max_d;
        if(day_idx < 0) day_idx = 0;
        if(day_idx > max_d) day_idx = max_d;
        uint32_t from = mids[day_idx];
        if(out_from) *out_from = from;
        if(out_to) *out_to = from + 86400u - 60u;
    } else {
        if(out_max_day) *out_max_day = 0;
        if(out_from) *out_from = 0u;
        if(out_to) *out_to = 0u;
    }
}

#endif
