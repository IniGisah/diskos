/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
#include "jack_detect.h"
#include <stddef.h>

#ifndef JACK_CORE_ONLY
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define JACK_GPIO_DEV       "/dev/gpio"
#define JACK_GPIO_GET_IOCTL 0x2000477aUL
#define JACK_ADC_BAL_DEV    "/dev/jz_adc_aux_2"
#define JACK_ADC_EN_IOCTL   0x2000410bUL
#define JACK_POLL_AWAKE_MS  500u
#define JACK_POLL_DARK_MS   2000u
#define JACK_RETRY_OPEN_MS  30000u
#define JACK_DEBOUNCE_POLLS 3
#endif

int jack_adc_classify_44(int mv){
    if(mv < 0) return -1;
    if(mv >= 1501 || (mv >= 801 && mv <= 949)) return 1;
    if(mv >= 1151 && mv <= 1349) return 0;
    return -1;
}

void jack_debouncer_init(jack_debouncer_t *d){
    if(!d) return;
    d->init_35 = 0;
    d->state_35 = 0;
    d->pend_35 = -1;
    d->cnt_35 = 0;
    d->init_44 = 0;
    d->state_44 = 0;
    d->pend_44 = -1;
    d->cnt_44 = 0;
}

static void step_channel(int raw_cls, int debounce_polls, int *init, int *state, int *pend, int *cnt){
    if(raw_cls < 0){
        *pend = -1;
        *cnt = 0;
        return;
    }
    int v = raw_cls ? 1 : 0;
    if(!*init){
        *init = 1;
        *state = v;
        *pend = -1;
        *cnt = 0;
        return;
    }
    if(v == *state){
        *pend = -1;
        *cnt = 0;
        return;
    }
    if(*pend != v){
        *pend = v;
        *cnt = 1;
    } else {
        (*cnt)++;
    }
    int req = debounce_polls > 0 ? debounce_polls : 1;
    if(*cnt >= req){
        *state = v;
        *pend = -1;
        *cnt = 0;
    }
}

int jack_debouncer_step(jack_debouncer_t *d, int raw_35, int raw_44_mv, int debounce_polls){
    if(!d) return 0;
    int prev_mask = jack_debouncer_mask(d);
    int cls_35 = (raw_35 < 0) ? -1 : (raw_35 ? 1 : 0);
    int cls_44 = jack_adc_classify_44(raw_44_mv);
    step_channel(cls_35, debounce_polls, &d->init_35, &d->state_35, &d->pend_35, &d->cnt_35);
    step_channel(cls_44, debounce_polls, &d->init_44, &d->state_44, &d->pend_44, &d->cnt_44);
    return jack_debouncer_mask(d) != prev_mask ? 1 : 0;
}

int jack_debouncer_mask(const jack_debouncer_t *d){
    if(!d) return JACK_NONE;
    int mask = JACK_NONE;
    if(d->state_35) mask |= JACK_35;
    if(d->state_44) mask |= JACK_44;
    return mask;
}

const char *jack_active_label(int mask){
    if((mask & (JACK_35 | JACK_44)) == (JACK_35 | JACK_44)) return "3.5mm + 4.4mm";
    if(mask & JACK_44) return "4.4mm Balanced";
    if(mask & JACK_35) return "3.5mm";
    return "None";
}

const char *jack_short_badge(int mask){
    if(mask & JACK_44) return "4.4";
    if(mask & JACK_35) return "3.5";
    return "";
}

const char *jack_eq_key(int mask){
    if(mask & JACK_44) return "WIRED_44";
    if(mask & JACK_35) return "WIRED_35";
    return "WIRED";
}

#ifndef JACK_CORE_ONLY
static jack_debouncer_t s_debouncer;
static int s_gpio_fd = -1;
static int s_adc_fd  = -1;
static int s_gpio_err_logged = 0;
static int s_adc_err_logged  = 0;
static int s_gpio_retry_armed = 0;
static int s_adc_retry_armed  = 0;
static uint32_t s_gpio_retry_at = 0;
static uint32_t s_adc_retry_at  = 0;
static int s_polled_once = 0;
static uint32_t s_last_poll_ms = 0;

