/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* 22_grid.c - Why a periodic RTOS loop must not reset its time reference.
 * Chapter 7, section 7.3. It simulates, with a virtual clock, the "wait until" of an RTOS
 * (xTaskDelayUntil in FreeRTOS, a cyclic handler in µITRON): the task wakes up at
 * exact multiples of the period, unless the code overwrites the reference.
 *   gcc -std=c11 -Wall -Wextra -O2 22_grid.c -o 22_grid
 *   ./22_grid [period_us] [passes] [passes_per_long_one] [long_duration_us]
 */
#include <stdio.h>
#include <stdlib.h>

typedef struct { long passes, late; double end_us; } result;

/* policy 0: the reference always advances one period (the grid does not move).
 * policy 1: if the pass ran over the period, the reference is reset to "now"
 *           (the bug: a line such as 'last = now' in the overrun path). */
static result run(int policy, long period, long n, long every, long long_one)
{
    result r = {0, 0, 0};
    long now = 0, last = 0;                        /* µs, virtual clock */
    for (long v = 0; v < n; v++) {
        long work = (v % every == every - 1) ? long_one : period * 3 / 10;  /* 30 % or a long one */
        now += work;                               /* the pass does its work */
        long target = last + period;               /* the next wake-up on the grid */
        if (now >= target) {                       /* it is late: no sleep needed */
            r.late++;
            if (policy == 1) last = now;           /* THE BUG: shifts the grid for good */
            else             last = target;        /* the grid stays in place */
        } else {
            now = target;                          /* sleep until the target */
            last = target;
        }
        r.passes++;
    }
    r.end_us = (double)now;
    return r;
}

int main(int argc, char **argv)
{
    long period   = argc > 1 ? atol(argv[1]) : 1000;   /* 1 ms */
    long n        = argc > 2 ? atol(argv[2]) : 100000;
    long every    = argc > 3 ? atol(argv[3]) : 300;    /* one long pass every 300 */
    long long_one = argc > 4 ? atol(argv[4]) : 1900;   /* lasting 1.9 periods */
    printf("period %ld µs, %ld passes, one of %ld µs every %ld\n", period, n, long_one, every);
    const char *name[] = { "reference that advances one period", "reference reset when a pass is late" };
    for (int p = 0; p < 2; p++) {
        result r = run(p, period, n, every, long_one);
        printf("%-38s: mean period %.2f µs, late passes %ld, lag %.1f ms\n",
               name[p], r.end_us / r.passes, r.late, (r.end_us - (double)n * period) / 1000);
    }
    return 0;
}
