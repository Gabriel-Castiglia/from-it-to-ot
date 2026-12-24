/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 30_modbus_server.c
 * A minimal Modbus TCP server, without libraries: 100 coils and 100 holding registers in
 * memory, functions 01, 03, 05, 06, and 16, and exceptions 01, 02, and 03 (section 7.4).
 * It serves up to 8 clients at once with poll() (section 5.7 of Volume 1).
 *
 * Usage: ./30_modbus_server <port>         (502 needs privileges; for testing, 1502)
 * Compile: gcc -std=c11 -Wall -Wextra -Wpedantic -O2 30_modbus_server.c -o 30_modbus_server
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <poll.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>                       /* struct timeval */

#define N_COILS 100
#define N_REGS  100
#define MAX_CLIENTS 8

static uint8_t  coils[N_COILS];             /* one byte per coil: simple, though it wastes memory */
static uint16_t regs[N_REGS];               /* holding registers: 16 bits each */

static uint16_t be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }
static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }

/* TCP is a stream (section 5.5 of Volume 1): keep trying until there are 'len' bytes */
static int recv_all(int fd, uint8_t *buf, size_t len)
{
    for (size_t done = 0; done < len; ) {
        ssize_t r = recv(fd, buf + done, len - done, 0);
        if (r <= 0) return -1;              /* 0: the client closed; -1: error or time limit */
        done += (size_t)r;
    }
    return 0;
}

/* Processes a PDU (function + data) and writes the response to 'res'. Returns its length. */
static size_t handle_pdu(const uint8_t *pdu, size_t len, uint8_t *res)
{
    uint8_t fc = pdu[0];
    uint8_t exc = 0;                        /* exception code, 0 = no error */
    size_t n = 0;
    uint16_t addr = len >= 3 ? be16(pdu + 1) : 0;
    uint16_t qty = len >= 5 ? be16(pdu + 3) : 0;

    switch (fc) {
    case 0x01:                              /* Read Coils */
        if (len != 5 || qty < 1 || qty > 2000) { exc = 3; break; }
        if ((uint32_t)addr + qty > N_COILS)    { exc = 2; break; }
        res[n++] = fc;
        res[n++] = (uint8_t)((qty + 7) / 8);    /* bytes that follow: 8 coils per byte */
        memset(res + n, 0, res[1]);
        for (uint16_t i = 0; i < qty; i++)      /* the first coil goes in bit 0 */
            if (coils[addr + i]) res[n + i / 8] |= (uint8_t)(1u << (i % 8));
        n += res[1];
        break;
    case 0x03:                              /* Read Holding Registers */
        if (len != 5 || qty < 1 || qty > 125)  { exc = 3; break; }
        if ((uint32_t)addr + qty > N_REGS)     { exc = 2; break; }
        res[n++] = fc;
        res[n++] = (uint8_t)(qty * 2);
        for (uint16_t i = 0; i < qty; i++, n += 2) put16(res + n, regs[addr + i]);
        break;
    case 0x05:                              /* Write Single Coil: FF00 = 1, 0000 = 0 */
        if (len != 5 || (qty != 0xFF00 && qty != 0x0000)) { exc = 3; break; }
        if (addr >= N_COILS) { exc = 2; break; }
        coils[addr] = qty == 0xFF00;
        memcpy(res, pdu, 5); n = 5;         /* the response echoes the request */
        break;
    case 0x06:                              /* Write Single Register */
        if (len != 5) { exc = 3; break; }
        if (addr >= N_REGS) { exc = 2; break; }
        regs[addr] = qty;                   /* here "qty" is the value to write */
        memcpy(res, pdu, 5); n = 5;
        break;
    case 0x10: {                            /* Write Multiple Registers */
        if (len < 6 || qty < 1 || qty > 123 || pdu[5] != qty * 2 || len != 6u + pdu[5]) { exc = 3; break; }
        if ((uint32_t)addr + qty > N_REGS) { exc = 2; break; }
        for (uint16_t i = 0; i < qty; i++) regs[addr + i] = be16(pdu + 6 + 2 * i);
        memcpy(res, pdu, 5); n = 5;         /* responds with function, address, and quantity */
        break;
    }
    default:
        exc = 1;                            /* Illegal Function */
    }
    if (exc) {                              /* exception response: function | 0x80 */
        res[0] = (uint8_t)(fc | 0x80);
        res[1] = exc;
        n = 2;
    }
    return n;
}

/* Reads one complete request (MBAP + PDU) from a client and responds. -1 if it has to be closed. */
static int one_request(int fd)
{
    uint8_t adu[260], res[260];             /* 260 bytes: the longest Modbus TCP ADU */
    if (recv_all(fd, adu, 7) < 0) return -1;            /* the MBAP header */
    uint16_t length = be16(adu + 4);        /* bytes that follow: unit + PDU */
    if (be16(adu + 2) != 0 || length < 2 || length > 254) return -1;  /* not Modbus: drop it */
    if (recv_all(fd, adu + 7, length - 1u) < 0) return -1;
    size_t n = handle_pdu(adu + 7, length - 1u, res + 7);
    memcpy(res, adu, 4);                    /* same transaction and protocol as the request */
    put16(res + 4, (uint16_t)(n + 1));      /* length = unit + response PDU */
    res[6] = adu[6];                        /* same unit */
    printf("request: transaction %u, unit %u, function 0x%02X -> %s\n", be16(adu), adu[6],
           adu[7], (res[7] & 0x80) ? "exception" : "ok");
    fflush(stdout);
    return send(fd, res, 7 + n, MSG_NOSIGNAL) == (ssize_t)(7 + n) ? 0 : -1;
}

int main(int argc, char **argv)
{
    if (argc != 2) { fprintf(stderr, "usage: %s <port>\n", argv[0]); return 2; }
    for (int i = 0; i < N_REGS; i++) regs[i] = (uint16_t)(i * 10);   /* recognizable values */

    int srv = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);     /* restart without waiting */
    struct sockaddr_in a = {0};
    a.sin_family = AF_INET;
    a.sin_port = htons((uint16_t)atoi(argv[1]));
    a.sin_addr.s_addr = htonl(INADDR_ANY);  /* all the interfaces */
    if (bind(srv, (struct sockaddr *)&a, sizeof a) < 0 || listen(srv, 4) < 0) {
        perror("bind/listen"); return 1;
    }
    printf("listening on port %s\n", argv[1]); fflush(stdout);

    struct pollfd fds[1 + MAX_CLIENTS];
    int nfds = 1;
    fds[0].fd = srv; fds[0].events = POLLIN;
    for (;;) {
        if (poll(fds, (nfds_t)nfds, -1) < 0) { perror("poll"); return 1; }
        if (fds[0].revents & POLLIN) {      /* a new client */
            int c = accept(srv, NULL, NULL);
            if (c >= 0 && nfds < 1 + MAX_CLIENTS) {
                struct timeval limit = { .tv_sec = 2 };   /* half a request does not hold up the rest forever */
                setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
                fds[nfds++] = (struct pollfd){.fd = c, .events = POLLIN};
            } else if (c >= 0) close(c);      /* no room: it is refused */
        }
        for (int i = 1; i < nfds; i++) {
            if (!(fds[i].revents & (POLLIN | POLLHUP | POLLERR))) continue;
            if (one_request(fds[i].fd) < 0) { /* it closed or sent garbage: its slot is freed */
                close(fds[i].fd);
                fds[i] = fds[--nfds];
                i--;
            }
        }
    }
}
