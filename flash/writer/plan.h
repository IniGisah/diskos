/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors
 * The flash plan the host uploads to WR_PLAN (little-endian, 256 bytes).
 * Supports all diskOS stock bases dynamically via base[3] + base_id + catalogue_sha. */
#ifndef PLAN_H
#define PLAN_H

#include "nand.h"
#include "proto.h"

struct base_part {
    u32 len;
    u8 sha[32];
};

struct plan {
    u32 magic, version, size, command;
    u32 nblocks, flags, blocks_per_step, mib_per_step;
    u8 image_sha[32];
    struct base_part base[3];
    u8 base_id[16];
    u8 catalogue_sha[32];
    u8 reserved[4];
    u8 self_sha[32];
};

_Static_assert(sizeof(struct plan) == PLAN_SIZE, "plan layout");

#endif
