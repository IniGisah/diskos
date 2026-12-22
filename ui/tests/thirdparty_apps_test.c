/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
/* Host unit test for third-party app icon discovery/caching and icon downscaling. */
#include "thirdparty_apps.h"

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int fails = 0;
#define CHECK(c, m) do { if (!(c)) { printf("  FAIL: %s\n", m); fails++; } } while (0)

#define APP_ICON_PX 48

/* Match ui/apps.c:apps_icon_scale() */
static uint8_t *apps_icon_scale(const uint8_t *src, int sw, int sh, int *out_w, int *out_h){
    if(!src || sw <= 0 || sh <= 0 || !out_w || !out_h) return NULL;
    if(sw <= APP_ICON_PX && sh <= APP_ICON_PX){
        size_t bytes = (size_t)sw * (size_t)sh * 4u;
        uint8_t *dst = malloc(bytes);
        if(!dst) return NULL;
        memcpy(dst, src, bytes);
        *out_w = sw;
        *out_h = sh;
        return dst;
    }
    int dw, dh;
    if(sw >= sh){
        dw = APP_ICON_PX;
        dh = (sh * APP_ICON_PX + sw / 2) / sw;
    } else {
        dh = APP_ICON_PX;
        dw = (sw * APP_ICON_PX + sh / 2) / sh;
    }
    if(dw < 1) dw = 1;
    if(dh < 1) dh = 1;

    uint8_t *dst = malloc((size_t)dw * (size_t)dh * 4u);
    if(!dst) return NULL;
    for(int dy = 0; dy < dh; dy++){
        int y0 = (dy * sh) / dh;
        int y1 = ((dy + 1) * sh) / dh;
        if(y1 <= y0) y1 = y0 + 1;
        if(y1 > sh) y1 = sh;
        for(int dx = 0; dx < dw; dx++){
            int x0 = (dx * sw) / dw;
            int x1 = ((dx + 1) * sw) / dw;
            if(x1 <= x0) x1 = x0 + 1;
            if(x1 > sw) x1 = sw;
            uint64_t sum_b = 0, sum_g = 0, sum_r = 0, sum_a = 0, cnt = 0;
            for(int sy = y0; sy < y1; sy++){
                const uint8_t *row = src + (size_t)sy * (size_t)sw * 4u;
                for(int sx = x0; sx < x1; sx++){
                    const uint8_t *p = row + (size_t)sx * 4u;
                    uint64_t a = p[3];
                    sum_b += (uint64_t)p[0] * a;
                    sum_g += (uint64_t)p[1] * a;
                    sum_r += (uint64_t)p[2] * a;
                    sum_a += a;
                    cnt++;
                }
            }
            uint8_t *out = dst + ((size_t)dy * (size_t)dw + (size_t)dx) * 4u;
            if(sum_a > 0){
                out[0] = (uint8_t)((sum_b + sum_a / 2u) / sum_a);
                out[1] = (uint8_t)((sum_g + sum_a / 2u) / sum_a);
                out[2] = (uint8_t)((sum_r + sum_a / 2u) / sum_a);
            } else {
                out[0] = 0;
                out[1] = 0;
                out[2] = 0;
            }
            out[3] = cnt > 0 ? (uint8_t)((sum_a + cnt / 2u) / cnt) : 0;
        }
    }
    *out_w = dw;
    *out_h = dh;
    return dst;
}

static int write_text(const char *path, const char *s, mode_t mode){
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, mode);
    if(fd < 0) return -1;
    size_t n = strlen(s);
    ssize_t w = write(fd, s, n);
    close(fd);
    if(mode & 0111) chmod(path, mode);
    return w == (ssize_t)n ? 0 : -1;
}

static int copy_file(const char *src, const char *dst){
    int in = open(src, O_RDONLY);
    if(in < 0) return -1;
    int out = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if(out < 0){ close(in); return -1; }
    char buf[4096];
    ssize_t r;
    int ok = 1;
    while((r = read(in, buf, sizeof buf)) > 0){
        ssize_t off = 0;
        while(off < r){
            ssize_t w = write(out, buf + off, (size_t)(r - off));
            if(w <= 0){ ok = 0; break; }
            off += w;
        }
        if(!ok) break;
    }
    close(in);
    close(out);
    return ok && r == 0 ? 0 : -1;
}

static void rm_tree_best_effort(const char *root){
    char cmd[512];
    snprintf(cmd, sizeof cmd, "rm -rf '%s'", root);
    (void)system(cmd);
}

