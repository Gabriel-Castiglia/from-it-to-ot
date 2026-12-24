/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: tcp_client.c - sends a text to a TCP server and shows the response */
#include <stdio.h>       /* printf, fprintf, perror                                 */
#include <stdlib.h>      /* atoi                                                    */
#include <string.h>      /* strlen, memset                                          */
#include <unistd.h>      /* close                                                   */
#include <arpa/inet.h>   /* inet_pton: text -> binary address                       */
#include <sys/socket.h>  /* socket, connect, send, recv                             */

int main(int argc, char *argv[])
{
    if (argc != 4) {                                  /* program, IP, port, text      */
        fprintf(stderr, "usage: %s IP PORT TEXT\n", argv[0]);   /* stderr: for errors */
        return 1;
    }

    int s = socket(AF_INET, SOCK_STREAM, 0);          /* the same kind of window      */
    if (s < 0) { perror("socket"); return 1; }

    struct sockaddr_in srv;                           /* where we want to go          */
    memset(&srv, 0, sizeof srv);
    srv.sin_family = AF_INET;
    srv.sin_port = htons((uint16_t)atoi(argv[2]));
    if (inet_pton(AF_INET, argv[1], &srv.sin_addr) != 1) {   /* "192.0.2.10" -> 4 bytes */
        fprintf(stderr, "invalid address: %s\n", argv[1]);
        return 1;
    }

    /* connect() does the three-way handshake of chapter 4. It blocks until the
       handshake ends: completed, refused (RST), or no answer (timed out). */
    if (connect(s, (struct sockaddr *)&srv, sizeof srv) < 0) { perror("connect"); return 1; }

    size_t length = strlen(argv[3]);                  /* bytes of text, without the 0 */
    if (send(s, argv[3], length, 0) != (ssize_t)length) { perror("send"); return 1; }

    /* The echo can arrive in several pieces: read until 'length' bytes are in. */
    char buf[1024];
    size_t received = 0;
    while (received < length && received < sizeof buf - 1) {
        ssize_t n = recv(s, buf + received, sizeof buf - 1 - received, 0);
        if (n <= 0) { if (n < 0) perror("recv"); break; }   /* 0 = the server closed  */
        received += (size_t)n;
    }
    buf[received] = '\0';                             /* end the text for printf      */
    printf("response (%zu bytes): %s\n", received, buf);     /* %zu: a size_t         */

    close(s);                                         /* sends FIN: an orderly close  */
    return 0;
}
