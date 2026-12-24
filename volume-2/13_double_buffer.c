/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 13_double_buffer.c - the "stack" thread and the application thread on two
   cores, handing each other the process image in three ways:
     nolock      both touch the shared buffer with no protection (BAD, on purpose)
     shortlock   lock held only during the copy; each one works on its own copy
     longlock    the application holds the lock while it processes (BAD)
   Measures torn reads and how long the stack thread waits for the lock. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <sched.h>
#include <pthread.h>
#include <stdatomic.h>

#define CHANNELS 65536       /* 256 KiB: oversized on purpose, so that the copy takes time */

typedef struct {                               /* consistent if every v[i]          */
    uint32_t cycle;                            /* is equal to cycle                 */
    uint32_t v[CHANNELS];
} image_t;

static image_t stack_image;                    /* only the stack thread touches it  */
static image_t shared_data;                    /* the only area both of them touch  */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static atomic_int done;                        /* end notice, stack to application  */

static int mode, cpu_stack, cpu_app, cycles, work_us;
static long long max_wait_ns, max_late_ns;     /* written only by the stack         */
static long readings, torn;                    /* written only by the application   */

static long long now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000000LL + t.tv_nsec;
}

static void pin_cpu(int cpu)
{
    cpu_set_t m;
    CPU_ZERO(&m);
    CPU_SET(cpu, &m);
    if (pthread_setaffinity_np(pthread_self(), sizeof m, &m) != 0)
        fprintf(stderr, "could not pin to CPU %d\n", cpu);
}

static void work(void)                         /* simulates the control logic       */
{
    long long until = now_ns() + work_us * 1000LL;
    while (now_ns() < until)
        ;
}

static void *stack_thread(void *arg)
{
    (void)arg;
    pin_cpu(cpu_stack);
    struct timespec next_t;
    clock_gettime(CLOCK_MONOTONIC, &next_t);
    for (int c = 1; c <= cycles; c++) {
        next_t.tv_nsec += 1000000;                             /* 1 ms cycle      */
        if (next_t.tv_nsec >= 1000000000) { next_t.tv_nsec -= 1000000000; next_t.tv_sec++; }
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next_t, NULL);
        long long late = now_ns() - (next_t.tv_sec * 1000000000LL + next_t.tv_nsec);
        if (late > max_late_ns) max_late_ns = late;

        stack_image.cycle = (uint32_t)c;                       /* "frame arrived"   */
        for (int i = 0; i < CHANNELS; i++) stack_image.v[i] = (uint32_t)c;

        if (mode == 0) {                                       /* no lock           */
            volatile uint32_t *d = (volatile uint32_t *)&shared_data;
            const uint32_t *o = (const uint32_t *)&stack_image;
            for (size_t i = 0; i < sizeof(image_t) / 4; i++) d[i] = o[i];
        } else {
            long long t0 = now_ns();
            pthread_mutex_lock(&lock);                         /* it may wait       */
            long long wait_time = now_ns() - t0;
            memcpy(&shared_data, &stack_image, sizeof shared_data);
            pthread_mutex_unlock(&lock);
            if (wait_time > max_wait_ns) max_wait_ns = wait_time;
        }
    }
    atomic_store(&done, 1);
    return NULL;
}

static void *app_thread(void *arg)
{
    (void)arg;
    pin_cpu(cpu_app);
    static image_t own_copy;                                   /* its private copy  */
    struct timespec next_t;
    clock_gettime(CLOCK_MONOTONIC, &next_t);
    while (!atomic_load(&done)) {
        next_t.tv_nsec += 1700000;                   /* its cycle: 1.7 ms (not a multiple of 1 ms) */
        if (next_t.tv_nsec >= 1000000000) { next_t.tv_nsec -= 1000000000; next_t.tv_sec++; }
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next_t, NULL);
        if (mode == 0) {
            const volatile uint32_t *o = (const volatile uint32_t *)&shared_data;
            uint32_t *d = (uint32_t *)&own_copy;
            for (size_t i = 0; i < sizeof(image_t) / 4; i++) d[i] = o[i];
            work();
        } else if (mode == 1) {
            pthread_mutex_lock(&lock);
            memcpy(&own_copy, &shared_data, sizeof own_copy);  /* only the copy     */
            pthread_mutex_unlock(&lock);
            work();                                            /* outside the lock */
        } else {
            pthread_mutex_lock(&lock);
            memcpy(&own_copy, &shared_data, sizeof own_copy);
            work();                                            /* lock still held!  */
            pthread_mutex_unlock(&lock);
        }
        readings++;
        for (int i = 0; i < CHANNELS; i++)
            if (own_copy.v[i] != own_copy.cycle) { torn++; break; }  /* old/new mixture */
    }
    return NULL;
}

int main(int argc, char *argv[])
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s nolock|shortlock|longlock [cpu_stack cpu_app cycles work_us]\n", argv[0]);
        return 1;
    }
    mode      = !strcmp(argv[1], "nolock") ? 0 : !strcmp(argv[1], "shortlock") ? 1 : 2;
    cpu_stack = (argc > 2) ? atoi(argv[2]) : 0;
    cpu_app   = (argc > 3) ? atoi(argv[3]) : 1;
    cycles    = (argc > 4) ? atoi(argv[4]) : 5000;
    work_us   = (argc > 5) ? atoi(argv[5]) : 200;

    pthread_t s, a;
    pthread_create(&a, NULL, app_thread, NULL);
    pthread_create(&s, NULL, stack_thread, NULL);
    pthread_join(s, NULL);
    pthread_join(a, NULL);
    printf("%-10s readings %ld, torn %ld | stack: max wait for the lock %lld us, "
           "latest wake-up %lld us\n", argv[1], readings, torn,
           max_wait_ns / 1000, max_late_ns / 1000);
    return 0;
}
