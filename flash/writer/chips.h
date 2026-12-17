/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Stock V2.57 kernel's 2 Gbit 2 KiB-page SPI NANDs (from olegantonyan/discfw):
 * ID, ECC status width at C0 bit 4, bitset of values it fails a read on,
 * address bytes of READ FROM CACHE, two planes (column bit 12 = block bit 0). */
#ifndef CHIPS_H
#define CHIPS_H

#include "nand.h"

struct chip {
    u16 id;
    u8 ecc_bits;
    u16 ecc_bad;
    u8 cache_addr;
    u8 two_plane;
};

static const struct chip CHIPS[] = {
    {0xc8d2, 2, 0x000c, 2, 0},
    {0xc8b2, 3, 0x0080, 3, 0},
    {0xc852, 2, 0x000c, 2, 0},
    {0xc832, 2, 0x000c, 2, 0},
    {0xc892, 2, 0x000c, 2, 0},
    {0xc222, 2, 0x000c, 2, 1},
    {0xc226, 2, 0x000c, 2, 0},
    {0xc2a6, 2, 0x000c, 2, 0},
    {0xa1e2, 2, 0x000c, 2, 0},
    {0xe572, 2, 0x000c, 2, 1},
    {0xe5f2, 3, 0x00d4, 2, 1},
    {0xe522, 2, 0x000c, 2, 1},
    {0xe5b2, 3, 0x00d4, 2, 0},
    {0xcd72, 2, 0x000c, 2, 0},
    {0x0bf2, 2, 0x000c, 2, 0},
    {0x0b12, 4, 0x8000, 2, 0},
    {0xba72, 2, 0x000c, 2, 1},
    {0x2c24, 3, 0x0004, 2, 1},
    {0xa1e5, 2, 0x000c, 2, 0},
    {0xc952, 2, 0x000c, 2, 0},
    {0x9ca1, 2, 0x0008, 2, 0},
};

#endif
