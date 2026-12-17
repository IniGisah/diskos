# SPDX-License-Identifier: GPL-3.0-or-later
# make test  -> build & run host NAND simulator with ASan + UBSan
# make all   -> cross-compile MIPS kseg0 writer (requires mipsel-linux-gnu-gcc or CROSS=)
CROSS ?= mipsel-linux-gnu-
CC := $(CROSS)gcc
OBJCOPY := $(CROSS)objcopy
NM := $(CROSS)nm
HOSTCC ?= cc
B ?= build
SRC := start.S writer.c sfc.c sha256.c
HDR := proto.h plan.h nand.h sha256.h chips.h
CFLAGS := -O2 -march=mips32r2 -EL -msoft-float -mno-abicalls -fno-pic -G0 -ffreestanding -nostdlib -fno-builtin -fno-stack-protector -fno-asynchronous-unwind-tables -fno-pie -no-pie -static -mno-check-zero-division -Wall -Wextra -Werror

.PHONY: all test clean
all: $(B)/my_write7_dram.bin

$(B)/my_write7_dram.bin.elf: $(SRC) $(HDR) writer.ld
	mkdir -p $(B)
	$(CC) $(CFLAGS) -T writer.ld -Wl,--build-id=none -o $@ $(SRC)
	@if $(NM) -u $@ | grep -q .; then echo "undefined symbols in $@" >&2; $(NM) -u $@; exit 1; fi

$(B)/my_write7_dram.bin: $(B)/my_write7_dram.bin.elf
	$(OBJCOPY) -O binary $< $@

test: $(B)/sim
	$(B)/sim

$(B)/sim: sim/nandsim.c writer.c sha256.c $(HDR)
	mkdir -p $(B)
	$(HOSTCC) -std=c11 -DHOST_SIM -O1 -g -Wall -Wextra -Werror -Wno-int-to-pointer-cast -fsanitize=address,undefined -I. -o $@ sim/nandsim.c writer.c sha256.c

clean:
	rm -rf $(B)