static void test_manifest_and_cache(void){
    char tmpl[] = "/tmp/diskos_tptest_XXXXXX";
    char *root = mkdtemp(tmpl);
    CHECK(root != NULL, "mkdtemp succeeded");
    if(!root) return;

    char sd[256], sd_root[260], reg[256], icon_dir[256], launch_dir[256];
    snprintf(sd, sizeof sd, "%s/sd", root);
    snprintf(sd_root, sizeof sd_root, "%s/sd/", root);
    snprintf(reg, sizeof reg, "%s/data/third_party_apps.json", root);
    snprintf(icon_dir, sizeof icon_dir, "%s/data/third_party_app", root);
    snprintf(launch_dir, sizeof launch_dir, "%s/run", root);
    mkdir(sd, 0755);
    char data_dir[256];
    snprintf(data_dir, sizeof data_dir, "%s/data", root);
    mkdir(data_dir, 0755);
    mkdir(launch_dir, 0755);

    tp_set_test_paths(reg, icon_dir, launch_dir, sd_root);

    const char *fixture_png = "../../app_pkg/icon.png";
    struct stat fst;
    CHECK(stat(fixture_png, &fst) == 0, "app_pkg/icon.png fixture present");

    /* 1. Explicit "icon": "custom.png" */
    char app1[300], exec1[320], json1[320], icon1[320];
    snprintf(app1, sizeof app1, "%s/app_explicit", sd);
    mkdir(app1, 0755);
    snprintf(exec1, sizeof exec1, "%s/run1", app1);
    snprintf(json1, sizeof json1, "%s/app.json", app1);
    snprintf(icon1, sizeof icon1, "%s/custom.png", app1);
    CHECK(write_text(exec1, "#!/bin/sh\n", 0755) == 0, "write app1 exec");
    CHECK(copy_file(fixture_png, icon1) == 0, "copy app1 icon");
    CHECK(write_text(json1,
        "{\"schema_version\":1,\"name\":\"App One\",\"executable\":\"run1\",\"icon\":\"custom.png\"}\n",
        0644) == 0, "write app1 json");

    tp_app_t inst;
    char err[128] = {0};
    CHECK(tp_apps_install_dir(app1, &inst, err, sizeof err) == 0, "install explicit-icon app");
    CHECK(inst.icon[0] != '\0', "explicit icon path populated");
    CHECK(access(inst.icon, R_OK) == 0, "explicit cached icon file exists");

    tp_app_t list[TP_APPS_MAX];
    int n = tp_apps_load(list, TP_APPS_MAX);
    CHECK(n == 1, "registry has 1 app after explicit install");
    if(n == 1){
        CHECK(!strcmp(list[0].icon, inst.icon), "loaded icon matches installed cached icon");
        CHECK(strstr(list[0].icon, icon_dir) == list[0].icon, "cached icon stored under icon_dir");
    }

    /* 2. Omitted "icon" in app.json with icon.png present */
    char app2[300], exec2[320], json2[320], icon2[320];
    snprintf(app2, sizeof app2, "%s/app_implicit", sd);
    mkdir(app2, 0755);
    snprintf(exec2, sizeof exec2, "%s/run2", app2);
    snprintf(json2, sizeof json2, "%s/app.json", app2);
    snprintf(icon2, sizeof icon2, "%s/icon.png", app2);
    CHECK(write_text(exec2, "#!/bin/sh\n", 0755) == 0, "write app2 exec");
    CHECK(copy_file(fixture_png, icon2) == 0, "copy app2 icon.png");
    CHECK(write_text(json2,
        "{\"schema_version\":1,\"name\":\"App Two\",\"executable\":\"run2\"}\n",
        0644) == 0, "write app2 json");

    memset(&inst, 0, sizeof inst);
    err[0] = '\0';
    CHECK(tp_apps_install_dir(app2, &inst, err, sizeof err) == 0, "install implicit-icon app");
    CHECK(inst.icon[0] != '\0', "implicit icon.png auto-discovered");
    CHECK(access(inst.icon, R_OK) == 0, "implicit cached icon file exists");

    /* 3. Missing / invalid icon -> succeeds with empty icon */
    char app3[300], exec3[320], json3[320], icon3[320];
    snprintf(app3, sizeof app3, "%s/app_badicon", sd);
    mkdir(app3, 0755);
    snprintf(exec3, sizeof exec3, "%s/run3", app3);
    snprintf(json3, sizeof json3, "%s/app.json", app3);
    snprintf(icon3, sizeof icon3, "%s/icon.png", app3);
    CHECK(write_text(exec3, "#!/bin/sh\n", 0755) == 0, "write app3 exec");
    CHECK(write_text(icon3, "not a png", 0644) == 0, "write corrupt icon.png");
    CHECK(write_text(json3,
        "{\"schema_version\":1,\"name\":\"App Three\",\"executable\":\"run3\"}\n",
        0644) == 0, "write app3 json");

    memset(&inst, 0, sizeof inst);
    err[0] = '\0';
    CHECK(tp_apps_install_dir(app3, &inst, err, sizeof err) == 0, "install invalid-icon app still succeeds");
    CHECK(inst.icon[0] == '\0', "invalid icon yields empty cached icon path");

    char app4[300], exec4[320], json4[320];
    snprintf(app4, sizeof app4, "%s/app_noicon", sd);
    mkdir(app4, 0755);
    snprintf(exec4, sizeof exec4, "%s/run4", app4);
    snprintf(json4, sizeof json4, "%s/app.json", app4);
    CHECK(write_text(exec4, "#!/bin/sh\n", 0755) == 0, "write app4 exec");
    CHECK(write_text(json4,
        "{\"schema_version\":1,\"name\":\"App Four\",\"executable\":\"run4\",\"icon\":\"missing.png\"}\n",
        0644) == 0, "write app4 json");

    memset(&inst, 0, sizeof inst);
    err[0] = '\0';
    CHECK(tp_apps_install_dir(app4, &inst, err, sizeof err) == 0, "install missing-icon app still succeeds");
    CHECK(inst.icon[0] == '\0', "missing icon yields empty cached icon path");

    /* 4. Uninstall removes entry from registry */
    CHECK(tp_apps_load(list, TP_APPS_MAX) == 4, "4 apps installed before uninstall");
    CHECK(tp_apps_is_installed(exec2) == 1, "app2 reported installed");
    CHECK(tp_apps_uninstall(exec2) == 0, "uninstall app2 succeeded");
    CHECK(tp_apps_is_installed(exec2) == 0, "app2 no longer installed");
    CHECK(tp_apps_load(list, TP_APPS_MAX) == 3, "3 apps remain after uninstall");

    rm_tree_best_effort(root);
}

