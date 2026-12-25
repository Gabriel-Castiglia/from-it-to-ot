/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: ecat_count.c - what an EtherCAT MainDevice does at startup, in miniature:
   it sends a read "to everyone" and counts how many SubDevices answered it.
   Only on a test bench: do not disconnect the MainDevice of a line in service to try it. */
#define _DEFAULT_SOURCE
/* The headers of raw_send.c, plus sys/time.h.                                      */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <sys/time.h>    /* struct timeval, for the timeout                         */
#include <net/if.h>
#include <linux/if_packet.h>
#include <linux/if_ether.h>
#include <arpa/inet.h>

#define ETHERTYPE_ECAT 0x88A4

int main(int argc, char *argv[])
{
    if (argc != 2) { fprintf(stderr, "usage: %s CARD\n", argv[0]); return 1; }

    int s = socket(AF_PACKET, SOCK_RAW, htons(ETHERTYPE_ECAT));   /* only 0x88A4 */
    if (s < 0) { perror("socket (missing sudo?)"); return 1; }
    struct sockaddr_ll a;
    memset(&a, 0, sizeof a);
    a.sll_family = AF_PACKET;
    a.sll_protocol = htons(ETHERTYPE_ECAT);
    a.sll_ifindex = (int)if_nametoindex(argv[1]);
    a.sll_halen = ETH_ALEN;
    memset(a.sll_addr, 0xFF, 6);
    if (bind(s, (struct sockaddr *)&a, sizeof a) < 0) { perror("bind"); return 1; }

    struct ifreq ifr;
    memset(&ifr, 0, sizeof ifr);
    strncpy(ifr.ifr_name, argv[1], IFNAMSIZ - 1);
    if (ioctl(s, SIOCGIFHWADDR, &ifr) < 0) { perror("SIOCGIFHWADDR"); return 1; }

    struct timeval tmo = { 0, 100000 };               /* wait 100 ms for its return   */
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tmo, sizeof tmo);

    uint8_t t[60];
    memset(t, 0, sizeof t);
    memset(t, 0xFF, 6);                               /* destination: broadcast       */
    memcpy(t + 6, ifr.ifr_hwaddr.sa_data, 6);         /* source: my MAC               */
    t[12] = 0x88; t[13] = 0xA4;                       /* EtherType EtherCAT           */
    /* From here on, everything is little-endian (chapter 2).                         */
    t[14] = 14;   t[15] = 0x10;                       /* EtherCAT header: length 14,
                                                         type 1 in the top 4 bits     */
    t[16] = 0x07;                                     /* command 7 = BRD, reads all   */
    t[17] = 0x00;                                     /* index: number of the request */
    t[18] = 0; t[19] = 0;                             /* position: BRD picks none     */
    t[20] = 0x00; t[21] = 0x00;                       /* register 0x0000 in each one  */
    t[22] = 2; t[23] = 0;                             /* read 2 bytes; last datagram  */
    t[24] = 0; t[25] = 0;                             /* interrupts: none             */
    /* t[26], t[27]: the 2 data bytes, at 0. t[28], t[29]: the counter, at 0.         */

    if (sendto(s, t, sizeof t, 0, (struct sockaddr *)&a, sizeof a) < 0) { perror("sendto"); return 1; }

    for (;;) {
        uint8_t r[1514];
        struct sockaddr_ll from; socklen_t l = sizeof from;
        ssize_t n = recvfrom(s, r, sizeof r, 0, (struct sockaddr *)&from, &l);
        if (n < 0) { printf("no frame came back: no SubDevices connected\n"); break; }
        if (from.sll_pkttype == PACKET_OUTGOING) continue; /* another socket with ETH_P_ALL sees it */
        if (n < 30) continue;
        unsigned wkc = (unsigned)(r[28] | r[29] << 8);     /* counter, little-endian  */
        printf("the frame came back: %u SubDevice(s) answered; register 0x0000 = 0x%02x%02x\n",
               wkc, r[27], r[26]);
        break;
    }
    close(s);
    return 0;
}
