/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
#include "jack_detect.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_adc_44_thresholds(void){
    /* Negative / deadband lows */
    assert(jack_adc_classify_44(-1) == -1);
    assert(jack_adc_classify_44(0) == -1);
    assert(jack_adc_classify_44(800) == -1);
    /* Lower plugged window [801..949] */
    assert(jack_adc_classify_44(801) == 1);
    assert(jack_adc_classify_44(875) == 1);
    assert(jack_adc_classify_44(949) == 1);
    /* Mid deadband [950..1150] */
    assert(jack_adc_classify_44(950) == -1);
    assert(jack_adc_classify_44(1150) == -1);
    /* Unplugged window [1151..1349] */
    assert(jack_adc_classify_44(1151) == 0);
    assert(jack_adc_classify_44(1250) == 0);
    assert(jack_adc_classify_44(1349) == 0);
    /* Upper deadband [1350..1500] */
    assert(jack_adc_classify_44(1350) == -1);
    assert(jack_adc_classify_44(1500) == -1);
    /* Upper plugged window [1501..] */
    assert(jack_adc_classify_44(1501) == 1);
    assert(jack_adc_classify_44(1661) == 1);
    assert(jack_adc_classify_44(1800) == 1);
}

static void test_debouncer_and_deadband(void){
    jack_debouncer_t d;
    jack_debouncer_init(&d);

    /* Initial latch happens immediately on first valid reading */
    assert(jack_debouncer_step(&d, 0, 1661, 3) == 1);
    assert(jack_debouncer_mask(&d) == JACK_44);

    /* Glitch on 3.5mm (only 2 polls, then back to 0) must not flip confirmed state */
    assert(jack_debouncer_step(&d, 1, 1661, 3) == 0);
    assert(jack_debouncer_step(&d, 1, 1661, 3) == 0);
    assert(jack_debouncer_step(&d, 0, 1661, 3) == 0);
    assert(jack_debouncer_mask(&d) == JACK_44);

    /* Deadband holds state and resets pending counter */
    assert(jack_debouncer_step(&d, 0, 1250, 3) == 0);
    assert(jack_debouncer_step(&d, 0, 1250, 3) == 0);
    assert(jack_debouncer_step(&d, 0, 1400, 3) == 0); /* deadband resets count */
    assert(jack_debouncer_step(&d, 0, 1250, 3) == 0);
    assert(jack_debouncer_step(&d, 0, 1250, 3) == 0);
    assert(jack_debouncer_mask(&d) == JACK_44);
    /* 3rd consecutive unplug reading flips 4.4mm off */
    assert(jack_debouncer_step(&d, 0, 1250, 3) == 1);
    assert(jack_debouncer_mask(&d) == JACK_NONE);

    /* Plug in 3.5mm -> 3 polls -> confirmed JACK_35 */
    assert(jack_debouncer_step(&d, 1, 1250, 3) == 0);
    assert(jack_debouncer_step(&d, 1, 1250, 3) == 0);
    assert(jack_debouncer_step(&d, 1, 1250, 3) == 1);
    assert(jack_debouncer_mask(&d) == JACK_35);

    /* Also plug 4.4mm simultaneously -> JACK_35 | JACK_44 */
    assert(jack_debouncer_step(&d, 1, 880, 3) == 0);
    assert(jack_debouncer_step(&d, 1, 880, 3) == 0);
    assert(jack_debouncer_step(&d, 1, 880, 3) == 1);
    assert(jack_debouncer_mask(&d) == (JACK_35 | JACK_44));

    /* Negative/unreadable inputs hold previous state */
    assert(jack_debouncer_step(&d, -1, -1, 3) == 0);
    assert(jack_debouncer_mask(&d) == (JACK_35 | JACK_44));
}

static void test_labels_badges_and_keys(void){
    assert(strcmp(jack_active_label(JACK_NONE), "None") == 0);
    assert(strcmp(jack_active_label(JACK_35), "3.5mm") == 0);
    assert(strcmp(jack_active_label(JACK_44), "4.4mm Balanced") == 0);
    assert(strcmp(jack_active_label(JACK_35 | JACK_44), "3.5mm + 4.4mm") == 0);

    assert(strcmp(jack_short_badge(JACK_NONE), "") == 0);
    assert(strcmp(jack_short_badge(JACK_35), "3.5") == 0);
    assert(strcmp(jack_short_badge(JACK_44), "4.4") == 0);
    assert(strcmp(jack_short_badge(JACK_35 | JACK_44), "4.4") == 0);

    assert(strcmp(jack_eq_key(JACK_NONE), "WIRED") == 0);
    assert(strcmp(jack_eq_key(JACK_35), "WIRED_35") == 0);
    assert(strcmp(jack_eq_key(JACK_44), "WIRED_44") == 0);
    assert(strcmp(jack_eq_key(JACK_35 | JACK_44), "WIRED_44") == 0);
}

int main(void){
    test_adc_44_thresholds();
    test_debouncer_and_deadband();
    test_labels_badges_and_keys();
    puts("jack_test: all assertions passed");
    return 0;
}
