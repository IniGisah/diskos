/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
#include "thirdparty_apps.h"
#define JSMN_STATIC
#include "jsmn.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *g_reg_path   = TP_REGISTRY_PATH;
static const char *g_icon_dir   = TP_ICON_DIR;
static const char *g_launch_dir = TP_LAUNCH_DIR;
static const char *g_sd_root    = TP_SD_ROOT;

#ifdef THIRDPARTY_TEST_PATHS
void tp_set_test_paths(const char *registry, const char *icon_dir,
                       const char *launch_dir, const char *sd_root){
    g_reg_path   = registry   ? registry   : TP_REGISTRY_PATH;
    g_icon_dir   = icon_dir   ? icon_dir   : TP_ICON_DIR;
    g_launch_dir = launch_dir ? launch_dir : TP_LAUNCH_DIR;
    g_sd_root    = sd_root    ? sd_root    : TP_SD_ROOT;
}
#endif

static void set_err(char *err, size_t cap, const char *msg){
    if(err && cap) snprintf(err, cap, "%s", msg ? msg : "error");
}

static int path_under_sd(const char *p){
    if(!p || !g_sd_root) return 0;
    size_t rl = strlen(g_sd_root);
    if(strncmp(p, g_sd_root, rl) != 0) return 0;
    return p[rl] != '\0' && p[rl] != '/';
}

/* Matches V2.73 mq_ui filename alphabet: [A-Za-z0-9._-], no traversal, non-empty. */
int tp_safe_filename(const char *name){
    if(!name || !name[0]) return 0;
    if(!strcmp(name, ".") || !strcmp(name, "..")) return 0;
    for(const unsigned char *p = (const unsigned char *)name; *p; p++){
        unsigned char c = *p;
        if(!(isalnum(c) || c == '.' || c == '_' || c == '-')) return 0;
    }
    return 1;
}

static int tok_eq(const char *js, const jsmntok_t *t, const char *s){
    size_t len = (size_t)(t->end - t->start);
    return t->type == JSMN_STRING && strlen(s) == len && strncmp(js + t->start, s, len) == 0;
}

/* Unescape JSON string token into out (cap > 0). Returns 0 on success, -1 on overflow/bad escape. */
static int tok_copy_str(const char *js, const jsmntok_t *t, char *out, size_t cap){
    if(t->type != JSMN_STRING || !out || cap == 0) return -1;
    size_t o = 0;
    for(int i = t->start; i < t->end; i++){
        char c = js[i];
        if(c == '\\'){
            if(++i >= t->end) return -1;
            switch(js[i]){
            case '"':  c = '"';  break;
            case '\\': c = '\\'; break;
            case '/':  c = '/';  break;
            case 'b':  c = '\b'; break;
            case 'f':  c = '\f'; break;
            case 'n':  c = '\n'; break;
            case 'r':  c = '\r'; break;
            case 't':  c = '\t'; break;
            default: return -1;
            }
        }
        if(o + 1 >= cap) return -1;
        out[o++] = c;
    }
    out[o] = '\0';
    return 0;
}

static int tok_int(const char *js, const jsmntok_t *t, int *out){
    if(t->type != JSMN_PRIMITIVE || !out) return -1;
    char buf[32];
    int len = t->end - t->start;
    if(len <= 0 || len >= (int)sizeof buf) return -1;
    memcpy(buf, js + t->start, (size_t)len);
    buf[len] = '\0';
    char *end = NULL;
    long v = strtol(buf, &end, 10);
    if(end == buf || *end != '\0') return -1;
    *out = (int)v;
    return 0;
}

static int tok_bool(const char *js, const jsmntok_t *t, int *out){
    if(t->type != JSMN_PRIMITIVE || !out) return -1;
    int len = t->end - t->start;
    if(len == 4 && !strncmp(js + t->start, "true", 4)){ *out = 1; return 0; }
    if(len == 5 && !strncmp(js + t->start, "false", 5)){ *out = 0; return 0; }
    return -1;
}

static int tok_skip(const jsmntok_t *toks, int ntok, int idx){
    if(idx >= ntok) return ntok;
    int end = toks[idx].end;
    idx++;
    while(idx < ntok && toks[idx].start < end) idx++;
    return idx;
}

