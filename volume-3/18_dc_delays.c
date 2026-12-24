/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 18_dc_delays.c - the three calculations of Distributed Clocks, with example numbers.
   1) Propagation delay: from the receive times that each SubDevice recorded at its
      ports (registers 0x0900 and 0x0904) when the measurement frame passed through.
   2) Offset: how much to add to each device's local clock so that it shows the time
      of the reference clock (what the MainDevice writes to 0x0920).
   3) Drift: a clock that runs 50 ppm fast, with and without the correction loop.
   The input times are examples; the calculations are the ones a MainDevice does.
   Compile: gcc -std=c11 -Wall -Wextra -O2 18_dc_delays.c -o 18_dc_delays */
#include <stdio.h>
#include <stdint.h>

#define N 4                               /* SubDevices in a line; number 1 is the reference */

int main(void)
{
    /* Local times (ns, 32 bits) recorded by each SubDevice when the same frame passed
       through its port 0 (outbound) and came back through its port 1 (return). Each clock
       has its own origin: absolute values are not compared between devices, only the
       differences within one device. The last one has nothing connected to port 1. */
    uint32_t p0[N] = { 1000000u, 7340520u,  52000980u, 900001510u };
    uint32_t p1[N] = { 1003120u, 7342600u,  52002040u, 0 };
    uint32_t round_trip[N];                /* how long the frame took to go and return from i */
    int32_t segment[N];                    /* delay between i-1 and i */
    int32_t delay[N];                      /* accumulated delay from the reference */

    for (int i = 0; i < N; i++)            /* 32-bit unsigned subtraction: tolerates wraparound */
        round_trip[i] = (i < N - 1) ? (uint32_t)(p1[i] - p0[i]) : 0;

    delay[0] = 0;
    printf("SubDevice  trip(ns)  segment(ns)  delay from the reference(ns)\n");
    printf("    1      %6u          -            0\n", round_trip[0]);
    for (int i = 1; i < N; i++) {
        /* the round trip from i-1, minus the round trip from i, is twice the
           segment between the two (out and back over the same cable) */
        segment[i] = (int32_t)(round_trip[i - 1] - round_trip[i]) / 2;
        delay[i] = delay[i - 1] + segment[i];
        printf("    %d      %6u      %6d       %6d\n", i + 1, round_trip[i], segment[i], delay[i]);
    }

    /* Offset: the measurement frame passed through the reference at time p0[0] (reference
       time) and reached SubDevice i delay[i] ns later. At that instant the local clock of i
       showed p0[i]. What must be added to it so that it shows the reference time: */
    printf("\nSubDevice  offset to write to 0x0920 (ns)\n");
    for (int i = 0; i < N; i++) {
        int64_t off = ((int64_t)p0[0] + delay[i]) - (int64_t)p0[i];
        printf("    %d      %+lld\n", i + 1, (long long)off);
    }

    /* Drift: the clock of SubDevice 2 runs 50 ppm fast = 50 ns every ms. In each 1 ms cycle
       the MainDevice sends the reference time (ARMW/FRMW on 0x0910) and the SubDevice
       compares. Simplified model of the loop: it corrects a fraction of the error and
       accumulates a speed correction. A real ESC does it with its own filter. */
    double err_free = 0, err = 0, speed = 0;
    const double drift = 50.0;             /* ns gained per 1 ms cycle */
    printf("\ncycle     uncorrected(ns)       corrected(ns)\n");
    for (int c = 1; c <= 400; c++) {
        err_free += drift;                 /* nobody corrects it: it grows without limit */
        err += drift + speed;              /* the loop adjusts the speed of the clock */
        speed -= 0.05 * err;               /* integral: learns the drift */
        err -= 0.3 * err;                  /* proportional: trims part of the error */
        if (c == 1 || c == 2 || c == 5 || c == 10 || c == 20 || c == 50 || c == 100 || c == 400)
            printf("%5d  %18.0f  %18.1f\n", c, err_free,
                   (err > -0.05 && err < 0.05) ? 0.0 : err);   /* avoids "-0.0" */
    }
    return 0;
}
