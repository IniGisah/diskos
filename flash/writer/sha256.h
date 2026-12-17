/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Streaming word-aligned SHA-256 for kseg0 writer (adapted from olegantonyan/discfw). */
#ifndef SHA256_H
#define SHA256_H

#include "nand.h"

struct sha256 {
    u32 h[8];
    u32 len_lo, len_hi, fill;
    u32 buf[16];
};

void sha256_init(struct sha256 *c);
/* data must be 4-byte aligned */
void sha256_update(struct sha256 *c, const void *data, u32 len);
void sha256_final(struct sha256 *c, u8 out[32]);

#endif
