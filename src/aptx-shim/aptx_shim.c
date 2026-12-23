/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Drop-in openaptx ABI wrapper backed by standalone libfreeaptx (no FFmpeg). */
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "freeaptx.h"

struct aptx_shim {
    struct aptx_context *ctx;
    int swap;
    int first_done;
};

#ifdef APTX_HD
#define SHIM_HD 1
#define SHIM_BUILD "freeaptx-0.2.2-hd"
#define SHIM_VER   "1.0.0"

static inline int32_t s32_from_s24_le(const unsigned char *p) {
    /* Place 24-bit signed LE sample into upper 24 bits of int32_t (S32_LE). */
    uint32_t v = ((uint32_t)p[0] << 8) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 24);
    return (int32_t)v;
}

static inline void s24_to_le_from_s32(int32_t v, unsigned char *p) {
    /* Extract upper 24 bits of S32_LE sample as 24-bit signed LE. */
    uint32_t u = (uint32_t)(v >> 8);
    p[0] = (unsigned char)(u & 0xFFu);
    p[1] = (unsigned char)((u >> 8) & 0xFFu);
    p[2] = (unsigned char)((u >> 16) & 0xFFu);
}

int SizeofAptxhdbtenc(void) { return (int)sizeof(struct aptx_shim); }
int SizeofAptxhdbtdec(void) { return (int)sizeof(struct aptx_shim); }

void aptxhdbtenc_destroy(void *enc) {
    struct aptx_shim *s = (struct aptx_shim *)enc;
    if (s && s->ctx) { aptx_finish(s->ctx); s->ctx = NULL; }
}

void aptxhdbtdec_destroy(void *dec) {
    struct aptx_shim *s = (struct aptx_shim *)dec;
    if (s && s->ctx) { aptx_finish(s->ctx); s->ctx = NULL; }
}

int aptxhdbtenc_init(void *enc, short swap) {
    struct aptx_shim *s = (struct aptx_shim *)enc;
    if (!s) return -1;
    s->ctx = aptx_init(SHIM_HD);
    if (!s->ctx) return -1;
    s->swap = swap ? 1 : 0;
    s->first_done = 0;
    return 0;
}

int aptxhdbtdec_init(void *dec, short swap) {
    struct aptx_shim *s = (struct aptx_shim *)dec;
    if (!s) return -1;
    s->ctx = aptx_init(SHIM_HD);
    if (!s->ctx) return -1;
    s->swap = swap ? 1 : 0;
    s->first_done = 0;
    return 0;
}

void *NewAptxhdEnc(short swap) {
    void *p = calloc(1, sizeof(struct aptx_shim));
    if (!p) return NULL;
    if (aptxhdbtenc_init(p, swap) != 0) { free(p); return NULL; }
    return p;
}

int aptxhdbtenc_encodestereo(void *enc, const int32_t pcmL[4], const int32_t pcmR[4], uint32_t code[2]) {
    struct aptx_shim *s = (struct aptx_shim *)enc;
    if (!s || !s->ctx) return -1;
    unsigned char in[24], out[6];
    for (int i = 0; i < 4; i++) {
        s24_to_le_from_s32(pcmL[i], in + i * 6);
        s24_to_le_from_s32(pcmR[i], in + i * 6 + 3);
    }
    size_t written = 0;
    size_t consumed = aptx_encode(s->ctx, in, sizeof(in), out, sizeof(out), &written);
    if (consumed != sizeof(in) || written != sizeof(out)) return -1;
    if (!s->swap) {
        code[0] = ((uint32_t)out[0] << 16) | ((uint32_t)out[1] << 8) | (uint32_t)out[2];
        code[1] = ((uint32_t)out[3] << 16) | ((uint32_t)out[4] << 8) | (uint32_t)out[5];
    } else {
        code[0] = ((uint32_t)out[2] << 16) | ((uint32_t)out[1] << 8) | (uint32_t)out[0];
        code[1] = ((uint32_t)out[5] << 16) | ((uint32_t)out[4] << 8) | (uint32_t)out[3];
    }
    return 0;
}

int aptxhdbtdec_decodestereo(void *dec, int32_t pcmL[4], int32_t pcmR[4], const uint32_t code[2]) {
    struct aptx_shim *s = (struct aptx_shim *)dec;
    if (!s || !s->ctx) return -1;
    unsigned char in[6], out[48];
    if (!s->swap) {
        in[0] = (unsigned char)((code[0] >> 16) & 0xFFu);
        in[1] = (unsigned char)((code[0] >> 8) & 0xFFu);
        in[2] = (unsigned char)(code[0] & 0xFFu);
        in[3] = (unsigned char)((code[1] >> 16) & 0xFFu);
        in[4] = (unsigned char)((code[1] >> 8) & 0xFFu);
        in[5] = (unsigned char)(code[1] & 0xFFu);
    } else {
        in[0] = (unsigned char)(code[0] & 0xFFu);
        in[1] = (unsigned char)((code[0] >> 8) & 0xFFu);
        in[2] = (unsigned char)((code[0] >> 16) & 0xFFu);
        in[3] = (unsigned char)(code[1] & 0xFFu);
        in[4] = (unsigned char)((code[1] >> 8) & 0xFFu);
        in[5] = (unsigned char)((code[1] >> 16) & 0xFFu);
    }
    size_t written = 0, dropped = 0;
    int synced = 0;
    aptx_decode_sync(s->ctx, in, sizeof(in), out, sizeof(out), &written, &synced, &dropped);
    if (written >= 24) {
        for (int i = 0; i < 4; i++) {
            pcmL[i] = s32_from_s24_le(out + i * 6);
            pcmR[i] = s32_from_s24_le(out + i * 6 + 3);
        }
    } else {
        for (int i = 0; i < 4; i++) { pcmL[i] = 0; pcmR[i] = 0; }
    }
    return 0;
}

