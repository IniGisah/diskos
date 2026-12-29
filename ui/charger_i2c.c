/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* SGM41513 I2C charger control & CW2217 live battery current over /dev/i2c-2.
 * Register map and CW2217 calibration derived from olegantonyan/discfw (GPL-3.0-or-later). */
#include "charger_i2c.h"

#define CW2217_COUNT_UA 783
#define TEMP_HYST_10C   30

static const int LIMIT_PCTS[CHARGER_LIMIT_N] = { 100, 95, 90, 85, 80, 75, 70, 60, 50 };
static const int TEMP_MAX_10C[CHARGER_TEMP_N] = { 0, 380, 400, 420, 450 };

int charger_limit_pct_for_idx(int idx){
    return (idx >= 0 && idx < CHARGER_LIMIT_N) ? LIMIT_PCTS[idx] : 100;
}

int charger_temp_10c_for_idx(int idx){
    return (idx >= 0 && idx < CHARGER_TEMP_N) ? TEMP_MAX_10C[idx] : 0;
}

int charger_cw2217_raw_to_ma(uint8_t hi, uint8_t lo){
    int16_t raw = (int16_t)(((uint16_t)hi << 8) | lo);
    return (int)(((int32_t)raw * CW2217_COUNT_UA) / 1000);
}

int charger_policy_step(charger_state_t *st, const charger_cfg_t *cfg,
                        int powered, int boosting, int cap, int temp_10c,
                        int chg_now){
    if(!st || !cfg) return 1;
    if(boosting){
        st->was_powered = 0;
        st->held_reason = CHARGER_HELD_NONE;
        return chg_now ? 1 : 0;
    }
    if(!powered){
        st->was_powered = 0;
        st->full_once = 0;
        st->too_hot = 0;
        st->held_reason = CHARGER_HELD_NONE;
        return 1; /* Always re-enable CHG_CONFIG when unplugged so a crash never strands charging off. */
    }
    if(cfg->temp_max_10c > 0){
        if(temp_10c >= cfg->temp_max_10c) st->too_hot = 1;
        else if(temp_10c <= cfg->temp_max_10c - TEMP_HYST_10C) st->too_hot = 0;
        if(st->too_hot){
            st->was_powered = 1;
            st->held_reason = CHARGER_HELD_TEMP;
            return 0;
        }
    } else {
        st->too_hot = 0;
    }
    if(cfg->limit_pct >= 100 || cfg->limit_pct < 50 || st->full_once || cap < 0){
        st->was_powered = 1;
        st->held_reason = CHARGER_HELD_NONE;
        return 1;
    }
    int drop = cfg->resume_drop > 0 ? cfg->resume_drop : 5;
    int want = (!st->was_powered || chg_now)
        ? (cap < cfg->limit_pct)
        : (cap <= cfg->limit_pct - drop);
    st->was_powered = 1;
    st->held_reason = want ? CHARGER_HELD_NONE : CHARGER_HELD_LIMIT;
    return want ? 1 : 0;
}

void charger_stock_ipc_plan(int powered, int boosting, int want_charge,
                            int reduced_ichg, int cap,
                            charger_ipc_plan_t *out){
    if(!out) return;
    if(boosting || !powered){
        out->charge_protect = 0;
        out->pc_or_phone = 0;
        out->suppress_aa1f = 0;
        return;
    }
    if(!want_charge){
        out->charge_protect = 0;
        out->pc_or_phone = 1;
        out->suppress_aa1f = 0;
        return;
    }
    if(reduced_ichg && cap >= 0 && cap < 79){
        out->charge_protect = 1;
        out->pc_or_phone = 1;
        out->suppress_aa1f = 1;
        return;
    }
    out->charge_protect = 0;
    out->pc_or_phone = 0;
    out->suppress_aa1f = 0;
}

#ifndef CHARGER_CORE_ONLY
#include "config.h"
#include "fwcaps.h"
#include "ipc.h"
#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define I2C_BUS_PATH    "/dev/i2c-2"
#define SGM41513_ADDR   0x1a
#define CW2217_ADDR     0x64
#define CW2217_REG_CUR  0x0e

#define REG_CTRL        0x01
#define CHG_CONFIG      0x10
#define OTG_CONFIG      0x20
#define REG_ICHG        0x02
#define ICHG_MASK       0x3f
#define ICHG_NORMAL     0x2d
#define ICHG_REDUCED    0x21
#define REG_STATUS      0x08
#define PG_STAT         0x04
/* Never write REG00 (input limit set by USB/adapter detect) and never poll REG09/REG0E (read-clears faults). */

