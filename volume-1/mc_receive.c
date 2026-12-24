/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: mc_receive.c - join a multicast group and show what arrives */
#define _DEFAULT_SOURCE   /* also ask for the network definitions that are not standard C */
/* The headers of tcp_server.c (without string.h), plus the commented one.          */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>  /* struct ip_mreq, IP_ADD_MEMBERSHIP                       */
#include <sys/socket.h>

int main(int argc, char *argv[])
{
    if (argc != 4) {
        fprintf(stderr, "usage: %s GROUP PORT IP_OF_MY_CARD\n", argv[0]);
        return 1;
    }
    int s = socket(AF_INET, SOCK_DGRAM, 0), one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);  /* several receivers  */

    struct sockaddr_in d = { .sin_family = AF_INET, .sin_port = htons((uint16_t)atoi(argv[2])),
                             .sin_addr.s_addr = htonl(INADDR_ANY) };
    if (bind(s, (struct sockaddr *)&d, sizeof d) < 0) { perror("bind"); return 1; }

    /* Join: the system sends the IGMP message of chapter 4 and asks the card to
       accept the group's MAC, 01:00:5e:... */
    struct ip_mreq m;
    inet_pton(AF_INET, argv[1], &m.imr_multiaddr);    /* the group, e.g. 239.192.1.10 */
    inet_pton(AF_INET, argv[3], &m.imr_interface);    /* through which of my cards    */
    if (setsockopt(s, IPPROTO_IP, IP_ADD_MEMBERSHIP, &m, sizeof m) < 0) {
        perror("IP_ADD_MEMBERSHIP"); return 1;
    }
    printf("joined %s\n", argv[1]);

    for (;;) {
        char buf[1500];
        struct sockaddr_in from; socklen_t l = sizeof from;
        ssize_t n = recvfrom(s, buf, sizeof buf, 0, (struct sockaddr *)&from, &l);
        if (n < 0) { perror("recvfrom"); break; }
        char ip[INET_ADDRSTRLEN];
        printf("%zd bytes from %s\n", n, inet_ntop(AF_INET, &from.sin_addr, ip, sizeof ip));
    }
    return 0;                         /* at program exit, the system leaves the group */
}
