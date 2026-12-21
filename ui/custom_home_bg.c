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
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define HOME_BG_DIM       360u
#define HOME_BG_BGRA_SIZE (HOME_BG_DIM * HOME_BG_DIM * 4u) /* 518400 bytes */
#define HOME_BG_BMP_HDR   54u
#define HOME_BG_BMP_DATA  (HOME_BG_DIM * HOME_BG_DIM * 3u) /* 388800 bytes (row 1080, 4-byte aligned) */
#define HOME_BG_BMP_SIZE  (HOME_BG_BMP_HDR + HOME_BG_BMP_DATA) /* 388854 bytes */

extern void home_set_backdrop(const char *src);
extern void home_refresh_custom_bg(void);
extern void ui_toast(const char *msg);

static int g_bg_cached_ok = 0;
static int g_bg_enabled = 0;
static int g_bg_overlay = 40;
static int g_lazy_failed = 0;
static time_t g_lazy_fail_mtime = 0;
static off_t g_lazy_fail_size = 0;

static void ensure_fiio_dir(void){
    mkdir("/usr/data/fiio", 0755);
}

static int write_all(int fd, const void *buf, size_t len){
    const unsigned char *p = (const unsigned char *)buf;
    while(len > 0){
        ssize_t w = write(fd, p, len);
        if(w < 0 && errno == EINTR) continue;
        if(w <= 0) return -1;
        p += (size_t)w;
        len -= (size_t)w;
    }
    return 0;
}

static int read_all(int fd, void *buf, size_t len){
    unsigned char *p = (unsigned char *)buf;
    while(len > 0){
        ssize_t r = read(fd, p, len);
        if(r < 0 && errno == EINTR) continue;
        if(r <= 0) return -1;
        p += (size_t)r;
        len -= (size_t)r;
    }
    return 0;
}

static void put_le16(unsigned char *p, uint16_t v){
    p[0] = (unsigned char)(v & 0xFFu);
    p[1] = (unsigned char)((v >> 8) & 0xFFu);
}

static void put_le32(unsigned char *p, uint32_t v){
    p[0] = (unsigned char)(v & 0xFFu);
    p[1] = (unsigned char)((v >> 8) & 0xFFu);
    p[2] = (unsigned char)((v >> 16) & 0xFFu);
    p[3] = (unsigned char)((v >> 24) & 0xFFu);
}

static void put_be32(unsigned char *p, uint32_t v){
    p[0] = (unsigned char)((v >> 24) & 0xFFu);
    p[1] = (unsigned char)((v >> 16) & 0xFFu);
    p[2] = (unsigned char)((v >> 8) & 0xFFu);
    p[3] = (unsigned char)(v & 0xFFu);
}

