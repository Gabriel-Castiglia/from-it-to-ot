/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 12_wait.c - a flag that another thread changes: with and without volatile */
#include <stdio.h>       /* printf                                                  */
#include <pthread.h>     /* pthread_create, pthread_join                            */
#include <unistd.h>      /* sleep                                                   */

#ifdef WITH_VOLATILE                 /* chosen at compile time with -DWITH_VOLATILE */
static volatile int ready = 0;       /* "it can change from outside this code"      */
#else
static int ready = 0;                /* an ordinary variable                        */
#endif

/* The helper thread: waits one second and raises the flag. */
static void *helper(void *arg)
{
    (void)arg;                       /* argument not used: avoids the warning       */
    sleep(1);
    ready = 1;                       /* the OTHER thread writes the flag            */
    printf("helper: flag set to 1\n");
    return NULL;
}

int main(void)
{
    pthread_t h;
    pthread_create(&h, NULL, helper, NULL);     /* starts the second thread         */

    while (ready == 0)               /* busy wait: look at the flag nonstop         */
        ;

    printf("main: I saw it change\n");
    pthread_join(h, NULL);           /* wait for the helper to finish               */
    return 0;
}
