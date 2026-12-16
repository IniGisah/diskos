/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* 3.5mm (GPIO pb20) and 4.4mm balanced (/dev/jz_adc_aux_2) headphone jack detection.
 * Kernel interfaces and ADC thresholds verified against stock V2.57 mq_player:
 *   - 3.5mm: ioctl(/dev/gpio, 0x2000477a, "pb20") -> 1 plugged, 0 unplugged (3 polls)
 *   - 4.4mm: read(/dev/jz_adc_aux_2, 4B mV) after ioctl 0x2000410b ->
 *            plugged if mv >= 1501 or 801..949; unplugged if 1151..1349; deadband holds.
 * Set -DJACK_CORE_ONLY to build the pure logic core on host for unit tests. */
#ifndef DISKOS_JACK_DETECT_H
#define DISKOS_JACK_DETECT_H

#include <stdint.h>

enum {
    JACK_NONE = 0,
    JACK_35   = 1 << 0,
    JACK_44   = 1 << 1
};

typedef struct {
    int init_35;
    int state_35;
    int pend_35;
    int cnt_35;
    int init_44;
    int state_44;
    int pend_44;
    int cnt_44;
} jack_debouncer_t;

int         jack_adc_classify_44(int mv);
void        jack_debouncer_init(jack_debouncer_t *d);
int         jack_debouncer_step(jack_debouncer_t *d, int raw_35, int raw_44_mv, int debounce_polls);
int         jack_debouncer_mask(const jack_debouncer_t *d);
const char *jack_active_label(int mask);
const char *jack_short_badge(int mask);
const char *jack_eq_key(int mask);

#ifndef JACK_CORE_ONLY
int jack_detect_poll(uint32_t now_ms, int screen_dark);
int jack_detect_mask(void);
int jack_detect_available(void);
#endif

#endif