static char *read_file_bounded(const char *path, size_t max_bytes, size_t *out_len){
    struct stat st;
    if(lstat(path, &st) != 0 || !S_ISREG(st.st_mode)) return NULL;
    if((size_t)st.st_size > max_bytes) return NULL;
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if(fd < 0) return NULL;
    size_t sz = (size_t)st.st_size;
    char *buf = malloc(sz + 1);
    if(!buf){ close(fd); return NULL; }
    size_t got = 0;
    while(got < sz){
        ssize_t r = read(fd, buf + got, sz - got);
        if(r < 0 && errno == EINTR) continue;
        if(r <= 0){ free(buf); close(fd); return NULL; }
        got += (size_t)r;
    }
    close(fd);
    buf[got] = '\0';
    if(out_len) *out_len = got;
    return buf;
}

static void json_write_escaped(FILE *f, const char *s){
    fputc('"', f);
    for(const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++){
        switch(*p){
        case '"':  fputs("\\\"", f); break;
        case '\\': fputs("\\\\", f); break;
        case '\b': fputs("\\b", f);  break;
        case '\f': fputs("\\f", f);  break;
        case '\n': fputs("\\n", f);  break;
        case '\r': fputs("\\r", f);  break;
        case '\t': fputs("\\t", f);  break;
        default:
            if(*p >= 0x20) fputc(*p, f);
            break;
        }
    }
    fputc('"', f);
}

