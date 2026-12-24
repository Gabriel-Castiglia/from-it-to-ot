/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 19_subdevice_events.c - the skeleton of a SubDevice application
   on top of a generic multiprotocol API (section 4.4). The "stack" is simulated
   with a thread that plays the network: every 1 ms it leaves new outputs and calls the
   application's callback; every 40 ms it asks for an acyclic read.
   Usage: ./19_subdevice_events      short callbacks (the right way)
          ./19_subdevice_events -l   the output callback does the work itself (the pitfall) */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <pthread.h>
#include <stdatomic.h>
#include <time.h>

/* ===== The "stack" side (what comes precompiled in a real product) ===== */
typedef void (*callback_t)(void);
static callback_t cb_outputs, cb_read;
static uint8_t net_outputs[4], net_inputs[4];        /* the DPRAM, seen from the stack */
static pthread_mutex_t m_net = PTHREAD_MUTEX_INITIALIZER;
static atomic_int running = 1;
static long net_cycles = 0, late_cycles = 0;

static long now_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000L + t.tv_nsec / 1000;
}
static void sleep_us(long us)
{
    struct timespec t = { us / 1000000, (us % 1000000) * 1000 };
    nanosleep(&t, NULL);
}

static void *net_thread(void *arg)         /* simulates the network: a 1 ms cycle    */
{
    (void)arg;
    long next = now_us();
    while (running) {
        next += 1000;
        pthread_mutex_lock(&m_net);
        net_outputs[0]++;                    /* new outputs arrived from the MainDevice */
        pthread_mutex_unlock(&m_net);
        cb_outputs();                        /* the stack notifies the application     */
        if (++net_cycles % 40 == 0) cb_read();
        long wait_time = next - now_us();
        if (wait_time < 0) late_cycles++;    /* the callback took longer than a cycle  */
        else sleep_us(wait_time);
    }
    return NULL;
}
/* The API functions: register, read outputs, write inputs. */
static void api_register(callback_t s, callback_t l) { cb_outputs = s; cb_read = l; }
static void api_read_outputs(uint8_t *d)
{
    pthread_mutex_lock(&m_net); memcpy(d, net_outputs, 4); pthread_mutex_unlock(&m_net);
}
static void api_write_inputs(const uint8_t *d)
{
    pthread_mutex_lock(&m_net); memcpy(net_inputs, d, 4); pthread_mutex_unlock(&m_net);
}

/* ===== The application side (the only part you write) ===== */
enum { EV_OUTPUTS = 1, EV_READ = 2 };
static unsigned events = 0;                  /* bits of pending events                 */
static pthread_mutex_t m_ev = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  c_ev = PTHREAD_COND_INITIALIZER;
static long output_callbacks = 0, outputs_handled = 0, reads = 0;
static int slow_mode = 0;

static void publish(unsigned ev)             /* all a callback does: record and wake up */
{
    pthread_mutex_lock(&m_ev);
    events |= ev;                            /* if it was already recorded, they merge */
    pthread_cond_signal(&c_ev);
    pthread_mutex_unlock(&m_ev);
}
static void application_work(void)           /* read outputs, compute, write inputs    */
{
    uint8_t out[4], in[4];
    api_read_outputs(out);
    for (int i = 0; i < 4; i++) in[i] = (uint8_t)(out[i] + 1);    /* "logic": echo + 1 */
    sleep_us(1500);                          /* a 1.5 ms calculation, in both modes    */
    api_write_inputs(in);
    outputs_handled++;
}
static void on_outputs(void)
{
    output_callbacks++;
    if (slow_mode) application_work();       /* THE PITFALL: working inside the callback */
    else publish(EV_OUTPUTS);
}
static void on_read(void) { publish(EV_READ); }

int main(int argc, char **argv)
{
    slow_mode = argc > 1 && !strcmp(argv[1], "-l");
    api_register(on_outputs, on_read);                   /* 1. initialize and register  */
    pthread_t netw;
    pthread_create(&netw, NULL, net_thread, NULL);       /* 2. the stack goes online    */
    long end = now_us() + 500000;                        /* half a second of test       */
    while (now_us() < end) {                             /* 3. main loop                */
        pthread_mutex_lock(&m_ev);
        while (!events && now_us() < end) {              /* wait for an event (or 10 ms) */
            struct timespec t; clock_gettime(CLOCK_REALTIME, &t);
            t.tv_nsec += 10000000; if (t.tv_nsec >= 1000000000) { t.tv_sec++; t.tv_nsec -= 1000000000; }
            pthread_cond_timedwait(&c_ev, &m_ev, &t);
        }
        unsigned ev = events; events = 0;                /* take all the pending ones   */
        pthread_mutex_unlock(&m_ev);
        if (ev & EV_OUTPUTS) application_work();
        if (ev & EV_READ) reads++;                       /* the request would be answered here */
    }
    running = 0;
    pthread_join(netw, NULL);
    printf("mode: %s\n", slow_mode ? "work inside the callback" : "short callback + main loop");
    printf("network cycles %ld, cycles the network started late %ld\n", net_cycles, late_cycles);
    printf("output callbacks %ld, times the application computed %ld, reads handled %ld\n",
           output_callbacks, outputs_handled, reads);
    return 0;
}
