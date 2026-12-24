/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: loop.c - a periodic loop that measures how late the kernel wakes it up */
#define _GNU_SOURCE              /* for the glibc extensions (sched_*, clock_*)      */
#include <stdio.h>               /* printf, perror                                   */
#include <stdlib.h>              /* atol, atoi                                       */
#include <time.h>                /* clock_gettime, clock_nanosleep                   */
#include <sched.h>               /* sched_setscheduler, SCHED_FIFO                   */
#include <sys/mman.h>            /* mlockall                                         */

#define NS_PER_S 1000000000LL    /* nanoseconds in one second                        */
#define BINS 1000                /* histogram, 0 to 999 µs; the rest, in the last    */

static long histo[BINS];         /* histo[u] = how many cycles came u µs late        */

/* Adds 'ns' nanoseconds to a point in time, carrying into the seconds. */
static void add_ns(struct timespec *t, long long ns)
{
    t->tv_nsec += ns;
    while (t->tv_nsec >= NS_PER_S) { t->tv_nsec -= NS_PER_S; t->tv_sec++; }
}

/* Difference a - b in nanoseconds (signed). */
static long long diff_ns(const struct timespec *a, const struct timespec *b)
{
    return (a->tv_sec - b->tv_sec) * NS_PER_S + (a->tv_nsec - b->tv_nsec);
}

int main(int argc, char *argv[])
{
    long cycle_us = (argc > 1) ? atol(argv[1]) : 250;    /* period of the loop        */
    long cycles   = (argc > 2) ? atol(argv[2]) : 40000;  /* 40,000 × 250 µs = 10 s    */
    int  prio     = (argc > 3) ? atoi(argv[3]) : 80;     /* 0 = normal policy         */

    /* 1. Lock all memory in RAM: no page faults inside the loop. */
    if (mlockall(MCL_CURRENT | MCL_FUTURE) != 0) perror("mlockall");

    /* 2. Ask for real-time priority (needs permission: sudo or LimitRTPRIO). */
    if (prio > 0) {
        struct sched_param sp = { .sched_priority = prio };
        if (sched_setscheduler(0, SCHED_FIFO, &sp) != 0) perror("sched_setscheduler");
    }

    struct timespec next_t, now;                  /* the target time and the real one */
    long long minimum = NS_PER_S, maximum = 0, sum = 0;
    clock_gettime(CLOCK_MONOTONIC, &next_t);      /* starting point                   */

    for (long i = 0; i < cycles; i++) {
        add_ns(&next_t, cycle_us * 1000LL);       /* 3. the next ABSOLUTE target      */
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next_t, NULL); /* sleep      */
        clock_gettime(CLOCK_MONOTONIC, &now);     /* 4. what time did I wake up?      */
        long long lat = diff_ns(&now, &next_t);   /* how late: now - target           */

        if (lat < minimum) minimum = lat;
        if (lat > maximum) maximum = lat;
        sum += lat;
        long u = lat / 1000;                      /* to µs, for the histogram         */
        histo[u < BINS ? u : BINS - 1]++;
        /* The work of the cycle would go here. No printf inside the loop. */
    }

    /* 5. Print only at the end, once the loop is over.       */
    printf("cycles %ld of %ld us, priority %d\n", cycles, cycle_us, prio);
    printf("latency min %.1f us, avg %.1f us, max %.1f us\n",
           minimum / 1e3, (double)sum / cycles / 1e3, maximum / 1e3);
    for (int u = 0; u < BINS; u++)
        if (histo[u]) printf("%4d us: %ld\n", u, histo[u]);
    return 0;
}
