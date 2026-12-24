/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* 21_states.c - Decodes statuswords of a CiA 402 drive and says what to send.
 * Chapter 6, section 6.2.   gcc -std=c11 -Wall -Wextra -O2 21_states.c -o 21_states
 * Usage: ./21_states               (table with typical values)
 *        ./21_states 0x0637 ...    (the values given, in hexadecimal)
 */
#include <stdio.h>
#include <stdlib.h>
#include "21_cia402.h"

static void print_one(uint16_t sw)
{
    cia402_state e = cia402_decode(sw);
    int cw = cia402_step_to_operation(e);
    printf("0x%04X  &0x6F=0x%04X  %-24s", sw, sw & 0x006F, CIA402_NAME[e]);
    if (cw < 0)
        printf("  wait");
    else
        printf("  send 0x%04X", cw);
    if (e == FAULT) printf(" (one pulse, when a person commands it)");
    if (e == QUICK_STOP_ACTIVE) printf(" (0x0000 only with the axis still)");
    /* The bits that do not decide the state but are checked in each cycle. */
    if (sw & SW_TARGET_REACHED) printf("  [bit 10]");
    if (sw & SW_BIT12)  printf("  [bit 12]");
    if (sw & SW_BIT13)  printf("  [bit 13]");
    if (!(sw & SW_REMOTE)) printf("  [no bit 9]");
    printf("\n");
}

int main(int argc, char **argv)
{
    /* Values seen in a real startup, in this order; then a quick stop,
     * two fault values, and two without bit 9. */
    static const uint16_t typical[] = { 0x0250, 0x0231, 0x0233, 0x0637, 0x1237,
                                        0x0217, 0x021F, 0x0218, 0x0050, 0x0000 };
    if (argc > 1) {
        for (int i = 1; i < argc; i++)
            print_one((uint16_t)strtoul(argv[i], NULL, 16));   /* accepts "0x0637" or "637" */
        return 0;
    }
    for (size_t i = 0; i < sizeof typical / sizeof typical[0]; i++)
        print_one(typical[i]);

    /* The pitfall: comparing the whole word. With bit 9 (remote) and bit 4 (voltage)
     * at 1, "sw == 0x0027" is never true, even if the drive is enabled.              */
    uint16_t sw = 0x0637;
    printf("\nsw = 0x%04X: (sw == 0x0027) gives %d; ((sw & 0x006F) == 0x0027) gives %d\n",
           sw, sw == 0x0027, (sw & 0x006F) == 0x0027);
    return 0;
}
