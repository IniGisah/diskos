/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
#include "charger_i2c.h"
#include <assert.h>
#include <stdio.h>

static void test_cw2217_conversion(void){
    /* +765 counts -> ~598 mA (600 mA charge) */
    assert(charger_cw2217_raw_to_ma(0x02, 0xfd) == 598);
    /* -140 counts -> -109 mA (discharge) */
    uint16_t neg = (uint16_t)((int16_t)-140);
    assert(charger_cw2217_raw_to_ma((uint8_t)(neg >> 8), (uint8_t)(neg & 0xff)) == -109);
    assert(charger_cw2217_raw_to_ma(0, 0) == 0);
}

static void test_limit_and_hysteresis(void){
    charger_cfg_t cfg = { .limit_pct = 80, .resume_drop = 5, .temp_max_10c = 0, .reduced_ichg = 0 };
    charger_state_t st = { 0 };

    /* Plugged in below limit: charge enabled */
    assert(charger_policy_step(&st, &cfg, 1, 0, 78, 300, 1) == 1);
    assert(st.held_reason == CHARGER_HELD_NONE);

    /* Reaches 80%: stop charging */
    assert(charger_policy_step(&st, &cfg, 1, 0, 80, 300, 1) == 0);
    assert(st.held_reason == CHARGER_HELD_LIMIT);

    /* Drops slightly to 77%: stay held until 75% (80 - 5) */
    assert(charger_policy_step(&st, &cfg, 1, 0, 77, 300, 0) == 0);
    assert(st.held_reason == CHARGER_HELD_LIMIT);

    /* Drops to 75%: resume charging */
    assert(charger_policy_step(&st, &cfg, 1, 0, 75, 300, 0) == 1);
    assert(st.held_reason == CHARGER_HELD_NONE);

    /* Plugged in already at 80%: stay held */
    charger_state_t st2 = { 0 };
    assert(charger_policy_step(&st2, &cfg, 1, 0, 80, 300, 0) == 0);
    assert(st2.held_reason == CHARGER_HELD_LIMIT);
}

static void test_full_once_and_unplug_reset(void){
    charger_cfg_t cfg = { .limit_pct = 80, .resume_drop = 5, .temp_max_10c = 0, .reduced_ichg = 0 };
    charger_state_t st = { 0 };

    assert(charger_policy_step(&st, &cfg, 1, 0, 85, 300, 1) == 0);
    st.full_once = 1;
    assert(charger_policy_step(&st, &cfg, 1, 0, 95, 300, 0) == 1);
    assert(st.held_reason == CHARGER_HELD_NONE);

    /* Unplug resets full_once and re-enables CHG_CONFIG for safety */
    assert(charger_policy_step(&st, &cfg, 0, 0, 95, 300, 0) == 1);
    assert(st.full_once == 0);

    /* Re-plug at 85%: limit is active again */
    assert(charger_policy_step(&st, &cfg, 1, 0, 85, 300, 1) == 0);
    assert(st.held_reason == CHARGER_HELD_LIMIT);
}

static void test_temp_cutoff_hysteresis(void){
    charger_cfg_t cfg = { .limit_pct = 100, .resume_drop = 5, .temp_max_10c = 420, .reduced_ichg = 0 };
    charger_state_t st = { 0 };

    assert(charger_policy_step(&st, &cfg, 1, 0, 50, 419, 1) == 1);
    assert(charger_policy_step(&st, &cfg, 1, 0, 50, 420, 1) == 0);
    assert(st.held_reason == CHARGER_HELD_TEMP);

    /* Must cool 3.0 C (to <= 39.0 C) before resuming */
    assert(charger_policy_step(&st, &cfg, 1, 0, 50, 395, 0) == 0);
    assert(charger_policy_step(&st, &cfg, 1, 0, 50, 390, 0) == 1);
    assert(st.held_reason == CHARGER_HELD_NONE);
}

static void test_otg_boost_preserves_state(void){
    charger_cfg_t cfg = { .limit_pct = 80, .resume_drop = 5, .temp_max_10c = 400, .reduced_ichg = 1 };
    charger_state_t st = { 0 };
    assert(charger_policy_step(&st, &cfg, 0, 1, 90, 450, 0) == 0);
    assert(charger_policy_step(&st, &cfg, 0, 1, 90, 450, 1) == 1);
    assert(st.held_reason == CHARGER_HELD_NONE);
}

static void test_stock_ipc_plan(void){
    charger_ipc_plan_t p;

    /* Unplugged */
    charger_stock_ipc_plan(0, 0, 1, 0, 50, &p);
    assert(p.charge_protect == 0 && p.pc_or_phone == 0 && p.suppress_aa1f == 0);
    charger_stock_ipc_plan(0, 0, 0, 1, 90, &p);
    assert(p.charge_protect == 0 && p.pc_or_phone == 0 && p.suppress_aa1f == 0);

    /* OTG boost */
    charger_stock_ipc_plan(0, 1, 0, 1, 50, &p);
    assert(p.charge_protect == 0 && p.pc_or_phone == 0 && p.suppress_aa1f == 0);
    charger_stock_ipc_plan(1, 1, 1, 1, 50, &p);
    assert(p.charge_protect == 0 && p.pc_or_phone == 0 && p.suppress_aa1f == 0);

    /* Paused by limit or temp (normal and reduced ichg) */
    charger_stock_ipc_plan(1, 0, 0, 0, 80, &p);
    assert(p.charge_protect == 0 && p.pc_or_phone == 1 && p.suppress_aa1f == 0);
    charger_stock_ipc_plan(1, 0, 0, 1, 50, &p);
    assert(p.charge_protect == 0 && p.pc_or_phone == 1 && p.suppress_aa1f == 0);

    /* Charging normal (1.3 A) */
    charger_stock_ipc_plan(1, 0, 1, 0, 50, &p);
    assert(p.charge_protect == 0 && p.pc_or_phone == 0 && p.suppress_aa1f == 0);
    charger_stock_ipc_plan(1, 0, 1, 0, 90, &p);
    assert(p.charge_protect == 0 && p.pc_or_phone == 0 && p.suppress_aa1f == 0);

    /* Charging slow (0.6 A): hold stock off below 79%, release at >= 79% for CV taper */
    charger_stock_ipc_plan(1, 0, 1, 1, 50, &p);
    assert(p.charge_protect == 1 && p.pc_or_phone == 1 && p.suppress_aa1f == 1);
    charger_stock_ipc_plan(1, 0, 1, 1, 78, &p);
    assert(p.charge_protect == 1 && p.pc_or_phone == 1 && p.suppress_aa1f == 1);
    charger_stock_ipc_plan(1, 0, 1, 1, 79, &p);
    assert(p.charge_protect == 0 && p.pc_or_phone == 0 && p.suppress_aa1f == 0);
    charger_stock_ipc_plan(1, 0, 1, 1, 85, &p);
    assert(p.charge_protect == 0 && p.pc_or_phone == 0 && p.suppress_aa1f == 0);
    charger_stock_ipc_plan(1, 0, 1, 1, -1, &p);
    assert(p.charge_protect == 0 && p.pc_or_phone == 0 && p.suppress_aa1f == 0);
}

int main(void){
    test_cw2217_conversion();
    test_limit_and_hysteresis();
    test_full_once_and_unplug_reset();
    test_temp_cutoff_hysteresis();
    test_otg_boost_preserves_state();
    test_stock_ipc_plan();
    puts("charger_test: all assertions passed");
    return 0;
}
