/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 32_ptp_math.c
 * The arithmetic of PTP and of a TSN window, with example numbers (chapter 9):
 *   1. offset and delay from the four timestamps t1..t4;
 *   2. what an asymmetric path does to the result;
 *   3. how long a frame lasts on the wire, and the guard band of a Qbv window.
 * Compile: gcc -std=c11 -Wall -Wextra -Wpedantic -O2 32_ptp_math.c -o 32_ptp_math
 */
#include <stdio.h>
#include <stdint.h>

/* t1: the time transmitter sends Sync          (transmitter clock)
 * t2: the time receiver receives Sync          (receiver clock)
 * t3: the receiver sends Delay_Req             (receiver clock)
 * t4: the transmitter receives Delay_Req       (transmitter clock)
 * With a symmetric path: t2 = t1 + delay + offset   and   t4 = t3 + delay - offset */
static void compute(const char *title, int64_t t1, int64_t t2, int64_t t3, int64_t t4)
{
    int64_t forward = t2 - t1, reverse = t4 - t3;
    double offset = (double)(forward - reverse) / 2.0;   /* how far ahead the receiver is */
    double delay = (double)(forward + reverse) / 2.0;    /* mean one-way delay */
    printf("%-14s t2-t1=%6lld  t4-t3=%6lld  -> offset %+8.1f ns, delay %7.1f ns\n",
           title, (long long)forward, (long long)reverse, offset, delay);
}

int main(void)
{
    /* Example values: the receiver is 1500 ns ahead and the cable takes 600 ns each way */
    const int64_t OFF = 1500, FORWARD = 600;
    int64_t t1 = 1000000;                 /* ns, transmitter time */
    int64_t t2 = t1 + FORWARD + OFF;      /* what the receiver clock reads on arrival */
    int64_t t3 = t2 + 20000;              /* the receiver answers 20 µs later */
    int64_t t4 = t3 + FORWARD - OFF;      /* it reaches the transmitter: its clock is 1500 ns behind */
    printf("1. Symmetric path (true offset +1500 ns, true delay 600 ns)\n");
    compute("   symmetric", t1, t2, t3, t4);

    /* 2. Same offset, but the forward path takes 800 ns and the reverse path 400 ns (mean: 600 ns) */
    printf("2. Asymmetric path: forward 800 ns, reverse 400 ns\n");
    t2 = t1 + 800 + OFF;
    t3 = t2 + 20000;
    t4 = t3 + 400 - OFF;
    compute("   asymmetric", t1, t2, t3, t4);
    printf("   error = (forward - reverse) / 2 = %d ns, and PTP cannot see it\n\n", (800 - 400) / 2);

    /* 3. Time on the wire: preamble and SFD (8) + frame + FCS + inter-frame gap (12) */
    printf("3. Duration on the wire (preamble, FCS, and gap included)\n");
    printf("   frame(bytes)   100 Mbit/s (µs)   1 Gbit/s (µs)\n");
    static const int frames[] = {64, 128, 256, 1522};    /* 1522: the longest, with a VLAN tag */
    for (int i = 0; i < 4; i++) {
        int wire_bytes = 8 + frames[i] + 12;              /* frames[i] already includes the FCS */
        double us100 = wire_bytes * 8 / 100.0;            /* 100 bit/µs */
        double us1g = wire_bytes * 8 / 1000.0;            /* 1000 bit/µs */
        printf("   %8d      %12.2f      %12.3f\n", frames[i], us100, us1g);
    }
    /* Guard band: before the protected window opens, the gate for the rest closes early by the
     * duration of the longest frame, so that no frame is caught halfway through. */
    double guard100 = (8 + 1522 + 12) * 8 / 100.0;
    double cycle = 1000.0, window = 50.0;                 /* µs: 1 ms cycle, 50 µs window */
    printf("\n   Cycle %.0f µs, protected window %.0f µs, guard band at 100 Mbit/s %.2f µs\n",
           cycle, window, guard100);
    printf("   left for ordinary traffic: %.2f µs per cycle (%.1f %%)\n",
           cycle - window - guard100, 100.0 * (cycle - window - guard100) / cycle);
    return 0;
}