static int g_i2c_fd = -1;
static int g_last_ma = CHARGER_MA_UNAVAILABLE;
static int g_powered = 0;
static int g_last_cap = -1;
static int g_last_temp = 0;
static charger_cfg_t g_cfg = { .limit_pct = 100, .resume_drop = 5, .temp_max_10c = 0, .reduced_ichg = 0 };
static charger_state_t g_st = { 0 };
static int g_cfg_loaded = 0;
static int g_sent_cp = -1;
static int g_sent_pop = -1;
static unsigned g_sent_gen = 0;
static int g_sent_gen_valid = 0;
static int g_last_want = 1;
static int g_suppress_aa1f = 0;
static int g_we_set_cp = 0;

static int charger_ipc_supported(void){
    int v = fw_os_ver();
    return v == 240 || v == 257 || v == 273;
}

static void i2c_close(void){
    if(g_i2c_fd >= 0){
        close(g_i2c_fd);
        g_i2c_fd = -1;
    }
}

static int i2c_ensure(void){
    if(g_i2c_fd >= 0) return 0;
    g_i2c_fd = open(I2C_BUS_PATH, O_RDWR | O_CLOEXEC);
    if(g_i2c_fd < 0) return -1;
    if(ioctl(g_i2c_fd, I2C_SLAVE_FORCE, SGM41513_ADDR) < 0){
        i2c_close();
        return -1;
    }
    return 0;
}

static int sgm_reg_rw(uint8_t rw, uint8_t reg, union i2c_smbus_data *d){
    if(i2c_ensure() < 0) return -1;
    struct i2c_smbus_ioctl_data a = {
        .read_write = rw,
        .command = reg,
        .size = I2C_SMBUS_BYTE_DATA,
        .data = d,
    };
    if(ioctl(g_i2c_fd, I2C_SMBUS, &a) < 0){
        i2c_close();
        return -1;
    }
    return 0;
}

static int sgm_read(uint8_t reg){
    union i2c_smbus_data d;
    if(sgm_reg_rw(I2C_SMBUS_READ, reg, &d) < 0) return -1;
    return (int)d.byte;
}

static int sgm_write(uint8_t reg, uint8_t val){
    union i2c_smbus_data d = { .byte = val };
    return sgm_reg_rw(I2C_SMBUS_WRITE, reg, &d);
}

static int cw2217_sysfs_ma(void){
    FILE *f = fopen("/sys/class/power_supply/cw221X-bat/current_now", "r");
    if(!f) return CHARGER_MA_UNAVAILABLE;
    long cur = 0;
    int ok = fscanf(f, "%ld", &cur) == 1;
    fclose(f);
    if(!ok) return CHARGER_MA_UNAVAILABLE;
    /* Avoid legacy boolean 0/1 quirk: accept 0 or microamp magnitudes >= 500 uA */
    if(cur == 0 || cur <= -500 || cur >= 500) return (int)(cur / 1000);
    return CHARGER_MA_UNAVAILABLE;
}

static int cw2217_read_ma(void){
    if(i2c_ensure() < 0) return cw2217_sysfs_ma();
    uint8_t reg = CW2217_REG_CUR;
    uint8_t v[2] = { 0, 0 };
    struct i2c_msg m[2] = {
        { .addr = CW2217_ADDR, .flags = 0,        .len = 1, .buf = &reg },
        { .addr = CW2217_ADDR, .flags = I2C_M_RD, .len = 2, .buf = v },
    };
    struct i2c_rdwr_ioctl_data d = { .msgs = m, .nmsgs = 2 };
    if(ioctl(g_i2c_fd, I2C_RDWR, &d) < 0){
        i2c_close();
        return cw2217_sysfs_ma();
    }
    return charger_cw2217_raw_to_ma(v[0], v[1]);
}

static void load_cfg(void){
    g_cfg.limit_pct = charger_limit_pct_for_idx(cfg_get_int("charge_limit_pct", 0));
    g_cfg.resume_drop = 5;
    g_cfg.temp_max_10c = charger_temp_10c_for_idx(cfg_get_int("charge_temp_max", 0));
    g_cfg.reduced_ichg = cfg_get_int("charge_current", 0) == 1;
    g_cfg_loaded = 1;
}

