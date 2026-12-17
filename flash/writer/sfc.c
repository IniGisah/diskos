/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 diskOS contributors
 * X2000 SFC (SPI flash controller) driving the SPI-NAND, 1-bit mode, CPU-polled FIFO.
 * Register sequences from diskOS flash/my_write6.c; modular CDT/multi-chip layout adapted from olegantonyan/discfw. */
#include "nand.h"

#define SFC_BASE        0xb3440000u
#define CPM_BASE        0xb0000000u
#define CPM_CLKGR       0x20u
#define CPM_SSICDR      0x74u
#define CPM_CPMPCR      0x14u
#define CPM_CPAPCR      0x10u
#define GPIO_PORTE      0xb0010400u
#define SFC_PINS        0x003f0000u

#define SFC_GLB         0x0000
#define SFC_DEV_CONF    0x0004
#define SFC_DEV_STA_EXP 0x0008
#define SFC_DEV_STA_MSK 0x0010
#define SFC_TRAN_CONF0  0x0014
#define SFC_TRAN_LEN    0x002c
#define SFC_DEV_ADDR0   0x0030
#define SFC_DEV_ADDR_P0 0x0048
#define SFC_MEM_ADDR    0x0060
#define SFC_TRIG        0x0064
#define SFC_SR          0x0068
#define SFC_SCR         0x006c
#define SFC_INTC        0x0070
#define SFC_CGE         0x0078
#define SFC_CMD_IDX     0x007c
#define SFC_ARG0        0x0080
#define SFC_ARG1        0x0084
#define SFC_ARG2        0x0088
#define SFC_ARG3        0x008c
#define SFC_UNK0        0x009c
#define SFC_CDT         0x0800
#define SFC_RM_DR       0x1000

#define GLB_TRAN_DIR    13
#define GLB_THRESHOLD   7
#define GLB_THR_MSK     (0x3fu << 7)
#define GLB_PHASE_NUM   3
#define GLB_PHASE_MSK   (0x7u << 3)
#define THRESHOLD       32u
#define SR_END          (1u << 4)
#define SR_TREQ         (1u << 3)
#define SR_RREQ         (1u << 2)
#define TRIG_START      (1u << 0)
#define TRIG_STOP       (1u << 1)
#define TRIG_FLUSH      (1u << 2)
#define GUARD           2000000u

#define T_RESET   0
#define T_RDID0   1
#define T_RDID    2
#define T_SETF    3
#define T_GETF    4
#define T_PREAD   5
#define T_RCACHE  7
#define T_WREN    8
#define T_PLOAD   9
#define T_PEXEC   10
#define T_ERASE   11

#define CDT_XFER(aw, dmy, den, cmd) (((u32)(aw) << 26) | (1u << 24) | ((u32)(dmy) << 17) | ((u32)(den) << 16) | ((cmd) & 0xffffu))
#define CDT_LINK(link, kind, tm) (((u32)(link) << 31) | ((u32)(tm) << 4) | ((kind) & 0xfu))

static inline void w32(u32 a, u32 v) { *(volatile u32 *)a = v; }
static inline u32 r32(u32 a) { return *(volatile u32 *)a; }
#define sfc_w(v, o) w32(SFC_BASE + (o), (u32)(v))
#define sfc_r(o) r32(SFC_BASE + (o))

u32 cycles(void)
{
    u32 c;
    __asm__ volatile("mfc0 %0, $9" : "=r"(c));
    return c;
}

static void cdt(u32 idx, u32 w0, u32 w1, u32 w2, u32 w3)
{
    u32 b = SFC_BASE + SFC_CDT + idx * 16u;
    w32(b, w0);
    w32(b + 4, w1);
    w32(b + 8, w2);
    w32(b + 12, w3);
}

static void set_clock(void)
{
    u32 reg = CPM_BASE + CPM_SSICDR, v = r32(reg);
    u32 pcr = r32(CPM_BASE + (((v >> 30) & 3u) ? CPM_CPMPCR : CPM_CPAPCR));
    u32 m = ((pcr >> 20) & 0xfffu) + 1, n = ((pcr >> 14) & 0x3fu) + 1, od = 1u << ((pcr >> 11) & 7u);
    u32 pll = (24u * m * 2u) / n / od, cdr = ((pll + 49u) / 50u - 1u) & 0xffu;
    u32 g = 0;
    w32(CPM_BASE + CPM_CLKGR, r32(CPM_BASE + CPM_CLKGR) & ~(1u << 2));
    v &= ~(0xffu | (3u << 27));
    v |= (1u << 29) | cdr;
    w32(reg, v);
    while ((r32(reg) & (1u << 28)) && ++g < GUARD)
        ;
}

