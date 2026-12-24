/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 19_frame_budget.c - how many frames per cycle does a given process
   image need, and how much wire time do they take? It distributes the process data
   over LRW datagrams the way a typical configurator does (cutting between
   SubDevices) and adds the two usual management datagrams: a 1-byte LRD
   (the state of the mailboxes) and an 8-byte ARMW (the DC time).
   Usage: ./19_frame_budget [-s] [-n] [-c cycle_us] out:in [out:in ...]
        -s  outputs and inputs in separate logical segments (by default, overlapped)
        -n  without Distributed Clocks (no ARMW)                                    */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FRAME_PAYLOAD 1498  /* 1500 of Ethernet payload - 2 of the EtherCAT header   */
#define DG_HDR        12    /* 10 of datagram header + 2 of the WKC                  */
#define MAX_FRAMES    16

static int payload[MAX_FRAMES];     /* bytes of datagrams in each frame               */
static int lrw[MAX_FRAMES];         /* process bytes carried by the LRW of the frame  */
static int n_frames = 0;

static void new_frame(void) { payload[n_frames] = 0; lrw[n_frames] = 0; n_frames++; }

int main(int argc, char **argv)
{
    int separate = 0, dc = 1, cycle_us = 250, i = 1;
    for (; i < argc && argv[i][0] == '-'; i++) {
        if (!strcmp(argv[i], "-s")) separate = 1;
        else if (!strcmp(argv[i], "-n")) dc = 0;
        else if (!strcmp(argv[i], "-c") && i + 1 < argc) cycle_us = atoi(argv[++i]);
        else { fprintf(stderr, "unknown option: %s\n", argv[i]); return 2; }
    }
    if (i >= argc) { fprintf(stderr, "usage: %s [-s] [-n] [-c cycle_us] out:in ...\n", argv[0]); return 2; }

    new_frame();
    int total_out = 0, total_in = 0;
    for (; i < argc; i++) {
        int out, in;
        if (sscanf(argv[i], "%d:%d", &out, &in) != 2) { fprintf(stderr, "bad: %s\n", argv[i]); return 2; }
        total_out += out; total_in += in;
        /* Logical segment of this SubDevice: when overlapped, the LRW carries the outputs
           and the ESC writes the inputs over the same bytes; otherwise, one goes right
           after the other. */
        int segment = separate ? out + in : (out > in ? out : in);
        while (segment > 0) {
            int hdr = lrw[n_frames - 1] ? 0 : DG_HDR;     /* the first byte opens the LRW */
            int room = FRAME_PAYLOAD - payload[n_frames - 1] - hdr;
            if (room <= 0 || (lrw[n_frames - 1] && segment > room && segment <= FRAME_PAYLOAD - DG_HDR)) {
                if (n_frames == MAX_FRAMES) { fprintf(stderr, "too many frames\n"); return 2; }
                new_frame();                              /* cut between SubDevices     */
                continue;
            }
            int part = segment < room ? segment : room;   /* a single one bigger than a frame is split */
            payload[n_frames - 1] += part + hdr; lrw[n_frames - 1] += part; segment -= part;
        }
    }
    /* Management: 1-byte LRD and, with DC, 8-byte ARMW; they travel together where they fit. */
    int management = (1 + DG_HDR) + (dc ? 8 + DG_HDR : 0);
    if (payload[n_frames - 1] + management > FRAME_PAYLOAD) {
        if (n_frames == MAX_FRAMES) { fprintf(stderr, "too many frames\n"); return 2; }
        new_frame();
    }
    payload[n_frames - 1] += management;

    printf("image: %d B of outputs, %d B of inputs (%s)\n", total_out, total_in,
           separate ? "separate segments" : "overlapped segments");
    printf("frame  LRW(B)  EtherCAT(B)  on the wire(B)    time(µs)\n");
    double t_total = 0;
    for (int t = 0; t < n_frames; t++) {
        int wire = 14 + 2 + payload[t] + 4;               /* Ethernet + EtherCAT + FCS  */
        if (wire < 64) wire = 64;                         /* minimum Ethernet frame     */
        double us = (wire + 20) * 0.08;                   /* + preamble and gap         */
        t_total += us;
        printf("%5d  %6d  %11d  %14d  %10.1f\n", t + 1, lrw[t], payload[t] + 2, wire, us);
    }
    printf("total: %d frame(s), %.1f µs on the wire = %.0f %% of a %d µs cycle\n",
           n_frames, t_total, 100.0 * t_total / cycle_us, cycle_us);
    return 0;
}
