/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 09_queue.c - a message queue that copies, and the pitfall of passing pointers */
/* Usage: ./09_queue copy|reference                                                 */
#include <stdio.h>               /* printf                                          */
#include <string.h>              /* strcmp, memcpy                                  */
#include <time.h>                /* nanosleep                                       */
#include <pthread.h>             /* threads, mutexes, condition variables           */

#define CAPACITY  4              /* slots in the queue                              */
#define MESSAGES  200            /* how many the producer sends                     */

typedef struct { unsigned n; unsigned copy_of_n; } sample_t;     /* two fields that must match */

/* The queue: a ring of CAPACITY elements of 'size' bytes, protected by a mutex. */
typedef struct {
    unsigned char payload[CAPACITY][sizeof(sample_t)];
    size_t size;                                 /* bytes per element               */
    int head, tail, count;                       /* where to take, where to put, how many */
    pthread_mutex_t m;
    pthread_cond_t has_space, has_data;          /* to sleep without using CPU      */
} queue_t;

static void queue_init(queue_t *q, size_t size)
{
    q->size = size; q->head = q->tail = q->count = 0;
    pthread_mutex_init(&q->m, NULL);
    pthread_cond_init(&q->has_space, NULL);
    pthread_cond_init(&q->has_data, NULL);
}

/* Send: COPIES 'size' bytes into the queue. If it is full, the sender blocks.        */
static void queue_send(queue_t *q, const void *elem)
{
    pthread_mutex_lock(&q->m);
    while (q->count == CAPACITY) pthread_cond_wait(&q->has_space, &q->m);
    memcpy(q->payload[q->tail], elem, q->size);
    q->tail = (q->tail + 1) % CAPACITY; q->count++;
    pthread_cond_signal(&q->has_data);           /* wake the receiver, if asleep */
    pthread_mutex_unlock(&q->m);
}

/* Receive: copies the oldest element out. If it is empty, the receiver blocks.        */
static void queue_receive(queue_t *q, void *elem)
{
    pthread_mutex_lock(&q->m);
    while (q->count == 0) pthread_cond_wait(&q->has_data, &q->m);
    memcpy(elem, q->payload[q->head], q->size);
    q->head = (q->head + 1) % CAPACITY; q->count--;
    pthread_cond_signal(&q->has_space);
    pthread_mutex_unlock(&q->m);
}

static queue_t q;
static int by_reference;
static sample_t shared_data;     /* the ONLY buffer the producer uses in reference mode */

static void sleep_us(long us) { struct timespec t = { 0, us * 1000 }; nanosleep(&t, NULL); }

static void *producer(void *arg)      /* plays the "interrupt": one sample every 100 µs */
{
    (void)arg;
    for (unsigned i = 1; i <= MESSAGES; i++) {
        if (by_reference) {
            shared_data.n = i;                      /* overwrites the same buffer...   */
            sleep_us(1);                            /* (between the two fields)        */
            shared_data.copy_of_n = i;
            sample_t *p = &shared_data;
            queue_send(&q, &p);                     /* ...and sends its ADDRESS        */
        } else {
            sample_t m = { i, i };                  /* local variable: dies on each pass */
            queue_send(&q, &m);                     /* the CONTENTS are sent           */
        }
        sleep_us(100);
    }
    return NULL;
}

int main(int argc, char *argv[])
{
    by_reference = argc > 1 && strcmp(argv[1], "reference") == 0;
    queue_init(&q, by_reference ? sizeof(sample_t *) : sizeof(sample_t));

    pthread_t h;
    pthread_create(&h, NULL, producer, NULL);

    unsigned expected = 1, skipped = 0, torn = 0;
    for (int k = 0; k < MESSAGES; k++) {
        sample_t m;
        if (by_reference) { sample_t *p; queue_receive(&q, &p); sleep_us(300); m = *p; }
        else              {              queue_receive(&q, &m); sleep_us(300); }
        /* sleep_us(300) simulates a consumer slower than the producer */
        if (m.n != m.copy_of_n) torn++;             /* the two fields do not match      */
        if (m.n != expected)    skipped++;          /* not the message that was due     */
        expected = m.n + 1;
    }
    pthread_join(h, NULL);
    printf("mode %-10s  received %d  out of order or repeated %u  inconsistent %u\n",
           by_reference ? "reference" : "copy", MESSAGES, skipped, torn);
    return 0;
}