static uint32_t crc32_update(uint32_t crc, const unsigned char *data, size_t len){
    static uint32_t tbl[256];
    static int init = 0;
    if(!init){
        for(uint32_t i = 0; i < 256; i++){
            uint32_t c = i;
            for(int j = 0; j < 8; j++) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            tbl[i] = c;
        }
        init = 1;
    }
    for(size_t i = 0; i < len; i++) crc = tbl[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
    return crc;
}

static uint32_t adler32_update(uint32_t adler, const unsigned char *data, size_t len){
    uint32_t s1 = adler & 0xFFFFu;
    uint32_t s2 = (adler >> 16) & 0xFFFFu;
    for(size_t i = 0; i < len; i++){
        s1 += data[i];
        if(s1 >= 65521u) s1 -= 65521u;
        s2 += s1;
        if(s2 >= 65521u) s2 -= 65521u;
    }
    return (s2 << 16) | s1;
}

static int png_write_chunk(int fd, const char type[4], const unsigned char *data, uint32_t len){
    unsigned char hdr[8];
    put_be32(hdr, len);
    memcpy(hdr + 4, type, 4);
    uint32_t crc = 0xFFFFFFFFu;
    crc = crc32_update(crc, (const unsigned char *)type, 4);
    if(len > 0) crc = crc32_update(crc, data, len);
    crc ^= 0xFFFFFFFFu;
    unsigned char crc_be[4];
    put_be32(crc_be, crc);
    if(write_all(fd, hdr, 8) != 0) return -1;
    if(len > 0 && write_all(fd, data, len) != 0) return -1;
    return write_all(fd, crc_be, 4);
}

static int write_bmp360_atomic(const unsigned char *bgra, const char *dst){
    char tmp[320];
    snprintf(tmp, sizeof tmp, "%s.tmp", dst);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0644);
    if(fd < 0) return -1;

    unsigned char hdr[HOME_BG_BMP_HDR];
    memset(hdr, 0, sizeof hdr);
    hdr[0] = 'B';
    hdr[1] = 'M';
    put_le32(hdr + 2, HOME_BG_BMP_SIZE);
    put_le32(hdr + 10, HOME_BG_BMP_HDR);
    put_le32(hdr + 14, 40u);
    put_le32(hdr + 18, HOME_BG_DIM);
    put_le32(hdr + 22, HOME_BG_DIM); /* positive = bottom-up */
    put_le16(hdr + 26, 1u);
    put_le16(hdr + 28, 24u);
    put_le32(hdr + 34, HOME_BG_BMP_DATA);

    int ok = write_all(fd, hdr, sizeof hdr) == 0;
    unsigned char row[HOME_BG_DIM * 3u];
    for(int y = (int)HOME_BG_DIM - 1; ok && y >= 0; y--){
        const unsigned char *src = bgra + (size_t)y * HOME_BG_DIM * 4u;
        for(unsigned x = 0; x < HOME_BG_DIM; x++){
            row[x * 3u + 0u] = src[x * 4u + 0u]; /* B */
            row[x * 3u + 1u] = src[x * 4u + 1u]; /* G */
            row[x * 3u + 2u] = src[x * 4u + 2u]; /* R */
        }
        if(write_all(fd, row, sizeof row) != 0) ok = 0;
    }
    if(ok && fsync(fd) != 0) ok = 0;
    if(close(fd) != 0) ok = 0;
    if(!ok){ unlink(tmp); return -1; }
    chmod(tmp, 0644);
    if(rename(tmp, dst) != 0){ unlink(tmp); return -1; }
    return 0;
}

