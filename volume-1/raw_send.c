/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: raw_send.c - build a complete Ethernet frame and put it on the cable.
   Only on a test bench: do not run it on the network of a running machine or of the office. */
#define _DEFAULT_SOURCE         /* ask for struct ifreq and the other Linux definitions */
#include <stdio.h>              /* printf, perror                                      */
#include <string.h>             /* memset, memcpy, strncpy, strlen                     */
#include <stdint.h>             /* uint8_t                                             */
#include <unistd.h>             /* close                                               */
#include <sys/socket.h>         /* socket, sendto                                      */
#include <sys/ioctl.h>          /* ioctl: ask the system for data about the card       */
#include <net/if.h>             /* if_nametoindex, struct ifreq                        */
#include <linux/if_packet.h>    /* struct sockaddr_ll: layer 2 address                 */
#include <linux/if_ether.h>     /* ETH_ALEN (6)                                        */
#include <arpa/inet.h>          /* htons                                               */

#define TEST_TYPE 0x88B5        /* local experimental EtherType (chapter 3)            */

int main(int argc, char *argv[])
{
    if (argc != 2) { fprintf(stderr, "usage: %s CARD   (e.g. enp3s0)\n", argv[0]); return 1; }

    /* A packet socket: the program builds the frame starting at the destination MAC. */
    int s = socket(AF_PACKET, SOCK_RAW, htons(TEST_TYPE));
    if (s < 0) { perror("socket (missing sudo?)"); return 1; }

    unsigned idx = if_nametoindex(argv[1]);           /* "enp3s0" -> card number      */
    if (idx == 0) { perror("if_nametoindex"); return 1; }

    struct ifreq ifr;                                 /* request for data on a card   */
    memset(&ifr, 0, sizeof ifr);
    strncpy(ifr.ifr_name, argv[1], IFNAMSIZ - 1);     /* about which card             */
    if (ioctl(s, SIOCGIFHWADDR, &ifr) < 0) { perror("SIOCGIFHWADDR"); return 1; }  /* its MAC */

    uint8_t t[60];                                    /* 60 = minimum without the FCS */
    memset(t, 0, sizeof t);                           /* the padding stays at zero    */
    memset(t, 0xFF, 6);                               /* destination: broadcast       */
    memcpy(t + 6, ifr.ifr_hwaddr.sa_data, 6);         /* source: the card's MAC       */
    t[12] = TEST_TYPE >> 8;                           /* EtherType in big-endian      */
    t[13] = TEST_TYPE & 0xFF;
    const char *txt = "Hello from a homemade frame";  /* the data: anything           */
    memcpy(t + 14, txt, strlen(txt));

    struct sockaddr_ll a;                             /* to: card, destination MAC    */
    memset(&a, 0, sizeof a);
    a.sll_family = AF_PACKET;
    a.sll_ifindex = (int)idx;                         /* through this card            */
    a.sll_halen = ETH_ALEN;                           /* 6-byte addresses             */
    memset(a.sll_addr, 0xFF, 6);                      /* destination (same as in t)   */

    ssize_t n = sendto(s, t, sizeof t, 0, (struct sockaddr *)&a, sizeof a);
    if (n < 0) { perror("sendto"); return 1; }
    printf("sent %zd bytes through %s (the card adds the FCS)\n", n, argv[1]);
    close(s);
    return 0;
}
