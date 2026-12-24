/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 16_counters.c - read the error counters of every ESC on a line
   with ONE frame: N APRD datagrams, each addressed to a different position.
   Usage:  sudo ./16_counters <interface> <positions> [clear]
   With "clear" it first sets everyone's counters to zero (one BWR) and waits 1 s.
   Only with the bus stopped: do not run it next to a MainDevice in operation. Stopping it takes
   the devices out of Op (an axis may be left without torque): stop the machine first.
   Compile: gcc -std=c11 -Wall -Wextra -O2 16_counters.c -o 16_counters */
#define _DEFAULT_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <sys/time.h>
#include <net/if.h>
#include <linux/if_packet.h>
#include <arpa/inet.h>

#define ETHERTYPE_ECAT 0x88A4
#define REG_ERRORS     0x0300   /* 0x0300..0x0313: errors per port, forwarded errors, lost links */
#define LENGTH         20       /* bytes read starting at 0x0300 */
#define MAX_POS        40       /* 40 × (10 + 20 + 2) bytes fit in one frame */

static int s;                   /* the raw socket */
static struct sockaddr_ll dest; /* where to send: the network card, as broadcast */
static uint8_t mac[6];

/* Builds the Ethernet and EtherCAT headers; returns where the first datagram starts. */
static size_t header(uint8_t *t, size_t datagrams_length)
{
    memset(t, 0xFF, 6);                                  /* destination: broadcast */
    memcpy(t + 6, mac, 6);                               /* source: this network card */
    t[12] = 0x88; t[13] = 0xA4;                          /* EtherType EtherCAT */
    t[14] = (uint8_t)datagrams_length;                   /* length, 11 bits, little-endian */
    t[15] = (uint8_t)(0x10 | ((datagrams_length >> 8) & 0x07));   /* type 1 = datagrams */
    return 16;
}

/* One datagram: command, index, ADP (position) and ADO (register), length, M bit. */
static size_t datagram(uint8_t *t, size_t p, uint8_t cmd, uint16_t adp, uint16_t ado,
                       uint16_t n, int has_more)
{
    t[p] = cmd; t[p + 1] = 0x40;                          /* index: a value of our own */
    t[p + 2] = (uint8_t)adp; t[p + 3] = (uint8_t)(adp >> 8);
    t[p + 4] = (uint8_t)ado; t[p + 5] = (uint8_t)(ado >> 8);
    uint16_t l = (uint16_t)(n | (has_more ? 0x8000 : 0)); /* bit 15: another one follows */
    t[p + 6] = (uint8_t)l; t[p + 7] = (uint8_t)(l >> 8);
    t[p + 8] = t[p + 9] = 0;                              /* IRQ */
    memset(t + p + 10, 0, n + 2u);                        /* data and WKC set to zero */
    return p + 10 + n + 2;
}

/* Sends the frame and waits for the one that comes back. */
static ssize_t round_trip(uint8_t *t, size_t n, uint8_t *r, size_t max)
{
    if (sendto(s, t, n < 60 ? 60 : n, 0, (struct sockaddr *)&dest, sizeof dest) < 0) {
        perror("sendto"); exit(1);
    }
    for (;;) {
        struct sockaddr_ll from; socklen_t l = sizeof from;
        ssize_t k = recvfrom(s, r, max, 0, (struct sockaddr *)&from, &l);
        if (k < 0) return -1;                             /* the wait timed out */
        /* Drops outgoing frames. This socket does not receive them, because Linux never copies them back to
           the sender; a socket opened with ETH_P_ALL would see the ones sent by others. */
        if (from.sll_pkttype == PACKET_OUTGOING) continue;
        return k;
    }
}

int main(int argc, char *argv[])
{
    if (argc < 3) { fprintf(stderr, "usage: %s INTERFACE POSITIONS [clear]\n", argv[0]); return 1; }
    int npos = atoi(argv[2]);
    if (npos < 1 || npos > MAX_POS) { fprintf(stderr, "positions: 1 to %d\n", MAX_POS); return 1; }

    s = socket(AF_PACKET, SOCK_RAW, htons(ETHERTYPE_ECAT));   /* only 0x88A4 frames */
    if (s < 0) { perror("socket (missing sudo?)"); return 1; }
    memset(&dest, 0, sizeof dest);
    dest.sll_family = AF_PACKET;
    dest.sll_protocol = htons(ETHERTYPE_ECAT);
    dest.sll_ifindex = (int)if_nametoindex(argv[1]);
    if (dest.sll_ifindex == 0) { fprintf(stderr, "interface %s does not exist\n", argv[1]); return 1; }
    dest.sll_halen = 6;
    memset(dest.sll_addr, 0xFF, 6);
    if (bind(s, (struct sockaddr *)&dest, sizeof dest) < 0) { perror("bind"); return 1; }
    struct ifreq ifr; memset(&ifr, 0, sizeof ifr);
    strncpy(ifr.ifr_name, argv[1], IFNAMSIZ - 1);
    if (ioctl(s, SIOCGIFHWADDR, &ifr) < 0) { perror("SIOCGIFHWADDR"); return 1; }
    memcpy(mac, ifr.ifr_hwaddr.sa_data, 6);
    struct timeval timeout = { 0, 100000 };              /* 100 ms for the frame to return */
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);

    uint8_t t[1514] = {0}, r[1514];                      /* zeroed: the padding goes out as zeros */
    if (argc > 3 && strcmp(argv[3], "clear") == 0) {
        /* BWR: everyone writes zeros to 0x0300..0x0313; writing there resets them to zero. */
        size_t p = header(t, 10 + LENGTH + 2);
        p = datagram(t, p, 8 /* BWR */, 0, REG_ERRORS, LENGTH, 0);
        ssize_t k = round_trip(t, p, r, sizeof r);
        printf("clear: %s\n", k < 0 ? "the frame did not come back" : "done");
        sleep(1);                                         /* let the traffic add up */
    }

    size_t p = header(t, (size_t)npos * (10 + LENGTH + 2));
    for (int i = 0; i < npos; i++)                        /* ADP = -i: the i-th one sees it as 0 */
        p = datagram(t, p, 1 /* APRD */, (uint16_t)(-i), REG_ERRORS, LENGTH, i < npos - 1);
    ssize_t k = round_trip(t, p, r, sizeof r);
    if (k < 0) {
        printf("no frame came back: there are no SubDevices or the network card has no link\n");
        return 0;
    }

    printf("pos WKC | inv0 rx0 | inv1 rx1 | fwd0 fwd1 | proc pdi | link0 link1\n");
    for (int i = 0; i < npos; i++) {
        const uint8_t *d = r + 16 + (size_t)i * (10 + LENGTH + 2) + 10;  /* data of datagram i */
        unsigned wkc = (unsigned)(d[LENGTH] | d[LENGTH + 1] << 8);
        if (wkc == 0) { printf("%3d   0 | (no SubDevice at this position)\n", i); continue; }
        printf("%3d %3u | %4u %3u | %4u %3u | %4u %4u | %4u %3u | %5u %5u\n", i, wkc,
               d[0], d[1], d[2], d[3],     /* 0x0300..0x0303: invalid frames and RX errors, ports 0 and 1 */
               d[8], d[9],                 /* 0x0308, 0x0309: forwarded errors, ports 0 and 1 */
               d[12], d[13],               /* 0x030C processing unit, 0x030D PDI */
               d[16], d[17]);              /* 0x0310, 0x0311: lost links, ports 0 and 1 */
    }
    close(s);
    return 0;
}
