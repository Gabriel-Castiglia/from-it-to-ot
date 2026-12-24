/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 13_race.c - two threads add to the same counter: with no protection,
   with a mutex, and with an atomic operation */
#include <stdio.h>
#include <string.h>      /* strcmp                                                  */
#include <pthread.h>
#include <stdatomic.h>   /* atomic_long, atomic_fetch_add (C11)                     */

#define PASSES 1000000

static long counter;                           /* the shared data item             */
static atomic_long atomic_counter;             /* its atomic version               */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int mode;                               /* 0 nothing, 1 mutex, 2 atomic     */

static void *add(void *arg)
{
    (void)arg;
    for (int i = 0; i < PASSES; i++) {
        if (mode == 0) {
            counter++;                         /* read, add, write: 3 steps        */
        } else if (mode == 1) {
            pthread_mutex_lock(&lock);         /* one at a time                    */
            counter++;
            pthread_mutex_unlock(&lock);
        } else {
            atomic_fetch_add(&atomic_counter, 1);     /* the 3 steps, indivisible */
        }
    }
    return NULL;
}

int main(int argc, char *argv[])
{
    if (argc > 1 && strcmp(argv[1], "mutex") == 0)  mode = 1;
    if (argc > 1 && strcmp(argv[1], "atomic") == 0) mode = 2;

    pthread_t a, b;
    pthread_create(&a, NULL, add, NULL);
    pthread_create(&b, NULL, add, NULL);
    pthread_join(a, NULL);                     /* wait for both                    */
    pthread_join(b, NULL);

    long total = (mode == 2) ? atomic_load(&atomic_counter) : counter;
    printf("expected %d, got %ld\n", 2 * PASSES, total);
    return 0;
}
