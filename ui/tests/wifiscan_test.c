/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Standalone host test for wifiscan.c (wrap-safe scan timing, interim/final reads, retry, cancel). */
#include <stdio.h>
#include <stdint.h>
#include "wifiscan.h"

static int fails = 0;
#define CHECK(c,m) do{ if(!(c)){ printf("  FAIL: %s\n", m); fails++; } }while(0)

int main(void){
    /* 1. Normal flow: start -> interim at FIRST_MS -> event -> final -> finish(ok) -> idle */
    {
        wifiscan_t s = {0};
        uint32_t t0 = 1000u;
        CHECK(!wifiscan_busy(&s), "idle initially");
        wifiscan_start(&s, t0);
        CHECK(wifiscan_busy(&s), "busy after start");
        CHECK(wifiscan_placeholder(&s), "placeholder before first read");
        CHECK(wifiscan_due(&s) == t0 + WIFISCAN_FIRST_MS, "first due = start + FIRST_MS");
        CHECK(wifiscan_tick(&s, t0 + WIFISCAN_FIRST_MS - 1u) == WIFISCAN_NONE, "no read before FIRST_MS");
        CHECK(wifiscan_tick(&s, t0 + WIFISCAN_FIRST_MS) == WIFISCAN_INTERIM, "interim at FIRST_MS");
        CHECK(!wifiscan_placeholder(&s), "no placeholder after interim");
        CHECK(wifiscan_due(&s) == t0 + WIFISCAN_CAP_MS, "wait due = start + CAP_MS");
        CHECK(wifiscan_tick(&s, t0 + WIFISCAN_CAP_MS - 1u) == WIFISCAN_NONE, "waiting before cap");
        wifiscan_event(&s);
        CHECK(wifiscan_due(&s) == t0 + WIFISCAN_FIRST_MS || wifiscan_tick(&s, t0 + WIFISCAN_FIRST_MS + 1u) == WIFISCAN_FINAL,
              "final immediately after event");
        wifiscan_finish(&s, t0 + WIFISCAN_FIRST_MS + 1u, 1);
        CHECK(!wifiscan_busy(&s), "idle after successful final");
    }

    /* 2. Failed final triggers one bounded retry, then stops */
    {
        wifiscan_t s = {0};
        uint32_t t = 0xFFFFFFFFu - 100u;
        wifiscan_start(&s, t);
        wifiscan_event(&s);
        CHECK(wifiscan_tick(&s, t + WIFISCAN_FIRST_MS) == WIFISCAN_FINAL, "wrap-safe final after early event");
        wifiscan_finish(&s, t + WIFISCAN_FIRST_MS, 0);
        CHECK(wifiscan_busy(&s), "retry pending after failed final");
        CHECK(wifiscan_due(&s) == t + WIFISCAN_FIRST_MS + WIFISCAN_RETRY_MS, "retry due wrapped");
        CHECK(wifiscan_tick(&s, t + WIFISCAN_FIRST_MS + WIFISCAN_RETRY_MS - 1u) == WIFISCAN_NONE, "no early retry");
        CHECK(wifiscan_tick(&s, t + WIFISCAN_FIRST_MS + WIFISCAN_RETRY_MS) == WIFISCAN_FINAL, "retry fires final");
        wifiscan_finish(&s, t + WIFISCAN_FIRST_MS + WIFISCAN_RETRY_MS, 0);
        CHECK(!wifiscan_busy(&s), "stops after one retry failure");
    }

    /* 3. Missing event falls back to CAP_MS; cancel clears busy */
    {
        wifiscan_t s = {0};
        wifiscan_start(&s, 5000u);
        CHECK(wifiscan_tick(&s, 5000u + WIFISCAN_FIRST_MS) == WIFISCAN_INTERIM, "interim without event");
        CHECK(wifiscan_tick(&s, 5000u + WIFISCAN_CAP_MS) == WIFISCAN_FINAL, "final at cap without event");
        wifiscan_cancel(&s);
        CHECK(!wifiscan_busy(&s), "cancel clears busy");
    }

    if(fails){ printf("wifiscan_test: %d FAIL\n", fails); return 1; }
    printf("wifiscan_test: PASS\n");
    return 0;
}
