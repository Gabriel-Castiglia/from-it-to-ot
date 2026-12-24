/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 09_inversion.c - priority inversion with three threads on a single CPU     */
/* Usage: sudo ./09_inversion none|inherit [cpu]                                    */
#define _GNU_SOURCE              /* for CPU_SET and pthread_attr_setaffinity_np     */
#include <stdio.h>               /* printf, fprintf                                 */
#include <stdlib.h>              /* atoi, exit                                      */
#include <string.h>              /* strcmp                                          */
#include <time.h>                /* clock_gettime, clock_nanosleep                  */
#include <pthread.h>             /* threads, mutexes, and their attributes          */
#include <sched.h>               /* SCHED_FIFO, cpu_set_t                           */
#include <sys/mman.h>            /* mlockall                                        */

#define MS 1000000LL             /* nanoseconds in one millisecond                  */

static pthread_mutex_t resource; /* the shared resource (a UART, for example)       */
static struct timespec t0;       /* starting instant, common to the three threads   */
static int cpu = 1;              /* the only CPU where all three run                */

static long long ns(const struct timespec *t) { return t->tv_sec * 1000000000LL + t->tv_nsec; }

static long long now_ms_x10(void)              /* tenths of a ms since t0, for the log */
{
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return (ns(&t) - ns(&t0)) / 100000;
}

/* Sleep until t0 + ms (an absolute instant, like the loop in chapter 3). */
static void sleep_until(long long ms)
{
    struct timespec t = t0;
    long long n = ns(&t) + ms * MS;
    t.tv_sec = n / 1000000000LL; t.tv_nsec = n % 1000000000LL;
    clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, NULL);
}

/* Work for 'ms' milliseconds of our own CPU time: time spent preempted does not count. */
static void work(long long ms)
{
    struct timespec a, b;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &a);
    do clock_gettime(CLOCK_THREAD_CPUTIME_ID, &b); while (ns(&b) - ns(&a) < ms * MS);
}

/* Log kept in memory: no printf while the threads compete (chapter 3). */
static char log_lines[16][64];
static int  nlines;
static pthread_mutex_t mlog = PTHREAD_MUTEX_INITIALIZER;
static void record(const char *what)
{
    long long t = now_ms_x10();
    pthread_mutex_lock(&mlog);
    snprintf(log_lines[nlines++], sizeof log_lines[0], "%6.1f ms  %s", t / 10.0, what);
    pthread_mutex_unlock(&mlog);
}

static void *low(void *arg)       /* priority 10: takes the resource and works 20 ms with it */
{
    (void)arg;
    sleep_until(0);
    pthread_mutex_lock(&resource);  record("LOW    takes the resource");
    work(20);
    record("LOW    releases the resource");  pthread_mutex_unlock(&resource);
    return NULL;
}

static long long high_wait;       /* how long the high task waited for the resource, in ns */

static void *high(void *arg)      /* priority 30: at 2 ms it needs the resource        */
{
    (void)arg;
    struct timespec a, b;
    sleep_until(2);
    record("HIGH   asks for the resource");
    clock_gettime(CLOCK_MONOTONIC, &a);
    pthread_mutex_lock(&resource);
    clock_gettime(CLOCK_MONOTONIC, &b);
    record("HIGH   gets the resource");
    work(1);
    pthread_mutex_unlock(&resource);
    high_wait = ns(&b) - ns(&a);
    return NULL;
}

static void *medium(void *arg)    /* priority 20: at 4 ms it works 100 ms and touches nothing */
{
    (void)arg;
    sleep_until(4);
    record("MEDIUM starts 100 ms of computation");
    work(100);
    record("MEDIUM finishes");
    return NULL;
}

/* Create a SCHED_FIFO thread with the requested priority, pinned to the chosen CPU. */
static pthread_t launch(void *(*f)(void *), int prio)
{
    pthread_attr_t at; struct sched_param sp = { .sched_priority = prio };
    cpu_set_t c; CPU_ZERO(&c); CPU_SET(cpu, &c);
    pthread_attr_init(&at);
    pthread_attr_setinheritsched(&at, PTHREAD_EXPLICIT_SCHED);   /* use THESE attributes  */
    pthread_attr_setschedpolicy(&at, SCHED_FIFO);
    pthread_attr_setschedparam(&at, &sp);
    pthread_attr_setaffinity_np(&at, sizeof c, &c);
    pthread_t h;
    int e = pthread_create(&h, &at, f, NULL);
    if (e) { fprintf(stderr, "pthread_create: error %d (missing sudo?)\n", e); exit(1); }
    return h;
}

int main(int argc, char *argv[])
{
    if (argc < 2) { fprintf(stderr, "usage: %s none|inherit [cpu]\n", argv[0]); return 1; }
    int inherit = strcmp(argv[1], "inherit") == 0;
    if (argc > 2) cpu = atoi(argv[2]);
    mlockall(MCL_CURRENT | MCL_FUTURE);               /* no page faults                    */

    /* The mutex, with or without priority inheritance: the only difference between runs. */
    pthread_mutexattr_t ma;
    pthread_mutexattr_init(&ma);
    pthread_mutexattr_setprotocol(&ma, inherit ? PTHREAD_PRIO_INHERIT : PTHREAD_PRIO_NONE);
    pthread_mutex_init(&resource, &ma);

    clock_gettime(CLOCK_MONOTONIC, &t0);
    t0.tv_nsec += 50 * MS;                            /* start 50 ms from now              */
    if (t0.tv_nsec >= 1000000000L) { t0.tv_nsec -= 1000000000L; t0.tv_sec++; }

    pthread_t h1 = launch(low, 10), h2 = launch(high, 30), h3 = launch(medium, 20);
    pthread_join(h1, NULL); pthread_join(h2, NULL); pthread_join(h3, NULL);

    printf("mutex protocol: %s, CPU %d\n", inherit ? "priority inheritance" : "none", cpu);
    for (int i = 0; i < nlines; i++) printf("%s\n", log_lines[i]);
    printf("the HIGH task waited %.1f ms for the resource\n", high_wait / 1e6);
    return 0;
}
