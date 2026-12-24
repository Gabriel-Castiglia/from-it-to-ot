/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: costs.c - what it costs to cross into the kernel and to touch new memory */
#define _GNU_SOURCE              /* for syscall() and SYS_getppid                   */
#include <stdio.h>               /* printf                                          */
#include <stdlib.h>              /* malloc, free                                    */
#include <string.h>              /* memset                                          */
#include <time.h>                /* clock_gettime, CLOCK_MONOTONIC                  */
#include <unistd.h>              /* syscall                                         */
#include <sys/syscall.h>         /* SYS_getppid: the number of the call             */
#include <sys/resource.h>        /* getrusage: how many page faults there were      */

/* Nanoseconds from a clock that does not jump with the time of day (chapter 3). */
static long long now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000000LL + t.tv_nsec;
}

/* An ordinary function, which does not enter the kernel. 'noinline' keeps the
   compiler from removing it by pasting its code in place of the call. */
__attribute__((noinline)) static long ordinary_function(long x) { return x + 1; }

/* "Minor" page faults accumulated by this process so far. */
static long page_faults(void)
{
    struct rusage u;
    getrusage(RUSAGE_SELF, &u);
    return u.ru_minflt;
}

int main(void)
{
    const int N = 1000000;                        /* one million repetitions       */
    volatile long accum = 0;                      /* volatile: not optimized away  */

    long long t0 = now_ns();
    for (int i = 0; i < N; i++) accum += ordinary_function(i);
    long long t1 = now_ns();
    for (int i = 0; i < N; i++) accum += syscall(SYS_getppid); /* into the kernel   */
    long long t2 = now_ns();
    printf("ordinary function:  %6.1f ns per call\n", (double)(t1 - t0) / N);
    printf("system call:        %6.1f ns per call\n", (double)(t2 - t1) / N);

    size_t size = 64u << 20;                      /* 64 MiB = 16,384 pages of 4 KiB */
    char *p = malloc(size);                       /* reserves addresses, not RAM    */
    if (p == NULL) return 1;                      /* no memory: nothing to measure  */
    long f0 = page_faults();
    long long t3 = now_ns();
    memset(p, 1, size);                           /* 1st pass: every page is new    */
    __asm__ volatile("" : : "r"(p) : "memory");   /* so the compiler cannot skip it */
    long long t4 = now_ns();
    long f1 = page_faults();
    memset(p, 2, size);                           /* 2nd pass: already in RAM       */
    __asm__ volatile("" : : "r"(p) : "memory");
    long long t5 = now_ns();
    long f2 = page_faults();
    printf("1st pass over 64 MiB: %6.2f ms, %ld page faults\n", (t4 - t3) / 1e6, f1 - f0);
    printf("2nd pass over 64 MiB: %6.2f ms, %ld page faults\n", (t5 - t4) / 1e6, f2 - f1);
    free(p);
    return 0;
}