static void ensure_gpio_fd(uint32_t now_ms){
    if(s_gpio_fd >= 0) return;
    if(s_gpio_retry_armed && (uint32_t)(now_ms - s_gpio_retry_at) < JACK_RETRY_OPEN_MS) return;
    int fd = open(JACK_GPIO_DEV, O_RDWR | O_CLOEXEC);
    if(fd < 0){
        s_gpio_retry_at = now_ms;
        s_gpio_retry_armed = 1;
        if(!s_gpio_err_logged){
            s_gpio_err_logged = 1;
            fprintf(stderr, "jack: open %s failed (errno=%d)\n", JACK_GPIO_DEV, errno);
        }
        return;
    }
    s_gpio_fd = fd;
    s_gpio_retry_armed = 0;
}

static void ensure_adc_fd(uint32_t now_ms){
    if(s_adc_fd >= 0) return;
    if(s_adc_retry_armed && (uint32_t)(now_ms - s_adc_retry_at) < JACK_RETRY_OPEN_MS) return;
    int fd = open(JACK_ADC_BAL_DEV, O_RDONLY | O_CLOEXEC);
    if(fd < 0){
        s_adc_retry_at = now_ms;
        s_adc_retry_armed = 1;
        if(!s_adc_err_logged){
            s_adc_err_logged = 1;
            fprintf(stderr, "jack: open %s failed (errno=%d)\n", JACK_ADC_BAL_DEV, errno);
        }
        return;
    }
    /* Ignore EBUSY/failure if mq_player already enabled aux ADC channel 2. */
    (void)ioctl(fd, JACK_ADC_EN_IOCTL, 0);
    s_adc_fd = fd;
    s_adc_retry_armed = 0;
}

static int read_raw_35(uint32_t now_ms){
    ensure_gpio_fd(now_ms);
    if(s_gpio_fd < 0) return -1;
    char pin[8] = "pb20";
    int rc = ioctl(s_gpio_fd, JACK_GPIO_GET_IOCTL, pin);
    if(rc < 0){
        close(s_gpio_fd);
        s_gpio_fd = -1;
        s_gpio_retry_at = now_ms;
        s_gpio_retry_armed = 1;
        return -1;
    }
    return rc ? 1 : 0;
}

static int read_raw_44_mv(uint32_t now_ms){
    ensure_adc_fd(now_ms);
    if(s_adc_fd < 0) return -1;
    uint32_t mv = 0;
    ssize_t n = read(s_adc_fd, &mv, sizeof(mv));
    if(n != (ssize_t)sizeof(mv) || mv > 10000u){
        if(n < 0){
            close(s_adc_fd);
            s_adc_fd = -1;
            s_adc_retry_at = now_ms;
            s_adc_retry_armed = 1;
        }
        return -1;
    }
    return (int)mv;
}

int jack_detect_poll(uint32_t now_ms, int screen_dark){
    uint32_t interval = screen_dark ? JACK_POLL_DARK_MS : JACK_POLL_AWAKE_MS;
    if(s_polled_once && (uint32_t)(now_ms - s_last_poll_ms) < interval) return 0;

    int first = !s_polled_once;
    if(first) jack_debouncer_init(&s_debouncer);
    s_polled_once = 1;
    s_last_poll_ms = now_ms;

    int prev = jack_debouncer_mask(&s_debouncer);
    int r35 = read_raw_35(now_ms);
    int mv  = read_raw_44_mv(now_ms);
    int chg = jack_debouncer_step(&s_debouncer, r35, mv, JACK_DEBOUNCE_POLLS);
    int cur = jack_debouncer_mask(&s_debouncer);

    if(first){
        fprintf(stderr, "jack: init %s (pb20=%d adc2=%dmV)\n", jack_active_label(cur), r35, mv);
        fflush(stderr);
        return 0;
    }
    if(chg){
        fprintf(stderr, "jack: %s -> %s (pb20=%d adc2=%dmV)\n",
                jack_active_label(prev), jack_active_label(cur), r35, mv);
        fflush(stderr);
        return 1;
    }
    return 0;
}

int jack_detect_mask(void){
    if(!s_polled_once) jack_detect_poll(0, 0);
    return jack_debouncer_mask(&s_debouncer);
}

int jack_detect_available(void){
    if(!s_polled_once) jack_detect_poll(0, 0);
    return (s_gpio_fd >= 0 || s_adc_fd >= 0) ? 1 : 0;
}
#endif
