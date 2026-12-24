/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 20_maindevice_sim.c - the contract between a MainDevice and its application,
   reduced to the essentials (section 5.4). It does not talk to any network: it
   simulates a 1 ms cycle in which inputs "arrive" (a counter) and the outputs left by
   the application "go out". It loads the application with dlopen and looks up its
   entry points by name with dlsym. It is compiled in two versions:
     gcc -rdynamic -DVERSION_MD=1 ... : knows app_init, app_cycle, and app_exit
     gcc -rdynamic -DVERSION_MD=2 ... : also knows app_cycle_start (optional)
   Usage: ./md_vN <application.so> [cycles]                                       */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>       /* memcpy                                                  */
#include <time.h>
#include <dlfcn.h>        /* dlopen, dlsym, dlerror                                  */

#ifndef VERSION_MD
#define VERSION_MD 2
#endif

/* The process image: what the application reads (inputs) and writes (outputs).
   The MainDevice offers it through an exported function (hence linking with -rdynamic). */
struct image { volatile uint32_t inputs, outputs; };
static struct image img;
struct image *md_image(void) { return &img; }

typedef int  (*fn_int)(void);
typedef void (*fn_void)(void);
static void call(fn_void f) { if (f) f(); }        /* the "trampoline": if missing, no call */

/* dlsym returns void *; standard C does not define its conversion to a function pointer (POSIX
   does guarantee it): copying the bytes avoids it and gives no warnings with -Wpedantic. */
static fn_void lookup(void *h, const char *name)
{
    void *p = dlsym(h, name);
    fn_void f;
    memcpy(&f, &p, sizeof f);
    return f;                                       /* NULL if the name is not there  */
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s <application.so> [cycles]\n", argv[0]); return 2; }
    long cycles = argc > 2 ? atol(argv[2]) : 1000;

    /* RTLD_NOW: resolve every symbol now, so that a missing one fails here and not halfway through the run. */
    void *h = dlopen(argv[1], RTLD_NOW);
    if (!h) { fprintf(stderr, "could not load the application: %s\n", dlerror()); return 1; }

    fn_int  app_init  = (fn_int)lookup(h, "app_init");         /* required */
    fn_void app_cycle = lookup(h, "app_cycle");
    fn_void app_exit  = lookup(h, "app_exit");
    fn_void app_cycle_start = NULL;
#if VERSION_MD >= 2
    app_cycle_start = lookup(h, "app_cycle_start");            /* new in version 2 */
#endif
    printf("MainDevice v%d, application %s: init %s, cycle %s, exit %s, cycle_start %s\n",
           VERSION_MD, argv[1], app_init ? "yes" : "no", app_cycle ? "yes" : "no",
           app_exit ? "yes" : "no", app_cycle_start ? "yes" : "no");
    if (!app_init || app_init() != 0) { fprintf(stderr, "app_init is missing or failed\n"); return 1; }

    struct timespec next_t;
    clock_gettime(CLOCK_MONOTONIC, &next_t);
    uint32_t last = 0;
    long changes = 0, unchanged = 0, max_unchanged = 0;
    for (long c = 1; c <= cycles; c++) {
        next_t.tv_nsec += 1000000;                          /* 1 ms cycle, absolute   */
        if (next_t.tv_nsec >= 1000000000) { next_t.tv_nsec -= 1000000000; next_t.tv_sec++; }
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next_t, NULL);

        img.inputs = (uint32_t)c;                           /* "the frame came back"  */
        call(app_cycle_start);                              /* version 2 only         */
        call(app_cycle);
        if (img.outputs != last) { changes++; last = img.outputs; unchanged = 0; }   /* "the frame goes out" */
        else if (++unchanged > max_unchanged) max_unchanged = unchanged;
    }
    call(app_exit);
    printf("  %ld cycles; the outputs changed %ld times; longest stretch without a change: %ld cycles; "
           "last output %u with input %u\n", cycles, changes, max_unchanged,
           (unsigned)img.outputs, (unsigned)img.inputs);
    dlclose(h);
    return 0;
}
