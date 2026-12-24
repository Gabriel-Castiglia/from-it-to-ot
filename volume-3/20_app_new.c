/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 20_app_new.c - the same logic, running in a thread that belongs to the
   application (chapter 8 of Volume 2). The MainDevice wakes it up in each cycle by calling
   app_cycle_start, an entry point that only version 2 knows. That call passes the
   outputs already calculated to the image, and the new inputs to the thread.
   gcc -shared -fPIC -pthread 20_app_new.c -o libapp_new.so                      */
#include <stdint.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdatomic.h>

struct image { volatile uint32_t inputs, outputs; };
extern struct image *md_image(void);
static struct image *im;

static sem_t wake_up;                    /* posted by app_cycle_start, once per cycle   */
static pthread_t thread;
static atomic_int keep_running = 1;
static atomic_uint inputs_copy, outputs_ready;   /* the "pass" between the two threads */

static void *control(void *arg)
{
    (void)arg;
    for (;;) {
        sem_wait(&wake_up);                       /* with no signal, it stays here forever */
        if (!atomic_load(&keep_running)) break;
        atomic_store(&outputs_ready, atomic_load(&inputs_copy));   /* the logic: a mirror */
    }
    return 0;
}

int app_init(void)
{
    im = md_image();
    if (sem_init(&wake_up, 0, 0) != 0) return -1;
    return pthread_create(&thread, 0, control, 0) == 0 ? 0 : -1;
}
void app_cycle_start(void)
{
    im->outputs = atomic_load(&outputs_ready);    /* what the thread calculated, to the image */
    atomic_store(&inputs_copy, im->inputs);       /* the new inputs, to the thread            */
    sem_post(&wake_up);
}
void app_cycle(void) { }                          /* nothing: the thread does the work   */
void app_exit(void)
{
    atomic_store(&keep_running, 0);
    sem_post(&wake_up);
    pthread_join(thread, 0);
}