const char *aptxhdbtenc_build(void)   { return SHIM_BUILD; }
const char *aptxhdbtdec_build(void)   { return SHIM_BUILD; }
const char *aptxhdbtenc_version(void) { return SHIM_VER; }
const char *aptxhdbtdec_version(void) { return SHIM_VER; }

#else
#define SHIM_HD 0
#define SHIM_BUILD "freeaptx-0.2.2"
#define SHIM_VER   "4.2.2"

static inline int32_t s16_from_s24_le(const unsigned char *p) {
    /* Upper 16 bits of 24-bit signed LE sample */
    return (int32_t)(int16_t)((uint16_t)p[1] | ((uint16_t)p[2] << 8));
}

static inline void s16_to_s24_le(int32_t v, unsigned char *p) {
    uint16_t u = (uint16_t)(int16_t)v;
    p[0] = 0;
    p[1] = (unsigned char)(u & 0xFFu);
    p[2] = (unsigned char)((u >> 8) & 0xFFu);
}

int SizeofAptxbtenc(void) { return (int)sizeof(struct aptx_shim); }
int SizeofAptxbtdec(void) { return (int)sizeof(struct aptx_shim); }

void aptxbtenc_destroy(void *enc) {
    struct aptx_shim *s = (struct aptx_shim *)enc;
    if (s && s->ctx) { aptx_finish(s->ctx); s->ctx = NULL; }
}

void aptxbtdec_destroy(void *dec) {
    struct aptx_shim *s = (struct aptx_shim *)dec;
    if (s && s->ctx) { aptx_finish(s->ctx); s->ctx = NULL; }
}

int aptxbtenc_init(void *enc, short swap) {
    struct aptx_shim *s = (struct aptx_shim *)enc;
    if (!s) return -1;
    s->ctx = aptx_init(SHIM_HD);
    if (!s->ctx) return -1;
    s->swap = swap ? 1 : 0;
    s->first_done = 0;
    return 0;
}

int aptxbtdec_init(void *dec, short swap) {
    struct aptx_shim *s = (struct aptx_shim *)dec;
    if (!s) return -1;
    s->ctx = aptx_init(SHIM_HD);
    if (!s->ctx) return -1;
    s->swap = swap ? 1 : 0;
    s->first_done = 0;
    return 0;
}

void *NewAptxEnc(short swap) {
    void *p = calloc(1, sizeof(struct aptx_shim));
    if (!p) return NULL;
    if (aptxbtenc_init(p, swap) != 0) { free(p); return NULL; }
    return p;
}

int aptxbtenc_encodestereo(void *enc, const int32_t pcmL[4], const int32_t pcmR[4], uint16_t code[2]) {
    struct aptx_shim *s = (struct aptx_shim *)enc;
    if (!s || !s->ctx) return -1;
    unsigned char in[24], out[4];
    for (int i = 0; i < 4; i++) {
        s16_to_s24_le(pcmL[i], in + i * 6);
        s16_to_s24_le(pcmR[i], in + i * 6 + 3);
    }
    size_t written = 0;
    size_t consumed = aptx_encode(s->ctx, in, sizeof(in), out, sizeof(out), &written);
    if (consumed != sizeof(in) || written != sizeof(out)) return -1;
    if (!s->swap) {
        code[0] = (uint16_t)(((uint16_t)out[0] << 8) | (uint16_t)out[1]);
        code[1] = (uint16_t)(((uint16_t)out[2] << 8) | (uint16_t)out[3]);
    } else {
        code[0] = (uint16_t)(((uint16_t)out[1] << 8) | (uint16_t)out[0]);
        code[1] = (uint16_t)(((uint16_t)out[3] << 8) | (uint16_t)out[2]);
    }
    return 0;
}

int aptxbtdec_decodestereo(void *dec, int32_t pcmL[4], int32_t pcmR[4], const uint16_t code[2]) {
    struct aptx_shim *s = (struct aptx_shim *)dec;
    if (!s || !s->ctx) return -1;
    unsigned char in[4], out[48];
    if (!s->swap) {
        in[0] = (unsigned char)((code[0] >> 8) & 0xFFu);
        in[1] = (unsigned char)(code[0] & 0xFFu);
        in[2] = (unsigned char)((code[1] >> 8) & 0xFFu);
        in[3] = (unsigned char)(code[1] & 0xFFu);
    } else {
        in[0] = (unsigned char)(code[0] & 0xFFu);
        in[1] = (unsigned char)((code[0] >> 8) & 0xFFu);
        in[2] = (unsigned char)(code[1] & 0xFFu);
        in[3] = (unsigned char)((code[1] >> 8) & 0xFFu);
    }
    size_t written = 0, dropped = 0;
    int synced = 0;
    aptx_decode_sync(s->ctx, in, sizeof(in), out, sizeof(out), &written, &synced, &dropped);
    if (written >= 24) {
        for (int i = 0; i < 4; i++) {
            pcmL[i] = s16_from_s24_le(out + i * 6);
            pcmR[i] = s16_from_s24_le(out + i * 6 + 3);
        }
    } else {
        for (int i = 0; i < 4; i++) { pcmL[i] = 0; pcmR[i] = 0; }
    }
    return 0;
}

const char *aptxbtenc_build(void)   { return SHIM_BUILD; }
const char *aptxbtdec_build(void)   { return SHIM_BUILD; }
const char *aptxbtenc_version(void) { return SHIM_VER; }
const char *aptxbtdec_version(void) { return SHIM_VER; }
#endif
