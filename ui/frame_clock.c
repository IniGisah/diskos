/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "frame_clock.h"
#include "frame_trace.h"
#include "fb_pan.h"
#include "lvgl/src/misc/lv_timer_private.h"
#include <time.h>

#define STILL_US 150000
#define INTERACT_HOLD_US 600000

static struct {
    lv_display_t *display;
    lv_timer_t *refresh, *anim;
    lv_timer_cb_t refresh_cb, anim_cb;
    int64_t slot, expiry;
    int fps;
    int64_t slot_us;
    int bl_state;
    int64_t last_interact_us;
    uint32_t cur_period_ms;
    bool moving, dark, continuous, pending, drawing;
} clock_state = { .fps = 60, .slot_us = 16667 };

int64_t frame_clock_now(void)
{
    struct timespec time;
    clock_gettime(CLOCK_MONOTONIC, &time);
    return (int64_t)time.tv_sec * 1000000 + time.tv_nsec / 1000;
}

static void set_moving(bool moving)
{
    if(clock_state.moving == moving) return;
    clock_state.moving = moving;
    ftrace_set_mode(moving, moving ? 2 : 0);
}

static void refresh_callback(lv_timer_t *timer)
{
    if(clock_state.dark || clock_state.moving || clock_state.drawing){
        if(!clock_state.dark) clock_state.pending = true;
        lv_timer_pause(timer);
        return;
    }
    clock_state.drawing = true;
    clock_state.refresh_cb(timer);
    clock_state.drawing = false;
}

static void anim_callback(lv_timer_t *timer)
{
    if(clock_state.moving) return;
    clock_state.anim_cb(timer);
}

void frame_clock_init(lv_display_t *display)
{
    clock_state.display = display;
    clock_state.refresh = lv_display_get_refr_timer(display);
    clock_state.anim = lv_anim_get_timer();
    clock_state.refresh_cb = clock_state.refresh->timer_cb;
    clock_state.anim_cb = clock_state.anim->timer_cb;
    lv_timer_set_cb(clock_state.refresh, refresh_callback);
    lv_timer_set_cb(clock_state.anim, anim_callback);
    frame_clock_set_fps(clock_state.fps ? clock_state.fps : 60);
}

void frame_clock_sync_rate(int64_t now)
{
    uint32_t active_period = (clock_state.fps >= 60) ? 16u : 33u;
    uint32_t target;
    if(clock_state.moving || clock_state.continuous ||
       (clock_state.last_interact_us > 0 && now - clock_state.last_interact_us < INTERACT_HOLD_US)){
        target = active_period;
    } else if(clock_state.bl_state == 1){
        target = 50u;
    } else {
        target = 33u;
    }
    if(target < active_period) target = active_period;
    if(target != clock_state.cur_period_ms){
        clock_state.cur_period_ms = target;
        if(clock_state.refresh) lv_timer_set_period(clock_state.refresh, target);
        if(clock_state.anim) lv_timer_set_period(clock_state.anim, target);
    }
}

void frame_clock_set_power_state(int bl_state)
{
    clock_state.bl_state = bl_state;
    frame_clock_sync_rate(frame_clock_now());
}

void frame_clock_set_fps(int fps)
{
    int norm = (fps >= 60) ? 60 : 30;
    clock_state.fps = norm;
    clock_state.slot_us = (norm >= 60) ? 16667 : 33333;
    clock_state.cur_period_ms = 0;
    frame_clock_sync_rate(frame_clock_now());
    if(clock_state.moving) clock_state.slot = frame_clock_now();
}

int frame_clock_get_fps(void)
{
    return clock_state.fps ? clock_state.fps : 60;
}

bool frame_clock_installed(void)
{
    return clock_state.display != NULL;
}

void frame_clock_activity(void)
{
    if(!clock_state.display || clock_state.dark) return;
    int64_t now = frame_clock_now();
    clock_state.last_interact_us = now;
    frame_clock_sync_rate(now);
    if(!clock_state.moving) clock_state.slot = now;
    clock_state.expiry = now + STILL_US;
    clock_state.pending = true;
    set_moving(true);
}

void frame_clock_native_drag_released(void)
{
    if(clock_state.moving) clock_state.expiry = 0;
}

void frame_clock_dark(bool dark)
{
    clock_state.dark = dark;
    if(dark){
        set_moving(false);
        clock_state.pending = clock_state.continuous = false;
        clock_state.expiry = 0;
    }
}

void frame_clock_refresh(bool force)
{
    if(clock_state.dark) return;
    if(clock_state.drawing || (!force && clock_state.moving)){
        clock_state.pending = true;
        return;
    }
    if(force){
        set_moving(false);
        clock_state.continuous = false;
        clock_state.expiry = 0;
    }
    clock_state.pending = false;
    clock_state.drawing = true;
    lv_refr_now(clock_state.display);
    clock_state.drawing = false;
}

void frame_clock_run(int64_t now, bool continuous, void (*step)(int64_t))
{
    if(clock_state.dark) return;
    if(continuous && !clock_state.moving){
        clock_state.slot = now;
        set_moving(true);
    }
    clock_state.continuous = continuous;
    if(continuous || clock_state.moving){
        clock_state.last_interact_us = now;
        frame_clock_sync_rate(now);
    }
    if(!clock_state.moving){
        if(clock_state.pending) frame_clock_refresh(false);
        return;
    }
    if(!continuous && !clock_state.pending && now >= clock_state.expiry){
        set_moving(false);
        return;
    }
    if((!continuous && !clock_state.pending) || now < clock_state.slot) return;

    /* Claim the slot before application callbacks can request another refresh. */
    int64_t slot_us = clock_state.slot_us > 0 ? clock_state.slot_us : 16667;
    int vsync_60 = (clock_state.fps >= 60 && fbpan_vsync_active());
    if(!vsync_60)
        clock_state.slot += ((now - clock_state.slot) / slot_us + 1) * slot_us;
    clock_state.pending = false;
    clock_state.drawing = true;
    if(step) step(now);
    if(!clock_state.dark){
        uint32_t tick = lv_tick_get();
        clock_state.anim->last_run = tick;
        clock_state.refresh->last_run = tick;
        lv_refr_now(clock_state.display);
    }
    clock_state.drawing = false;
    int64_t finished = frame_clock_now();
    if(vsync_60){
        /* lv_refr_now already waited for the 60 Hz VSync edge; run the next frame right away
         * so it renders and hits the immediately following VSync without halving to 30 FPS. */
        clock_state.slot = finished;
    } else if(finished >= clock_state.slot){
        clock_state.slot += ((finished - clock_state.slot) / slot_us + 1) * slot_us;
    }
}

bool frame_clock_excludes(const lv_timer_t *timer)
{
    return ((clock_state.dark || clock_state.moving) && timer == clock_state.refresh) ||
           (clock_state.moving && timer == clock_state.anim);
}

uint64_t frame_clock_deadline(void)
{
    if(clock_state.dark) return UINT64_MAX;
    if(!clock_state.moving) return clock_state.pending ? 0 : UINT64_MAX;
    int64_t due = (clock_state.continuous || clock_state.pending) ? clock_state.slot : clock_state.expiry;
    return (uint64_t)(due + 999) / 1000;
}
