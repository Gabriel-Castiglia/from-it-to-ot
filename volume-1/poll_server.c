/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: poll_server.c - echo server that handles many clients with one thread */
/* The headers of tcp_server.c, plus poll.h.                                        */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <poll.h>        /* poll, struct pollfd                                     */
#include <arpa/inet.h>
#include <sys/socket.h>

#define MAX 64                                        /* maximum number of clients    */

int main(int argc, char *argv[])
{
    int port = (argc > 1) ? atoi(argv[1]) : 5000, one = 1;
    int srv = socket(AF_INET, SOCK_STREAM, 0);
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in d = { .sin_family = AF_INET, .sin_port = htons((uint16_t)port),
                             .sin_addr.s_addr = htonl(INADDR_ANY) };
    if (bind(srv, (struct sockaddr *)&d, sizeof d) < 0 || listen(srv, 16) < 0) {
        perror("bind/listen"); return 1;
    }

    /* The list that poll() watches: each entry is a socket and the events of interest.
       Entry 0 is always the listening socket. */
    struct pollfd fds[MAX + 1];
    int n = 1;                                        /* how many entries are in use  */
    fds[0].fd = srv;
    fds[0].events = POLLIN;                           /* POLLIN: "something to read"  */

    for (;;) {
        /* Sleep until some socket has something. -1 = no time limit. */
        if (poll(fds, (nfds_t)n, -1) < 0) { perror("poll"); return 1; }

        if (fds[0].revents & POLLIN) {                /* revents: what has happened   */
            int c = accept(srv, NULL, NULL);          /* on the listening socket,
                                                         that means a new client      */
            if (c >= 0 && n <= MAX) {
                fds[n].fd = c; fds[n].events = POLLIN; fds[n].revents = 0; n++;
                printf("new client (%d connected)\n", n - 1);
            } else if (c >= 0) {
                close(c);                             /* full: turn it away           */
            }
        }
        for (int i = 1; i < n; i++) {                 /* check each client            */
            if (!(fds[i].revents & (POLLIN | POLLERR | POLLHUP))) continue;
            char buf[1024];
            ssize_t k = recv(fds[i].fd, buf, sizeof buf, 0);  /* no block: data waits   */
            if (k > 0) {
                send(fds[i].fd, buf, (size_t)k, MSG_NOSIGNAL);  /* echo (section 5.7) */
            } else {                                  /* 0 = closed; <0 = error       */
                close(fds[i].fd);
                fds[i] = fds[n - 1];                  /* fill the gap with the last   */
                n--; i--;                             /* and check this slot again    */
                printf("client closed (%d connected)\n", n - 1);
            }
        }
    }
}
