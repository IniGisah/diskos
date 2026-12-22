/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* SGM41513 I2C charger control & CW2217 fuel-gauge current reading over /dev/i2c-2.
 * Register map and scale constants derived from olegantonyan/discfw (GPL-3.0-or-later). */
#ifndef DISKOS_CHARGER_I2C_H
#define DISKOS_CHARGER_I2C_H

#include <limits.h>
#include <stdint.h>

#define CHARGER_MA_UNAVAILABLE INT_MIN

enum {
    CHARGER_HELD_NONE  = 0,
    CHARGER_HELD_LIMIT = 1,
    CHARGER_HELD_TEMP  = 2,
};

typedef struct {
    int limit_pct;     /* 50..100 (100 = disabled) */
    int resume_drop;   /* percentage points below limit to resume (default 5) */
    int temp_max_10c;  /* tenths of deg C (0 = disabled, e.g. 420 = 42.0 C) */
    int reduced_ichg;  /* 0 = 1320 mA (normal), 1 = 600 mA (reduced) */
} charger_cfg_t;

typedef struct {
    int was_powered;
    int too_hot;
    int full_once;
    int held_reason;
} charger_state_t;

typedef struct {
    int charge_protect; /* desired stock 0808 value (0 or 1) */
    int pc_or_phone;    /* desired stock 0818 value (0 or 1) */
    int suppress_aa1f;  /* 1 when pc_or_phone==1 is used while actively slow-charging */
} charger_ipc_plan_t;

/* Pure conversion & policy helpers (host-testable with -DCHARGER_CORE_ONLY). */
int charger_cw2217_raw_to_ma(uint8_t hi, uint8_t lo);
int charger_policy_step(charger_state_t *st, const charger_cfg_t *cfg,
                        int powered, int boosting, int cap, int temp_10c,
                        int chg_now);
void charger_stock_ipc_plan(int powered, int boosting, int want_charge,
                            int reduced_ichg, int cap,
                            charger_ipc_plan_t *out);

#define CHARGER_LIMIT_N 9
#define CHARGER_CUR_N   2
#define CHARGER_TEMP_N  5

int charger_limit_pct_for_idx(int idx);
int charger_temp_10c_for_idx(int idx);

#ifndef CHARGER_CORE_ONLY
void charger_tick(int cap, int temp_10c);
void charger_reload_cfg(void);
int  charger_last_ma(void);
int  charger_is_powered(void);
int  charger_held_reason(void);
int  charger_limit_pct(void);
void charger_set_full_once(int on);
int  charger_full_once(void);
int  charger_suppressing_aa1f(void);
void charger_cleanup(void);
#endif

#endif
