/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
#include "prof.h"
#include "fb_pan.h"
#include "controls.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <linux/fb.h>
#include "disc_touch.h"

#ifndef FBIO_WAITFORVSYNC
#define FBIO_WAITFORVSYNC _IOW('F', 0x20, __u32)
#endif

/* The panel is mounted 180 degrees turned; we render upright into LVGL draw buffers and copy each dirty area into the
   visible fb page through ctl_blit (180 by default; stock's Screen rotation can turn it 0/90/180/270). */
typedef struct {
    int fd;
    uint8_t *map;
    uint8_t *shadow;        /* cached RAM copy of the rotated frame (360x360x4) */
    size_t frame_bytes;
    size_t visible_off;     /* byte offset of the page actually on screen */
    int npages;
    int double_buf;         /* 1 when double-buffered FBIOPAN_DISPLAY flipping is active */
    int front_page;         /* currently scanned-out page (0 or 1) */
    int back_page;          /* off-screen page for next flip (front_page ^ 1) */
    int cur_y1, cur_y2;     /* dirty rotated row range accumulated for this refresh */
    int prev_y1, prev_y2;   /* dirty rotated row range copied on the previous flip */
    int vsync_ok;           /* 1 while FBIO_WAITFORVSYNC succeeds */
    int vsync_err_logged;   /* log VSync error once */
    struct fb_var_screeninfo vinfo;
    struct fb_fix_screeninfo finfo;
} fbpan_t;

static fbpan_t *g_fbpan = NULL;

static uint32_t tick_cb(void){
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)(t.tv_sec*1000u + t.tv_nsec/1000000u);
}

static uint64_t mono_ns(void){
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000ULL + (uint64_t)t.tv_nsec;
}

static void fbpan_wait_vsync(fbpan_t *f){
    uint64_t now_ns = mono_ns();
    for(int attempt = 0; attempt < 64; attempt++){
        uint64_t vsync_ns = 0;
        if(ioctl(f->fd, FBIO_WAITFORVSYNC, &vsync_ns) < 0){
            if(errno == EINTR) continue;
            if(!f->vsync_err_logged){
                perror("fbpan: FBIO_WAITFORVSYNC");
                f->vsync_err_logged = 1;
            }
            f->vsync_ok = 0;
            return;
        }
        if(vsync_ns > now_ns){
            f->vsync_ok = 1;
            return;
        }
        if(mono_ns() - now_ns > 40000000ULL){
            /* Panel likely suspended/blanked; don't stall the UI loop. */
            return;
        }
    }
}

static void fbpan_mark_dirty(fbpan_t *f, const lv_area_t *area){
    int W = (int)f->vinfo.xres;
    int H = (int)f->vinfo.yres;
    int d = ctl_rot_deg(ctl_rot_get());
    if(W != H && (d == 90 || d == 270)) d = 180;
    int ry1, ry2;
    switch(d){
        case 0:   ry1 = area->y1;         ry2 = area->y2;         break;
        case 90:  ry1 = area->x1;         ry2 = area->x2;         break;
        case 270: ry1 = W - 1 - area->x2; ry2 = W - 1 - area->x1; break;
        default:  ry1 = H - 1 - area->y2; ry2 = H - 1 - area->y1; break;
    }
    if(ry1 < 0) ry1 = 0;
    if(ry2 >= H) ry2 = H - 1;
    if(ry1 < f->cur_y1) f->cur_y1 = ry1;
    if(ry2 > f->cur_y2) f->cur_y2 = ry2;
}

/* PARTIAL mode with optional cached shadow + double-buffered FBIOPAN_DISPLAY page flipping:
 * LVGL renders only dirty rectangle(s) into 60-row bands. We rotate-copy each band into the
 * cached RAM shadow buffer, then on the last flush of the frame we copy the union of this
 * frame's and the previous frame's dirty rotated rows into the off-screen fb0 page, pan to it,
 * and wait for VSync so the scanout beam never reads a partially-written frame. */
