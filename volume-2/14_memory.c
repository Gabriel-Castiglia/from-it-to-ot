/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 14_memory.c - which section each thing ends up in (see it with size and the .map) */
#include <stdio.h>
#include <stdint.h>

/* const with a value: it never changes -> .rodata (on an MCU, it stays in flash) */
const uint16_t curve_table[2048] = { 1, 2, 3 };      /* 4 KiB; the rest is zero     */

/* global with a nonzero initial value -> .data: it lives in RAM, but its initial
   value has to be stored in flash so that it can be copied at boot */
int32_t gains[256] = { 100, 200, 300 };              /* 1 KiB                       */

/* global with no initial value (or zero) -> .bss: RAM only; it is set to 0 at boot
   and takes no space in flash */
uint8_t rx_buffer[8192];                             /* 8 KiB                       */

int main(void)
{
    static uint32_t calls;                           /* static: also goes to .bss   */
    calls++;
    rx_buffer[0] = (uint8_t)curve_table[1];
    printf("%u %d %u\n", (unsigned)rx_buffer[0], (int)gains[2], (unsigned)calls);
    return 0;
}
