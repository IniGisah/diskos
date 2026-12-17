/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors
 * Entry, called by the mask ROM at WR_LOAD (kseg1 0xa0c00000). Saves the ROM's ra, sp and CP0 Status
 * at WR_STATE + 0xff0..0xff8, keeps interrupts off, switches to the cached kseg0 stack (0x80bffff0),
 * invalidates stale L1 I/D lines of the writer image, runs writer_step from kseg0, restores and returns. */
    .set noreorder
    .section .text.start,"ax"
    .globl _start
_start:
    lui     $8, 0xa0a0
    sw      $31, 0x7ff0($8)
    sw      $29, 0x7ff4($8)
    mfc0    $9, $12
    sw      $9, 0x7ff8($8)
    di
    ehb
    lui     $29, 0x80bf
    ori     $29, $29, 0xfff0
    la      $9, _start
    la      $10, _end
1:  cache   0x10, 0($9)
    cache   0x11, 0($9)
    addiu   $9, $9, 32
    sltu    $11, $9, $10
    bnez    $11, 1b
    nop
    sync
    la      $9, writer_step
    jalr.hb $9
    nop
    lui     $8, 0xa0a0
    lw      $9, 0x7ff8($8)
    mtc0    $9, $12
    ehb
    lw      $31, 0x7ff0($8)
    lw      $29, 0x7ff4($8)
    jr      $31
    nop
