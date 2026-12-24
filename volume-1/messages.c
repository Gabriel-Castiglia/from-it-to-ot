/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: messages.c - length-prefixed messages over TCP (server and client) */
/* The headers of tcp_server.c, plus three new ones.                                */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>       /* also memcpy and strcmp                                 */
#include <stdint.h>       /* uint8_t: an unsigned byte                              */
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>   /* IPPROTO_TCP                                            */
#include <netinet/tcp.h>  /* TCP_NODELAY                                            */
#include <sys/socket.h>

/* Read EXACTLY n bytes: recv() may return fewer, so it is called again and again.
   Returns 1 if it got them all, 0 if the other side closed first, -1 on error. */
static int recv_exact(int s, uint8_t *buf, size_t n)
{
    size_t total = 0;
    while (total < n) {
        ssize_t k = recv(s, buf + total, n - total, 0);   /* ask for what is missing  */
        if (k == 0) return 0;                             /* closed in mid-message    */
        if (k < 0) return -1;
        total += (size_t)k;
    }
    return 1;
}

static int send_all(int s, const uint8_t *buf, size_t n)
{
    while (n > 0) {
        ssize_t k = send(s, buf, n, MSG_NOSIGNAL);
        if (k < 0) return -1;
        buf += k; n -= (size_t)k;
    }
    return 0;
}

/* A message = 2 bytes of length in big-endian + the contents. It is built in ONE
   buffer and sent with ONE call, so that it is not split (Nagle, chapter 4). */
static int send_message(int s, const char *txt)
{
    uint8_t buf[2 + 512];
    size_t n = strlen(txt);
    if (n > 512) return -1;                           /* this protocol's maximum      */
    buf[0] = (uint8_t)(n >> 8);                       /* length, high byte            */
    buf[1] = (uint8_t)n;                              /* length, low byte             */
    memcpy(buf + 2, txt, n);                          /* the contents go after it     */
    return send_all(s, buf, 2 + n);
}

/* Receive one complete message into 'txt' (which has room for 'cap' bytes). */
static int recv_message(int s, char *txt, size_t cap)
{
    uint8_t hdr[2];
    int r = recv_exact(s, hdr, 2);                    /* first, the 2 length bytes    */
    if (r <= 0) return r;
    size_t n = ((size_t)hdr[0] << 8) | hdr[1];        /* build the length (chapter 1) */
    if (n >= cap) return -1;                          /* too long: invalid message    */
    r = recv_exact(s, (uint8_t *)txt, n);             /* then, exactly n bytes        */
    if (r <= 0) return r;
    txt[n] = '\0';
    return 1;
}

int main(int argc, char *argv[])
{
    if (argc < 3) {
        fprintf(stderr, "usage: %s server PORT | %s client IP PORT\n", argv[0], argv[0]);
        return 1;
    }
    char txt[600];

    if (strcmp(argv[1], "server") == 0) {             /* strcmp == 0: equal texts     */
        int srv = socket(AF_INET, SOCK_STREAM, 0), one = 1;
        setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
        /* Initializer with field names: the fields that are not named are set to 0. */
        struct sockaddr_in d = { .sin_family = AF_INET,
                                 .sin_port = htons((uint16_t)atoi(argv[2])),
                                 .sin_addr.s_addr = htonl(INADDR_ANY) };
        if (bind(srv, (struct sockaddr *)&d, sizeof d) < 0 || listen(srv, 4) < 0) {
            perror("bind/listen"); return 1;
        }
        int conn = accept(srv, NULL, NULL);           /* NULL: we skip its address    */
        if (conn < 0) { perror("accept"); return 1; }
        while (recv_message(conn, txt, sizeof txt) == 1) {
            printf("message: \"%s\"\n", txt);
            char resp[64];
            snprintf(resp, sizeof resp, "received %zu bytes", strlen(txt)); /* build text */
            if (send_message(conn, resp) < 0) break;
        }
        close(conn); close(srv);
    } else if (argc == 4) {                           /* client mode                  */
        int s = socket(AF_INET, SOCK_STREAM, 0), one = 1;
        setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);   /* no Nagle       */
        struct sockaddr_in d = { .sin_family = AF_INET, .sin_port = htons((uint16_t)atoi(argv[3])) };
        if (inet_pton(AF_INET, argv[2], &d.sin_addr) != 1) {
            fprintf(stderr, "invalid address: %s\n", argv[2]); return 1;
        }
        if (connect(s, (struct sockaddr *)&d, sizeof d) < 0) { perror("connect"); return 1; }
        const char *requests[] = { "read 0 2", "write to 5 100", "read 5 1" };
        for (int i = 0; i < 3; i++)                   /* three messages in a row,      */
            send_message(s, requests[i]);             /* without waiting for replies   */
        for (int i = 0; i < 3; i++)                   /* and then the three responses  */
            if (recv_message(s, txt, sizeof txt) == 1) printf("response: %s\n", txt);
        close(s);
    }
    return 0;
}
