/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
#include "usage_logic.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static uint32_t make_local_ts(int year, int mon, int day, int hour, int min){
    struct tm tm = { 0 };
    tm.tm_year = year - 1900;
    tm.tm_mon  = mon - 1;
    tm.tm_mday = day;
    tm.tm_hour = hour;
    tm.tm_min  = min;
    tm.tm_isdst = -1;
    return (uint32_t)mktime(&tm);
}

static void test_unset_clock_shows_saved_days(void){
    usmp_t ring[16] = { 0 };
    int n = 0;
    /* Non-consecutive days from Oct 2026 */
    ring[n++] = (usmp_t){ make_local_ts(2026, 10, 22, 14,  0), 80, 0, 0 };
    ring[n++] = (usmp_t){ make_local_ts(2026, 10, 23,  9, 30), 65, 2, 0 };
    ring[n++] = (usmp_t){ make_local_ts(2026, 10, 25, 18, 15), 50, 0, 0 };
    ring[n++] = (usmp_t){ make_local_ts(2026, 10, 26,  8, 40), 35, 0, 0 };
    ring[n++] = (usmp_t){ make_local_ts(2026, 10, 26,  8, 41), 35, 0, 0 };

    time_t unset_now = (time_t)make_local_ts(2020, 3, 22, 6, 12);
    uint32_t from = 0, to = 0;
    int max_day = -1, clock_ok = -1, live_24h = -1;

    usage_resolve_window(unset_now, ring, 0, n, 16, 0, &from, &to, &max_day, &clock_ok, &live_24h);
    assert(clock_ok == 0);
    assert(live_24h == 0);
    assert(max_day == 3);
    assert(from == make_local_ts(2026, 10, 26, 0, 0));
    assert(to == from + 86400u - 60u);

    usage_resolve_window(unset_now, ring, 0, n, 16, 1, &from, &to, &max_day, &clock_ok, &live_24h);
    assert(from == make_local_ts(2026, 10, 25, 0, 0));

    usage_resolve_window(unset_now, ring, 0, n, 16, 2, &from, &to, &max_day, &clock_ok, &live_24h);
    assert(from == make_local_ts(2026, 10, 23, 0, 0));

    usage_resolve_window(unset_now, ring, 0, n, 16, 3, &from, &to, &max_day, &clock_ok, &live_24h);
    assert(from == make_local_ts(2026, 10, 22, 0, 0));
}

static void test_unset_clock_empty_history(void){
    usmp_t ring[4] = { 0 };
    time_t unset_now = (time_t)make_local_ts(2020, 3, 22, 6, 12);
    uint32_t from = 1, to = 1;
    int max_day = -1, clock_ok = -1, live_24h = -1;

    usage_resolve_window(unset_now, ring, 0, 0, 4, 0, &from, &to, &max_day, &clock_ok, &live_24h);
    assert(clock_ok == 0);
    assert(live_24h == 0);
    assert(max_day == 0);
    assert(from == 0 && to == 0);
}

static void test_valid_clock_with_old_and_today_samples(void){
    usmp_t ring[16] = { 0 };
    int n = 0;
    ring[n++] = (usmp_t){ make_local_ts(2026, 10, 25, 12, 0), 70, 0, 0 };
    ring[n++] = (usmp_t){ make_local_ts(2026, 10, 26,  8, 0), 35, 0, 0 };
    ring[n++] = (usmp_t){ make_local_ts(2026, 12, 16,  9, 30), 99, 1, 0 };

    time_t now = (time_t)make_local_ts(2026, 12, 16, 9, 45);
    uint32_t from = 0, to = 0;
    int max_day = -1, clock_ok = -1, live_24h = -1;

    usage_resolve_window(now, ring, 0, n, 16, 0, &from, &to, &max_day, &clock_ok, &live_24h);
    assert(clock_ok == 1);
    assert(live_24h == 1);
    assert(max_day == 2);
    assert(to == (uint32_t)now);
    assert(from == to - 86400u + 60u);

    usage_resolve_window(now, ring, 0, n, 16, 1, &from, &to, &max_day, &clock_ok, &live_24h);
    assert(live_24h == 0);
    assert(from == make_local_ts(2026, 10, 26, 0, 0));

    usage_resolve_window(now, ring, 0, n, 16, 2, &from, &to, &max_day, &clock_ok, &live_24h);
    assert(from == make_local_ts(2026, 10, 25, 0, 0));
}

static void test_wrapped_ring_dedup(void){
    usmp_t ring[4];
    /* Logical order: idx 2 (Oct 10), idx 3 (Oct 11), idx 0 (Oct 11), idx 1 (Oct 12) */
    ring[2] = (usmp_t){ make_local_ts(2026, 10, 10, 10, 0), 90, 0, 0 };
    ring[3] = (usmp_t){ make_local_ts(2026, 10, 11, 10, 0), 80, 0, 0 };
    ring[0] = (usmp_t){ make_local_ts(2026, 10, 11, 15, 0), 75, 0, 0 };
    ring[1] = (usmp_t){ make_local_ts(2026, 10, 12, 10, 0), 60, 0, 0 };

    uint32_t mids[4];
    int cnt = usage_collect_days(ring, 2, 4, 4, 0u, mids, 4);
    assert(cnt == 3);
    assert(mids[0] == make_local_ts(2026, 10, 12, 0, 0));
    assert(mids[1] == make_local_ts(2026, 10, 11, 0, 0));
    assert(mids[2] == make_local_ts(2026, 10, 10, 0, 0));
}

int main(void){
    setenv("TZ", "UTC0", 1);
    tzset();
    test_unset_clock_shows_saved_days();
    test_unset_clock_empty_history();
    test_valid_clock_with_old_and_today_samples();
    test_wrapped_ring_dedup();
    puts("usage_test: all assertions passed");
    return 0;
}