static int write_png360_atomic(const unsigned char *bgra, const char *dst){
    const size_t row_bytes = 1u + HOME_BG_DIM * 3u;
    const size_t raw_size = (size_t)HOME_BG_DIM * row_bytes;
    unsigned char *raw = (unsigned char *)malloc(raw_size);
    if(!raw) return -1;

    for(unsigned y = 0; y < HOME_BG_DIM; y++){
        unsigned char *out = raw + (size_t)y * row_bytes;
        const unsigned char *src = bgra + (size_t)y * HOME_BG_DIM * 4u;
        out[0] = 0; /* filter: None */
        for(unsigned x = 0; x < HOME_BG_DIM; x++){
            out[1u + x * 3u + 0u] = src[x * 4u + 2u]; /* R */
            out[1u + x * 3u + 1u] = src[x * 4u + 1u]; /* G */
            out[1u + x * 3u + 2u] = src[x * 4u + 0u]; /* B */
        }
    }

    size_t nblocks = (raw_size + 65534u) / 65535u;
    size_t zsize = 2u + nblocks * 5u + raw_size + 4u;
    unsigned char *zbuf = (unsigned char *)malloc(zsize);
    if(!zbuf){ free(raw); return -1; }

    size_t zp = 0;
    zbuf[zp++] = 0x78u;
    zbuf[zp++] = 0x01u;
    uint32_t adler = 1u;
    size_t off = 0;
    while(off < raw_size){
        size_t chunk = raw_size - off;
        if(chunk > 65535u) chunk = 65535u;
        int last = (off + chunk == raw_size) ? 1 : 0;
        zbuf[zp++] = (unsigned char)last;
        put_le16(zbuf + zp, (uint16_t)chunk); zp += 2;
        put_le16(zbuf + zp, (uint16_t)(~chunk & 0xFFFFu)); zp += 2;
        memcpy(zbuf + zp, raw + off, chunk);
        zp += chunk;
        adler = adler32_update(adler, raw + off, chunk);
        off += chunk;
    }
    put_be32(zbuf + zp, adler); zp += 4;
    free(raw);

    char tmp[320];
    snprintf(tmp, sizeof tmp, "%s.tmp", dst);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0644);
    if(fd < 0){ free(zbuf); return -1; }

    static const unsigned char sig[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };
    unsigned char ihdr[13];
    put_be32(ihdr, HOME_BG_DIM);
    put_be32(ihdr + 4, HOME_BG_DIM);
    ihdr[8] = 8; /* bit depth */
    ihdr[9] = 2; /* truecolor RGB */
    ihdr[10] = 0; /* deflate */
    ihdr[11] = 0; /* filter */
    ihdr[12] = 0; /* no interlace */

    int ok = write_all(fd, sig, sizeof sig) == 0 &&
             png_write_chunk(fd, "IHDR", ihdr, sizeof ihdr) == 0 &&
             png_write_chunk(fd, "IDAT", zbuf, (uint32_t)zp) == 0 &&
             png_write_chunk(fd, "IEND", NULL, 0) == 0;
    free(zbuf);
    if(ok && fsync(fd) != 0) ok = 0;
    if(close(fd) != 0) ok = 0;
    if(!ok){ unlink(tmp); return -1; }
    chmod(tmp, 0644);
    if(rename(tmp, dst) != 0){ unlink(tmp); return -1; }
    return 0;
}

static const char *find_artdec_bin(void){
    const char *first = getenv("DISKOS_APP_MODE") ? "/tmp/diskos-app/bin/diskos-artdec" : "/opt/diskos/bin/diskos-artdec";
    const char *second = getenv("DISKOS_APP_MODE") ? "/opt/diskos/bin/diskos-artdec" : "/tmp/diskos-app/bin/diskos-artdec";
    if(access(first, X_OK) == 0) return first;
    if(access(second, X_OK) == 0) return second;
    return NULL;
}

static int file_is_jpeg(const char *path){
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if(fd < 0) return 0;
    unsigned char b[3] = {0};
    ssize_t n = read(fd, b, sizeof b);
    close(fd);
    return n == 3 && b[0] == 0xFF && b[1] == 0xD8 && b[2] == 0xFF;
}

