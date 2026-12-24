/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* 20_soem_maindevice.c: a complete EtherCAT MainDevice with SOEM 2.x (ecx_* API).
 * It scans the network, takes it to Op, cycles against an absolute time, and watches the WKC.
 * Usage:  sudo ./md_soem <interface> [cycle_us] [seconds] [dc]
 * "dc" turns on SYNC0 in the SubDevices that have distributed clocks (chapter 3).
 * The example logic copies the first input to the first output: use it only on a test
 * bench with I/O that has nothing connected that can move.
 * SOEM names its structures with "slave" (slavelist, ec_slavet): they are literals of the API. */
#include "soem/soem.h"
#include <inttypes.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sched.h>
#include <sys/mman.h>
#include <time.h>

static ecx_contextt ctx;                 /* all the state of the MainDevice: socket, SubDevices, groups */
static uint8 image[4096];                /* the process image: SOEM places outputs and inputs here */
static int64_t cycle_ns = 1000000;       /* 1 ms by default */
static volatile sig_atomic_t keep_running = 1;

static void on_interrupt(int s) { (void)s; keep_running = 0; }   /* Ctrl+C: leave the loop cleanly */

static void add_ns(struct timespec *t, int64_t ns)
{
    t->tv_nsec += ns;
    while (t->tv_nsec >= 1000000000L) { t->tv_nsec -= 1000000000L; t->tv_sec++; }
    while (t->tv_nsec < 0)            { t->tv_nsec += 1000000000L; t->tv_sec--; }
}

/* Pre-Op → Safe-Op hook: SOEM calls it for each SubDevice inside ecx_config_map_group. */
static int enable_sync0(ecx_contextt *c, uint16 sd)
{
    ecx_dcsync0(c, sd, TRUE, (uint32)cycle_ns, (int32)(cycle_ns / 4));   /* example shift time */
    return 0;
}

/* Follow the reference clock (section 3.3): a PI controller shifts the next wake-up so that the
 * frame always passes at the same point of the network cycle. Example gains: P = 0.01; I = 0.00002. */
static int64_t follow_dc(int64_t dc_time)
{
    static int64_t integral = 0;
    int64_t error = dc_time % cycle_ns;                 /* where the frame fell within the network cycle */
    if (error > cycle_ns / 2) error -= cycle_ns;        /* between −cycle/2 and +cycle/2 */
    integral += error;
    return -(error / 100 + integral / 50000);
}

