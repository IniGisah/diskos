/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
#include "custom_home_bg.h"
#include "custom_picker_ui.h"
#include "custom_saver_picker.h"
#include "screens.h"
#include "sdio.h"
#include "lvgl/lvgl.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern void home_set_backdrop(const char *src);
extern void home_refresh_custom_bg(void);
extern void ui_toast(const char *msg);

static int g_bg_cached_ok = 0;
static int g_bg_enabled = 0;
static int g_bg_overlay = 40;

static void ensure_fiio_dir(void){
    mkdir("/usr/data/fiio", 0755);
}

int custom_home_bg_read(int *enabled, int *overlay_pct){
    int en = 0, ov = 40;
    FILE *f = fopen(HOME_BG_CONF_PATH, "r");
    if(f){
        int a = 0, b = 40;
        if(fscanf(f, "%d %d", &a, &b) >= 1){
            en = (a != 0) ? 1 : 0;
            if(b >= 0 && b <= 90) ov = b;
        }
        fclose(f);
    }
    g_bg_enabled = en;
    g_bg_overlay = ov;
    g_bg_cached_ok = 1;
    if(enabled) *enabled = en;
    if(overlay_pct) *overlay_pct = ov;
    return 0;
}

int custom_home_bg_write(int enabled, int overlay_pct){
    ensure_fiio_dir();
    if(overlay_pct < 0) overlay_pct = 0;
    if(overlay_pct > 90) overlay_pct = 90;
    enabled = enabled ? 1 : 0;
    const char *tmp = HOME_BG_CONF_PATH ".tmp";
    FILE *f = fopen(tmp, "w");
    if(!f) return -1;
    fprintf(f, "%d %d\n", enabled, overlay_pct);
    int ok = fflush(f) == 0 && fsync(fileno(f)) == 0;
    if(fclose(f) != 0) ok = 0;
    if(!ok){ unlink(tmp); return -1; }
    chmod(tmp, 0644);
    if(rename(tmp, HOME_BG_CONF_PATH) != 0){ unlink(tmp); return -1; }
    g_bg_enabled = enabled;
    g_bg_overlay = overlay_pct;
    g_bg_cached_ok = 1;
    return 0;
}

int custom_home_bg_enabled(void){
    if(!g_bg_cached_ok) custom_home_bg_read(NULL, NULL);
    return g_bg_enabled;
}

int custom_home_bg_overlay_pct(void){
    if(!g_bg_cached_ok) custom_home_bg_read(NULL, NULL);
    return g_bg_overlay;
}

int custom_home_bg_has_image(void){
    struct stat st;
    return lstat(HOME_BG_IMG_PATH, &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 24;
}

static int copy_png_atomic(const char *src, const char *dst){
    int in = open(src, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if(in < 0) return -1;
    struct stat st;
    if(fstat(in, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 24 || st.st_size > 8 * 1024 * 1024){
        close(in);
        return -1;
    }
    unsigned char sig[8];
    if(pread(in, sig, 8, 0) != 8 || memcmp(sig, "\x89PNG\r\n\x1a\n", 8) != 0){
        close(in);
        return -1;
    }
    char tmp[320];
    snprintf(tmp, sizeof tmp, "%s.tmp", dst);
    int out = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0644);
    if(out < 0){ close(in); return -1; }
    char buf[16384];
    int ok = 1;
    for(;;){
        ssize_t r = read(in, buf, sizeof buf);
        if(r < 0 && errno == EINTR) continue;
        if(r < 0){ ok = 0; break; }
        if(r == 0) break;
        ssize_t off = 0;
        while(off < r){
            ssize_t w = write(out, buf + off, (size_t)(r - off));
            if(w < 0 && errno == EINTR) continue;
            if(w <= 0){ ok = 0; break; }
            off += w;
        }
        if(!ok) break;
    }
    close(in);
    if(ok && fsync(out) != 0) ok = 0;
    if(close(out) != 0) ok = 0;
    if(!ok){ unlink(tmp); return -1; }
    if(rename(tmp, dst) != 0){ unlink(tmp); return -1; }
    return 0;
}

static int convert_via_artdec(const char *src, const char *dst){
    char tmp[320];
    snprintf(tmp, sizeof tmp, "%s.tmp", dst);
    unlink(tmp);
    const char *artdec = access("/opt/diskos/bin/diskos-artdec", X_OK) == 0
        ? "/opt/diskos/bin/diskos-artdec"
        : (access("/tmp/diskos-app/bin/diskos-artdec", X_OK) == 0
           ? "/tmp/diskos-app/bin/diskos-artdec" : NULL);
    if(!artdec) return -1;
    pid_t pid = fork();
    if(pid < 0) return -1;
    if(pid == 0){
        execl(artdec, artdec, src, tmp, "360", (char *)NULL);
        _exit(127);
    }
    int status = 0;
    while(waitpid(pid, &status, 0) < 0 && errno == EINTR){}
    if(!WIFEXITED(status) || WEXITSTATUS(status) != 0){
        unlink(tmp);
        return -1;
    }
    chmod(tmp, 0644);
    if(rename(tmp, dst) != 0){
        unlink(tmp);
        return -1;
    }
    return 0;
}

int custom_home_bg_import(const char *src_path){
    if(!src_path || strncmp(src_path, "/tmp/sdcard/CustomCover/", 24) != 0) return -1;
    ensure_fiio_dir();
    const char *dot = strrchr(src_path, '.');
    int rc = -1;
    if(!sd_io_begin()) return -1;
    if(dot && !strcasecmp(dot, ".png")){
        rc = copy_png_atomic(src_path, HOME_BG_IMG_PATH);
    }
    if(rc != 0){
        rc = convert_via_artdec(src_path, HOME_BG_IMG_PATH);
    }
    sd_io_end();
    if(rc != 0) return -1;
    lv_image_cache_drop(HOME_BG_LV_SRC);
    int en = 1, ov = 40;
    custom_home_bg_read(&en, &ov);
    custom_home_bg_write(1, ov);
    home_refresh_custom_bg();
    return 0;
}

static void on_home_bg_picked(const char *path, const csp_entry *en){
    (void)en;
    /* Reset picker callback back to default screensaver target immediately */
    custom_picker_set_use_cb(NULL);
    if(custom_home_bg_import(path) == 0){
        ui_toast("Home background applied");
        screen_back();
    } else {
        ui_toast("Could not import image");
    }
}

void custom_home_bg_open_picker(void){
    custom_picker_set_use_cb(on_home_bg_picked);
    custom_picker_open();
}