static int run_artdec_saver(const char *artdec, const char *src, unsigned char *bgra_out, int *out_rc){
    if(out_rc) *out_rc = -1;
    char tmp_bgra[] = "/tmp/.diskos-homebg-XXXXXX";
    int tfd = mkstemp(tmp_bgra);
    if(tfd < 0) return -1;
    close(tfd);
    unlink(tmp_bgra); /* diskos-artdec saver creates outfile exclusively */

    pid_t pid = fork();
    if(pid < 0) return -1;
    if(pid == 0){
        /* Close inherited fds so diskos-artdec's RLIMIT_NOFILE=16 never hits EMFILE. */
        for(int fd = 3; fd < 64; fd++) close(fd);
        execl(artdec, "diskos-artdec", "saver", src, tmp_bgra, (char *)NULL);
        _exit(127);
    }
    int status = 0;
    while(waitpid(pid, &status, 0) < 0 && errno == EINTR){}
    int rc = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    if(out_rc) *out_rc = rc;
    if(rc != 0){
        fprintf(stderr, "home_bg: artdec failed for %s (status=0x%x rc=%d)\n", src, status, rc);
        unlink(tmp_bgra);
        return -1;
    }

    int fd = open(tmp_bgra, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if(fd < 0){ unlink(tmp_bgra); return -1; }
    struct stat st;
    int ok = fstat(fd, &st) == 0 && S_ISREG(st.st_mode) &&
             st.st_size == (off_t)HOME_BG_BGRA_SIZE &&
             read_all(fd, bgra_out, HOME_BG_BGRA_SIZE) == 0;
    close(fd);
    unlink(tmp_bgra);
    return ok ? 0 : -1;
}

static int djpeg_downscale_to_bmp(const char *src, const char *dst_bmp){
    if(access("/usr/bin/djpeg", X_OK) != 0) return -1;
    pid_t pid = fork();
    if(pid < 0) return -1;
    if(pid == 0){
        for(int fd = 3; fd < 64; fd++) close(fd);
        struct rlimit core = { 0, 0 };
        struct rlimit fsz  = { 16u << 20, 16u << 20 };
        struct rlimit as   = { 76u << 20, 76u << 20 };
        (void)setrlimit(RLIMIT_CORE, &core);
        (void)setrlimit(RLIMIT_FSIZE, &fsz);
        (void)setrlimit(RLIMIT_AS, &as);
        execl("/usr/bin/djpeg", "djpeg", "-scale", "1/4", "-bmp", "-maxmemory", "52000",
              "-outfile", dst_bmp, src, (char *)NULL);
        _exit(127);
    }
    int status = 0;
    while(waitpid(pid, &status, 0) < 0 && errno == EINTR){}
    if(!WIFEXITED(status) || WEXITSTATUS(status) != 0){
        fprintf(stderr, "home_bg: djpeg fallback failed for %s (status=0x%x)\n", src, status);
        unlink(dst_bmp);
        return -1;
    }
    return 0;
}

static int render_bgra_via_artdec(const char *src, unsigned char *bgra_out, int *out_rc){
    if(out_rc) *out_rc = -1;
    const char *artdec = find_artdec_bin();
    if(!artdec){
        fprintf(stderr, "home_bg: diskos-artdec not found\n");
        return -1;
    }

    int rc = -1;
    if(run_artdec_saver(artdec, src, bgra_out, &rc) == 0){
        if(out_rc) *out_rc = 0;
        return 0;
    }

    /* Fallback for large progressive JPEGs that exceed artdec's 52 MiB budget:
     * use stock /usr/bin/djpeg DCT 1/4 downscale to a temp BMP, then render to 360x360 BGRA. */
    if(rc == 6 && file_is_jpeg(src) && access("/usr/bin/djpeg", X_OK) == 0){
        char tmp_bmp[] = "/tmp/.diskos-djpeg-XXXXXX";
        int bfd = mkstemp(tmp_bmp);
        if(bfd >= 0){
            close(bfd);
            unlink(tmp_bmp);
            if(djpeg_downscale_to_bmp(src, tmp_bmp) == 0){
                int rc2 = -1;
                int ok = (run_artdec_saver(artdec, tmp_bmp, bgra_out, &rc2) == 0);
                unlink(tmp_bmp);
                if(ok){
                    if(out_rc) *out_rc = 0;
                    return 0;
                }
            } else {
                unlink(tmp_bmp);
            }
        }
    }

    if(out_rc) *out_rc = rc;
    return -1;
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
        if(write_all(out, buf, (size_t)r) != 0){ ok = 0; break; }
    }
    close(in);
    if(ok && fsync(out) != 0) ok = 0;
    if(close(out) != 0) ok = 0;
    if(!ok){ unlink(tmp); return -1; }
    chmod(tmp, 0644);
    if(rename(tmp, dst) != 0){ unlink(tmp); return -1; }
    return 0;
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
    struct stat bmp_st, png_st;
    int bmp_ok = lstat(HOME_BG_BMP_PATH, &bmp_st) == 0 &&
                 S_ISREG(bmp_st.st_mode) &&
                 bmp_st.st_size == (off_t)HOME_BG_BMP_SIZE;
    int png_ok = lstat(HOME_BG_IMG_PATH, &png_st) == 0 &&
                 S_ISREG(png_st.st_mode) &&
                 png_st.st_size > 24;

    if(png_ok && (!bmp_ok || bmp_st.st_mtime < png_st.st_mtime)){
        if(!(g_lazy_failed && g_lazy_fail_mtime == png_st.st_mtime && g_lazy_fail_size == png_st.st_size)){
            unsigned char *bgra = (unsigned char *)malloc(HOME_BG_BGRA_SIZE);
            if(bgra){
                if(render_bgra_via_artdec(HOME_BG_IMG_PATH, bgra, NULL) == 0 &&
                   write_bmp360_atomic(bgra, HOME_BG_BMP_PATH) == 0){
                    lv_image_cache_drop(HOME_BG_LV_SRC);
                    g_lazy_failed = 0;
                    bmp_ok = 1;
                } else {
                    g_lazy_failed = 1;
                    g_lazy_fail_mtime = png_st.st_mtime;
                    g_lazy_fail_size = png_st.st_size;
                }
                free(bgra);
            }
        }
    }
    return bmp_ok;
}