static void show_states(void)
{
    ecx_readstate(&ctx);
    for (int i = 1; i <= ctx.slavecount; i++)
        if (ctx.slavelist[i].state != EC_STATE_OPERATIONAL)
            printf("  SubDevice %d: state 0x%02X, AL status code 0x%04X (%s)\n", i, ctx.slavelist[i].state,
                   ctx.slavelist[i].ALstatuscode, ec_ALstatuscode2string(ctx.slavelist[i].ALstatuscode));
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s <interface> [cycle_us] [seconds] [dc]\n", argv[0]); return 2; }
    if (argc > 2) cycle_ns = atoll(argv[2]) * 1000;
    if (cycle_ns <= 0) { fprintf(stderr, "cycle_us has to be greater than 0\n"); return 2; }
    long seconds = argc > 3 ? atol(argv[3]) : 10;
    int with_dc = argc > 4 && strcmp(argv[4], "dc") == 0;

    /* 1. Open the network card with a raw socket and in promiscuous mode: this takes root, or
     *    CAP_NET_RAW and CAP_NET_ADMIN. */
    if (!ecx_init(&ctx, argv[1])) { printf("could not open %s\n", argv[1]); return 1; }

    /* 2. Count the SubDevices, read their SII, assign their station addresses, and take them to Pre-Op. */
    int n = ecx_config_init(&ctx);
    if (n <= 0) {
        printf("0 SubDevices on %s: check the power and the cable (section 5.3)\n", argv[1]);
        ecx_close(&ctx);
        return 1;
    }
    printf("%d SubDevices\n", n);

    /* 3. Distributed clocks: measure the delays and choose the reference clock (section 3.3). */
    if (ecx_configdc(&ctx) && with_dc)
        for (int i = 1; i <= n; i++)
            if (ctx.slavelist[i].hasdc) ctx.slavelist[i].PO2SOconfig = enable_sync0;

    /* 4. Set up SMs, FMMUs, and the process image; SOEM requests Safe-Op from each SubDevice. */
    ecx_config_map_group(&ctx, image, 0);
    for (int i = 1; i <= n; i++) {                                /* the mapping calculates the bits */
        ec_slavet *s = &ctx.slavelist[i];
        printf("  %d: %-16s vendor 0x%08" PRIX32 " product 0x%08" PRIX32 " outputs %3u bits"
               " inputs %3u bits%s\n", i, s->name, s->eep_man, s->eep_id, s->Obits, s->Ibits,
               s->hasdc ? " DC" : "");
    }
    ec_groupt *g = &ctx.grouplist[0];
    int expected_wkc = g->outputsWKC * 2 + g->inputsWKC;          /* LRW: outputs add 2, inputs add 1 */
    printf("image: outputs %u B, inputs %u B; expected WKC %d\n",
           g->Obytes, g->Ibytes, expected_wkc);
    if (ecx_statecheck(&ctx, 0, EC_STATE_SAFE_OP, EC_TIMEOUTSTATE * 4) != EC_STATE_SAFE_OP) {
        printf("the network did not reach Safe-Op\n");
        show_states();
        ctx.slavelist[0].state = EC_STATE_INIT;                    /* leave none of them halfway */
        ecx_writestate(&ctx, 0);
        ecx_close(&ctx);
        return 1;
    }

    /* 5. Real time: locked memory (section 3.4 of Volume 2) and SCHED_FIFO (section 8.1 of Volume 2). */
    if (mlockall(MCL_CURRENT | MCL_FUTURE) != 0) perror("mlockall");
    struct sched_param sp = { .sched_priority = 99 };
    if (sched_setscheduler(0, SCHED_FIFO, &sp) != 0) perror("SCHED_FIFO");
    signal(SIGINT, on_interrupt);

    /* 6. Request Op with the outputs at zero already circulating: the SubDevice watchdog wants frames.
     *    ecx_writestate only requests it; ecx_statecheck reads the real state, up to 50 ms per pass. */
    ctx.slavelist[0].state = EC_STATE_OPERATIONAL;                 /* 0 means "all of them" (broadcast) */
    ecx_send_processdata(&ctx);
    ecx_receive_processdata(&ctx, EC_TIMEOUTRET);
    ecx_writestate(&ctx, 0);
    int al_state, passes = 0;
    do {
        ecx_send_processdata(&ctx);
        ecx_receive_processdata(&ctx, EC_TIMEOUTRET);
        al_state = ecx_statecheck(&ctx, 0, EC_STATE_OPERATIONAL, 50000);
    } while (al_state != EC_STATE_OPERATIONAL && ++passes < 40);
    if (al_state != EC_STATE_OPERATIONAL) {
        printf("the network did not reach Op\n");
        show_states();
        ctx.slavelist[0].state = EC_STATE_INIT;                    /* leave none of them halfway */
        ecx_writestate(&ctx, 0);
        ecx_close(&ctx);
        return 1;
    }
    printf("Op\n");

    /* 7. The loop: wake up against an absolute time (section 3.6 of Volume 2), send, receive, calculate. */
    struct timespec t, now;
    int wait_us = (int)(cycle_ns / 2000);        /* half a cycle: a frame not back by then counts as lost */
    clock_gettime(CLOCK_MONOTONIC, &t);
    int64_t cycles = 0, bad_ones = 0, late_max = 0, correction = 0;
    int64_t total = seconds * 1000000000LL / cycle_ns;
    while (keep_running && cycles < total) {
        add_ns(&t, cycle_ns + correction);
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, NULL);
        clock_gettime(CLOCK_MONOTONIC, &now);
        int64_t late = (now.tv_sec - t.tv_sec) * 1000000000LL + (now.tv_nsec - t.tv_nsec);
        if (late > late_max) late_max = late;

        ecx_send_processdata(&ctx);                                /* outputs of the previous cycle */
        int wkc = ecx_receive_processdata(&ctx, wait_us);          /* inputs of this cycle */
        if (wkc < expected_wkc) bad_ones++;                        /* some SubDevice did not do its part */
        else if (g->Ibytes && g->Obytes) g->outputs[0] = g->inputs[0];   /* the "application" */
        if (with_dc && ctx.slavelist[0].hasdc && wkc > 0) correction = follow_dc(ctx.DCtime);
        cycles++;
    }

    /* 8. Shut down cleanly: all SubDevices to Init, and release the network card. */
    printf("%" PRId64 " cycles; low WKC in %" PRId64 "; late wake-up, maximum %" PRId64 " µs\n",
           cycles, bad_ones, late_max / 1000);
    ctx.slavelist[0].state = EC_STATE_INIT;
    ecx_writestate(&ctx, 0);
    ecx_close(&ctx);
    return 0;
}
