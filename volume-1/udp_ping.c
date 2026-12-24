/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: udp_ping.c - measures the round trip of UDP datagrams: minimum, average, and maximum */
#define _POSIX_C_SOURCE 200809L   /* ask for the POSIX time functions (clock_gettime) */
/* The headers of tcp_server.c, plus three new ones.                                */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>      /* also memcmp                                             */
#include <stdint.h>      /* uint8_t, uint32_t                                       */
#include <time.h>        /* clock_gettime, nanosleep                                */
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/time.h>    /* struct timeval, for the timeout                         */

/* Current time in microseconds, from a clock that never goes backward. */
static double now_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);               /* unaffected by clock changes  */
    return t.tv_sec * 1e6 + t.tv_nsec / 1e3;          /* seconds and nanos -> micros  */
}

int main(int argc, char *argv[])
{
    if (argc != 4) { fprintf(stderr, "usage: %s IP PORT COUNT\n", argv[0]); return 1; }
    int count = atoi(argv[3]);

    int s = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in d = { .sin_family = AF_INET, .sin_port = htons((uint16_t)atoi(argv[2])) };
    if (s < 0) { perror("socket"); return 1; }
    if (inet_pton(AF_INET, argv[1], &d.sin_addr) != 1) {      /* 0: not an IP (errno untouched) */
        fprintf(stderr, "invalid address: %s\n", argv[1]); return 1;
    }

    /* connect() on UDP sends nothing: it only sets the destination and filters what arrives. */
    if (connect(s, (struct sockaddr *)&d, sizeof d) < 0) { perror("connect"); return 1; }

    struct timeval wait_time = { .tv_sec = 0, .tv_usec = 200000 }; /* 200 ms at most     */
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &wait_time, sizeof wait_time);

    double min = 1e9, max = 0, sum = 0;
    int ok = 0, lost = 0;
    for (uint32_t i = 0; i < (uint32_t)count; i++) {
        uint8_t msg[4] = { (uint8_t)(i >> 24), (uint8_t)(i >> 16),  /* send number,        */
                           (uint8_t)(i >> 8), (uint8_t)i };          /* in big-endian      */
        double t0 = now_us();
        send(s, msg, sizeof msg, 0);                  /* connected: send is enough    */
        uint8_t r[4];
        ssize_t n;
        do n = recv(s, r, sizeof r, 0);               /* waits up to 200 ms...        */
        while (n == 4 && memcmp(r, msg, 4) != 0);     /* ...and skips old responses   */
        double dt = now_us() - t0;
        if (n == 4) {                                 /* the response to THIS one     */
            ok++; sum += dt;
            if (dt < min) min = dt;
            if (dt > max) max = dt;
        } else {
            lost++;                                   /* the deadline passed: lost    */
        }
        struct timespec pause_time = { 0, 10 * 1000 * 1000 }; /* 10 ms between sends */
        nanosleep(&pause_time, NULL);
    }
    if (ok) printf("%d responses, %d lost: min %.1f us, avg %.1f us, max %.1f us\n",
                   ok, lost, min, sum / ok, max);
    else    printf("no responses (%d lost)\n", lost);
    close(s);
    return 0;
}
