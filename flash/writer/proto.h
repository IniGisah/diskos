/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors
 * Host <-> writer v7 protocol (stepwise kseg0 architecture adapted from olegantonyan/discfw).
 * diskos_installer/basegate.py mirrors every WR_, PLAN_, STATUS_, S_, ST_, E_, and CMD_ constant;
 * tests/test_flasher_v7.py verifies exact parity against this header. */
#ifndef PROTO_H
#define PROTO_H

#define WR_LOAD         0xa0c00000u
#define WR_LINK         0x80c00000u
#define WR_MAX_CODE     0x00040000u
#define WR_STACK_TOP    0x80bffff0u
#define WR_PLAN         0xa0b00000u
#define WR_STATUS       0xa0a00000u
#define WR_STATUS_LEN   0x00004000u
#define WR_STATE        0xa0a07000u
#define WR_CLEAR_LEN    0x00008000u
#define WR_IMAGE        0xa1000000u
#define WR_MAX_BLOCKS   768u

#define PLAN_MAGIC      0x50574644u
#define STATUS_MAGIC    0x53574644u
#define PROTO_VERSION   2u
#define PLAN_SIZE       256u

#define CMD_PROBE       1u
#define CMD_WRITE       2u
#define CMD_GATE        3u
#define FLAG_SKIP_SAME  1u

#define MTD2_FIRST      80u
#define MTD2_BLOCKS     1024u
#define MAX_BAD         64u
#define PAGE_SIZE       2048u
#define PAGES_PER_BLOCK 64u
#define BLOCK_SIZE      131072u

/* status words */
#define S_MAGIC         0
#define S_VERSION       1
#define S_STATE         2
#define S_ERROR         3
#define S_DETAIL        4
#define S_STEPS         5
#define S_ERASED        6
#define S_NAND_ID       7
#define S_A0            8
#define S_B0            9
#define S_CONFIG0       10
#define S_CPCCR         11
#define S_CPAPCR        12
#define S_CPMPCR        13
#define S_DONE          14
#define S_WRITTEN       15
#define S_SKIPPED       16
#define S_RETRIED       17
#define S_ECC_FIXED     18
#define S_NBAD          19
#define S_PHYS          20
#define S_HASHED        21
#define S_TOTAL         22
#define S_CP0_STATUS    23
#define S_IMG_SHA       24
#define S_FINAL_SHA     32
#define S_BASE          40
#define S_CYCLES        72
#define S_ECC_UNCOR     88
#define S_ECC_UNCOR_PG  89
#define S_VARIANT       90
#define S_BAD           96
#define S_OOB_P0        1024
#define S_OOB_P1        2048
#define S_OOB_P0_ECC    3072

/* states in order (each may take several START1 calls); the host uploads the image once ST_IMAGE is reached */
#define ST_NEW          0
#define ST_GATE         1
#define ST_IMAGE        2
#define ST_SCAN         3
#define ST_WRITE        4
#define ST_FINAL        5
#define ST_DONE         6
#define ST_FAILED       15

/* errors */
#define E_OK            0
#define E_PLAN          1
#define E_NAND_ID       2
#define E_SFC           3
#define E_POWERON_STATE 4
#define E_IMAGE_SHA     5
#define E_BASE_HEADER   6
#define E_BASE_MISMATCH 7
#define E_BASE_ECC      8
#define E_TOO_MANY_BAD  9
#define E_OOB_UNSTABLE  10
#define E_UNLOCK        11
#define E_BLOCK         12
#define E_NO_SPACE      13
#define E_FINAL         14
#define E_STATE         15

#endif
