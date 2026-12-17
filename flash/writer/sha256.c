/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Word-aligned SHA-256 using __builtin_bswap32 (from olegantonyan/discfw). */
#include "sha256.h"

static const u32 K[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
};

#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static u32 be(u32 le)
{
    return __builtin_bswap32(le);
}

static void block(u32 *h, const volatile u32 *in)
{
    u32 w[64], a, b, c, d, e, f, g, hh, i, t1, t2;
    for (i = 0; i < 16; i++)
        w[i] = be(in[i]);
    for (i = 16; i < 64; i++) {
        u32 s0 = ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ (w[i - 15] >> 3);
        u32 s1 = ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = h[0]; b = h[1]; c = h[2]; d = h[3]; e = h[4]; f = h[5]; g = h[6]; hh = h[7];
    for (i = 0; i < 64; i++) {
        t1 = hh + (ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
        t2 = (ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
}

void sha256_init(struct sha256 *c)
{
    static const u32 iv[8] = {
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au, 0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u,
    };
    u32 i;
    for (i = 0; i < 8; i++)
        c->h[i] = iv[i];
    c->len_lo = c->len_hi = c->fill = 0;
}

static void add_len(struct sha256 *c, u32 n)
{
    u32 lo = c->len_lo + n;
    if (lo < c->len_lo)
        c->len_hi++;
    c->len_lo = lo;
}

void sha256_update(struct sha256 *c, const void *data, u32 len)
{
    const volatile u32 *p = (const volatile u32 *)data;
    u32 words = len / 4, i;
    add_len(c, words * 4);
    for (i = 0; i < words; i++) {
        if (c->fill == 0 && words - i >= 16) {
            block(c->h, p + i);
            i += 15;
            continue;
        }
        c->buf[c->fill++] = p[i];
        if (c->fill == 16) {
            block(c->h, c->buf);
            c->fill = 0;
        }
    }
    if (len & 3) {
        u32 tail = p[words], keep = len & 3;
        tail &= (1u << (keep * 8)) - 1u;
        add_len(c, keep);
        c->buf[c->fill] = tail;
        c->fill |= keep << 8;
    }
}

void sha256_final(struct sha256 *c, u8 out[32])
{
    u32 fill = c->fill & 0xffu, keep = c->fill >> 8, i;
    u32 bits_hi = (c->len_hi << 3) | (c->len_lo >> 29), bits_lo = c->len_lo << 3;
    if (keep)
        c->buf[fill] |= 0x80u << (keep * 8);
    else
        c->buf[fill] = 0x80u;
    fill++;
    if (fill > 14) {
        while (fill < 16)
            c->buf[fill++] = 0;
        block(c->h, c->buf);
        fill = 0;
    }
    while (fill < 14)
        c->buf[fill++] = 0;
    c->buf[14] = be(bits_hi);
    c->buf[15] = be(bits_lo);
    block(c->h, c->buf);
    for (i = 0; i < 8; i++) {
        out[i * 4] = (u8)(c->h[i] >> 24);
        out[i * 4 + 1] = (u8)(c->h[i] >> 16);
        out[i * 4 + 2] = (u8)(c->h[i] >> 8);
        out[i * 4 + 3] = (u8)c->h[i];
    }
}
