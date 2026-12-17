/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors
 * SPI-NAND commands; sfc.c drives the X2000 SFC, sim/nandsim.c a simulated chip. */
#ifndef NAND_H
#define NAND_H

#if defined(PROBE_ONLY) || defined(GATE_ONLY)
#ifndef NO_WRITE_CODE
#define NO_WRITE_CODE 1
#endif
#endif

typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;

#define FEAT_PROTECT 0xa0u
/* BP3-BP0, TB/INV, CMP: the A0 bits that lock blocks on any of the chips */
#define A0_PROTECT   0x7eu
#define FEAT_CONFIG  0xb0u
#define FEAT_STATUS  0xc0u
#define ST_OIP       0x01u
#define ST_EFAIL     0x04u
#define ST_PFAIL     0x08u
#define CFG_ECC_EN   0x10u
#define NAND_PAGE    2048u

void nand_init(void);
int nand_reset(void);
int nand_read_id(int with_addr, u32 *id);
void nand_set_cache_addr_bytes(u32 n);
int nand_get_feature(u32 addr, u32 *val);
int nand_set_feature(u32 addr, u32 val);
/* page -> chip cache, waits until ready; *status = C0 afterwards */
int nand_page_read(u32 page, u32 *status);
/* len must be a multiple of 4 */
int nand_read_cache(u32 col, u32 *dst, u32 len);
#ifndef NO_WRITE_CODE
void nand_init_write(void);
/* WREN + PROGRAM LOAD (2048 bytes at col) + PROGRAM EXECUTE + wait; *status = C0 */
int nand_program(u32 page, u32 col, const u32 *src, u32 *status);
/* WREN + BLOCK ERASE + wait; *status = C0 */
int nand_erase(u32 block, u32 *status);
#endif
u32 cycles(void);

#endif
