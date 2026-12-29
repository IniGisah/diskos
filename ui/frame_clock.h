/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef FRAME_CLOCK_H
#define FRAME_CLOCK_H
#include "lvgl/lvgl.h"
#include <math.h>
#include <stdint.h>

void frame_clock_init(lv_display_t *display);
void frame_clock_set_fps(int fps);
int  frame_clock_get_fps(void);
void frame_clock_set_power_state(int bl_state);
void frame_clock_sync_rate(int64_t now);

static inline double frame_clock_smooth_drag(double shown, double target, int64_t dt_us)
{
    if (frame_clock_get_fps() < 60) return target;
    double diff = target - shown;
    if (fabs(diff) < 0.5) return target;
    if (dt_us <= 0) return shown;
    if (dt_us > 100000) dt_us = 100000;
    double alpha = 1.0 - exp(-(double)dt_us / 14000.0);
    double next = shown + diff * alpha;
    return fabs(target - next) < 0.5 ? target : next;
}
int64_t frame_clock_now(void);
bool frame_clock_installed(void);
void frame_clock_activity(void);
void frame_clock_native_drag_released(void);
void frame_clock_dark(bool dark);
void frame_clock_refresh(bool force);
void frame_clock_run(int64_t now, bool continuous, void (*step)(int64_t));
bool frame_clock_excludes(const lv_timer_t *timer);
uint64_t frame_clock_deadline(void);  /* absolute monotonic milliseconds, rounded up */

#endif
