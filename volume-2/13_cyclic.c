/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 13_cyclic.c - a cyclic thread "done right": locked memory, fixed core,
   real-time priority, and an absolute alarm clock. Measures how late it wakes up. */
#define _GNU_SOURCE      /* pthread_setaffinity_np, CPU_SET: Linux extensions       */
#include <stdio.h>
#include <stdlib.h>      /* atoi                                                    */
#include <string.h>      /* strerror                                                */
#include <errno.h>
#include <time.h>        /* clock_gettime, clock_nanosleep                          */
#include <sched.h>       /* SCHED_FIFO, cpu_set_t, sched_getcpu                     */
#include <pthread.h>
#include <sys/mman.h>    /* mlockall                                                */

static int period_us, cycles, cpu, priority;

static long long ns(const struct timespec *t) { return t->tv_sec * 1000000000LL + t->tv_nsec; }

static void add_ns(struct timespec *t, long d)            /* t += d nanoseconds     */
{
    t->tv_nsec += d;
    while (t->tv_nsec >= 1000000000L) { t->tv_nsec -= 1000000000L; t->tv_sec++; }
}

static void *cycle(void *arg)
{
    (void)arg;
    /* 1. Pin to one core. It fails if the core is not in the allowed mask. */
    cpu_set_t m;
    CPU_ZERO(&m);
    CPU_SET(cpu, &m);
    int r = pthread_setaffinity_np(pthread_self(), sizeof m, &m);
    if (r != 0) printf("affinity to CPU %d: %s\n", cpu, strerror(r));    /* returns the error, not errno */

    /* 2. Touch in advance the stack we are going to use: no page faults later on. */
    volatile char stack[64 * 1024];
    for (size_t k = 0; k < sizeof stack; k += 4096) stack[k] = 0; /* one write per page */

    long long worst = 0, sum = 0, best = 1LL << 60;
    struct timespec next_t, now;
    clock_gettime(CLOCK_MONOTONIC, &next_t);               /* starting point        */
    for (int i = 0; i < cycles; i++) {
        add_ns(&next_t, period_us * 1000L);                /* next wake-up          */
        /* ABSTIME: sleep UNTIL an instant, not "for" a while: error does not build up */
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next_t, NULL);
        clock_gettime(CLOCK_MONOTONIC, &now);
        long long late = ns(&now) - ns(&next_t);           /* wake-up latency       */
        if (late > worst) worst = late;
        if (late < best) best = late;
        sum += late;
        /* ... the work of the cycle would go here ... */
    }
    printf("CPU %d, %d cycles of %d us: late min %lld us, avg %lld us, max %lld us\n",
           sched_getcpu(), cycles, period_us, best / 1000, sum / cycles / 1000, worst / 1000);
    return NULL;
}

int main(int argc, char *argv[])
{
    period_us = (argc > 1) ? atoi(argv[1]) : 1000;
    cycles    = (argc > 2) ? atoi(argv[2]) : 10000;
    cpu       = (argc > 3) ? atoi(argv[3]) : 1;
    priority  = (argc > 4) ? atoi(argv[4]) : 80;           /* 0 = no real time      */

    /* Lock into RAM everything the process has and whatever it asks for later. */
    if (mlockall(MCL_CURRENT | MCL_FUTURE) != 0)
        printf("mlockall: %s (continuing without locking memory)\n", strerror(errno));

    pthread_attr_t at;
    pthread_attr_init(&at);
    /* 256 KiB stack. The default is 8 MiB, and with memory locked it does not fit
       within an ordinary user's limit (ulimit -l): pthread_create fails with EAGAIN. */
    pthread_attr_setstacksize(&at, 256 * 1024);
    if (priority > 0) {
        struct sched_param sp = { .sched_priority = priority };
        pthread_attr_setschedpolicy(&at, SCHED_FIFO);      /* real-time policy       */
        pthread_attr_setschedparam(&at, &sp);              /* and priority (1-99)    */
        /* Without this the thread INHERITS its creator's policy and the lines above are ignored. */
        pthread_attr_setinheritsched(&at, PTHREAD_EXPLICIT_SCHED);
    }
    pthread_t h;
    int r = pthread_create(&h, &at, cycle, NULL);
    if (r == EPERM) {                                      /* no permission for RT   */
        printf("SCHED_FIFO %d: %s; continuing with the normal policy\n", priority, strerror(r));
        pthread_attr_destroy(&at);
        pthread_attr_init(&at);
        pthread_attr_setstacksize(&at, 256 * 1024);        /* same stack size        */
        r = pthread_create(&h, &at, cycle, NULL);
    }
    if (r != 0) { printf("pthread_create: %s\n", strerror(r)); return 1; }
    pthread_join(h, NULL);
    pthread_attr_destroy(&at);
    return 0;
}
