/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
#ifndef THIRDPARTY_APPS_H
#define THIRDPARTY_APPS_H

#include <stddef.h>

/* FiiO Snowsky DISC V2.73 third-party app protocol (verified from V2.73 fiio_init.sh + mq_ui).
 * Registry JSON: /usr/data/fiio/third_party_apps.json (array of objects):
 *   { "path": "/tmp/sdcard/.../<exec>", "name": "...", "icon": "/usr/data/fiio/third_party_app/...",
 *     "self_audio": true|false, "power_manage": true|false, "long_press_exit": true|false }
 * Launch request: /run/fiio-apps/launch (4 lines, atomic write + rename):
 *   <exec_path>\n<self|managed>\n<y|n>\n<y|n>\n
 */

#define TP_APPS_MAX       32
#define TP_PATH_MAX       320
#define TP_NAME_MAX       128
#define TP_ICON_MAX       320

#define TP_REGISTRY_PATH  "/usr/data/fiio/third_party_apps.json"
#define TP_ICON_DIR       "/usr/data/fiio/third_party_app"
#define TP_LAUNCH_DIR     "/run/fiio-apps"
#define TP_LAUNCH_PATH    "/run/fiio-apps/launch"
#define TP_SD_ROOT        "/tmp/sdcard/"

typedef struct {
    char path[TP_PATH_MAX];      /* canonical executable path under /tmp/sdcard/ */
    char name[TP_NAME_MAX];      /* display name */
    char icon[TP_ICON_MAX];      /* cached icon PNG path under TP_ICON_DIR (may be empty) */
    int  self_audio;             /* 1 = "self", 0 = "managed" */
    int  power_manage;           /* 1 = "y", 0 = "n" */
    int  long_press_exit;        /* 1 = "y", 0 = "n" */
} tp_app_t;

typedef struct {
    int  schema_version;
    char dir[TP_PATH_MAX];       /* app directory on SD */
    char executable[TP_NAME_MAX];/* validated relative filename inside dir */
    char exec_path[TP_PATH_MAX]; /* canonical full path under /tmp/sdcard/ */
    char name[TP_NAME_MAX];      /* display name (fallback: dir basename) */
    char icon_src[TP_PATH_MAX];  /* optional validated icon path in dir (may be empty) */
    int  self_audio;
    int  power_manage;
    int  long_press_exit;
} tp_manifest_t;

#ifdef THIRDPARTY_TEST_PATHS
void tp_set_test_paths(const char *registry, const char *icon_dir,
                       const char *launch_dir, const char *sd_root);
#endif

/* Pure/OS helpers (host-testable without LVGL). */
int tp_safe_filename(const char *name);
int tp_parse_manifest_dir(const char *app_dir, tp_manifest_t *out, char *err, size_t errcap);
int tp_apps_load(tp_app_t *out, int cap);
int tp_apps_save(const tp_app_t *apps, int count);
int tp_apps_install_dir(const char *app_dir, tp_app_t *installed, char *err, size_t errcap);
int tp_apps_uninstall(const char *exec_path);
int tp_apps_is_installed(const char *exec_path);
int tp_app_write_launch_request(const tp_app_t *app, char *err, size_t errcap);

#endif /* THIRDPARTY_APPS_H */