void nand_init(void)
{
    u32 n, v;
    w32(GPIO_PORTE + 0x18, SFC_PINS);
    w32(GPIO_PORTE + 0x28, SFC_PINS);
    w32(GPIO_PORTE + 0x38, SFC_PINS);
    w32(GPIO_PORTE + 0x48, SFC_PINS);
    set_clock();
    for (n = 0; n < 6; n++) {
        sfc_w(0, SFC_TRAN_CONF0 + n * 4);
        sfc_w(0, SFC_UNK0 + n * 4);
        sfc_w(0, SFC_DEV_ADDR0 + n * 4);
        sfc_w(0, SFC_DEV_ADDR_P0 + n * 4);
    }
    sfc_w(0, SFC_DEV_CONF);
    sfc_w(0, SFC_DEV_STA_EXP);
    sfc_w(0, SFC_DEV_STA_MSK);
    sfc_w(0, SFC_TRAN_LEN);
    sfc_w(0, SFC_MEM_ADDR);
    sfc_w(0, SFC_TRIG);
    sfc_w(0, SFC_SCR);
    sfc_w(0, SFC_INTC);
    sfc_w(0, SFC_CGE);
    sfc_w(0, SFC_RM_DR);
    v = sfc_r(SFC_GLB);
    sfc_w((v & ~3u) | 2u, SFC_GLB);
    sfc_w(TRIG_STOP, SFC_TRIG);
    sfc_w(0x1f, SFC_SCR);
    sfc_w(0x1f, SFC_INTC);
    sfc_w((1 << 1) | (1 << 0) | (1 << 2) | (2 << 5), SFC_DEV_CONF);
    v = sfc_r(SFC_GLB) & ~(GLB_THR_MSK | (1u << 6) | 3u);
    sfc_w(v | (THRESHOLD << GLB_THRESHOLD) | 2u | 0x4000u, SFC_GLB);

    cdt(0, CDT_LINK(0, 0, 0), CDT_XFER(0, 0, 0, 0xff), 0, 0);
    cdt(1, CDT_LINK(0, 0, 0), CDT_XFER(0, 0, 1, 0x9f), 0, 0);
    cdt(2, CDT_LINK(0, 1, 0), CDT_XFER(1, 0, 1, 0x9f), 0, 0);
    cdt(3, CDT_LINK(0, 2, 0), CDT_XFER(1, 0, 1, 0x1f), 0, 0);
    cdt(4, CDT_LINK(0, 2, 0), CDT_XFER(1, 0, 1, 0x0f), 0, 0);
    cdt(5, CDT_LINK(1, 1, 0), CDT_XFER(3, 0, 0, 0x13), 0, 0);
    cdt(6, CDT_LINK(0, 2, 0), (1u << 25) | CDT_XFER(1, 0, 1, 0x0f), 0, 1);
    nand_set_cache_addr_bytes(2);
    cdt(8, 0, 0, 0, 0);
    cdt(9, 0, 0, 0, 0);
    cdt(10, 0, 0, 0, 0);
    cdt(11, 0, 0, 0, 0);
}

#ifndef NO_WRITE_CODE
__attribute__((noinline)) void nand_init_write(void)
{
    cdt(8, CDT_LINK(0, 0, 0), CDT_XFER(0, 0, 0, 0x06), 0, 0);
    cdt(9, CDT_LINK(0, 2, 0), CDT_XFER(2, 0, 1, 0x02), 0, 0);
    cdt(10, CDT_LINK(0, 1, 0), CDT_XFER(3, 0, 0, 0x10), 0, 0);
    cdt(11, CDT_LINK(0, 1, 0), CDT_XFER(3, 0, 0, 0xd8), 0, 0);
}
#endif

void nand_set_cache_addr_bytes(u32 n)
{
    cdt(7, CDT_LINK(0, 0, 0), CDT_XFER(n, 8, 1, 0x0b), 0, 0);
}

static void send(u32 id, u32 len, u32 a0, u32 a1, u32 a2, u32 dir)
{
    u32 v, g;
    sfc_w(TRIG_STOP, SFC_TRIG);
    v = sfc_r(SFC_CMD_IDX);
    sfc_w((v & ~0x3fu) | (id & 0x3fu), SFC_CMD_IDX);
    sfc_w(a0, SFC_ARG0);
    sfc_w(a1, SFC_ARG1);
    sfc_w(a2, SFC_ARG2);
    sfc_w(0, SFC_ARG3);
    v = sfc_r(SFC_CMD_IDX) & 0x7fffffffu;
    if (len)
        v |= 0x80000000u;
    sfc_w(v, SFC_CMD_IDX);
    if (len) {
        v = sfc_r(SFC_CMD_IDX) & ~0x40000000u;
        sfc_w(v | ((dir & 1u) << 30), SFC_CMD_IDX);
    }
    g = sfc_r(SFC_GLB);
    g &= ~((1u << GLB_TRAN_DIR) | GLB_PHASE_MSK | GLB_THR_MSK | (1u << 6) | 3u);
    g |= (THRESHOLD << GLB_THRESHOLD) | (1u << GLB_PHASE_NUM) | 2u | 0x4000u | (dir << GLB_TRAN_DIR);
    sfc_w(g, SFC_GLB);
    sfc_w(len, SFC_TRAN_LEN);
    sfc_w(0, SFC_MEM_ADDR);
    sfc_w(TRIG_FLUSH, SFC_TRIG);
    sfc_w(TRIG_START, SFC_TRIG);
}

