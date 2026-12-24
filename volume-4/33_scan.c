/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* 33_scan.c  -  A PLC scan cycle written in C, to see what an IEC 61131-3
 * program does inside. It is not CODESYS or any real runtime: it is the SAME
 * execution model (read inputs -> execute the logic -> write outputs), so you
 * can see why a seal-in "holds itself" and how a TON counts.
 *
 * It reproduces three of the examples of the chapter, one scan per iteration:
 *   - Seal-in:                  Motor := (Start OR Motor) AND NOT Stop;
 *   - TON timer:                the output goes to 1 PT milliseconds after
 *                               the input went to 1, and not before.
 *   - CTUD counter:             counts rising edges, up and down.
 *
 * Compile:   gcc -std=c11 -Wall -Wextra -Wpedantic -O2 33_scan.c -o 33_scan
 * Run:       ./33_scan
 */
#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>

/* ----- The TON block, as IEC 61131-3 defines it ------------------------------
 * A function block has STATE of its own that survives between scans: that is why
 * it is a struct and not a plain function. 'IN' is the input, 'PT' the preset
 * time, 'Q' the output, 'ET' the elapsed time.                                  */
typedef struct {
    bool    q;          /* output Q: 1 when IN has been 1 for PT                 */
    uint32_t et;        /* ET: time elapsed with IN at 1, in ms                  */
} Ton;

/* One "scan" of the TON. dt_ms = how much time has passed since the last scan.  */
static void ton(Ton *t, bool in, uint32_t pt_ms, uint32_t dt_ms)
{
    if (!in) {                 /* IN at 0: the timer resets immediately          */
        t->et = 0;
        t->q  = false;
    } else {                   /* IN at 1: accumulates time until it reaches PT  */
        if (t->et < pt_ms) {
            t->et += dt_ms;
            if (t->et > pt_ms) t->et = pt_ms;  /* ET does not go past PT         */
        }
        t->q = (t->et >= pt_ms);               /* Q turns on only on reaching PT */
    }
}

/* ----- The CTUD block (up/down counter) -------------------------------------- */
typedef struct {
    int16_t cv;         /* CV: current value of the counter                      */
    bool    cu_prev;    /* previous state of CU, to count only the edges         */
    bool    cd_prev;    /* previous state of CD                                  */
} Ctud;

static void ctud(Ctud *c, bool cu, bool cd, bool reset, int16_t pv, bool *qu, bool *qd)
{
    if (reset) c->cv = 0;                               /* RESET overrides all   */
    else {
        if (cu && !c->cu_prev && c->cv < 32767) c->cv++;    /* rising edge of CU */
        if (cd && !c->cd_prev && c->cv > -32768) c->cv--;   /* rising edge of CD */
    }
    c->cu_prev = cu;
    c->cd_prev = cd;
    *qu = (c->cv >= pv);   /* QU: it reached the preset                          */
    *qd = (c->cv <= 0);    /* QD: it reached zero                                */
}

int main(void)
{
    /* Input process image: a copy that is read ONCE per scan. All the
     * logic works on this copy, not on the real world: that is why an input that
     * changes halfway through a scan is not seen until the next scan.           */
    bool Start, Stop;           /* seal-in buttons (pushbuttons)                 */
    bool Motor = false;         /* output with memory: it holds itself           */

    Ton  t1 = {0};
    Ctud parts = {0};
    bool QU, QD;

    const uint32_t PT_MS = 500;   /* the TON turns on 500 ms later               */
    const uint32_t DT_MS = 100;   /* each scan represents 100 ms of clock time   */
    const int16_t  PV    = 3;     /* the counter reports at 3 parts              */

    /* A script of inputs, one line per scan: {Start, Stop, sensorTON,
     * sensorUp, sensorDown}. It is what the PLC would "see" in each cycle.
     * In scans 2 and 3 the part sensor stays at 1: it is ONE part.              */
    struct { bool start, stop, ton_in, up, down; } script[] = {
        {0,0,0,0,0}, {1,0,0,0,0}, {0,0,1,1,0}, {0,0,1,1,0}, {0,0,1,0,0},
        {0,0,1,1,0}, {0,0,1,0,0}, {0,0,0,1,0}, {0,1,0,0,1}, {1,0,0,0,0},
    };
    const int N = (int)(sizeof script / sizeof script[0]);

    printf("scan     t(ms)  Start  Stop | Motor | TON.Q PT=%3ums | CV QU QD\n", PT_MS);
    printf("-------  -----  ------ ---- | ----- | ---------------- | --------\n");

    for (int k = 0; k < N; k++) {
        /* 1) READ INPUTS into the process image (only once)                     */
        Start = script[k].start;
        Stop  = script[k].stop;

        /* 2) EXECUTE THE LOGIC on the process image                             */
        Motor = (Start || Motor) && !Stop;        /* seal-in                     */
        ton(&t1, script[k].ton_in, PT_MS, DT_MS); /* timer                       */
        ctud(&parts, script[k].up, script[k].down, false, PV, &QU, &QD);

        /* 3) WRITE OUTPUTS (here they are only shown)                           */
        printf("  %2d     %4u     %d     %d   |   %d   |   %d    ET=%3u    | %2d  %d  %d\n",
               k, (unsigned)k * DT_MS, Start, Stop, Motor,
               t1.q, (unsigned)t1.et, parts.cv, QU, QD);
    }
    return 0;
}
