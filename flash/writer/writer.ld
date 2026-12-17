/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors */
ENTRY(_start)
SECTIONS {
  . = 0x80c00000;
  .text : { *(.text.start) *(.rodata.desc) *(.text*) *(.rodata*) }
  .data : { *(.data*) *(.sdata*) }
  .bss : { *(.bss*) *(.sbss*) *(COMMON) }
  _end = ALIGN(32);
  /DISCARD/ : { *(.MIPS.*) *(.comment) *(.reginfo) *(.pdr) *(.gnu.*) *(.note*) *(.eh_frame*) }
}
ASSERT(SIZEOF(.data) == 0 && SIZEOF(.bss) == 0, "the writer keeps all state in WR_STATE, not in .data/.bss")
ASSERT(_end - 0x80c00000 <= 0x40000, "the writer must stay below WR_MAX_CODE")