static void test_icon_scale(void){
    int ow = 0, oh = 0;

    /* 1. 180x180 -> 48x48 */
    uint8_t *src180 = calloc(180u * 180u * 4u, 1);
    uint8_t *out = apps_icon_scale(src180, 180, 180, &ow, &oh);
    CHECK(out != NULL && ow == 48 && oh == 48, "180x180 scales to 48x48");
    free(out);
    free(src180);

    /* 2. 180x90 -> 48x24 */
    uint8_t *src_wide = calloc(180u * 90u * 4u, 1);
    out = apps_icon_scale(src_wide, 180, 90, &ow, &oh);
    CHECK(out != NULL && ow == 48 && oh == 24, "180x90 scales to 48x24");
    free(out);
    free(src_wide);

    /* 3. 32x32 passthrough */
    uint8_t *src32 = malloc(32u * 32u * 4u);
    for(size_t i = 0; i < 32u * 32u * 4u; i++) src32[i] = (uint8_t)(i & 255u);
    out = apps_icon_scale(src32, 32, 32, &ow, &oh);
    CHECK(out != NULL && ow == 32 && oh == 32, "32x32 keeps original dimensions");
    CHECK(out != NULL && memcmp(out, src32, 32u * 32u * 4u) == 0, "32x32 passthrough is exact copy");
    free(out);
    free(src32);

    /* 4. Alpha-weighted box filter prevents dark fringe from transparent black pixels */
    uint8_t *fringe = calloc(96u * 96u * 4u, 1);
    for(int y = 0; y < 96; y++){
        for(int x = 0; x < 96; x++){
            uint8_t *p = fringe + ((size_t)y * 96u + (size_t)x) * 4u;
            if((x & 1) == 0 && (y & 1) == 0){
                p[0] = 200; p[1] = 150; p[2] = 250; p[3] = 255; /* bright opaque */
            } else {
                p[0] = 0; p[1] = 0; p[2] = 0; p[3] = 0;         /* transparent black */
            }
        }
    }
    out = apps_icon_scale(fringe, 96, 96, &ow, &oh);
    CHECK(out != NULL && ow == 48 && oh == 48, "96x96 alpha test scales to 48x48");
    if(out){
        CHECK(out[0] == 200 && out[1] == 150 && out[2] == 250, "alpha-weighted RGB preserves bright color without dark fringe");
        CHECK(out[3] == 64, "average alpha rounds 255/4 to 64");
        free(out);
    }
    free(fringe);
}

int main(void){
    test_manifest_and_cache();
    test_icon_scale();
    if(fails){
        printf("thirdparty_apps_test: %d FAIL\n", fails);
        return 1;
    }
    printf("thirdparty_apps_test: PASS\n");
    return 0;
}
