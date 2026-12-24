/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 16_datagrams.c - an EtherCAT frame travels through three simulated SubDevices.
   It builds a frame with two datagrams (a BRD to the status register and an LRW over the
   process image), passes it "on the fly" through three SubDevices with their FMMUs and
   shows how it comes back: the changed data, the ADP of the BRD, the working counter of
   each datagram, and the U/L bit of the source MAC, which the first SubDevice sets to 1.
   It does not use the network: it is the math the hardware does, written in C so you can follow it.
   Compile: gcc -std=c11 -Wall -Wextra -O2 16_datagrams.c -o 16_datagrams */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define CMD_BRD 7                 /* broadcast read: read from everyone */
#define CMD_LRW 12                /* logical read/write */
#define LOG_START 0x00010000u     /* where the logical process image begins */

/* An FMMU: "logical bytes [log, log+length) are my physical memory phys". */
struct fmmu { uint32_t log; uint16_t length; uint16_t phys; int writes; };
/* writes = 1: the SubDevice takes those bytes from the frame (outputs, SM2).
   writes = 0: the SubDevice puts its bytes into the frame (inputs, SM3). */

struct subdevice {
    const char *name;
    uint16_t al_status;           /* register 0x0130: 1 Init, 2 PreOp, 4 SafeOp, 8 Op */
    uint8_t mem[0x2000];          /* the internal memory of the ESC (registers + DPRAM) */
    struct fmmu f[2]; int nf;     /* its configured FMMUs */
};

/* Read and write little-endian integers inside the frame (chapter 1 of Volume 1). */
static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> 8 * i); }

/* Appends a datagram at the end; returns the new used length. */
static size_t datagram(uint8_t *t, size_t pos, uint8_t cmd, uint8_t idx,
                       uint32_t addr, uint16_t n, int has_more)
{
    t[pos] = cmd;                              /* command */
    t[pos + 1] = idx;                          /* index: the MainDevice uses it to match replies */
    put32(t + pos + 2, addr);                  /* address (32 bits) */
    put16(t + pos + 6, (uint16_t)(n | (has_more ? 0x8000 : 0)));  /* length + M bit */
    put16(t + pos + 8, 0);                     /* IRQ */
    memset(t + pos + 10, 0, n);                /* data: the MainDevice sends zeros or outputs */
    put16(t + pos + 10 + n, 0);                /* working counter, leaves as 0 */
    return pos + 10 + n + 2;
}

/* What the ESC of a SubDevice does with each datagram while the frame passes through.
   first = 1: it is the first one on the line, the one that marks the frame (U/L bit of the MAC). */
static void process(struct subdevice *s, uint8_t *t, size_t start, size_t end, int first)
{
    size_t p = start;
    if (first) t[6] |= 0x02;                /* U/L bit of the 1st byte of the source MAC */
    while (p < end) {
        uint8_t cmd = t[p];
        uint32_t addr = (uint32_t)(t[p + 2] | t[p + 3] << 8 | t[p + 4] << 16 | (uint32_t)t[p + 5] << 24);
        uint16_t n = le16(t + p + 6) & 0x07FF;   /* 11 bits of length */
        int has_more = le16(t + p + 6) & 0x8000; /* M bit: another datagram follows */
        uint8_t *dat = t + p + 10;
        uint8_t *wkc = dat + n;
        if (cmd == CMD_BRD) {                   /* everyone reads: OR of their values */
            uint16_t reg = (uint16_t)(addr >> 16);  /* in a BRD the high half is the register */
            for (uint16_t i = 0; i < n; i++) dat[i] |= s->mem[reg + i];
            put16(t + p + 2, (uint16_t)(le16(t + p + 2) + 1));      /* each ESC adds 1 to the ADP */
            put16(wkc, (uint16_t)(le16(wkc) + 1));
        } else if (cmd == CMD_LRW) {            /* each one checks whether any of its FMMUs falls inside */
            int did_read = 0, did_write = 0;
            for (int k = 0; k < s->nf; k++) {
                struct fmmu *f = &s->f[k];
                for (uint16_t i = 0; i < f->length; i++) {
                    uint32_t l = f->log + i;
                    if (l < addr || l >= addr + n) continue;    /* outside this datagram */
                    if (f->writes) { s->mem[f->phys + i] = dat[l - addr]; did_write = 1; }
                    else           { dat[l - addr] = s->mem[f->phys + i]; did_read = 1; }
                }
            }
            /* LRW rule: +1 if it read, +2 if it wrote, +3 if it did both. */
            put16(wkc, (uint16_t)(le16(wkc) + did_read + 2 * did_write));
        }
        p += 10 + n + 2;                        /* next datagram */
        if (!has_more) break;                   /* M bit at 0: that was the last one */
    }
}