unsigned char *custom_home_bg_render_preview(const char *src_path, int *w, int *h){
    if(!src_path || !src_path[0]) return NULL;
    unsigned char *bgra = (unsigned char *)malloc(HOME_BG_BGRA_SIZE);
    if(!bgra) return NULL;
    if(render_bgra_via_artdec(src_path, bgra, NULL) != 0){
        free(bgra);
        return NULL;
    }
    if(w) *w = (int)HOME_BG_DIM;
    if(h) *h = (int)HOME_BG_DIM;
    return bgra;
}

int custom_home_bg_import_ex(const char *src_path, int *out_artdec_rc){
    if(out_artdec_rc) *out_artdec_rc = -1;
    if(!src_path || strncmp(src_path, "/tmp/sdcard/CustomCover/", 24) != 0) return -1;
    ensure_fiio_dir();
    unsigned char *bgra = (unsigned char *)malloc(HOME_BG_BGRA_SIZE);
    if(!bgra) return -1;

    const char *dot = strrchr(src_path, '.');
    int decoded = 0, png_ok = 0;
    if(!sd_io_begin()){
        free(bgra);
        return -1;
    }
    decoded = (render_bgra_via_artdec(src_path, bgra, out_artdec_rc) == 0);
    if(decoded && dot && !strcasecmp(dot, ".png")){
        png_ok = (copy_png_atomic(src_path, HOME_BG_IMG_PATH) == 0);
    }
    sd_io_end();

    if(!decoded){
        free(bgra);
        return -1;
    }
    /* Sync non-PNG imports (JPG/BMP/GIF) to Stock V2.73's system_background.png as well. */
    if(!png_ok){
        (void)write_png360_atomic(bgra, HOME_BG_IMG_PATH);
    }
    int bmp_rc = write_bmp360_atomic(bgra, HOME_BG_BMP_PATH);
    free(bgra);
    if(bmp_rc != 0) return -1;

    g_lazy_failed = 0;
    lv_image_cache_drop(HOME_BG_LV_SRC);
    int en = 1, ov = 40;
    custom_home_bg_read(&en, &ov);
    custom_home_bg_write(1, ov);
    home_refresh_custom_bg();
    return 0;
}

int custom_home_bg_import(const char *src_path){
    return custom_home_bg_import_ex(src_path, NULL);
}

static void on_home_bg_picked(const char *path, const csp_entry *en){
    (void)en;
    int artdec_rc = -1;
    if(custom_home_bg_import_ex(path, &artdec_rc) == 0){
        custom_picker_set_use_cb(NULL);
        ui_toast("Home background applied");
        screen_back();
    } else if(artdec_rc == 6){
        ui_toast("Image too large (max 8 MP / 16 MB)");
    } else if(artdec_rc == 4){
        ui_toast("Unsupported image format");
    } else if(artdec_rc == 5){
        ui_toast("Image file is invalid");
    } else {
        ui_toast("Could not import image");
    }
}

void custom_home_bg_open_picker(void){
    custom_picker_set_use_cb(on_home_bg_picked);
    custom_picker_open();
}