static int end(void)
{
    u32 g = 0;
    while (!(sfc_r(SFC_SR) & SR_END))
        if (++g > GUARD)
            return -1;
    sfc_w(SR_END, SFC_SCR);
    return 0;
}

static int rd(u32 *d, u32 bytes)
{
    u32 done = 0, len = (bytes + 3) / 4, g = 0, n, i;
    while (done < len) {
        if (++g > GUARD)
            return -1;
        if (sfc_r(SFC_SR) & SR_RREQ) {
            sfc_w(SR_RREQ, SFC_SCR);
            n = len - done > THRESHOLD ? THRESHOLD : len - done;
            for (i = 0; i < n; i++)
                d[done++] = sfc_r(SFC_RM_DR);
            g = 0;
        }
    }
    return end();
}

static int wr(const u32 *s, u32 bytes)
{
    u32 done = 0, len = (bytes + 3) / 4, g = 0, n, i;
    while (done < len) {
        if (++g > GUARD)
            return -1;
        if (sfc_r(SFC_SR) & SR_TREQ) {
            sfc_w(SR_TREQ, SFC_SCR);
            n = len - done > THRESHOLD ? THRESHOLD : len - done;
            for (i = 0; i < n; i++)
                sfc_w(s[done++], SFC_RM_DR);
            g = 0;
        }
    }
    return end();
}

int nand_get_feature(u32 addr, u32 *val)
{
    u32 v = 0;
    send(T_GETF, 1, 0, 0, addr, 0);
    if (rd(&v, 1))
        return -1;
    *val = v & 0xffu;
    return 0;
}

int nand_set_feature(u32 addr, u32 val)
{
    send(T_SETF, 1, 0, 0, addr, 1);
    return wr(&val, 1);
}

int nand_reset(void)
{
    u32 st = ST_OIP, g = 0;
    send(T_RESET, 0, 0, 0, 0, 0);
    if (end())
        return -1;
    do {
        if (++g > GUARD || nand_get_feature(FEAT_STATUS, &st))
            return -1;
    } while (st & ST_OIP);
    return 0;
}

int nand_read_id(int with_addr, u32 *id)
{
    u32 v = 0;
    send(with_addr ? T_RDID : T_RDID0, 2, 0, 0, 0, 0);
    if (rd(&v, 2))
        return -1;
    *id = ((v & 0xffu) << 8) | ((v >> 8) & 0xffu);
    return 0;
}

int nand_page_read(u32 page, u32 *status)
{
    send(T_PREAD, 0, 0, page, FEAT_STATUS, 0);
    if (end())
        return -1;
    return nand_get_feature(FEAT_STATUS, status);
}

int nand_read_cache(u32 col, u32 *dst, u32 len)
{
    send(T_RCACHE, len, col, 0, 0, 0);
    return rd(dst, len);
}

#ifndef NO_WRITE_CODE
__attribute__((noinline)) static int wait_ready(u32 *status)
{
    u32 st = ST_OIP, g = 0;
    while (st & ST_OIP) {
        if (++g > GUARD || nand_get_feature(FEAT_STATUS, &st))
            return -1;
    }
    *status = st;
    return 0;
}

__attribute__((noinline)) int nand_program(u32 page, u32 col, const u32 *src, u32 *status)
{
    send(T_WREN, 0, 0, 0, 0, 0);
    if (end())
        return -1;
    send(T_PLOAD, NAND_PAGE, col, 0, 0, 1);
    if (wr(src, NAND_PAGE))
        return -2;
    send(T_PEXEC, 0, 0, page, 0, 0);
    if (end())
        return -3;
    return wait_ready(status) ? -4 : 0;
}

__attribute__((noinline)) int nand_erase(u32 block, u32 *status)
{
    send(T_WREN, 0, 0, 0, 0, 0);
    if (end())
        return -1;
    send(T_ERASE, 0, 0, block * 64u, 0, 0);
    if (end())
        return -2;
    return wait_ready(status) ? -3 : 0;
}
#endif