static void dump(const char *title, const uint8_t *t, size_t n)
{
    printf("%s (%zu bytes)\n", title, n);
    for (size_t i = 0; i < n; i++) printf("%02x%s", t[i], (i % 16 == 15 || i == n - 1) ? "\n" : " ");
}

static void report(const uint8_t *t, size_t d1, size_t d2)
{
    printf("  BRD 0x0130: AL status (OR of all) = 0x%04x, WKC = %u\n",
           le16(t + d1 + 10), le16(t + d1 + 12));
    printf("  LRW 0x%08x: data =", LOG_START);
    for (int i = 0; i < 4; i++) printf(" %02x", t[d2 + 10 + i]);
    printf(", WKC = %u\n", le16(t + d2 + 14));
}

int main(void)
{
    /* Three SubDevices: outputs (1 byte), inputs (1 byte), and a device with both (1+1). */
    static struct subdevice sd[3] = {
        { "outputs", 8, {0}, { {LOG_START + 0, 1, 0x1000, 1} }, 1 },
        { "inputs",  8, {0}, { {LOG_START + 1, 1, 0x1100, 0} }, 1 },
        { "mixed",   8, {0}, { {LOG_START + 2, 1, 0x1000, 1}, {LOG_START + 3, 1, 0x1100, 0} }, 2 },
    };
    for (int i = 0; i < 3; i++) put16(sd[i].mem + 0x0130, sd[i].al_status);
    sd[1].mem[0x1100] = 0x5A;                  /* what the input device "reads from the field" */
    sd[2].mem[0x1100] = 0x3C;                  /* and the mixed one */

    for (int run = 0; run < 2; run++) {
        int how_many = run == 0 ? 3 : 2;       /* second run: the third one is disconnected */
        uint8_t t[64] = {0};
        memset(t, 0xFF, 6);                    /* destination MAC: broadcast */
        /* Source MAC of the MainDevice: one from the documentation range 00:00:5E:00:53:xx
           (RFC 9542), with the U/L bit at 0, so the change is visible when it comes back. */
        uint8_t mac[6] = {0x00, 0x00, 0x5E, 0x00, 0x53, 0x01};
        memcpy(t + 6, mac, 6);
        t[12] = 0x88; t[13] = 0xA4;            /* EtherType EtherCAT, big-endian */
        size_t d1 = 16;
        size_t d2 = datagram(t, d1, CMD_BRD, 0, 0x0130u << 16, 2, 1);
        size_t end = datagram(t, d2, CMD_LRW, 1, LOG_START, 4, 0);
        t[d2 + 10] = 0xA1;                     /* output for "outputs" */
        t[d2 + 12] = 0xB2;                     /* output for "mixed" */
        put16(t + 14, (uint16_t)((end - 16) | 0x1000));   /* header: length + type 1 */

        printf("=== run %d: %d SubDevices on the line ===\n", run + 1, how_many);
        if (run == 0) dump("leaves the MainDevice", t, end < 60 ? 60 : end);
        for (int i = 0; i < how_many; i++) process(&sd[i], t, d1, end, i == 0);
        if (run == 0) dump("returns to the MainDevice", t, end < 60 ? 60 : end);
        printf("  source MAC: leaves as 00:00:5e:00:53:01, returns as %02x:%02x:%02x:%02x:%02x:%02x\n",
               t[6], t[7], t[8], t[9], t[10], t[11]);
        report(t, d1, d2);
        printf("  expected: BRD = 3, LRW = 2 (outputs) + 1 (inputs) + 3 (mixed) = 6\n");
        printf("  output memory: \"outputs\" 0x%02x, \"mixed\" 0x%02x\n",
               sd[0].mem[0x1000], sd[2].mem[0x1000]);
        memset(sd[2].mem + 0x1000, 0, 1);      /* cleared for the second run */
    }
    return 0;
}
