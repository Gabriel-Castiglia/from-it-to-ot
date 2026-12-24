/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: tcp_server.c - TCP echo server: sends back everything it receives */
#include <stdio.h>       /* printf, perror                                          */
#include <stdlib.h>      /* atoi: text to number                                    */
#include <string.h>      /* memset: fill memory with a value                        */
#include <unistd.h>      /* close                                                   */
#include <arpa/inet.h>   /* htons, htonl, ntohs, inet_ntop, struct sockaddr_in      */
#include <sys/socket.h>  /* socket, bind, listen, accept, recv, send                */

/* Sends the 'n' bytes of 'buf' through socket 's', even if send() takes them in
   pieces. Returns 0 if everything went out, -1 on error. The caller supplies all three
   parameters: the socket of the connection, the buffer, and how many bytes it holds. */
static int send_all(int s, const char *buf, size_t n)
{
    while (n > 0) {                                   /* while there is more to send  */
        ssize_t k = send(s, buf, n, MSG_NOSIGNAL);    /* k = how many it took         */
        if (k < 0) return -1;                         /* error: the connection broke  */
        buf += k;                                     /* move along the buffer...     */
        n -= (size_t)k;                               /* ...and subtract what went    */
    }
    return 0;
}

int main(int argc, char *argv[])
{
    int port = (argc > 1) ? atoi(argv[1]) : 5000;     /* port from argument, or 5000  */

    /* 1. Open the window: an IPv4 (AF_INET) stream socket (SOCK_STREAM = TCP). */
    int srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv < 0) { perror("socket"); return 1; }      /* perror explains the error    */

    /* Allow the port to be reused right away when the program restarts (section 5.9). */
    int one = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);

    /* 2. Hang the sign: at which address and port it serves. */
    struct sockaddr_in addr;                          /* IPv4 address + port          */
    memset(&addr, 0, sizeof addr);                    /* everything to zero first     */
    addr.sin_family = AF_INET;                        /* it is an IPv4 address        */
    addr.sin_addr.s_addr = htonl(INADDR_ANY);         /* any IP of this machine       */
    addr.sin_port = htons((uint16_t)port);            /* the port, in network order   */
    if (bind(srv, (struct sockaddr *)&addr, sizeof addr) < 0) { perror("bind"); return 1; }

    /* 3. Start serving: up to 8 clients can wait in line. */
    if (listen(srv, 8) < 0) { perror("listen"); return 1; }
    printf("listening on port %d\n", port);

    for (;;) {                                        /* serve clients forever        */
        /* 4. Wait for a client. accept() returns a NEW socket for it. */
        struct sockaddr_in cli;                       /* accept() fills in who it is  */
        socklen_t length = sizeof cli;                /* how much room we give it     */
        int conn = accept(srv, (struct sockaddr *)&cli, &length);
        if (conn < 0) { perror("accept"); continue; }

        char ip[INET_ADDRSTRLEN];                     /* room for "255.255.255.255"   */
        inet_ntop(AF_INET, &cli.sin_addr, ip, sizeof ip);  /* binary -> text          */
        unsigned p = ntohs(cli.sin_port);             /* client port, to host order   */
        printf("connection from %s:%u\n", ip, p);

        /* 5. Read and send back until the client closes. */
        char buf[1024];
        ssize_t n;
        while ((n = recv(conn, buf, sizeof buf, 0)) > 0)  /* n = bytes that arrived    */
            if (send_all(conn, buf, (size_t)n) < 0) { perror("send"); break; }
        if (n < 0) perror("recv");                    /* n == 0: the client closed    */

        printf("%s:%u closed\n", ip, p);
        close(conn);                                  /* 6. Close ITS socket, not srv */
    }
}