static void fbpan_flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map){
    fbpan_t *f = lv_display_get_driver_data(disp);
    int W = (int)f->vinfo.xres;
    int H = (int)f->vinfo.yres;
    int rot = ctl_rot_get();
    if(!f->double_buf || !f->shadow){
        uint8_t *base = f->map + f->visible_off;
        if(rot == 0)
            ctl_flush_default(base, f->finfo.line_length, W, H,
                              (const uint32_t*)px_map, area->x1, area->y1, area->x2, area->y2);
        else
            ctl_blit(base, f->finfo.line_length, W, H, rot,
                     (const uint32_t*)px_map, area->x1, area->y1, area->x2, area->y2);
    } else {
        if(rot == 0)
            ctl_flush_default(f->shadow, f->finfo.line_length, W, H,
                              (const uint32_t*)px_map, area->x1, area->y1, area->x2, area->y2);
        else
            ctl_blit(f->shadow, f->finfo.line_length, W, H, rot,
                     (const uint32_t*)px_map, area->x1, area->y1, area->x2, area->y2);
        fbpan_mark_dirty(f, area);

        if(lv_display_flush_is_last(disp)){
            int u1 = f->prev_y1 < f->cur_y1 ? f->prev_y1 : f->cur_y1;
            int u2 = f->prev_y2 > f->cur_y2 ? f->prev_y2 : f->cur_y2;
            if(u1 < 0) u1 = 0;
            if(u2 >= H) u2 = H - 1;
            if(u1 <= u2){
                size_t back_off = (size_t)f->back_page * f->frame_bytes;
                size_t row_off = (size_t)u1 * f->finfo.line_length;
                size_t copy_bytes = (size_t)(u2 - u1 + 1) * f->finfo.line_length;
                memcpy(f->map + back_off + row_off, f->shadow + row_off, copy_bytes);

                f->vinfo.xoffset = 0;
                f->vinfo.yoffset = (uint32_t)(f->back_page * H);
                f->vinfo.activate = FB_ACTIVATE_NOW;
                if(ioctl(f->fd, FBIOPAN_DISPLAY, &f->vinfo) == 0){
                    fbpan_wait_vsync(f);
                    f->front_page = f->back_page;
                    f->visible_off = back_off;
                    f->back_page ^= 1;
                    f->prev_y1 = f->cur_y1;
                    f->prev_y2 = f->cur_y2;
                } else {
                    perror("fbpan: FBIOPAN_DISPLAY failed, falling back to single-buffer");
                    memcpy(f->map + f->visible_off, f->shadow, f->frame_bytes);
                    f->double_buf = 0;
                    f->vsync_ok = 0;
                }
            }
            f->cur_y1 = H;
            f->cur_y2 = -1;
        }
    }
#ifdef DISKOS_PROFILE
    prof_flush((area->x2 - area->x1 + 1) * (area->y2 - area->y1 + 1));
#endif
    lv_display_flush_ready(disp);
}

/* Touch follows the picture: the touch reader's swap + calibration is the inverse of the frame's rotation (controls.c). */
static lv_indev_t *g_touch_indev;
static void fbpan_touch_cal(void){
    if(!g_touch_indev) return;
    int swap, x0, y0, x1, y1;
    ctl_rot_touch_cal(ctl_rot_get(), lv_display_get_horizontal_resolution(lv_display_get_default()), &swap, &x0, &y0, &x1, &y1);
    disc_touch_configure(g_touch_indev, swap != 0, x0, y0, x1, y1);
}
void fbpan_bind_touch(lv_indev_t *indev){ g_touch_indev = indev; fbpan_touch_cal(); }
void fbpan_resync(void){
    fbpan_t *f = g_fbpan;
    if(!f) return;
    if(ioctl(f->fd, FBIOGET_VSCREENINFO, &f->vinfo) == 0){
        f->visible_off = (size_t)f->vinfo.yoffset * f->finfo.line_length;
        if(f->double_buf && f->vinfo.yres > 0){
            f->front_page = (int)(f->vinfo.yoffset / f->vinfo.yres) % 2;
            f->back_page = f->front_page ^ 1;
        }
    }
    f->prev_y1 = 0;
    f->prev_y2 = (int)f->vinfo.yres - 1;
}
int fbpan_vsync_active(void){
    return g_fbpan && g_fbpan->double_buf && g_fbpan->vsync_ok;
}
void fbpan_set_rotation(int v){
    ctl_rot_set(v);
    fbpan_touch_cal();
    if(g_fbpan){
        g_fbpan->prev_y1 = 0;
        g_fbpan->prev_y2 = (int)g_fbpan->vinfo.yres - 1;
    }
    if(lv_display_get_default()){                     /* redraw everything through the new mapping */
        lv_obj_invalidate(lv_screen_active());
        lv_obj_invalidate(lv_layer_top());
        lv_obj_invalidate(lv_layer_sys());
    }
}

