/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: raw_capture.c - a minimal capture tool: shows the frames of one card */
#define _DEFAULT_SOURCE
/* The headers of raw_send.c (without ioctl.h), plus stdlib.h.                         */
#include <stdio.h>
#include <stdlib.h>             /* strtoul: hexadecimal text -> number                 */
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/socket.h>
#include <net/if.h>
#include <linux/if_packet.h>    /* also struct packet_mreq and PACKET_OUTGOING         */
#include <linux/if_ether.h>
#include <arpa/inet.h>

int main(int argc, char *argv[])
{
    if (argc < 2) { fprintf(stderr, "usage: %s CARD [ETHERTYPE_HEX]\n", argv[0]); return 1; }
    unsigned filter = (argc > 2) ? (unsigned)strtoul(argv[2], NULL, 16) : 0;  /* 0 = all */

    int s = socket(AF_PACKET, SOCK_RAW, htons(ETH_P_ALL));   /* ETH_P_ALL: any type   */
    if (s < 0) { perror("socket (missing sudo?)"); return 1; }

    /* Bind the socket to ONE card: otherwise it receives from all of them. */
    struct sockaddr_ll a;
    memset(&a, 0, sizeof a);
    a.sll_family = AF_PACKET;
    a.sll_protocol = htons(ETH_P_ALL);
    a.sll_ifindex = (int)if_nametoindex(argv[1]);
    if (a.sll_ifindex == 0) { perror("if_nametoindex"); return 1; }  /* 0 = all cards */
    if (bind(s, (struct sockaddr *)&a, sizeof a) < 0) { perror("bind"); return 1; }

    /* Promiscuous mode: the card also delivers frames meant for other MACs. */
    struct packet_mreq m;
    memset(&m, 0, sizeof m);
    m.mr_ifindex = a.sll_ifindex;
    m.mr_type = PACKET_MR_PROMISC;
    setsockopt(s, SOL_PACKET, PACKET_ADD_MEMBERSHIP, &m, sizeof m);

    for (;;) {
        uint8_t t[2048];
        struct sockaddr_ll from;                      /* recvfrom gives its origin    */
        socklen_t l = sizeof from;
        ssize_t n = recvfrom(s, t, sizeof t, 0, (struct sockaddr *)&from, &l);
        if (n < 14) continue;                         /* shorter than a header        */
        unsigned type_ = (unsigned)(t[12] << 8 | t[13]); /* EtherType, big-endian     */
        if (filter && type_ != filter) continue;

        printf("%s %02x:%02x:%02x:%02x:%02x:%02x -> %02x:%02x:%02x:%02x:%02x:%02x type 0x%04x  %zd bytes\n",
               from.sll_pkttype == PACKET_OUTGOING ? "OUT   " : "IN    ", /* did I send it? */
               t[6], t[7], t[8], t[9], t[10], t[11],  /* source                       */
               t[0], t[1], t[2], t[3], t[4], t[5],    /* destination                  */
               type_, n);
        for (ssize_t i = 0; i < n && i < 64; i++)     /* dump of the first 64         */
            printf("%02x%s", t[i], (i % 16 == 15) ? "\n" : " ");
        printf("\n");
    }
}
