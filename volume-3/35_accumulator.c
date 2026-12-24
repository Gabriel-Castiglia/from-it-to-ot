/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* 35_accumulator.c - Case 9.5: the wait correction that overflows.
 *
 * It reproduces, without hardware, the arithmetic of a receive thread that corrects
 * its wait with an accumulator of nanoseconds in a signed 32-bit integer.
 * The accumulator drops 1000 ns per pass (the correction is always applied) and:
 *   1. within a few passes the wait requested from nanosleep is negative: it returns EINVAL
 *      and does NOT sleep, but the thread keeps draining the queue;
 *   2. at some point it crosses INT32_MIN and "wraps around" to a huge positive value:
 *      tv_nsec >= 1e9, EINVAL again and no sleep (grace window);
 *   3. when the value drops below 1e9 - base, the wait becomes valid again and lasts
 *      almost one second per pass: the thread stops draining the receive queue.
 * Then it shows the fix: a 64-bit accumulator with a floor.
 *
 * Compile:  gcc -std=c11 -Wall -Wextra -O2 35_accumulator.c -o 35_accumulator
 */
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define BASE_NS   103480LL    /* base wait per pass; in the case, about 103 µs       */
#define START     9000LL      /* accumulator value when the drift begins             */
#define STEP      (-1000LL)   /* what the correction subtracts on each pass          */
#define FLOOR     0LL         /* the fix: the accumulator never goes below this      */

/* Stores a value in 32 signed bits the way the hardware would: modulo 2^32.
 * It uses unsigned arithmetic to stay clear of signed overflow (UB). */
static int32_t to_int32(int64_t v)
{
    uint32_t u = (uint32_t)(uint64_t)v;              /* keeps the low 32 bits          */
    return (u <= INT32_MAX) ? (int32_t)u : (int32_t)(u - 2147483648u) + INT32_MIN;
}

int main(void)
{
    /* --- 1. When does it stop sleeping, and when does the accumulator wrap? ----- */
    int32_t accum = (int32_t)START;
    int64_t pass = 0;
    int negative = 0;                                    /* already reported?          */
    for (;;) {
        int32_t next = to_int32((int64_t)accum + STEP);  /* what the int32_t stores    */
        pass++;
        if (!negative && BASE_NS + next < 0) {           /* the wait is now negative   */
            struct timespec n = { 0, (long)(BASE_NS + next) };
            int e = nanosleep(&n, NULL);
            printf("pass %" PRId64 ": nanosleep(tv_nsec=%ld) -> %d (%s)\n",
                   pass, n.tv_nsec, e, e ? strerror(errno) : "slept");
            negative = 1;
        }
        if (next > accum) {                              /* it went down and came out larger */
            printf("overflow at pass %" PRId64 ": %" PRId32 " -> %" PRId32 "\n",
                   pass, accum, next);
            accum = next;
            break;
        }
        accum = next;
    }

    /* --- 2. The grace window: nanosleep rejects the wait ------------------------ */
    struct timespec t = { 0, (long)(BASE_NS + accum) };  /* tv_nsec out of range      */
    int r = nanosleep(&t, NULL);
    printf("nanosleep(tv_nsec=%ld) -> %d (%s)\n",
           t.tv_nsec, r, r ? strerror(errno) : "slept");

    int64_t grace = 0;
    while (BASE_NS + accum > 999999999LL) {              /* while it is still EINVAL   */
        accum = to_int32((int64_t)accum + STEP);
        grace++;
    }
    printf("grace passes (EINVAL, no sleep): %" PRId64 "\n", grace);
    printf("first valid wait: %.3f s per pass\n", (BASE_NS + accum) / 1e9);

    /* --- 3. The fix: 64 bits and a floor ------------------------------------------ */
    int64_t accum64 = START;
    int64_t clamps = 0;
    for (int64_t v = 0; v < 5000000; v++) {                  /* more passes than the overflow */
        accum64 += STEP;
        if (accum64 < FLOOR) { accum64 = FLOOR; clamps++; }  /* each clamp = a decrement that */
    }                                                        /* would apply without the floor */
    printf("with floor: final accumulator %" PRId64 " ns, %" PRId64 " decrements blocked\n",
           accum64, clamps);
    return 0;
}