lv_display_t *fbpan_create(const char *dev){
    fbpan_t *f = calloc(1, sizeof(*f));
    if(!f){ perror("fbpan calloc"); return NULL; }
    f->fd = open(dev, O_RDWR);
    if(f->fd < 0){ perror("open fb"); free(f); return NULL; }
    if(ioctl(f->fd, FBIOGET_VSCREENINFO, &f->vinfo) < 0){ perror("vinfo"); close(f->fd); free(f); return NULL; }
    if(ioctl(f->fd, FBIOGET_FSCREENINFO, &f->finfo) < 0){ perror("finfo"); close(f->fd); free(f); return NULL; }
    f->frame_bytes = (size_t)f->vinfo.xres * f->vinfo.yres * (f->vinfo.bits_per_pixel/8);
    f->npages = f->finfo.smem_len / f->frame_bytes;
    if(f->npages < 1) f->npages = 1;
    f->map = mmap(NULL, f->finfo.smem_len, PROT_READ|PROT_WRITE, MAP_SHARED, f->fd, 0);
    if(f->map == MAP_FAILED){ perror("mmap"); close(f->fd); free(f); return NULL; }
    f->shadow = aligned_alloc(64, f->frame_bytes);
    if(f->shadow) memset(f->shadow, 0, f->frame_bytes);
    /* Clear the WHOLE framebuffer (all pages) to black up front. */
    memset(f->map, 0, f->finfo.smem_len);
    controls_boot_rotation();                       /* the player's stored Screen rotation, from the first frame */

    /* Try to pan to page 0 for determinism, then re-read vinfo and use whatever page is
     * ACTUALLY visible. Enable double-buffered page flipping when >= 2 pages and shadow exist. */
    f->vinfo.xoffset = 0; f->vinfo.yoffset = 0; f->vinfo.activate = FB_ACTIVATE_NOW;
    int pan_ok = (ioctl(f->fd, FBIOPAN_DISPLAY, &f->vinfo) == 0);
    if(!pan_ok) perror("fbpan: pan to 0");
    if(ioctl(f->fd, FBIOGET_VSCREENINFO, &f->vinfo) < 0) perror("fbpan: re-read vinfo");
    f->visible_off = (size_t)f->vinfo.yoffset * f->finfo.line_length;
    f->double_buf = (pan_ok && f->npages >= 2 && f->shadow != NULL);
    f->front_page = (f->double_buf && f->vinfo.yres > 0) ? ((int)(f->vinfo.yoffset / f->vinfo.yres) % 2) : 0;
    f->back_page = f->front_page ^ 1;
    f->vsync_ok = f->double_buf ? 1 : 0;
    f->cur_y1 = (int)f->vinfo.yres;
    f->cur_y2 = -1;
    f->prev_y1 = 0;
    f->prev_y2 = (int)f->vinfo.yres - 1;
    g_fbpan = f;
    fprintf(stderr,"fbpan: %ux%u bpp=%u frame=%zu pages=%d (rot=%d, PARTIAL, double_buf=%d)\n",
            f->vinfo.xres,f->vinfo.yres,f->vinfo.bits_per_pixel,f->frame_bytes,f->npages,ctl_rot_get(),f->double_buf);
    fprintf(stderr,"fbpan: visible yoffset=%u off=%zu line=%u front=%d back=%d\n",
            f->vinfo.yoffset, f->visible_off, f->finfo.line_length, f->front_page, f->back_page);

    /* PARTIAL mode: two small banded draw buffers (~60 rows) instead of two full
     * 518KB frames - ~1MB less RAM and the renderer only touches dirty regions. */
    #define FBPAN_BAND_ROWS 60
    size_t bufsz = (size_t)f->vinfo.xres * FBPAN_BAND_ROWS * 4;
    uint8_t *b1 = aligned_alloc(64, bufsz);
    uint8_t *b2 = aligned_alloc(64, bufsz);
    if(!b1 || !b2){ perror("fbpan: aligned_alloc"); free(b1); free(b2);
                    munmap(f->map, f->finfo.smem_len); close(f->fd); free(f); return NULL; }

    lv_tick_set_cb(tick_cb);
    lv_display_t *disp = lv_display_create(f->vinfo.xres, f->vinfo.yres);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_XRGB8888);
    lv_display_set_driver_data(disp, f);
    lv_display_set_flush_cb(disp, fbpan_flush_cb);
    lv_display_set_buffers(disp, b1, b2, bufsz, LV_DISPLAY_RENDER_MODE_PARTIAL);
    return disp;
}
