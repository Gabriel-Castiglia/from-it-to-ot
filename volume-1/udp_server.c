/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: udp_server.c - returns each datagram to whoever sent it */
/* The same headers as tcp_server.c.                                              */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>

int main(int argc, char *argv[])
{
    int port = (argc > 1) ? atoi(argv[1]) : 5001;
    int s = socket(AF_INET, SOCK_DGRAM, 0);           /* SOCK_DGRAM = UDP             */
    if (s < 0) { perror("socket"); return 1; }

    struct sockaddr_in d = { .sin_family = AF_INET, .sin_port = htons((uint16_t)port),
                             .sin_addr.s_addr = htonl(INADDR_ANY) };
    if (bind(s, (struct sockaddr *)&d, sizeof d) < 0) { perror("bind"); return 1; }
    printf("UDP: listening on port %d\n", port);

    for (;;) {                                        /* no listen or accept: mailbox */
        char buf[1500];
        struct sockaddr_in from;                      /* recvfrom notes the sender    */
        socklen_t length = sizeof from;
        ssize_t n = recvfrom(s, buf, sizeof buf, 0, (struct sockaddr *)&from, &length);
        if (n < 0) { perror("recvfrom"); continue; }
        /* Answer to the same address and port it came from. */
        if (sendto(s, buf, (size_t)n, 0, (struct sockaddr *)&from, length) < 0) perror("sendto");
    }
}