static void mkdir_p_parent(const char *path){
    char tmp[TP_PATH_MAX];
    snprintf(tmp, sizeof tmp, "%s", path);
    for(char *p = tmp + 1; *p; p++){
        if(*p == '/'){
            *p = '\0';
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
}

static int validate_png_header(const char *path, int max_w, int max_h){
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if(fd < 0) return 0;
    unsigned char hdr[24];
    ssize_t n = read(fd, hdr, sizeof hdr);
    close(fd);
    if(n != (ssize_t)sizeof hdr) return 0;
    static const unsigned char PNG_SIG[8] = { 0x89,'P','N','G',0x0D,0x0A,0x1A,0x0A };
    if(memcmp(hdr, PNG_SIG, 8) != 0) return 0;
    if(memcmp(hdr + 12, "IHDR", 4) != 0) return 0;
    unsigned w = ((unsigned)hdr[16]<<24)|((unsigned)hdr[17]<<16)|((unsigned)hdr[18]<<8)|hdr[19];
    unsigned h = ((unsigned)hdr[20]<<24)|((unsigned)hdr[21]<<16)|((unsigned)hdr[22]<<8)|hdr[23];
    return w > 0 && h > 0 && (int)w <= max_w && (int)h <= max_h;
}

static unsigned fnv1a(const char *s){
    unsigned h = 2166136261u;
    for(const unsigned char *p = (const unsigned char *)s; *p; p++){
        h ^= *p;
        h *= 16777619u;
    }
    return h;
}

static int copy_icon_cached(const char *src, char *dst, size_t dst_cap){
    if(!src || !src[0] || !validate_png_header(src, 180, 180)) return -1;
    mkdir_p_parent(g_icon_dir);
    mkdir(g_icon_dir, 0755);
    snprintf(dst, dst_cap, "%s/%08x.png", g_icon_dir, fnv1a(src));
    char tmp[TP_ICON_MAX + 16];
    snprintf(tmp, sizeof tmp, "%s.XXXXXX", dst);
    int in = open(src, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if(in < 0) return -1;
    struct stat st;
    if(fstat(in, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 || st.st_size > 262144){
        close(in);
        return -1;
    }
    int out = mkstemp(tmp);
    if(out < 0){ close(in); return -1; }
    char buf[8192];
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
    if(!ok){ unlink(tmp); dst[0] = '\0'; return -1; }
    chmod(tmp, 0644);
    if(rename(tmp, dst) != 0){ unlink(tmp); dst[0] = '\0'; return -1; }
    return 0;
}

int tp_parse_manifest_dir(const char *app_dir, tp_manifest_t *out, char *err, size_t errcap){
    if(!app_dir || !out){ set_err(err, errcap, "Invalid arguments"); return -1; }
    memset(out, 0, sizeof *out);
    out->self_audio = 1;
    out->power_manage = 1;
    out->long_press_exit = 1;

    char canon_dir[PATH_MAX];
    if(!realpath(app_dir, canon_dir) || !path_under_sd(canon_dir)){
        set_err(err, errcap, "App folder must be on the SD card");
        return -1;
    }
    struct stat dst;
    if(lstat(canon_dir, &dst) != 0 || !S_ISDIR(dst.st_mode)){
        set_err(err, errcap, "App folder not found");
        return -1;
    }

    char mpath[PATH_MAX + 16];
    snprintf(mpath, sizeof mpath, "%s/app.json", canon_dir);
    size_t len = 0;
    char *js = read_file_bounded(mpath, 16384, &len);
    if(!js){
        set_err(err, errcap, "Missing or unreadable app.json");
        return -1;
    }

    jsmn_parser p;
    jsmntok_t toks[128];
    jsmn_init(&p);
    int n = jsmn_parse(&p, js, len, toks, 128);
    if(n < 1 || toks[0].type != JSMN_OBJECT){
        free(js);
        set_err(err, errcap, "Invalid app.json syntax");
        return -1;
    }

    int have_schema = 0, have_exec = 0;
    char icon_rel[TP_NAME_MAX] = {0};
    char mode_str[32] = {0};
    char pm_str[8] = {0};
    char lp_str[8] = {0};

    int i = 1;
    while(i < n && toks[i].start < toks[0].end){
        jsmntok_t *k = &toks[i];
        int vi = i + 1;
        if(vi >= n) break;
        jsmntok_t *v = &toks[vi];
        if(tok_eq(js, k, "schema_version")){
            if(tok_int(js, v, &out->schema_version) != 0){ free(js); set_err(err, errcap, "Bad schema_version"); return -1; }
            have_schema = 1;
        } else if(tok_eq(js, k, "executable")){
            if(tok_copy_str(js, v, out->executable, sizeof out->executable) != 0){ free(js); set_err(err, errcap, "Bad executable"); return -1; }
            have_exec = 1;
        } else if(tok_eq(js, k, "name")){
            (void)tok_copy_str(js, v, out->name, sizeof out->name);
        } else if(tok_eq(js, k, "icon")){
            (void)tok_copy_str(js, v, icon_rel, sizeof icon_rel);
        } else if(tok_eq(js, k, "audio_mode")){
            (void)tok_copy_str(js, v, mode_str, sizeof mode_str);
        } else if(tok_eq(js, k, "power_manage")){
            if(v->type == JSMN_STRING) (void)tok_copy_str(js, v, pm_str, sizeof pm_str);
            else (void)tok_bool(js, v, &out->power_manage);
        } else if(tok_eq(js, k, "long_press_exit")){
            if(v->type == JSMN_STRING) (void)tok_copy_str(js, v, lp_str, sizeof lp_str);
            else (void)tok_bool(js, v, &out->long_press_exit);
        }
        i = tok_skip(toks, n, vi);
    }
    free(js);

    if(!have_schema || out->schema_version != 1){
        set_err(err, errcap, "Unsupported schema_version (expected 1)");
        return -1;
    }
    if(!have_exec || !tp_safe_filename(out->executable)){
        set_err(err, errcap, "Invalid executable filename in app.json");
        return -1;
    }
    if(mode_str[0]){
        if(!strcmp(mode_str, "self")) out->self_audio = 1;
        else if(!strcmp(mode_str, "managed")) out->self_audio = 0;
        else { set_err(err, errcap, "Invalid audio_mode (expected self or managed)"); return -1; }
    }
    if(pm_str[0]){
        if(!strcmp(pm_str, "y")) out->power_manage = 1;
        else if(!strcmp(pm_str, "n")) out->power_manage = 0;
        else { set_err(err, errcap, "Invalid power_manage (expected y or n)"); return -1; }
    }
    if(lp_str[0]){
        if(!strcmp(lp_str, "y")) out->long_press_exit = 1;
        else if(!strcmp(lp_str, "n")) out->long_press_exit = 0;
        else { set_err(err, errcap, "Invalid long_press_exit (expected y or n)"); return -1; }
    }

    char raw_exec[PATH_MAX + TP_NAME_MAX + 4];
    snprintf(raw_exec, sizeof raw_exec, "%s/%s", canon_dir, out->executable);
    struct stat est;
    if(lstat(raw_exec, &est) != 0 || !S_ISREG(est.st_mode)){
        set_err(err, errcap, "Executable missing or not a regular file");
        return -1;
    }
    if(access(raw_exec, X_OK) != 0){
        set_err(err, errcap, "App binary is not executable");
        return -1;
    }
    char canon_exec[PATH_MAX];
    if(!realpath(raw_exec, canon_exec) || !path_under_sd(canon_exec) || strcmp(canon_exec, raw_exec) != 0){
        set_err(err, errcap, "Executable path escapes SD card or uses symlinks");
        return -1;
    }

    if(strlen(canon_dir) >= sizeof out->dir || strlen(canon_exec) >= sizeof out->exec_path){
        set_err(err, errcap, "App path too long");
        return -1;
    }
    memcpy(out->dir, canon_dir, strlen(canon_dir) + 1);
    memcpy(out->exec_path, canon_exec, strlen(canon_exec) + 1);
    if(!out->name[0]){
        const char *base = strrchr(canon_dir, '/');
        snprintf(out->name, sizeof out->name, "%s", (base && base[1]) ? base + 1 : out->executable);
    }
    const char *icon_pick = icon_rel[0] ? icon_rel : "icon.png";
    if(tp_safe_filename(icon_pick)){
        char raw_icon[PATH_MAX + TP_NAME_MAX + 4];
        int il = snprintf(raw_icon, sizeof raw_icon, "%s/%s", canon_dir, icon_pick);
        if(il > 0 && (size_t)il < sizeof out->icon_src && validate_png_header(raw_icon, 180, 180)){
            memcpy(out->icon_src, raw_icon, (size_t)il + 1);
        }
    }
    return 0;
}

int tp_apps_load(tp_app_t *out, int cap){
    if(!out || cap <= 0) return 0;
    size_t len = 0;
    char *js = read_file_bounded(g_reg_path, 131072, &len);
    if(!js) return 0;

    jsmn_parser p;
    jsmntok_t toks[512];
    jsmn_init(&p);
    int n = jsmn_parse(&p, js, len, toks, 512);
    if(n < 1 || toks[0].type != JSMN_ARRAY){
        free(js);
        return 0;
    }

    int count = 0;
    int idx = 1;
    while(idx < n && toks[idx].start < toks[0].end && count < cap){
        if(toks[idx].type != JSMN_OBJECT){
            idx = tok_skip(toks, n, idx);
            continue;
        }
        int obj_end = toks[idx].end;
        tp_app_t a;
        memset(&a, 0, sizeof a);
        a.self_audio = 1;
        a.power_manage = 1;
        a.long_press_exit = 1;

        int j = idx + 1;
        while(j < n && toks[j].start < obj_end){
            jsmntok_t *k = &toks[j];
            int vj = j + 1;
            if(vj >= n) break;
            jsmntok_t *v = &toks[vj];
            if(tok_eq(js, k, "path"))            (void)tok_copy_str(js, v, a.path, sizeof a.path);
            else if(tok_eq(js, k, "name"))       (void)tok_copy_str(js, v, a.name, sizeof a.name);
            else if(tok_eq(js, k, "icon"))       (void)tok_copy_str(js, v, a.icon, sizeof a.icon);
            else if(tok_eq(js, k, "self_audio")) (void)tok_bool(js, v, &a.self_audio);
            else if(tok_eq(js, k, "power_manage"))    (void)tok_bool(js, v, &a.power_manage);
            else if(tok_eq(js, k, "long_press_exit")) (void)tok_bool(js, v, &a.long_press_exit);
            j = tok_skip(toks, n, vj);
        }
        if(a.path[0] && path_under_sd(a.path)){
            if(!a.name[0]){
                const char *base = strrchr(a.path, '/');
                snprintf(a.name, sizeof a.name, "%s", (base && base[1]) ? base + 1 : "App");
            }
            out[count++] = a;
        }
        idx = j;
    }
    free(js);
    return count;
}

int tp_apps_save(const tp_app_t *apps, int count){
    mkdir_p_parent(g_reg_path);
    char tmp[TP_PATH_MAX + 16];
    snprintf(tmp, sizeof tmp, "%s.XXXXXX", g_reg_path);
    int fd = mkstemp(tmp);
    if(fd < 0) return -1;
    FILE *f = fdopen(fd, "w");
    if(!f){ close(fd); unlink(tmp); return -1; }

    fputs("[\n", f);
    for(int i = 0; i < count; i++){
        fputs("  {\n    \"path\": ", f);
        json_write_escaped(f, apps[i].path);
        fputs(",\n    \"name\": ", f);
        json_write_escaped(f, apps[i].name);
        fputs(",\n    \"icon\": ", f);
        json_write_escaped(f, apps[i].icon);
        fprintf(f, ",\n    \"self_audio\": %s,\n    \"power_manage\": %s,\n    \"long_press_exit\": %s\n  }%s\n",
                apps[i].self_audio ? "true" : "false",
                apps[i].power_manage ? "true" : "false",
                apps[i].long_press_exit ? "true" : "false",
                (i + 1 < count) ? "," : "");
    }
    fputs("]\n", f);
    int ok = fflush(f) == 0 && fsync(fileno(f)) == 0;
    if(fclose(f) != 0) ok = 0;
    if(!ok){ unlink(tmp); return -1; }
    chmod(tmp, 0644);
    if(rename(tmp, g_reg_path) != 0){ unlink(tmp); return -1; }
    return 0;
}

int tp_apps_install_dir(const char *app_dir, tp_app_t *installed, char *err, size_t errcap){
    tp_manifest_t m;
    if(tp_parse_manifest_dir(app_dir, &m, err, errcap) != 0) return -1;

    tp_app_t list[TP_APPS_MAX];
    int n = tp_apps_load(list, TP_APPS_MAX);
    int slot = -1;
    for(int i = 0; i < n; i++){
        if(!strcmp(list[i].path, m.exec_path)){ slot = i; break; }
    }
    if(slot < 0){
        if(n >= TP_APPS_MAX){
            set_err(err, errcap, "Maximum number of apps reached");
            return -1;
        }
        slot = n++;
    }

    tp_app_t entry;
    memset(&entry, 0, sizeof entry);
    snprintf(entry.path, sizeof entry.path, "%s", m.exec_path);
    snprintf(entry.name, sizeof entry.name, "%s", m.name);
    entry.self_audio = m.self_audio;
    entry.power_manage = m.power_manage;
    entry.long_press_exit = m.long_press_exit;
    if(m.icon_src[0]){
        (void)copy_icon_cached(m.icon_src, entry.icon, sizeof entry.icon);
    }
    list[slot] = entry;
    if(tp_apps_save(list, n) != 0){
        set_err(err, errcap, "Failed to update third_party_apps.json");
        return -1;
    }
    if(installed) *installed = entry;
    return 0;
}

int tp_apps_uninstall(const char *exec_path){
    if(!exec_path || !exec_path[0]) return -1;
    tp_app_t list[TP_APPS_MAX];
    int n = tp_apps_load(list, TP_APPS_MAX);
    int out = 0, removed = 0;
    for(int i = 0; i < n; i++){
        if(!strcmp(list[i].path, exec_path)){ removed = 1; continue; }
        list[out++] = list[i];
    }
    if(!removed) return 0;
    return tp_apps_save(list, out);
}

int tp_apps_is_installed(const char *exec_path){
    if(!exec_path || !exec_path[0]) return 0;
    tp_app_t list[TP_APPS_MAX];
    int n = tp_apps_load(list, TP_APPS_MAX);
    for(int i = 0; i < n; i++){
        if(!strcmp(list[i].path, exec_path)) return 1;
    }
    return 0;
}

int tp_app_write_launch_request(const tp_app_t *app, char *err, size_t errcap){
    if(!app || !app->path[0]){ set_err(err, errcap, "Invalid app"); return -1; }
    if(!path_under_sd(app->path)){
        set_err(err, errcap, "App path is outside SD card");
        return -1;
    }
    struct stat st;
    if(lstat(app->path, &st) != 0 || !S_ISREG(st.st_mode) || access(app->path, X_OK) != 0){
        set_err(err, errcap, "App unavailable on SD card");
        return -1;
    }
    char dir_check[TP_PATH_MAX];
    if(!realpath(app->path, dir_check) || strcmp(dir_check, app->path) != 0){
        set_err(err, errcap, "App path uses symlinks");
        return -1;
    }
    if(mkdir(g_launch_dir, 0700) != 0 && errno != EEXIST){
        set_err(err, errcap, "Launch directory unavailable");
        return -1;
    }

    char tmp[TP_PATH_MAX], dst[TP_PATH_MAX];
    snprintf(dst, sizeof dst, "%s/launch", g_launch_dir);
    snprintf(tmp, sizeof tmp, "%s/launch.XXXXXX", g_launch_dir);
    int fd = mkstemp(tmp);
    if(fd < 0){ set_err(err, errcap, "Failed to create launch request"); return -1; }
    FILE *f = fdopen(fd, "w");
    if(!f){ close(fd); unlink(tmp); set_err(err, errcap, "Failed to open launch request"); return -1; }

    fprintf(f, "%s\n%s\n%s\n%s\n",
            app->path,
            app->self_audio ? "self" : "managed",
            app->power_manage ? "y" : "n",
            app->long_press_exit ? "y" : "n");
    int ok = fflush(f) == 0 && fsync(fileno(f)) == 0;
    if(fclose(f) != 0) ok = 0;
    if(!ok){ unlink(tmp); set_err(err, errcap, "Failed to write launch request"); return -1; }
    if(rename(tmp, dst) != 0){ unlink(tmp); set_err(err, errcap, "Failed to commit launch request"); return -1; }
    return 0;
}
