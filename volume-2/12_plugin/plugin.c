/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: plugin.c - an application that another program loads at run time */
#include <stdio.h>

#ifdef NO_EXPORT
#define APP_EXPORT                                    /* to see the failure         */
#else
#define APP_EXPORT __attribute__((visibility("default")))   /* "visible outside"    */
#endif

static int cycles;                                    /* private to the plugin      */

void internal_helper(void)                            /* not static, but with       */
{                                                     /* -fvisibility=hidden it is  */
    cycles = 0;                                       /* hidden all the same        */
}

APP_EXPORT int app_start(void)                        /* the entry points that      */
{                                                     /* the host looks up by       */
    internal_helper();                                /* name                       */
    printf("plugin: started\n");
    return 0;
}

APP_EXPORT void app_cycle(void)
{
    cycles++;
}

APP_EXPORT int app_cycles(void)
{
    return cycles;
}