void charger_tick(int cap, int temp_10c){
    if(!g_cfg_loaded) load_cfg();
    if(cap >= 0 && cap <= 100) g_last_cap = cap;
    g_last_temp = temp_10c;

    g_last_ma = cw2217_read_ma();

    int ctrl = sgm_read(REG_CTRL);
    int status = sgm_read(REG_STATUS);
    if(ctrl < 0 || status < 0){
        g_powered = 0;
        g_suppress_aa1f = 0;
        return;
    }

    int boosting = (ctrl & OTG_CONFIG) != 0;
    g_powered = !boosting && ((status & PG_STAT) != 0);

    int chg_now = (ctrl & CHG_CONFIG) != 0;
    int ipc_ok = charger_ipc_supported();
    int eff_chg_now = (g_st.was_powered && g_last_want == 0 && ipc_ok) ? 0 : chg_now;
    int want = charger_policy_step(&g_st, &g_cfg, g_powered, boosting,
                                   g_last_cap, temp_10c, eff_chg_now);

    int reg_ichg = -1;
    if(!boosting) reg_ichg = sgm_read(REG_ICHG);

    charger_ipc_plan_t plan;
    charger_stock_ipc_plan(g_powered, boosting, want, g_cfg.reduced_ichg, g_last_cap, &plan);

    unsigned gen = 0;
    if(ipc_ok && ipc_confirmed_snapshot(&gen)){
        if(!g_sent_gen_valid || gen != g_sent_gen){
            g_sent_gen = gen;
            g_sent_gen_valid = 1;
            g_sent_cp = -1;
            g_sent_pop = -1;
        }
        /* Detect external resets (e.g., BT RX sending 0818000C0000 or stock re-init) */
        if(plan.pc_or_phone == 1 && !plan.suppress_aa1f && chg_now == 1){
            g_sent_pop = -1;
        }
        if(plan.suppress_aa1f && reg_ichg >= 0 && (reg_ichg & ICHG_MASK) != ICHG_REDUCED){
            g_sent_cp = -1;
            g_sent_pop = -1;
        }

        if(plan.charge_protect == 1){
            /* Entering slow charge: send 0818=1 FIRST so battery_thread never hits 0x20004929 */
            if(g_sent_pop != 1){
                if(ipc_send_automatic("0818000C0001", gen) == 0) g_sent_pop = 1;
            }
            if(g_sent_pop == 1 && g_sent_cp != 1){
                if(ipc_send_automatic("0808000C0001", gen) == 0){
                    g_sent_cp = 1;
                    g_we_set_cp = 1;
                }
            }
        } else {
            /* Clear 0808=0 FIRST (only if we set it), then apply 0818 */
            if(g_sent_cp == 1 || g_we_set_cp){
                if(ipc_send_automatic("0808000C0000", gen) == 0){
                    g_sent_cp = 0;
                    g_we_set_cp = 0;
                }
            }
            if(g_sent_pop != plan.pc_or_phone){
                const char *cmd = plan.pc_or_phone ? "0818000C0001" : "0818000C0000";
                if(ipc_send_automatic(cmd, gen) == 0) g_sent_pop = plan.pc_or_phone;
            }
        }
        g_suppress_aa1f = (plan.suppress_aa1f && g_sent_cp == 1 && g_sent_pop == 1) ? 1 : 0;
    } else {
        g_suppress_aa1f = 0;
    }
    g_last_want = want;

    if(!boosting && want != chg_now){
        uint8_t next_ctrl = want ? (uint8_t)(ctrl | CHG_CONFIG) : (uint8_t)(ctrl & ~CHG_CONFIG);
        sgm_write(REG_CTRL, next_ctrl);
    }

    if(!boosting && reg_ichg >= 0){
        uint8_t want_ichg = g_cfg.reduced_ichg ? ICHG_REDUCED : ICHG_NORMAL;
        if((reg_ichg & ICHG_MASK) != want_ichg){
            sgm_write(REG_ICHG, (uint8_t)((reg_ichg & ~ICHG_MASK) | want_ichg));
        }
    }
}

int charger_suppressing_aa1f(void){ return g_suppress_aa1f; }

void charger_cleanup(void){
    unsigned gen = 0;
    if(charger_ipc_supported() && ipc_confirmed_snapshot(&gen)){
        if(g_we_set_cp || g_sent_cp == 1){
            ipc_send_probe("0808000C0000");
        }
        if(g_sent_pop == 1){
            ipc_send_probe("0818000C0000");
        }
    }
    g_sent_cp = 0;
    g_sent_pop = 0;
    g_we_set_cp = 0;
    g_suppress_aa1f = 0;
}

void charger_reload_cfg(void){
    load_cfg();
    if(g_last_cap >= 0) charger_tick(g_last_cap, g_last_temp);
}

int charger_last_ma(void){ return g_last_ma; }
int charger_is_powered(void){ return g_powered; }
int charger_held_reason(void){ return g_st.held_reason; }
int charger_limit_pct(void){
    if(!g_cfg_loaded) load_cfg();
    return g_cfg.limit_pct;
}
void charger_set_full_once(int on){
    g_st.full_once = on ? 1 : 0;
    if(g_last_cap >= 0) charger_tick(g_last_cap, g_last_temp);
}
int charger_full_once(void){ return g_st.full_once; }
#endif
